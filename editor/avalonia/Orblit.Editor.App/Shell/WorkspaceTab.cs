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
/// One mode of a place in the workspace list: 2D, 3D, Visual or Code. <c>IsChecked</c> lifts the tab, brightens the name
/// and turns the icon to the accent colour, and a click never changes that.
/// </summary>
internal sealed class WorkspaceTab : ToggleButton
{
    const double ModeHeight = 30;

    WorkspaceTab(string icon, string name, string word)
    {
        Label = name;
        Height = ModeHeight;
        MinHeight = 0;
        Padding = new Thickness(Gaps.Group, 0);
        CornerRadius = EditorTheme.Corners;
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

    /// <summary>A mode tab. The name is the engine's, and the word is what the tab shows.</summary>
    internal static WorkspaceTab Mode(string icon, string name, string word) => new(icon, name, word);

    protected override Type StyleKeyOverride => typeof(ToggleButton);

    protected override void Toggle()
    {
    }
}
