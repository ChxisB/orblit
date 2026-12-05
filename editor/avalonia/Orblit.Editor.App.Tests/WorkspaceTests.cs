using Orblit.Editor.App.Shell;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests;

public sealed class WorkspaceTests
{
    static string[] Lit(EditorWindow window) => [.. window.Bar.Tabs.Where(tab => tab.IsChecked == true).Select(tab => tab.Label)];

    [Fact]
    public void The_3D_tab_brings_the_toolbar_and_viewport_back()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            ClickOn(TabOf(window, "Game"), window);

            ClickOn(TabOf(window, "3D"), window);
            window.UpdateLayout();

            Assert.Equal(["3D"], Lit(window));
            Assert.False(window.Game.IsVisible);
            Assert.True(window.Center.Toolbar.IsVisible);
            Assert.True(window.Viewport.IsEffectivelyVisible);
            AssertBox(305, 96, 2794, 951, BoxOf(window.Viewport, window));
        });
    }

    [Fact]
    public void The_modes_are_2D_3D_Both_Graph_and_Script_and_Game_is_the_third_place()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.Equal(["2D", "3D", "Both", "Graph", "Script"], window.Bar.Tabs.Select(tab => tab.Label));
            Assert.Equal(3, window.Bar.Groups.Count);
        });
    }

    [Fact]
    public void Each_mode_and_place_raises_WorkspaceChosen_with_its_name()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var chosen = new List<string>();
            window.Bar.WorkspaceChosen += chosen.Add;

            ClickOn(TabOf(window, "2D"), window);
            ClickOn(TabOf(window, "Graph"), window);
            ClickOn(TabOf(window, "Game"), window);
            ClickOn(TabOf(window, "3D"), window);

            Assert.Equal(["2D", "Graph", "Game", "3D"], chosen);
        });
    }
}
