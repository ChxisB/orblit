using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App;

/// <summary>What the Project settings dialog asks of the open project.</summary>
internal interface IProjectSettings
{
    /// <summary>Every setting in the engine's order. Throws <see cref="IOException"/> when project.orblit cannot be read.</summary>
    IReadOnlyList<ProjectSetting> Settings();

    /// <summary>Writes one setting to project.orblit. Throws <see cref="IOException"/> when it cannot.</summary>
    void SetSetting(string name, object value);

    /// <summary>Takes one setting out of project.orblit, so it holds its default again.</summary>
    void ResetSetting(string name);
}

/// <summary>
/// The Project settings dialog: the sections at the left and the settings of the picked one at the right. A
/// change is written as it is made. The basic settings show until All settings is ticked, and a search looks
/// through all of them.
/// </summary>
internal sealed class ProjectSettingsTool
{
    internal const string Restart = "Takes effect after you reopen the project.";

    const double LabelWidth = 200;
    const double SectionsWidth = 190;
    const double BodyHeight = 380;
    const double ResetWidth = 64;
    const string AiTitle = "AI";

    // What a search for the AI section may be looking for.
    const string AiWords = "AI API key keys Claude Gemini OpenAI model provider service chat assistant";

    // Lists that a row cannot edit. Each needs a screen of its own.
    static readonly string[] s_elsewhere = ["editor_plugins/", "global_group/", "globals/", "input/", "shader_globals/"];

    readonly TextBox _search = new() { PlaceholderText = "Search settings", Classes = { EditorTheme.Field } };
    readonly CheckBox _all = new() { Content = "All settings", Margin = new Thickness(Gaps.Group, 0, 0, 0) };
    readonly ListBox _sections = new() { Width = SectionsWidth, Background = null, BorderThickness = new Thickness(0), Classes = { EditorTheme.Rows } };
    readonly StackPanel _rows = new() { Spacing = Gaps.Tight, Margin = new Thickness(Gaps.Group, 0, 0, 0) };
    readonly TextBlock _status = new() { FontSize = 12, Foreground = EditorBrushes.TextDim, TextWrapping = TextWrapping.Wrap, MaxWidth = 520, VerticalAlignment = VerticalAlignment.Center };
    readonly OrderedDictionary<string, ProjectSetting> _settings = [];
    readonly OrderedDictionary<string, PropertyRow> _shown = [];
    readonly Dictionary<string, Button> _resets = [];
    IProjectSettings? _project;
    AiKeysPane? _ai;

    public ProjectSettingsTool()
    {
        DockPanel.SetDock(_all, Dock.Right);
        var find = new DockPanel { Margin = new Thickness(0, 0, 0, Gaps.Group), Children = { _all, _search } };
        DockPanel.SetDock(find, Dock.Top);
        DockPanel.SetDock(_sections, Dock.Left);
        var body = new DockPanel { Height = BodyHeight, Children = { find, _sections, new ScrollViewer { Content = _rows } } };
        Dialog = new Dialog("Project settings", "How the whole game starts, looks and plays.", body) { MainText = "Done", EngineName = "Project Settings", CardWidth = 760, Hint = _status };
        Dialog.CancelButton.IsVisible = false;
        Dialog.MainButton.Click += (_, _) => Dialog.Close();
        _sections.SelectionChanged += (_, _) => ShowRows();
        _all.IsCheckedChanged += (_, _) => ShowSections();
        // The property changes as the text is set. The TextChanged event waits for a render.
        _search.PropertyChanged += (_, e) =>
        {
            if (e.Property == TextBox.TextProperty)
            {
                ShowSections();
            }
        };
    }

    internal Dialog Dialog { get; }

    /// <summary>Raised after a change reaches project.orblit.</summary>
    internal event Action? Written;

    internal TextBox SearchBox => _search;

    internal CheckBox AllBox => _all;

    internal ListBox Sections => _sections;

    internal TextBlock Status => _status;

    /// <summary>The rows shown now, by the setting's name.</summary>
    internal IReadOnlyDictionary<string, PropertyRow> Rows => _shown;

    internal IEnumerable<string> Headings => _rows.Children.OfType<TextBlock>().Select(heading => heading.Text ?? "");

    internal Button ResetOf(string name) => _resets[name];

    public void Show(IProjectSettings project) => _project = project;

    /// <summary>Adds the AI section, once the editor has the settings it keeps.</summary>
    internal void ShowAi(AiKeysPane pane) => _ai = pane;

    internal AiKeysPane? AiPane => _ai;

    /// <summary>Opens the dialog on the settings as the project file holds them now.</summary>
    public void Open()
    {
        _settings.Clear();
        _status.Text = "";
        try
        {
            foreach (var setting in _project?.Settings() ?? [])
            {
                if (!s_elsewhere.Any(prefix => setting.Name.StartsWith(prefix, StringComparison.Ordinal)))
                {
                    _settings[setting.Name] = setting;
                }
            }
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            _status.Text = error.Message;
        }

        ShowSections();
        Dialog.Open();
    }

    IEnumerable<ProjectSetting> Matches()
    {
        var query = _search.Text?.Trim() ?? "";
        return _settings.Values.Where(setting => query.Length == 0
            ? _all.IsChecked == true || setting.Basic
            : $"{setting.Name} {setting.Name.Replace('_', ' ')}".Contains(query, StringComparison.OrdinalIgnoreCase));
    }

    // The picked section stays picked while it still has a setting to show.
    void ShowSections()
    {
        var picked = _sections.SelectedItem as string;
        var titles = Matches().Select(setting => TitleOf(setting.Name)).Distinct().ToList();
        if (_ai is not null && AiWords.Contains(_search.Text?.Trim() ?? "", StringComparison.OrdinalIgnoreCase))
        {
            titles.Add(AiTitle);
        }

        _sections.ItemsSource = titles;
        _sections.SelectedIndex = titles.Count == 0 ? -1 : Math.Max(titles.IndexOf(picked ?? ""), 0);
        ShowRows();
    }

    void ShowRows()
    {
        _rows.Children.Clear();
        _shown.Clear();
        _resets.Clear();
        var title = _sections.SelectedItem as string;
        if (title == AiTitle && _ai is not null)
        {
            _rows.Children.Add(_ai.View);
            return;
        }

        var groups = Matches().Where(setting => TitleOf(setting.Name) == title)
            .GroupBy(setting => HeadingOf(setting.Name))
            .OrderBy(group => group.Key.Length > 0);
        foreach (var group in groups)
        {
            if (group.Key.Length > 0)
            {
                _rows.Children.Add(new TextBlock { Text = group.Key, FontSize = 12, FontWeight = FontWeight.SemiBold, Margin = new Thickness(0, Gaps.Item, 0, 0) });
            }

            _rows.Children.AddRange(group.Select(Row));
        }
    }

    Control Row(ProjectSetting setting)
    {
        var name = setting.Name;
        var leaf = name[(name.LastIndexOf('/') + 1)..];
        var row = new PropertyRow(new EntityProperty("", "", leaf, setting.Type, setting.Value) { Hint = setting.Hint, HintString = setting.HintString }, LabelWidth);
        row.Entered += value => Write(name, value, () => _project!.SetSetting(name, value));
        var reset = new Button { Content = "Reset", Classes = { EditorTheme.TextButton, EditorTheme.Ghost }, IsVisible = CanReset(setting) };
        reset.Click += (_, _) => Write(name, setting.Default, () => _project!.ResetSetting(name));
        new HoverCard("Reset", "Puts the default back.").On(reset);
        _shown[name] = row;
        _resets[name] = reset;
        // Keeps its width while Reset is hidden, so every editor ends at the same edge.
        var slot = new Panel { Width = ResetWidth, Margin = new Thickness(Gaps.Item, 0, 0, 0), Children = { reset } };
        DockPanel.SetDock(slot, Dock.Right);
        return new DockPanel { Children = { slot, row } };
    }

    // Writes through the project, then shows the value the file now gives, or the one it kept.
    void Write(string name, object? value, Action write)
    {
        var setting = _settings[name];
        try
        {
            write();
            setting = _settings[name] = setting with { Value = value };
            _status.Text = setting.NeedsRestart ? Restart : "";
            Written?.Invoke();
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            _status.Text = $"{name} did not change. {error.Message}";
        }

        _shown[name].Show(setting.Value);
        _resets[name].IsVisible = CanReset(setting);
    }

    static bool CanReset(ProjectSetting setting) => setting.Default is not null && !setting.Default.Equals(setting.Value);

    // display/window/size/viewport_width sits in Display › Window, under Size.
    static string TitleOf(string name) => InWords(name.Split('/')[..^1].Take(2));

    static string HeadingOf(string name) => InWords(name.Split('/')[..^1].Skip(2));

    static string InWords(IEnumerable<string> parts) => string.Join(" › ", parts.Select(PropertyRow.Words));
}
