using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Presenters;
using Avalonia.Headless;
using Avalonia.Input;
using Avalonia.LogicalTree;
using Avalonia.VisualTree;
using Avalonia.Media;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests;

public sealed class HeaderTests
{
    static PlaceRow RowOf(EditorWindow window, int at) => window.Bar.Groups[at].GetLogicalAncestors().OfType<PlaceRow>().Single();

    static string[] ModesOf(EditorWindow window, int at) => [.. RowOf(window, at).GetLogicalDescendants().OfType<WorkspaceTab>().Select(tab => tab.Label)];

    static string[] Tinted(EditorWindow window) =>
        [.. Enumerable.Range(0, window.Bar.Groups.Count).Where(at => RowOf(window, at).Background == EditorBrushes.AccentTintFill).Select(at => RowOf(window, at).GetLogicalDescendants().OfType<TextBlock>().First().Text!)];

    [Fact]
    public void The_header_is_56_high_and_holds_one_switcher_in_the_middle()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var switcher = BoxOf(window.Bar.Switcher, window);

            Assert.Equal(56, BoxOf(window.Bar, window).Height);
            Assert.Equal(new Avalonia.Size(240, 38), switcher.Size);
            Assert.Equal(window.Bounds.Width / 2, switcher.Center.X, 0.5);
            Assert.Equal(28, switcher.Center.Y, 0.5);
            Assert.Equal(3, window.Bar.Groups.Count);
        });
    }

    [Fact]
    public void The_switcher_says_the_place_and_its_mode_and_Game_has_no_mode()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            Assert.Equal("World · 3D", PlaceOf(window));

            Click(window.Bar.Groups[1]);
            Assert.Equal("Logic · Visual", PlaceOf(window));

            Click(window.Bar.Tabs.Single(tab => tab.Label == "Script"));
            Assert.Equal("Logic · Code", PlaceOf(window));

            Click(window.Bar.Groups[2]);
            Assert.Equal("Game", PlaceOf(window));
        });
    }

    [Fact]
    public void The_list_gives_2D_3D_and_Both_under_World_Visual_and_Code_under_Logic_and_nothing_under_Game()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.Equal(["2D", "3D", "Both"], ModesOf(window, 0));
            Assert.Equal(["Graph", "Script"], ModesOf(window, 1));
            Assert.Empty(ModesOf(window, 2));
        });
    }

    [Fact]
    public void Each_row_names_its_place_says_what_it_is_for_and_gives_its_number_key()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.Equal(["World", "Logic", "Game"], Enumerable.Range(0, 3).Select(at => Texts(RowOf(window, at)).First()));
            Assert.All(Enumerable.Range(0, 3), at => Assert.Contains(Parts.KeyText(new KeyGesture(Key.D1 + at, window.CommandKey)), Texts(RowOf(window, at))));
            Assert.All(Enumerable.Range(0, 3), at => Assert.False(string.IsNullOrEmpty(Texts(RowOf(window, at)).ElementAt(1))));
        });
    }

    [Fact]
    public void Only_the_row_of_the_place_you_are_in_is_tinted()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            Assert.Equal(["World"], Tinted(window));

            Click(window.Bar.Groups[2]);
            Assert.Equal(["Game"], Tinted(window));
        });
    }

    [Fact]
    public void A_place_opens_on_the_mode_it_showed_last()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Click(window.Bar.Groups[1]);
            Click(window.Bar.Tabs.Single(tab => tab.Label == "Script"));
            Click(window.Bar.Groups[2]);
            Click(window.Bar.Groups[1]);

            Assert.Equal("Logic · Code", PlaceOf(window));
            Assert.Equal(["Script"], window.Bar.Tabs.Where(tab => tab.IsChecked == true).Select(tab => tab.Label));
        });
    }

    [Fact]
    public void The_switcher_does_not_move_when_the_place_changes()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var before = BoxOf(window.Bar.Switcher, window);

            foreach (var place in window.Bar.Groups)
            {
                Click(place);
                window.UpdateLayout();
                Assert.Equal(before, BoxOf(window.Bar.Switcher, window));
            }
        });
    }

    [Fact]
    public void The_edge_is_the_accent_while_the_list_is_open_and_choosing_closes_it()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            Assert.Same(EditorBrushes.Line, window.Bar.Switcher.BorderBrush);

            OpenList(window);
            Assert.Same(EditorBrushes.Accent, window.Bar.Switcher.BorderBrush);
            Assert.All(window.Bar.Groups, row => Assert.True(row.IsEffectivelyVisible));

            Click(window.Bar.Groups[1]);
            window.UpdateLayout();
            Assert.Same(EditorBrushes.Line, window.Bar.Switcher.BorderBrush);
        });
    }

    [Fact]
    public void A_row_is_lit_across_its_whole_width_under_the_pointer_and_the_button_paints_no_band_of_its_own()
    {
        UiThread.Run(() =>
        {
            var modes = new Border { Width = 80, Height = 30, Child = new TextBlock { Text = "Visual" } };
            var row = new PlaceRow("Logic", "GuiTabMenu", "Graphs and code", "2", modes) { Width = 520 };
            var window = new Window { Width = 600, Height = 200, Content = new StackPanel { Children = { row } } };
            window.Show();
            window.UpdateLayout();
            var face = row.Open.GetVisualDescendants().OfType<ContentPresenter>().First();
            var key = row.GetVisualDescendants().OfType<TextBlock>().Single(text => text.Text == "2");

            Assert.Same(Brushes.Transparent, row.Background);

            window.MouseMove(modes.TranslatePoint(new Point(40, 15), window)!.Value);
            Assert.Same(EditorBrushes.Raised, row.Background);

            window.MouseMove(key.TranslatePoint(new Point(10, 8), window)!.Value);
            Assert.Same(EditorBrushes.Raised, row.Background);

            window.MouseMove(row.Open.TranslatePoint(new Point(20, 20), window)!.Value);
            Assert.Same(EditorBrushes.Raised, row.Background);
            Assert.Same(Brushes.Transparent, face.Background);

            window.MouseMove(new Point(300, 150));
            Assert.Same(Brushes.Transparent, row.Background);

            row.Light(true);
            window.MouseMove(key.TranslatePoint(new Point(10, 8), window)!.Value);
            Assert.Same(EditorBrushes.AccentTintFill, row.Background);
        });
    }
}
