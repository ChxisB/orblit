using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Controls.Presenters;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Styling;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>
/// One row of the workspace list: the place, what it is for, the modes inside it and the key that opens it. The row
/// of the place you are in is tinted, and any row is lit across its whole width under the pointer.
/// </summary>
internal sealed class PlaceRow : Border
{
    const double RowHeight = 52;
    const double IconSize = 18;
    const double KeyWidth = 28;

    readonly EditorIcon _icon;
    bool _current;

    public PlaceRow(string name, string icon, string line, string key, Border? modes)
    {
        _icon = new EditorIcon(icon) { Width = IconSize, Height = IconSize };
        Open = new Button
        {
            Classes = { EditorTheme.TextButton, EditorTheme.Ghost },
            Height = RowHeight,
            Padding = new Thickness(Gaps.Group, 0),
            HorizontalAlignment = HorizontalAlignment.Stretch,
            HorizontalContentAlignment = HorizontalAlignment.Left,
            Foreground = EditorBrushes.Text,
            Content = new StackPanel
            {
                Orientation = Orientation.Horizontal,
                Spacing = Gaps.Group,
                Children =
                {
                    _icon,
                    new StackPanel
                    {
                        VerticalAlignment = VerticalAlignment.Center,
                        Children =
                        {
                            new TextBlock { Text = name },
                            new TextBlock { Text = line, FontSize = 13, FontWeight = FontWeight.Normal, Foreground = EditorBrushes.TextSoft },
                        },
                    },
                },
            },
        };
        // The row paints the hover, so the button does not draw a narrower band of its own over the modes and key.
        Open.Styles.Add(new Style(x => x.OfType<Button>().Class(":pointerover").Template().OfType<ContentPresenter>().Name("PART_ContentPresenter"))
        {
            Setters = { new Setter(ContentPresenter.BackgroundProperty, Brushes.Transparent) },
        });
        var cap = new TextBlock
        {
            Text = key,
            Width = KeyWidth,
            TextAlignment = TextAlignment.Right,
            FontFamily = EditorTheme.Mono,
            FontSize = 11,
            Foreground = EditorBrushes.TextDim,
            VerticalAlignment = VerticalAlignment.Center,
            Margin = new Thickness(Gaps.Group, 0, Gaps.Item, 0),
        };
        var row = new Grid { ColumnDefinitions = new ColumnDefinitions("*,Auto,Auto"), Children = { Open, cap } };
        Grid.SetColumn(cap, 2);
        if (modes is not null)
        {
            Grid.SetColumn(modes, 1);
            row.Children.Add(modes);
        }

        CornerRadius = EditorTheme.ControlCorners;
        Child = row;
        Light(false);
    }

    /// <summary>The button that opens the place on the mode it showed last. The number key presses it.</summary>
    internal Button Open { get; }

    /// <summary>Tints the row and turns its icon to the accent while it is the place you are in.</summary>
    internal void Light(bool current)
    {
        _current = current;
        _icon.SetValue(TextElement.ForegroundProperty, current ? EditorBrushes.Accent : EditorBrushes.TextSoft);
        Paint();
    }

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change)
    {
        base.OnPropertyChanged(change);
        if (change.Property == IsPointerOverProperty)
        {
            Paint();
        }
    }

    void Paint() => Background = _current ? EditorBrushes.AccentTintFill : IsPointerOver ? EditorBrushes.Raised : Brushes.Transparent;
}
