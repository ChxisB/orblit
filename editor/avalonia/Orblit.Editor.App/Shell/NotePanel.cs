using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>
/// A bottom panel that holds a note or a list: the island and the titled strip of the Output panel, with a tool at the
/// right of the strip if it has one.
/// </summary>
internal sealed class NotePanel : Border
{
    public NotePanel(string title, Control note, Control? tool = null)
    {
        var words = new TextBlock { Text = title, FontSize = 12, FontWeight = FontWeight.SemiBold, VerticalAlignment = VerticalAlignment.Center };
        var head = new DockPanel();
        if (tool is not null)
        {
            DockPanel.SetDock(tool, Dock.Right);
            head.Children.Add(tool);
        }

        head.Children.Add(words);
        var strip = new Border
        {
            Height = OutputPanel.StripHeight,
            Padding = new Thickness(Gaps.Group, 0, Gaps.Item, 0),
            BorderBrush = EditorBrushes.Line,
            BorderThickness = new Thickness(0, 0, 0, 1),
            Child = head,
        };
        DockPanel.SetDock(strip, Dock.Top);
        Note = note;
        Child = new DockPanel { Children = { strip, note } };
    }

    internal Control Note { get; }
}
