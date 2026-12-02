using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App;

/// <summary>
/// The Export window's pane for one platform. With no setup it offers to make one. With a setup it shows the
/// setups the project keeps for the platform and where the app goes, and offers a new setup that starts as a copy
/// of the one shown.
/// </summary>
internal sealed class PlatformPane
{
    readonly ComboBox _presets = new() { HorizontalAlignment = HorizontalAlignment.Stretch };
    readonly StackPanel _picker;
    readonly TextBlock _nameHint = Parts.Hint("");
    IReadOnlyList<ExportPreset> _list = [];

    public PlatformPane()
    {
        Note = new TextBlock { FontSize = 12, Foreground = EditorBrushes.TextSoft, TextWrapping = TextWrapping.Wrap };
        SetUpButton = new Button { Classes = { EditorTheme.TextButton, EditorTheme.Primary }, HorizontalAlignment = HorizontalAlignment.Left };
        PathBox = new TextBox { PlaceholderText = "Where the app goes" };
        ChangeButton = new Button { Content = "Change…", Margin = new Thickness(Gaps.Item, 0, 0, 0), Classes = { EditorTheme.TextButton, EditorTheme.Ghost } };
        DockPanel.SetDock(ChangeButton, Dock.Right);
        NewButton = new Button { Content = "New setup", Margin = new Thickness(Gaps.Item, 0, 0, 0), Classes = { EditorTheme.TextButton, EditorTheme.Ghost } };
        DockPanel.SetDock(NewButton, Dock.Right);
        NameBox = new TextBox { PlaceholderText = "A name, such as Test build" };
        CreateButton = new Button { Content = "Create", Margin = new Thickness(Gaps.Item, 0, 0, 0), Classes = { EditorTheme.TextButton, EditorTheme.Primary } };
        DockPanel.SetDock(CreateButton, Dock.Right);
        NameRow = Parts.Labeled("Name of the new setup", new DockPanel { Children = { CreateButton, NameBox } }, _nameHint);
        NameRow.IsVisible = false;
        _picker = Parts.Labeled("Setup", new DockPanel { Children = { NewButton, _presets } });
        NoSetup = new StackPanel { Spacing = Gaps.Group, Children = { Note, SetUpButton } };
        HasSetup = new StackPanel { Spacing = Gaps.Group, Children = { _picker, NameRow, Parts.Labeled("Save the app to", new DockPanel { Children = { ChangeButton, PathBox } }) } };
        Body = new StackPanel { Children = { NoSetup, HasSetup } };
        new HoverCard("Set up", "Makes a setup for this platform, with its own settings.").On(SetUpButton);
        new HoverCard("Change…", "Pick the folder and name of the app.").On(ChangeButton);
        new HoverCard("New setup", "Makes another setup for this platform with the options of this one, such as a test build.").On(NewButton);
        NewButton.Click += (_, _) =>
        {
            NameRow.IsVisible = true;
            NameBox.Focus();
        };
        _presets.SelectionChanged += (_, _) => PathBox.Text = Picked?.Path ?? "";
    }

    internal Control Body { get; }

    internal TextBlock Note { get; }

    internal Button SetUpButton { get; }

    internal Button ChangeButton { get; }

    internal TextBox PathBox { get; }

    internal ComboBox PresetBox => _presets;

    internal Button NewButton { get; }

    internal Control NameRow { get; }

    internal TextBox NameBox { get; }

    internal Button CreateButton { get; }

    /// <summary>The line under the name box that says why a name will not do, or an empty string when it will.</summary>
    internal string NameProblem
    {
        get => _nameHint.Text ?? "";
        set
        {
            _nameHint.Text = value;
            CreateButton.IsEnabled = value == "";
        }
    }

    internal Control NoSetup { get; }

    internal Control HasSetup { get; }

    /// <summary>The setup the pane shows, or null while the platform has none.</summary>
    internal ExportPreset? Picked => _presets.SelectedIndex >= 0 && _presets.SelectedIndex < _list.Count ? _list[_presets.SelectedIndex] : null;

    /// <summary>Shows a platform and the setups the project keeps for it, with the first picked.</summary>
    public void Show(ExportPlatform platform, IReadOnlyList<ExportPreset> presets)
    {
        _list = presets;
        NoSetup.IsVisible = presets.Count == 0;
        HasSetup.IsVisible = presets.Count > 0;
        NameRow.IsVisible = false;
        NameBox.Text = "";
        Note.Text = $"{platform.Name} is not set up. A setup keeps where the app goes and the options this platform needs.";
        SetUpButton.Content = $"Set up {platform.Name}";
        _presets.ItemsSource = presets.Select(preset => preset.Name).ToArray();
        _presets.SelectedIndex = presets.Count > 0 ? 0 : -1;
        PathBox.Text = Picked?.Path ?? "";
    }
}
