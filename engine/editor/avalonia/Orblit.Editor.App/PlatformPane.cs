using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App;

/// <summary>
/// The Export window's pane for one platform. With no setup it offers to make one. With a setup it shows where the
/// app goes, and a picker when the project keeps several setups for the platform.
/// </summary>
internal sealed class PlatformPane
{
    readonly ComboBox _presets = new() { HorizontalAlignment = HorizontalAlignment.Stretch };
    readonly StackPanel _picker;
    IReadOnlyList<ExportPreset> _list = [];

    public PlatformPane()
    {
        Note = new TextBlock { FontSize = 12, Foreground = EditorBrushes.TextSoft, TextWrapping = TextWrapping.Wrap };
        SetUpButton = new Button { Classes = { EditorTheme.TextButton, EditorTheme.Primary }, HorizontalAlignment = HorizontalAlignment.Left };
        PathBox = new TextBox { PlaceholderText = "Where the app goes" };
        ChangeButton = new Button { Content = "Change…", Margin = new Thickness(Gaps.Item, 0, 0, 0), Classes = { EditorTheme.TextButton, EditorTheme.Ghost } };
        DockPanel.SetDock(ChangeButton, Dock.Right);
        _picker = Parts.Labeled("Setup", _presets);
        NoSetup = new StackPanel { Spacing = Gaps.Group, Children = { Note, SetUpButton } };
        HasSetup = new StackPanel { Spacing = Gaps.Group, Children = { _picker, Parts.Labeled("Save the app to", new DockPanel { Children = { ChangeButton, PathBox } }) } };
        Body = new StackPanel { Children = { NoSetup, HasSetup } };
        new HoverCard("Set up", "Makes a setup for this platform, with its own settings.").On(SetUpButton);
        new HoverCard("Change…", "Pick the folder and name of the app.").On(ChangeButton);
        _presets.SelectionChanged += (_, _) => PathBox.Text = Picked?.Path ?? "";
    }

    internal Control Body { get; }

    internal TextBlock Note { get; }

    internal Button SetUpButton { get; }

    internal Button ChangeButton { get; }

    internal TextBox PathBox { get; }

    internal ComboBox PresetBox => _presets;

    internal Control NoSetup { get; }

    internal Control HasSetup { get; }

    internal Control SetupPicker => _picker;

    /// <summary>The setup the pane shows, or null while the platform has none.</summary>
    internal ExportPreset? Picked => _presets.SelectedIndex >= 0 && _presets.SelectedIndex < _list.Count ? _list[_presets.SelectedIndex] : null;

    /// <summary>Shows a platform and the setups the project keeps for it, with the first picked.</summary>
    public void Show(ExportPlatform platform, IReadOnlyList<ExportPreset> presets)
    {
        _list = presets;
        NoSetup.IsVisible = presets.Count == 0;
        HasSetup.IsVisible = presets.Count > 0;
        _picker.IsVisible = presets.Count > 1;
        Note.Text = $"{platform.Name} is not set up. A setup keeps where the app goes and the options this platform needs.";
        SetUpButton.Content = $"Set up {platform.Name}";
        _presets.ItemsSource = presets.Select(preset => preset.Name).ToArray();
        _presets.SelectedIndex = presets.Count > 0 ? 0 : -1;
        PathBox.Text = Picked?.Path ?? "";
    }
}
