using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Controls.Primitives;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>
/// The one button in the middle of the header. It says where you are, as the place and its mode, and opens the
/// list of every place. The edge turns to the accent while the list is open.
/// </summary>
internal sealed class WorkspaceSwitcher : Button
{
    const double ButtonWidth = 240;
    const double ListWidth = 584;

    readonly Border _icon = new() { VerticalAlignment = VerticalAlignment.Center };
    readonly TextBlock _place = new() { FontWeight = FontWeight.Medium, VerticalAlignment = VerticalAlignment.Center };
    readonly TextBlock _mode = new() { Foreground = EditorBrushes.TextDim, FontWeight = FontWeight.Normal, VerticalAlignment = VerticalAlignment.Center };
    readonly Flyout _list;

    public WorkspaceSwitcher(IEnumerable<PlaceRow> rows)
    {
        Width = ButtonWidth;
        Height = EditorTheme.FieldHeight;
        Padding = new Thickness(Gaps.Group, 0);
        Background = EditorBrushes.Field;
        BorderBrush = EditorBrushes.Line;
        BorderThickness = new Thickness(1);
        CornerRadius = EditorTheme.ControlCorners;
        HorizontalContentAlignment = HorizontalAlignment.Stretch;
        VerticalContentAlignment = VerticalAlignment.Center;
        var chevron = new EditorIcon("GuiDropdown") { HorizontalAlignment = HorizontalAlignment.Right };
        chevron.SetValue(TextElement.ForegroundProperty, EditorBrushes.TextSoft);
        Content = new Grid
        {
            ColumnDefinitions = new ColumnDefinitions("*,Auto"),
            Children =
            {
                new StackPanel { Orientation = Orientation.Horizontal, Spacing = Gaps.Item, Children = { _icon, _place, _mode } },
                chevron,
            },
        };
        Grid.SetColumn(chevron, 1);
        var list = new StackPanel { Width = ListWidth, Margin = new Thickness(Gaps.Item), Spacing = Gaps.Tight };
        list.Children.AddRange(rows);
        _list = new Flyout { Placement = PlacementMode.Bottom, FlyoutPresenterClasses = { EditorTheme.Flush }, Content = list };
        _list.Opened += (_, _) => BorderBrush = EditorBrushes.Accent;
        _list.Closed += (_, _) => BorderBrush = EditorBrushes.Line;
        Flyout = _list;
    }

    /// <summary>Shows the place you are in, and its mode. Game has none, so its mode is null.</summary>
    internal void Show(string icon, string place, string? mode)
    {
        var art = new EditorIcon(icon);
        art.SetValue(TextElement.ForegroundProperty, EditorBrushes.Accent);
        _icon.Child = art;
        _place.Text = place;
        _mode.Text = mode is null ? null : $"· {mode}";
    }

    /// <summary>Shuts the list after a choice.</summary>
    internal void Close() => _list.Hide();
}
