using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.VisualTree;
using Orblit.Editor.App.Shell;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests;

/// <summary>A move from the panel menu takes the tab you are on, and every tab only when the menu's tick says so.</summary>
public sealed class PanelTabMoveTests
{
    const int UpperRight = (int)DockSlot.UpperRight;
    const int LowerRight = (int)DockSlot.LowerRight;
    const int Floating = 4;

    static MenuItem TickOf(DockTabs dock) =>
        ((MenuFlyout)dock.MenuButton.Flyout!).Items.OfType<MenuItem>().Single(item => AutomationProperties.GetName(item) == "Move all tabs");

    [Fact]
    public void A_move_to_an_empty_place_takes_the_tab_on_show_and_leaves_the_rest()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Click(window.SceneDock.Map.Boxes[LowerRight]);
            window.UpdateLayout();

            Assert.Equal(["Import"], window.SceneDock.Titles);
            var moved = window.Docks.GroupOf("Scene");
            Assert.Equal(["Scene"], moved.Titles);
            Assert.Equal(DockSlot.LowerRight, moved.Slot);
            Assert.Equal("Moved Scene to the right column, bottom.", window.Status);
        });
    }

    [Fact]
    public void A_move_to_a_taken_place_joins_the_tab_to_the_panel_there()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            window.FileDock.Select(1);

            Click(window.FileDock.Map.Boxes[UpperRight]);
            window.UpdateLayout();

            Assert.Equal(["Files"], window.FileDock.Titles);
            Assert.Equal(["Inspector", "Signals", "Assistant", "History"], window.InspectorDock.Titles);
            Assert.Equal("Moved History in with Inspector.", window.Status);
        });
    }

    [Fact]
    public void The_tick_sends_every_tab_and_the_map_says_the_panels_trade_places()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var dock = window.SceneDock;
            Assert.False(TickOf(dock).IsChecked);
            Assert.Equal("Joins the panel there", AutomationProperties.GetHelpText(dock.Map.Boxes[UpperRight]));

            TickOf(dock).IsChecked = true;
            Assert.Equal("Trades places with the panel there", AutomationProperties.GetHelpText(dock.Map.Boxes[UpperRight]));
            Click(dock.Map.Boxes[UpperRight]);
            window.UpdateLayout();

            Assert.Equal(["Scene", "Import"], dock.Titles);
            Assert.Equal(DockSlot.UpperRight, dock.Slot);
        });
    }

    [Fact]
    public void The_float_box_pops_out_the_tab_on_show_alone_unless_the_tick_is_on()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Click(window.SceneDock.Map.Boxes[Floating]);
            window.UpdateLayout();

            Assert.Equal(["Import"], window.SceneDock.Titles);
            Assert.NotSame(window, TopLevel.GetTopLevel(window.Docks.GroupOf("Scene")));
            Assert.Same(window, TopLevel.GetTopLevel(window.SceneDock));
        });
    }

    [Fact]
    public void A_panel_with_one_tab_moves_whole_and_has_the_tick_off_the_menu()
    {
        UiThread.Run(() =>
        {
            var one = new DockTabs(new DockPage("Only", "Output", new Border()));
            var two = new DockTabs(new DockPage("First", "Output", new Border()), new DockPage("Second", "Output", new Border()));

            Assert.True(one.MovesGroup);
            Assert.False(TickOf(one).IsEnabled);
            Assert.False(two.MovesGroup);
            Assert.True(TickOf(two).IsEnabled);

            TickOf(two).IsChecked = true;
            Assert.True(two.MovesGroup);
        });
    }
}
