using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App;

/// <summary>
/// The Export window's pane for one platform. With no setup it offers to make one. With a setup it shows the
/// setups the project keeps for the platform, where the app goes, the app id the platform keeps and the scenes the
/// app holds, and offers a new setup that starts as a copy of the one shown.
/// </summary>
internal sealed class PlatformPane
{
    readonly ComboBox _presets = new() { HorizontalAlignment = HorizontalAlignment.Stretch };
    readonly StackPanel _picker;
    readonly TextBlock _nameHint = Parts.Hint("");
    readonly TextBlock _idLine = Parts.Hint("");
    readonly TextBlock _scenesLine = Parts.Hint("");
    readonly StackPanel _sceneRows = new() { Spacing = Gaps.Tight };
    IReadOnlyList<ExportPreset> _list = [];
    IReadOnlyList<string> _scenes = [];
    ExportPlatform? _platform;
    string _idProblem = "";
    string _scenesProblem = "";
    string _scenesNote = "";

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
        DebugBox = new CheckBox { Content = "Debug build", FontSize = 12 };
        new HoverCard("Debug build", "Builds with the debugger and the console on. It is kept for you and not in the project.").On(DebugBox);
        IdBox = new TextBox { PlaceholderText = "Such as com.studio.game" };
        IdRow = Parts.Labeled("App id", IdBox, _idLine);
        var scenes = new ScrollViewer { MaxHeight = SceneListHeight, Content = _sceneRows };
        NoSetup = new StackPanel { Spacing = Gaps.Group, Children = { Note, SetUpButton } };
        HasSetup = new StackPanel
        {
            Spacing = Gaps.Group,
            Children = { _picker, NameRow, Parts.Labeled("Save the app to", new DockPanel { Children = { ChangeButton, PathBox } }), DebugBox, IdRow, Parts.Labeled("Scenes to include", scenes, _scenesLine) },
        };
        Body = new StackPanel { Children = { NoSetup, HasSetup } };
        new HoverCard("Set up", "Makes a setup for this platform, with its own settings.").On(SetUpButton);
        new HoverCard("Change…", "Pick the folder and name of the app.").On(ChangeButton);
        new HoverCard("New setup", "Makes another setup for this platform with the options of this one, such as a test build.").On(NewButton);
        NewButton.Click += (_, _) =>
        {
            NameRow.IsVisible = true;
            NameBox.Focus();
        };
        _presets.SelectionChanged += (_, _) => ShowPicked();
    }

    // The most the scene boxes grow before they scroll.
    const double SceneListHeight = 120;

    /// <summary>Raised when a scene box is ticked or cleared by the user.</summary>
    public event Action? ScenesChanged;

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

    /// <summary>Whether the app builds with the debugger and the console on. The tool keeps the choice, not the pane.</summary>
    internal CheckBox DebugBox { get; }

    internal TextBox IdBox { get; }

    internal Control IdRow { get; }

    /// <summary>The line under the app id box that says why an id will not do, or an empty string when it will.</summary>
    internal TextBlock IdLine => _idLine;

    internal string IdProblem
    {
        get => _idProblem;
        set
        {
            _idProblem = value;
            _idLine.Text = value;
        }
    }

    /// <summary>One box for each scene file the project has.</summary>
    internal IReadOnlyList<CheckBox> SceneBoxes => [.. _sceneRows.Children.OfType<CheckBox>()];

    /// <summary>The line under the scene boxes: the reason none is ticked, or what the pane cannot edit.</summary>
    internal TextBlock ScenesLine => _scenesLine;

    internal string ScenesProblem
    {
        get => _scenesProblem;
        set
        {
            _scenesProblem = value;
            _scenesLine.Text = value != "" ? value : _scenesNote;
        }
    }

    /// <summary>The reason the setup cannot be exported as the boxes stand, or an empty string.</summary>
    internal string Problem => _scenesProblem != "" ? _scenesProblem : _idProblem;

    /// <summary>The app id typed when it differs from the setup's, or null. An empty box leaves the id as it is.</summary>
    internal string? NewId => _platform?.IdKey is not null && IdBox.Text?.Trim() is { Length: > 0 } id && id != Picked?.AppId ? id : null;

    /// <summary>The scenes ticked, or null when every scene is, which exports every resource.</summary>
    internal IReadOnlyList<string>? PickedScenes
    {
        get
        {
            var ticked = SceneBoxes.Where(box => box.IsChecked == true).Select(box => (string)box.Content!).ToList(); // each box was made with its path
            return ticked.Count == SceneBoxes.Count ? null : ticked;
        }
    }

    internal Control NoSetup { get; }

    internal Control HasSetup { get; }

    /// <summary>The setup the pane shows, or null while the platform has none.</summary>
    internal ExportPreset? Picked => _presets.SelectedIndex >= 0 && _presets.SelectedIndex < _list.Count ? _list[_presets.SelectedIndex] : null;

    /// <summary>Shows a platform, the setups the project keeps for it with the first picked, and the scene files the project has.</summary>
    public void Show(ExportPlatform platform, IReadOnlyList<ExportPreset> presets, IReadOnlyList<string> scenes)
    {
        _platform = platform;
        _list = presets;
        _scenes = [.. scenes.Where(path => !path.EndsWith('/'))];
        NoSetup.IsVisible = presets.Count == 0;
        HasSetup.IsVisible = presets.Count > 0;
        NameRow.IsVisible = false;
        NameBox.Text = "";
        Note.Text = $"{platform.Name} is not set up. A setup keeps where the app goes and the options this platform needs.";
        SetUpButton.Content = $"Set up {platform.Name}";
        _presets.ItemsSource = presets.Select(preset => preset.Name).ToArray();
        _presets.SelectedIndex = presets.Count > 0 ? 0 : -1;
        ShowPicked();
    }

    /// <summary>Takes the setups again after one was written, so the pane shows what the file holds. The boxes stay as they are.</summary>
    public void Update(IReadOnlyList<ExportPreset> presets) => _list = presets;

    // The path, the app id and the scenes of the setup picked.
    void ShowPicked()
    {
        PathBox.Text = Picked?.Path ?? "";
        IdRow.IsVisible = _platform?.IdKey is not null;
        IdProblem = "";
        IdBox.Text = Picked?.AppId ?? "";
        ShowScenes();
    }

    /// <summary>Draws the scene boxes again from the setup picked, which drops a tick that was not saved.</summary>
    // A filter the window does not edit leaves every box off, so a write cannot replace it.
    internal void ShowScenes()
    {
        var kept = Picked?.CustomFilter == true;
        _sceneRows.Children.Clear();
        foreach (var path in _scenes)
        {
            var box = new CheckBox { Content = path, FontSize = 12, IsEnabled = !kept, IsChecked = !kept && (Picked?.Scenes?.Contains(path) ?? true) };
            // The handler comes after the first state, so showing a setup writes nothing.
            box.IsCheckedChanged += (_, _) => ScenesChanged?.Invoke();
            _sceneRows.Children.Add(box);
        }

        _scenesNote = kept ? "This setup picks files with a filter this window does not edit, so it is left as it is." : _scenes.Count == 0 ? "The project has no scene files yet." : "";
        ScenesProblem = "";
    }
}
