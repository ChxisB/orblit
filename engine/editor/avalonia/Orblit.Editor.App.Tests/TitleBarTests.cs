using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.LogicalTree;
using Avalonia.Media;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests;

public sealed class TitleBarTests
{
    static IEnumerable<TextBlock> HeadingParts(EditorWindow window) => window.Bar.Heading.GetLogicalDescendants().OfType<TextBlock>();

    static string Heading(EditorWindow window) =>
        string.Join(" ", HeadingParts(window).Where(text => text.IsVisible).Select(text => text.Text));

    static MenuItem[] RunItems(EditorWindow window) => [.. ((MenuFlyout)window.Bar.MoreButton.Flyout!).Items.OfType<MenuItem>()];

    static MenuItem RunItem(EditorWindow window, string header) => RunItems(window).Single(item => AutomationProperties.GetName(item) == header);

    static string? Note(MenuItem item) => ((Panel)item.Header!).Children.OfType<TextBlock>().Last().Text;

    static string[] Words(Control control) => [.. control.GetLogicalDescendants().OfType<TextBlock>().Select(text => text.Text ?? "")];

    static HoverCard CardOf(Control control) => Assert.IsType<HoverCard>(ToolTip.GetTip(control));

    static string Keys(EditorWindow window, Key key) => Parts.KeyText(new KeyGesture(key, window.CommandKey));

    static void Press(EditorWindow window, Key key) =>
        window.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = key, KeyModifiers = window.CommandKey });

    [Fact]
    public void The_bar_shows_project_slash_scene_and_an_orange_dot_while_the_scene_has_edits()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize(new FakeScene { SceneFile = "res://main.oscn", ProjectName = "view_demo" });
            Assert.Equal("view_demo / main.oscn", Heading(window));
            Assert.Equal("main.oscn - view_demo", window.Title);
            Assert.False(window.Bar.EditedDot.IsVisible);

            MakeAnEdit(window);
            Assert.True(window.Bar.EditedDot.IsVisible);
            Assert.Equal(EditorColors.Accent, ((ISolidColorBrush)window.Bar.EditedDot.Fill!).Color);
            Assert.Equal("(*) main.oscn - view_demo", window.Title);

            Click(window.SaveButton);
            Assert.False(window.Bar.EditedDot.IsVisible);
        });
    }

    [Fact]
    public void A_scene_with_no_file_shows_the_project_alone()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize(new FakeScene { SceneFile = "", ProjectName = "" });

            Assert.Equal("Unnamed Project", Heading(window));
        });
    }

    [Fact]
    public void The_project_name_is_13_medium_and_soft_the_slash_dim_and_the_scene_soft()
    {
        UiThread.Run(() =>
        {
            var parts = HeadingParts(OpenAtReferenceSize()).ToArray();

            Assert.Equal(13, parts[0].FontSize);
            Assert.Equal(FontWeight.Medium, parts[0].FontWeight);
            Assert.Equal(EditorColors.TextSoft, ((ISolidColorBrush)parts[0].Foreground!).Color);
            Assert.Equal(EditorColors.Disabled, ((ISolidColorBrush)parts[1].Foreground!).Color);
            Assert.Equal(EditorColors.TextSoft, ((ISolidColorBrush)parts[2].Foreground!).Color);
        });
    }

    [Fact]
    public void The_logo_is_the_Orblit_mark_24_wide_after_the_traffic_lights()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.Equal("Orblit", window.Bar.Logo.IconName);
            var box = BoxOf(window.Bar.Logo, window);
            // The mark sits inside the menu button, which starts where the lights end.
            Assert.Equal(BoxOf(window.Bar.MenuButton, window).X + window.Bar.MenuButton.Padding.Left + window.Bar.MenuButton.BorderThickness.Left, box.X);
            Assert.Equal(92, BoxOf(window.Bar.MenuButton, window).X);
            Assert.Equal(28, box.Center.Y, 0.5);
            Assert.Equal(24, box.Width);
        });
    }

    [Fact]
    public void The_heading_only_names_the_project_and_the_Menu_button_is_the_one_way_to_the_menu()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.IsNotAssignableFrom<Button>(window.Bar.Heading);
            Assert.Empty(window.Bar.Heading.GetLogicalDescendants().OfType<Button>());
            Assert.Empty(window.Bar.Heading.GetLogicalDescendants().OfType<EditorIcon>());
        });
    }

    [Fact]
    public void The_more_menu_lists_the_ways_to_run_with_their_keys()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var command = window.CommandKey;

            Assert.Equal(
                [
                    ("Play the game", "Starts the scene Play settings pick", new KeyGesture(Key.B, command)),
                    ("Play this scene", "Starts from the scene you are in", new KeyGesture(Key.R, command)),
                ],
                RunItems(window).Select(item => (AutomationProperties.GetName(item), Note(item), item.InputGesture)));
        });
    }

    [Fact]
    public void Run_the_project_in_the_more_menu_plays_like_the_button()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var window = OpenAtReferenceSize(scene);

            RunItem(window, "Play the game").RaiseEvent(new RoutedEventArgs(MenuItem.ClickEvent));

            Assert.Equal(1, scene.Plays);
        });
    }

    [Fact]
    public void Command_B_runs_the_project()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var window = OpenAtReferenceSize(scene);

            var press = new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.B, KeyModifiers = window.CommandKey };
            window.RaiseEvent(press);

            Assert.True(press.Handled);
            Assert.Equal(1, scene.Plays);
        });
    }

    [Fact]
    public void Run_the_current_scene_gives_the_game_the_open_scene_file()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene { SceneFile = "res://levels/one.oscn" };
            var window = OpenAtReferenceSize(scene);
            scene.PlayedFlags.Add("--stale");

            Click(window.PlaySceneButton);

            Assert.Equal(1, scene.Plays);
            Assert.Equal(["--scene", "res://levels/one.oscn"], scene.PlayedFlags.TakeLast(2));
            Assert.DoesNotContain("--stale", scene.PlayedFlags);
        });
    }

    [Fact]
    public void Command_R_and_the_more_menu_run_the_current_scene()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene { SceneFile = "res://levels/one.oscn" };
            var window = OpenAtReferenceSize(scene);

            var press = new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.R, KeyModifiers = window.CommandKey };
            window.RaiseEvent(press);
            RunItem(window, "Play this scene").RaiseEvent(new RoutedEventArgs(MenuItem.ClickEvent));

            Assert.True(press.Handled);
            Assert.Equal(2, scene.Plays);
            Assert.Equal("res://levels/one.oscn", scene.PlayedFlags[^1]);
        });
    }

    [Fact]
    public void Run_the_current_scene_is_off_while_the_scene_has_no_file()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize(new FakeScene());

            Assert.True(window.PlayButton.IsEnabled);
            Assert.False(window.PlaySceneButton.IsEnabled);
            Assert.False(RunItem(window, "Play this scene").IsEnabled);
        });
    }

    [Fact]
    public void Play_and_Stop_show_their_icon_and_word_with_the_key_on_the_card()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.Equal(["Play"], Words(window.PlayButton));
            Assert.Equal(["Stop"], Words(window.StopButton));
            Assert.Equal(Keys(window, Key.B), CardOf(window.PlayButton).Key);
            Assert.Equal(Keys(window, Key.OemPeriod), CardOf(window.StopButton).Key);
            Assert.Equal("MainPlay", window.PlayButton.GetLogicalDescendants().OfType<EditorIcon>().Single().IconName);
        });
    }

    [Fact]
    public void Every_control_of_the_bar_has_a_card()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            Control[] controls = [.. window.Bar.Tabs, window.Bar.Switcher, window.Bar.MenuButton, window.PlayButton, window.StopButton, window.Bar.MoreButton, window.Bar.SearchButton];

            Assert.All(controls, control => Assert.False(string.IsNullOrEmpty(CardOf(control).Line)));
            Assert.Equal(Keys(window, Key.K), CardOf(window.Bar.SearchButton).Key);
        });
    }

    [Fact]
    public void Each_place_has_a_number_key_and_each_mode_card_gives_its_word()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.Equal(
                [("World", Keys(window, Key.D1)), ("Logic", Keys(window, Key.D2)), ("Game", Keys(window, Key.D3))],
                TitleBar.PlaceKeys(window.CommandKey));
            Assert.Equal(["2D", "3D", "Visual", "Code"], window.Bar.Tabs.Select(tab => CardOf(tab).Title));
            Assert.Equal("Visual script editor", CardOf(window.Bar.Tabs[2]).Engine);
        });
    }

    [Theory]
    [InlineData(Key.D1, "World · 3D")]
    [InlineData(Key.D2, "Logic · Visual")]
    [InlineData(Key.D3, "Game")]
    public void Command_and_a_number_open_the_place_on_its_first_mode(Key key, string place)
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Press(window, key);

            Assert.Equal(place, PlaceOf(window));
        });
    }

    [Fact]
    public void Play_gives_way_to_Stop_while_the_game_plays()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize(new FakeScene());

            Assert.Equal([true, true, false], [window.PlayButton.IsVisible, window.Bar.MoreButton.IsVisible, window.StopButton.IsVisible]);
            Click(window.PlayButton);

            Assert.Equal([false, false, true], [window.PlayButton.IsVisible, window.Bar.MoreButton.IsVisible, window.StopButton.IsVisible]);
        });
    }

    [Fact]
    public void Command_and_full_stop_stops_the_game()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var window = OpenAtReferenceSize(scene);
            Click(window.PlayButton);

            Press(window, Key.OemPeriod);

            Assert.Equal(1, scene.Stops);
        });
    }
}
