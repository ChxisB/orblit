using Avalonia.Controls;
using Avalonia.Input;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests;

public sealed class MenuSheetTests
{
    static string[] Words(Button row) => [.. Texts(((DockPanel)row.Content!).Children.OfType<StackPanel>().Single())];

    static string KeyOf(Button row) => ((DockPanel)row.Content!).Children.OfType<TextBlock>().Single().Text!;

    static Button Row(EditorWindow window, string name) => window.Menu.ItemButtons.Single(row => Texts(row).Contains(name));

    static void Press(EditorWindow window, Key key) =>
        window.Menu.SearchBox.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = key });

    static string[] NavNames(EditorWindow window) => [.. window.Menu.NavButtons.Select(button => ((TextBlock)button.Content!).Text!)];

    static EditorWindow Opened(string? menu = null)
    {
        var window = OpenAtReferenceSize();
        window.Menu.Open(menu);
        window.UpdateLayout();
        return window;
    }

    [Fact]
    public void The_menu_button_opens_the_sheet_with_every_menu_in_a_column_and_the_first_lit()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            Assert.False(window.Menu.IsVisible);

            Click(window.Bar.MenuButton);
            window.UpdateLayout();

            string[] orblit = OperatingSystem.IsMacOS() ? [] : ["Orblit"];
            Assert.True(window.Menu.IsVisible);
            Assert.Equal([.. orblit, "File", "Edit", "View", "Play", "Help"], NavNames(window));
            Assert.Equal(NavNames(window)[0], window.Menu.LitMenu);
        });
    }

    [Fact]
    public void The_project_name_opens_the_sheet_on_File()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Click(window.Bar.Heading);

            Assert.True(window.Menu.IsVisible);
            Assert.Equal("File", window.Menu.LitMenu);
        });
    }

    [Fact]
    public void The_card_is_640_wide_and_a_name_in_the_column_is_36_high()
    {
        UiThread.Run(() =>
        {
            var window = Opened();

            Assert.Equal(640, BoxOf(window.Menu.Card, window).Width);
            Assert.All(window.Menu.NavButtons, button => Assert.Equal(36, button.Bounds.Height));
            Assert.Equal(EditorTheme.DialogCorners, window.Menu.Card.CornerRadius);
        });
    }

    [Fact]
    public void A_row_gives_the_name_the_engine_name_and_the_note_with_its_key_at_the_right()
    {
        UiThread.Run(() =>
        {
            var window = Opened("File");
            var row = Row(window, "Find a scene…");

            Assert.Equal(["Find a scene…", "Quick Open Scene…", "Type part of a name to open it"], Words(row));
            Assert.Equal(Parts.KeyText(new KeyGesture(Key.O, window.CommandKey | KeyModifiers.Shift)), KeyOf(row));
            Assert.True(row.Bounds.Height >= 40);
        });
    }

    [Fact]
    public void An_item_that_is_off_is_dim_and_says_what_to_do_first()
    {
        UiThread.Run(() =>
        {
            var window = Opened("Edit");
            var undo = Row(window, "Undo");

            Assert.False(undo.IsEnabled);
            Assert.Contains("Nothing to undo yet.", Words(undo));
        });
    }

    [Fact]
    public void A_pick_closes_the_sheet_and_runs_the_item()
    {
        UiThread.Run(() =>
        {
            var window = Opened("Edit");

            Click(Row(window, "Search"));

            Assert.False(window.Menu.IsVisible);
            Assert.True(window.Search.Picker.IsVisible);
        });
    }

    [Fact]
    public void A_menu_inside_a_menu_steps_in_with_a_way_back_and_Escape_steps_out_then_closes()
    {
        UiThread.Run(() =>
        {
            var window = Opened("File");

            Click(Row(window, "Open recent"));
            Assert.Equal("‹  File  /  Open recent", Texts(window.Menu.ItemButtons.First()).Single());
            Assert.Equal(["Scenes you open show here"], Words(window.Menu.ItemButtons.ElementAt(1)));

            Press(window, Key.Escape);
            Assert.True(window.Menu.IsVisible);
            Assert.Contains(window.Menu.ItemButtons, row => Texts(row).Contains("Save"));

            Press(window, Key.Escape);
            Assert.False(window.Menu.IsVisible);
        });
    }

    [Fact]
    public void Typing_looks_in_every_menu_and_Enter_runs_the_first_match()
    {
        UiThread.Run(() =>
        {
            var window = Opened("File");

            window.Menu.SearchBox.Text = "stop";
            Assert.Equal(["Stop"], window.Menu.ItemButtons.Select(row => Words(row)[0]));

            window.Menu.SearchBox.Text = "zzz";
            Assert.Empty(window.Menu.ItemButtons);

            window.Menu.SearchBox.Text = "search";
            Press(window, Key.Enter);
            Assert.False(window.Menu.IsVisible);
            Assert.True(window.Search.Picker.IsVisible);
        });
    }

    [Fact]
    public void Enter_does_not_run_a_match_that_is_dim()
    {
        UiThread.Run(() =>
        {
            var window = Opened("Edit");

            window.Menu.SearchBox.Text = "undo";
            Press(window, Key.Enter);

            Assert.True(window.Menu.IsVisible);
        });
    }

    [Fact]
    public void A_panel_the_view_shows_has_a_tick()
    {
        UiThread.Run(() =>
        {
            var window = Opened("View");

            Click(Row(window, "Panels"));
            var scene = Row(window, "Scene");

            Assert.Equal(1, ((DockPanel)scene.Content!).Children.OfType<EditorIcon>().Single().Opacity);
        });
    }

    [Fact]
    public void A_shortcut_does_not_act_behind_the_sheet()
    {
        UiThread.Run(() =>
        {
            var window = Opened("File");

            window.Menu.SearchBox.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.K, KeyModifiers = window.CommandKey });

            Assert.False(window.Search.Picker.IsVisible);
        });
    }
}
