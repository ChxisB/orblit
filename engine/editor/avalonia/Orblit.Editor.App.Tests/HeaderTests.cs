using Avalonia.VisualTree;
using Orblit.Editor.App.Shell;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests;

public sealed class HeaderTests
{
    static string[] ModePillModes(EditorWindow window) =>
        [.. window.Bar.ModePill.GetVisualDescendants().OfType<WorkspaceTab>().Where(tab => tab.IsEffectivelyVisible).Select(tab => tab.Label)];

    static string[] Words(EditorWindow window) =>
        [.. window.Bar.ModePill.GetVisualDescendants().OfType<WorkspaceTab>().Where(tab => tab.IsEffectivelyVisible).Select(tab => string.Join("", Texts(tab)))];

    static string[] Lit(EditorWindow window) => [.. window.Bar.Tabs.Where(tab => tab.IsChecked == true).Select(tab => tab.Label)];

    static string[] LitGroups(EditorWindow window) => [.. window.Bar.Groups.Where(tab => tab.IsChecked == true).Select(tab => tab.Label)];

    [Fact]
    public void The_header_is_56_high_and_holds_World_Logic_and_Game_in_one_group()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.Equal(56, BoxOf(window.Bar, window).Height);
            Assert.Equal(["World", "Logic", "Game"], window.Bar.Groups.Select(tab => tab.Label));
            Assert.All(window.Bar.Groups, tab => Assert.Equal(34, tab.Bounds.Height));
            Assert.Equal(["World"], LitGroups(window));
        });
    }

    [Fact]
    public void Under_World_the_mode_pill_offers_2D_and_3D_and_under_Logic_Visual_and_Code()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            Assert.Equal(["2D", "3D"], ModePillModes(window));
            Assert.Equal(["2D", "3D"], Words(window));

            Click(window.Bar.Groups[1]);

            Assert.Equal(["Graph", "Script"], ModePillModes(window));
            Assert.Equal(["Visual", "Code"], Words(window));
        });
    }

    [Fact]
    public void Game_has_no_modes_so_the_mode_pill_folds_away()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Click(window.Bar.Groups[2]);

            Assert.False(window.Bar.ModePill.IsVisible);
            Assert.Empty(ModePillModes(window));
            Assert.Equal(["Game"], LitGroups(window));
        });
    }

    [Fact]
    public void The_mode_pill_sits_on_the_header_row_and_the_group_does_not_move_when_it_changes()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var group = BoxOf(window.Bar.Switcher, window);
            var pill = BoxOf(window.Bar.ModePill, window);

            Assert.Equal(group.Right + 8, pill.X);
            Assert.True(pill.Y >= 0 && pill.Bottom <= TitleBar.BarHeight);

            foreach (var place in window.Bar.Groups)
            {
                Click(place);
                window.UpdateLayout();
                Assert.Equal(group, BoxOf(window.Bar.Switcher, window));
            }
        });
    }

    [Fact]
    public void A_group_opens_on_the_mode_it_showed_last()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Click(window.Bar.Groups[1]);
            window.UpdateLayout();
            Click(window.Bar.Tabs.Single(tab => tab.Label == "Script"));
            Assert.Equal(["Script"], Lit(window));

            Click(window.Bar.Groups[2]);
            Click(window.Bar.Groups[1]);

            Assert.Equal(["Script"], Lit(window));
            Assert.Equal(["Logic"], LitGroups(window));
        });
    }

    [Fact]
    public void A_mode_lights_its_group_and_no_other_workspace()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            ClickOn(window.Bar.Tabs.Single(tab => tab.Label == "2D"), window);

            Assert.Equal(["2D"], Lit(window));
            Assert.Equal(["World"], LitGroups(window));
        });
    }
}
