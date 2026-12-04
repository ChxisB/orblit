using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Controls.Primitives;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Styling;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>
/// One name in the header's workspace group or in the mode pill. <c>IsChecked</c> lifts the tab, brightens the name and
/// turns the icon to the accent colour, and a click never changes that.
/// </summary>
internal sealed class WorkspaceTab : ToggleButton
{
    const double HeaderHeight = 34;
    const double ModeHeight = 30;

    WorkspaceTab(string icon, string name, string word, double height)
    {
        Label = name;
        Height = height;
        MinHeight = 0;
        Padding = new Thickness(height == HeaderHeight ? 14 : Gaps.Group, 0);
        CornerRadius = height == HeaderHeight ? new CornerRadius(9) : EditorTheme.Corners;
        Resources["ToggleButtonForeground"] = EditorBrushes.TextDim;
        Resources["ToggleButtonBackgroundChecked"] = EditorBrushes.Lifted;
        Resources["ToggleButtonBackgroundCheckedPointerOver"] = EditorBrushes.Lifted;
        Resources["ToggleButtonForegroundChecked"] = EditorBrushes.Text;
        Resources["ToggleButtonForegroundCheckedPointerOver"] = EditorBrushes.Text;
        Styles.Add(new Style(x => x.OfType<ToggleButton>().Class(":checked").Descendant().OfType<EditorIcon>())
        {
            Setters = { new Setter(TextElement.ForegroundProperty, EditorBrushes.Accent) },
        });
        Content = new StackPanel
        {
            Orientation = Orientation.Horizontal,
            Spacing = Gaps.Item,
            Children =
            {
                new EditorIcon(icon),
                new TextBlock { Text = word, FontWeight = FontWeight.Medium, VerticalAlignment = VerticalAlignment.Center },
            },
        };
    }

    public string Label { get; }

    /// <summary>A tab of the header's group: the icon, the word, and the key that chooses it on a small cap.</summary>
    internal static WorkspaceTab Header(string icon, string name, string key)
    {
        var tab = new WorkspaceTab(icon, name, name, HeaderHeight);
        var cap = new TextBlock { Text = key, FontFamily = EditorTheme.Mono, FontSize = 11, Foreground = EditorBrushes.TextDim, VerticalAlignment = VerticalAlignment.Center };
        ((StackPanel)tab.Content!).Children.Add(cap);
        return tab;
    }

    /// <summary>A tab of the mode pill. The name is the engine's, and the word is what the pill shows.</summary>
    internal static WorkspaceTab Mode(string icon, string name, string word) => new(icon, name, word, ModeHeight);

    protected override Type StyleKeyOverride => typeof(ToggleButton);

    protected override void Toggle()
    {
    }
}
