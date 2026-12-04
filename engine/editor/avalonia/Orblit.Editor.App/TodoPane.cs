using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App;

/// <summary>
/// The Todo tab: the marked comments of the project's C# files, a heading per marker with its count and a row for
/// each comment. A click on a row asks to open its script at its line. The files are read again each time the tab comes
/// into view and when the refresh button is pressed.
/// </summary>
internal sealed class TodoPane : DockPanel
{
    const double RowHeight = 26;
    const double LocationWidth = 96;

    readonly StackPanel _rows = new() { Spacing = Gaps.Joined, Margin = new Thickness(0, Gaps.Tight), Classes = { EditorTheme.Joined } };
    readonly StackPanel _empty = Parts.EmptyState("CheckBox", "Nothing marked", "A comment that starts with TODO, FIXME or HACK is listed here.");
    Func<IReadOnlyList<TodoItem>>? _scan;

    public TodoPane()
    {
        Children.Add(_empty);
        Children.Add(new ScrollViewer { Content = _rows });
        RefreshButton.Click += (_, _) => Refresh();
        // The tab is in the tree only while it shows, so a script edited in the meantime is read again when the tab returns.
        AttachedToVisualTree += (_, _) => Refresh();
    }

    /// <summary>Raised with the comment a click on its row picked.</summary>
    public event Action<TodoItem>? Picked;

    /// <summary>The button the dock strip shows while this tab is chosen.</summary>
    internal Button RefreshButton { get; } = Parts.IconButton("Reload", "Scan the scripts again");

    internal StackPanel Rows => _rows;

    internal StackPanel Empty => _empty;

    /// <summary>Takes the project's scripts to list. They are read now when the tab shows, and again whenever it comes into view.</summary>
    public void Show(Func<IReadOnlyList<string>> scripts, Func<string, string> read)
    {
        _scan = () => TodoScanner.Scan(scripts(), read);
        if (TopLevel.GetTopLevel(this) is not null)
        {
            Refresh();
        }
    }

    // shortcut: every script is read on the UI thread each time the tab shows. Move the scan to a task when a project has thousands of scripts.
    void Refresh()
    {
        var items = _scan?.Invoke() ?? [];
        Clear();
        foreach (var marker in TodoScanner.Markers)
        {
            var group = items.Where(item => item.Marker == marker).ToList();
            if (group.Count == 0)
            {
                continue;
            }

            _rows.Children.Add(Heading(marker, group.Count));
            _rows.Children.AddRange(group.Select(Row));
        }

        _empty.IsVisible = items.Count == 0;
    }

    void Clear()
    {
        _rows.Children.Clear();
        _empty.IsVisible = true;
    }

    static IBrush Tint(string marker) => marker switch
    {
        "FIXME" => EditorBrushes.FaultText,
        "HACK" => EditorBrushes.Warn,
        _ => EditorBrushes.Accent,
    };

    static TextBlock Heading(string marker, int count) => new()
    {
        Text = $"{marker}  {count}",
        FontFamily = EditorTheme.Mono,
        FontSize = 11,
        Foreground = Tint(marker),
        Margin = new Thickness(Gaps.Group, Gaps.Item, Gaps.Group, Gaps.Tight),
    };

    Button Row(TodoItem item)
    {
        var place = new TextBlock
        {
            Text = $"{Path.GetFileName(item.Path)}:{item.Line}",
            FontFamily = EditorTheme.Mono,
            FontSize = 11,
            Foreground = EditorBrushes.TextDim,
            Width = LocationWidth,
            TextAlignment = TextAlignment.Right,
            TextTrimming = TextTrimming.CharacterEllipsis,
            VerticalAlignment = VerticalAlignment.Center,
        };
        DockPanel.SetDock(place, Dock.Right);
        var words = new TextBlock
        {
            Text = item.Text.Length == 0 ? item.Marker : item.Text,
            VerticalAlignment = VerticalAlignment.Center,
            TextTrimming = TextTrimming.CharacterEllipsis,
        };
        var row = new Button
        {
            Height = RowHeight,
            Margin = new Thickness(Gaps.Tight, 0),
            Padding = new Thickness(Gaps.Item, 0, Gaps.Item, 0),
            CornerRadius = new CornerRadius(6),
            Focusable = false,
            Background = Brushes.Transparent,
            Foreground = EditorBrushes.Text,
            HorizontalAlignment = HorizontalAlignment.Stretch,
            HorizontalContentAlignment = HorizontalAlignment.Stretch,
            VerticalContentAlignment = VerticalAlignment.Center,
            Content = new DockPanel { Children = { place, words } },
        };
        AutomationProperties.SetName(row, $"{words.Text}, {Path.GetFileName(item.Path)} line {item.Line}");
        ToolTip.SetTip(row, $"{item.Path} line {item.Line}");
        row.Click += (_, _) => Picked?.Invoke(item);
        return row;
    }
}
