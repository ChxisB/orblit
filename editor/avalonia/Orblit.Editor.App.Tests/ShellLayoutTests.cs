using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Controls.Presenters;
using Avalonia.Controls.Primitives;
using Avalonia.Headless;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Media;
using Avalonia.VisualTree;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests;

public sealed class ShellLayoutTests
{
    [Fact]
    public void The_title_bar_runs_across_the_top()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            AssertBox(0, 0, 3440, 56, BoxOf(window.Bar, window));
        });
    }

    [Fact]
    public void The_left_column_holds_the_scene_and_file_docks()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            AssertBox(8, 102, 280, 581, BoxOf(window.SceneDock, window));
            AssertBox(8, 691, 280, 580, BoxOf(window.FileDock, window));
        });
    }

    [Fact]
    public void The_middle_column_stacks_tabs_viewport_and_bottom_bar_with_the_tools_over_the_viewport()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            AssertBox(297, 103, 2810, 39, BoxOf(window.Center.SceneTabs, window));
            AssertBox(297, 142, 2810, 1082, BoxOf(window.Center.Toolbar, window));
            AssertBox(297, 142, 2810, 1082, BoxOf(window.Viewport, window));
            AssertBox(296, 1233, 2812, 38, BoxOf(window.Center.BottomBar, window));
        });
    }

    [Fact]
    public void The_right_column_holds_the_inspector_dock()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            AssertBox(3116, 102, 316, 1169, BoxOf(window.InspectorDock, window));
        });
    }

    [Fact]
    public void The_gaps_between_areas_show_the_window_colour()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.Equal(EditorColors.Window, Assert.IsAssignableFrom<ISolidColorBrush>(window.Background).Color);
        });
    }

    [Fact]
    public void Each_dock_starts_on_its_first_tab()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.Equal(0, window.SceneDock.SelectedIndex);
            Assert.Equal(0, window.FileDock.SelectedIndex);
            Assert.Equal(0, window.InspectorDock.SelectedIndex);
        });
    }

    [Fact]
    public void The_header_is_56_high_with_the_places_centred_in_a_group_and_search_and_play_at_the_right()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var group = window.Bar.Switcher;

            Assert.Equal(56, window.Bar.Bounds.Height);
            Assert.Equal(window.Bounds.Width / 2, BoxOf(group, window).Center.X, 0.5);
            Assert.Equal(28, BoxOf(group, window).Center.Y, 0.5);
            Assert.Equal(new Thickness(3), group.Padding);
            Assert.Equal(new CornerRadius(12), group.CornerRadius);
            Assert.All(window.Bar.Groups, tab => Assert.Equal(34, tab.Bounds.Height));
            Assert.Equal(["World", "Logic", "Game"], window.Bar.Groups.Select(tab => tab.Label));
            Assert.Equal(new Size(200, 36), window.Bar.SearchButton.Bounds.Size);
        });
    }

    [Fact]
    public void The_3D_workspace_is_lit_at_the_start_and_a_click_on_2D_lights_that_one_instead()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var tabs = window.Bar.Tabs.ToArray();
            Assert.Equal(["3D"], tabs.Where(tab => tab.IsChecked == true).Select(tab => tab.Label));

            ClickOn(tabs.Single(tab => tab.Label == "2D"), window);

            Assert.Equal(["2D"], tabs.Where(tab => tab.IsChecked == true).Select(tab => tab.Label));
        });
    }

    // An icon says nothing to someone new, so each one the window shows must open a card on hover.
    [Fact]
    public void Every_icon_button_in_every_workspace_has_a_hover_card()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var bare = new List<string>();

            foreach (var tab in window.Bar.Tabs)
            {
                ClickOn(tab, window);
                bare.AddRange(window.GetVisualDescendants().OfType<Button>()
                    .Where(button => button.IsEffectivelyVisible && button.Content is EditorIcon && ToolTip.GetTip(button) is not HoverCard)
                    .Select(button => $"{tab.Label}: {ToolTip.GetTip(button) ?? "no tip"} in {button.Parent?.GetType().Name}"));
            }

            Assert.Empty(bare.Distinct());
        });
    }

    [Fact]
    public void The_3D_workspace_is_built_so_a_click_says_nothing()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var before = window.Status;

            ClickOn(window.Bar.Tabs.Single(tab => tab.Label == "3D"), window);

            Assert.Equal(before, window.Status);
            Assert.True(window.Bar.Tabs.Single(tab => tab.Label == "3D").IsChecked);
        });
    }

    [Fact]
    public void Stop_is_off_while_no_game_runs()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.False(window.StopButton.IsEnabled);
        });
    }

    [Fact]
    public void The_play_button_sits_in_the_title_bar()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.Contains(window.PlayButton, window.Bar.GetVisualDescendants());
        });
    }

    [Fact]
    public void Play_and_its_dropdown_are_one_36_high_button_12_from_the_edge_and_Stop_takes_their_place()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var play = BoxOf(window.PlayButton, window);
            var more = BoxOf(window.Bar.MoreButton, window);

            Assert.Equal((36d, 36d), (play.Height, more.Height));
            Assert.Equal(play.Right + 4, more.X);
            Assert.Equal(3440 - 12, BoxOf(window.Bar.Run, window).Right);
            Assert.False(window.StopButton.IsVisible);
        });
    }

    [Fact]
    public void The_lit_workspace_is_lifted_with_a_bright_name_and_an_orange_icon()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var lit = window.Bar.Tabs.Single(tab => tab.IsChecked == true);
            var dim = window.Bar.Tabs.First(tab => tab.IsChecked != true);

            static Color Backing(WorkspaceTab tab) =>
                ((ISolidColorBrush)tab.GetVisualDescendants().OfType<ContentPresenter>().Single(presenter => presenter.Name == "PART_ContentPresenter").Background!).Color;
            static Color Name(WorkspaceTab tab) => ((ISolidColorBrush)tab.GetVisualDescendants().OfType<TextBlock>().Single().Foreground!).Color;
            static Color Icon(WorkspaceTab tab) => ((ISolidColorBrush)TextElement.GetForeground(tab.GetVisualDescendants().OfType<EditorIcon>().Single())!).Color;

            Assert.Equal((EditorColors.Lifted, EditorColors.Text, EditorColors.Accent), (Backing(lit), Name(lit), Icon(lit)));
            Assert.Equal((Colors.Transparent, EditorColors.TextDim, EditorColors.TextDim), (Backing(dim), Name(dim), Icon(dim)));
        });
    }

    [Fact]
    public void Each_workspace_name_is_medium_weight_and_sits_inside_the_padding_of_its_tab()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            foreach (var tab in window.Bar.Tabs.Where(tab => tab.IsEffectivelyVisible))
            {
                var content = (StackPanel)tab.Content!;
                Assert.Equal(FontWeight.Medium, content.Children.OfType<TextBlock>().First().FontWeight);
                Assert.Equal(BoxOf(tab, window).X + tab.Padding.Left + tab.BorderThickness.Left, BoxOf(content, window).X);
            }
        });
    }

    [Fact]
    public void An_icon_button_is_the_icon_with_5_pixels_around_it()
    {
        UiThread.Run(() =>
        {
            var button = Parts.IconButton("Add", "Add");
            button.HorizontalAlignment = Avalonia.Layout.HorizontalAlignment.Left;
            button.VerticalAlignment = Avalonia.Layout.VerticalAlignment.Top;
            var window = new Window { Width = 200, Height = 100, Content = button };
            window.Show();
            window.UpdateLayout();

            Assert.Equal(new Size(26, 26), button.Bounds.Size);
        });
    }

    [Fact]
    public void The_search_icon_of_each_filter_box_is_sixteen_square_and_centred()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            // The Files panel's empty state draws a Search mark too, outside any box.
            var icons = window.GetVisualDescendants().OfType<EditorIcon>().Where(icon => icon.IconName == "Search" && icon.FindAncestorOfType<TitleBar>() is null && icon.FindAncestorOfType<TextBox>() is not null).ToArray();

            Assert.Equal(3, icons.Length);
            foreach (var icon in icons)
            {
                var box = icon.FindAncestorOfType<TextBox>()!;
                Assert.Equal(new Size(16, 16), icon.Bounds.Size);
                Assert.Equal(BoxOf(box, window).Center.Y, BoxOf(icon, window).Center.Y);
            }
        });
    }

    [Fact]
    public void Selecting_a_dock_tab_swaps_the_body()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var first = window.FileDock.Content;

            window.FileDock.Select(1);

            Assert.NotSame(first, window.FileDock.Content);
            Assert.Null(first.GetVisualParent());
            Assert.Same(window.FileDock, window.FileDock.Content.FindAncestorOfType<DockTabs>());
        });
    }

    [Fact]
    public void A_left_press_on_a_dock_tab_selects_it()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var tab = window.InspectorDock.Tabs[1];

            tab.RaiseEvent(Press(tab, MouseButton.Left));

            Assert.Equal(1, window.InspectorDock.SelectedIndex);
        });
    }

    [Fact]
    public void A_right_press_on_a_dock_tab_leaves_the_choice()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var tab = window.InspectorDock.Tabs[1];

            tab.RaiseEvent(Press(tab, MouseButton.Right));

            Assert.Equal(0, window.InspectorDock.SelectedIndex);
        });
    }

    [Fact]
    public void The_active_tab_is_lit_and_the_others_are_dim()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            window.SceneDock.Select(1);

            Assert.Equal(EditorColors.TextDim, Foreground(window.SceneDock.Tabs[0]));
            Assert.Equal(EditorColors.Text, Foreground(window.SceneDock.Tabs[1]));
            Assert.Equal(EditorColors.Line, ((ISolidColorBrush)window.SceneDock.Tabs[1].Background!).Color);
            Assert.Equal(Colors.Transparent, ((ISolidColorBrush)window.SceneDock.Tabs[0].Background!).Color);
        });
    }

    [Fact]
    public void The_window_draws_under_the_system_title_bar()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.True(window.ExtendClientAreaToDecorationsHint);
            Assert.Equal(56, window.ExtendClientAreaTitleBarHeightHint);
        });
    }

    [Fact]
    public void The_heading_starts_after_the_traffic_lights_and_its_card_gives_the_names_in_full()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize(new FakeScene { SceneFile = "res://main.oscn", ProjectName = "view_demo" });
            window.Poll();

            Assert.Equal(92, BoxOf(window.Bar.Logo, window).X);
            Assert.Equal(BoxOf(window.Bar.MenuButton, window).Right + 12, BoxOf(window.Bar.Heading, window).X);
            Assert.Equal("view_demo / main.oscn", ToolTip.GetTip(window.Bar.Heading));
        });
    }

    [Fact]
    public void The_gaps_resize_the_side_columns_and_the_groups_in_a_side()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var splitters = window.GetVisualDescendants().OfType<GridSplitter>().ToArray();

            Assert.Equal(4, splitters.Length);
            Assert.Equal(2, splitters.Count(splitter => splitter.ResizeDirection == GridResizeDirection.Columns));
            // The right side has one group, so only the left side's gap between groups shows.
            Assert.Equal(2, splitters.Count(splitter => splitter.ResizeDirection == GridResizeDirection.Rows));
            Assert.Single(splitters, splitter => splitter.ResizeDirection == GridResizeDirection.Rows && splitter.IsEffectivelyVisible);
            Assert.All(splitters, splitter => Assert.Equal(Colors.Transparent, ((ISolidColorBrush)splitter.Background!).Color));
        });
    }

    [Fact]
    public void A_widened_side_gets_its_width_back_after_a_small_window_and_a_fold()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var right = ((Grid)window.RightSide.Parent!).ColumnDefinitions[4];
            double WidthAt(double windowWidth)
            {
                window.Width = windowWidth;
                window.UpdateLayout();
                return right.Width.Value;
            }

            // What a drag on the splitter does.
            right.Width = new GridLength(900);
            window.UpdateLayout();
            Assert.True(WidthAt(1280) < 900);

            Click(window.SceneTabs.PanelsButton);
            window.UpdateLayout();
            Click(window.SceneTabs.PanelsButton);
            window.UpdateLayout();

            Assert.Equal(900, WidthAt(3440));
        });
    }

    [Fact]
    public void The_inspector_scrolls_inside_its_dock()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            Assert.Same(window.InspectorPane, window.InspectorDock.Content);
            Assert.Same(window.Inspector, window.InspectorPane.Viewer.Content);
        });
    }

    [Fact]
    public void Each_dock_the_stage_and_the_bottom_bar_is_an_island()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();

            foreach (var island in new Border[] { window.SceneDock, window.FileDock, window.InspectorDock, window.Center.Stage, window.Center.BottomBar })
            {
                Assert.Equal(EditorColors.Panel, ((ISolidColorBrush)island.Background!).Color);
                Assert.Equal(EditorColors.Line, ((ISolidColorBrush)island.BorderBrush!).Color);
                Assert.Equal(new Thickness(1), island.BorderThickness);
                Assert.Equal(new CornerRadius(18), island.CornerRadius);
                Assert.True(island.ClipToBounds);
            }
        });
    }

    [Fact]
    public void The_dock_menu_opens_under_its_button_at_the_right()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var menu = window.SceneDock.MenuButton;

            Assert.Equal(PlacementMode.BottomEdgeAlignedRight, Assert.IsType<MenuFlyout>(menu.Flyout).Placement);
        });
    }

    [Fact]
    public void A_dock_tab_is_a_26_pixel_pill_in_a_39_pixel_strip()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var dock = BoxOf(window.SceneDock, window);
            var tab = BoxOf(window.SceneDock.Tabs[0], window);

            Assert.Equal(26, tab.Height);
            Assert.Equal(dock.X + 1 + 8, tab.X);
            Assert.Equal(dock.Y + 1 + 6, tab.Y);
            Assert.Equal(new CornerRadius(8), window.SceneDock.Tabs[0].CornerRadius);
        });
    }

    [Fact]
    public void Save_changes_covers_the_whole_window_and_leaves_the_docks_where_they_are()
    {
        UiThread.Run(() =>
        {
            var window = OpenAtReferenceSize();
            var dock = BoxOf(window.SceneDock, window);

            window.SaveChanges.Open();
            window.UpdateLayout();

            AssertBox(0, 0, window.Bounds.Width, window.Bounds.Height, BoxOf(window.SaveChanges, window));
            Assert.Equal(dock, BoxOf(window.SceneDock, window));
        });
    }

    static Color Foreground(Border tab) => ((ISolidColorBrush)((TextBlock)tab.Child!).Foreground!).Color;

    static PointerPressedEventArgs Press(Border tab, MouseButton button)
    {
        var left = button == MouseButton.Left;
        var properties = new PointerPointProperties(
            left ? RawInputModifiers.LeftMouseButton : RawInputModifiers.RightMouseButton,
            left ? PointerUpdateKind.LeftButtonPressed : PointerUpdateKind.RightButtonPressed);
        return new PointerPressedEventArgs(tab, new Pointer(0, PointerType.Mouse, true), tab, new Point(1, 1), 0, properties, KeyModifiers.None);
    }
}
