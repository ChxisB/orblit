using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Interactivity;

namespace Orblit.Editor.App.Tests;

public sealed class TodoPaneTests
{
    readonly Dictionary<string, string> _files = new()
    {
        ["res://a.cs"] = "// TODO split this\n// FIXME wrong sign\n",
        ["res://b.cs"] = "// TODO tidy\n",
    };

    TodoPane Shown()
    {
        var pane = new TodoPane();
        pane.Show(() => [.. _files.Keys], path => _files[path]);
        new Window { Content = pane, Width = 400, Height = 300 }.Show();
        return pane;
    }

    static string[] Lines(TodoPane pane) =>
    [
        .. pane.Rows.Children.Select(child => child is TextBlock heading ? heading.Text ?? "" : AutomationProperties.GetName(child) ?? ""),
    ];

    [Fact]
    public void Each_marker_gets_a_heading_with_its_count_and_a_row_per_comment()
    {
        UiThread.Run(() =>
        {
            var pane = Shown();

            Assert.Equal(
                ["TODO  2", "split this, a.cs line 1", "tidy, b.cs line 1", "FIXME  1", "wrong sign, a.cs line 2"],
                Lines(pane));
            Assert.False(pane.Empty.IsVisible);
        });
    }

    [Fact]
    public void A_project_with_nothing_marked_shows_the_empty_state()
    {
        UiThread.Run(() =>
        {
            _files.Clear();

            var pane = Shown();

            Assert.Empty(pane.Rows.Children);
            Assert.True(pane.Empty.IsVisible);
        });
    }

    [Fact]
    public void A_click_on_a_row_picks_its_comment()
    {
        UiThread.Run(() =>
        {
            var pane = Shown();
            var picked = new List<TodoItem>();
            pane.Picked += picked.Add;

            ((Button)pane.Rows.Children[2]).RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

            Assert.Equal([new TodoItem("TODO", "tidy", "res://b.cs", 1)], picked);
        });
    }

    [Fact]
    public void The_refresh_button_reads_the_files_again()
    {
        UiThread.Run(() =>
        {
            var pane = Shown();
            _files["res://b.cs"] = "// HACK keep\n";

            pane.RefreshButton.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

            Assert.Equal(["TODO  1", "split this, a.cs line 1", "FIXME  1", "wrong sign, a.cs line 2", "HACK  1", "keep, b.cs line 1"], Lines(pane));
        });
    }

    [Fact]
    public void A_panel_out_of_view_reads_nothing_until_it_is_refreshed()
    {
        UiThread.Run(() =>
        {
            var pane = new TodoPane();
            _ = new Border { Child = pane, IsVisible = false };
            pane.Show(() => [.. _files.Keys], path => _files[path]);

            Assert.Empty(pane.Rows.Children);

            pane.Refresh();

            Assert.Equal(5, pane.Rows.Children.Count);
        });
    }
}
