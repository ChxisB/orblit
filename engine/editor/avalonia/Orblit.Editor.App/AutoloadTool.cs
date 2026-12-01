using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Microsoft.CodeAnalysis.CSharp;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App;

/// <summary>A script or scene that loads with every game.</summary>
internal sealed record Autoload(string Name, string Path)
{
    /// <summary>What project.orblit holds for it, so a rewrite changes nothing. Empty for a new one.</summary>
    public string Written { get; init; } = "";
}

/// <summary>What the Always loaded dialog asks of the open project.</summary>
internal interface IAutoloads
{
    /// <summary>Those project.orblit names, in the order they load. Throws <see cref="IOException"/> when it cannot be read.</summary>
    IReadOnlyList<Autoload> Autoloads();

    /// <summary>Writes the list in place of the one there. Throws <see cref="IOException"/> when it cannot.</summary>
    void SetAutoloads(IReadOnlyList<Autoload> autoloads);

    /// <summary>The res:// paths of the scripts and scenes that can load with a game.</summary>
    IReadOnlyList<string> AutoloadFiles();

    bool IsEngineClass(string name);
}

/// <summary>The buttons of one line of the list.</summary>
internal sealed record AutoloadRow(Button Up, Button Down, Button Remove);

/// <summary>
/// The Always loaded dialog: the scripts and scenes that load with every game, in load order, and a line that adds
/// one. A change is written as it is made.
/// </summary>
internal sealed class AutoloadTool
{
    const double ListHeight = 260;
    const string Loading = "The project is still loading. Close this and open it again in a moment.";
    const double NameColumn = 150;
    const double NameBoxWidth = 170;

    readonly StackPanel _rows = new() { Spacing = Gaps.Tight };
    readonly TextBlock _empty = new() { Text = "Nothing loads with every game yet. Pick a script or a scene below and press Add.", FontSize = 12, Foreground = EditorBrushes.TextDim, TextWrapping = TextWrapping.Wrap };
    readonly ComboBox _file = new() { PlaceholderText = "Pick a script or a scene", HorizontalAlignment = HorizontalAlignment.Stretch };
    readonly TextBox _name = new() { PlaceholderText = "Name", Width = NameBoxWidth, Margin = new Thickness(Gaps.Item, 0, 0, 0), Classes = { EditorTheme.Field } };
    readonly Button _add = new() { Content = "Add", Margin = new Thickness(Gaps.Item, 0, 0, 0), Classes = { EditorTheme.TextButton } };
    readonly TextBlock _status = new() { FontSize = 12, Foreground = EditorBrushes.TextDim, TextWrapping = TextWrapping.Wrap, MaxWidth = 420, VerticalAlignment = VerticalAlignment.Center };
    readonly OrderedDictionary<string, AutoloadRow> _shown = [];
    IReadOnlyList<Autoload> _list = [];
    IAutoloads? _project;

    public AutoloadTool()
    {
        DockPanel.SetDock(_add, Dock.Right);
        DockPanel.SetDock(_name, Dock.Right);
        var adding = new DockPanel { Margin = new Thickness(0, Gaps.Group, 0, 0), Children = { _add, _name, _file } };
        var list = new ScrollViewer { Height = ListHeight, Content = new StackPanel { Children = { _empty, _rows } } };
        var body = new StackPanel { Children = { list, adding } };
        Dialog = new Dialog("Always loaded", "These load before the first scene and stay. A script finds one at /root/ and its name.", body) { MainText = "Done", EngineName = "Autoload", CardWidth = 640, Hint = _status };
        Dialog.CancelButton.IsVisible = false;
        Dialog.MainButton.Click += (_, _) => Dialog.Close();
        new HoverCard("Add", "Loads it with every game.").On(_add).IsEnabled = false;
        _file.SelectionChanged += (_, _) => SuggestName();
        _add.Click += (_, _) => Add();
        // The property changes as the text is set. The TextChanged event waits for a render.
        _name.PropertyChanged += (_, e) =>
        {
            if (e.Property == TextBox.TextProperty)
            {
                Judge();
            }
        };
    }

    internal Dialog Dialog { get; }

    internal ComboBox FileBox => _file;

    internal TextBox NameBox => _name;

    internal Button AddButton => _add;

    internal TextBlock Status => _status;

    internal TextBlock Empty => _empty;

    /// <summary>The lines shown now, by name, in load order.</summary>
    internal IReadOnlyDictionary<string, AutoloadRow> Rows => _shown;

    public void Show(IAutoloads project) => _project = project;

    /// <summary>Opens the dialog on the list as the project file holds it now.</summary>
    public void Open()
    {
        _list = [];
        _file.SelectedItem = null;
        _name.Text = "";
        _status.Text = _project is null ? Loading : "";
        try
        {
            _list = _project?.Autoloads() ?? [];
            _file.ItemsSource = _project?.AutoloadFiles();
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            _status.Text = error.Message;
        }

        ShowRows();
        Dialog.Open();
    }

    void ShowRows()
    {
        _shown.Clear();
        _rows.Children.Clear();
        _rows.Children.AddRange(_list.Select(Row));
        _empty.IsVisible = _list.Count == 0;
    }

    Control Row(Autoload autoload, int at)
    {
        var buttons = new AutoloadRow(
            RowButton("Up", "Loads it earlier.", () => Move(at, -1), at > 0 ? null : "It loads first already."),
            RowButton("Down", "Loads it later.", () => Move(at, 1), at < _list.Count - 1 ? null : "It loads last already."),
            RowButton("Remove", "Takes it off the list. The file stays.", () => Write([.. _list.Where((_, other) => other != at)])));
        _shown[autoload.Name] = buttons;
        var name = new TextBlock { Text = autoload.Name, Width = NameColumn, FontWeight = FontWeight.SemiBold, TextTrimming = TextTrimming.CharacterEllipsis, VerticalAlignment = VerticalAlignment.Center };
        var path = new TextBlock { Text = autoload.Path, FontSize = 12, FontFamily = EditorTheme.Mono, Foreground = EditorBrushes.TextDim, TextTrimming = TextTrimming.PrefixCharacterEllipsis, VerticalAlignment = VerticalAlignment.Center };
        ToolTip.SetTip(name, autoload.Name);
        ToolTip.SetTip(path, autoload.Path);
        var actions = new StackPanel { Orientation = Orientation.Horizontal, Spacing = Gaps.Tight, Margin = new Thickness(Gaps.Item, 0, 0, 0), Children = { buttons.Up, buttons.Down, buttons.Remove } };
        DockPanel.SetDock(actions, Dock.Right);
        DockPanel.SetDock(name, Dock.Left);
        return new DockPanel { Children = { actions, name, path } };
    }

    static Button RowButton(string word, string does, Action run, string? whyOff = null)
    {
        var button = new Button { Content = word, Classes = { EditorTheme.TextButton, EditorTheme.Ghost } };
        button.Click += (_, _) => run();
        var card = new HoverCard(word, does);
        if (whyOff is not null)
        {
            card.SaysWhyOff(button, whyOff);
        }

        card.On(button).IsEnabled = whyOff is null;
        return button;
    }

    void Move(int at, int by)
    {
        var next = _list.ToList();
        (next[at], next[at + by]) = (next[at + by], next[at]);
        Write(next);
    }

    void Add() => Write([.. _list, new Autoload(_name.Text!, (string)_file.SelectedItem!)], () =>
    {
        _file.SelectedItem = null;
        _name.Text = "";
    });

    // A write that fails keeps the list shown, which is the one the file still holds.
    void Write(IReadOnlyList<Autoload> next, Action? then = null)
    {
        try
        {
            _project!.SetAutoloads(next);
            _list = next;
            then?.Invoke();
            Judge();
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            _status.Text = $"The list did not change. {error.Message}";
        }

        ShowRows();
    }

    // save_game.cs offers SaveGame, as the C++ editor does.
    void SuggestName()
    {
        if (_file.SelectedItem is string path)
        {
            var words = System.IO.Path.GetFileNameWithoutExtension(path).Split(['_', '-', ' ', '.'], StringSplitOptions.RemoveEmptyEntries);
            _name.Text = string.Concat(words.Select(word => char.ToUpperInvariant(word[0]) + word[1..]));
        }

        Judge();
    }

    void Judge()
    {
        var name = _name.Text ?? "";
        var why = name.Length == 0 ? null : WhyNot(name);
        _status.Text = why ?? "";
        _add.IsEnabled = why is null && name.Length > 0 && _file.SelectedItem is not null;
    }

    string? WhyNot(string name) => name switch
    {
        _ when _project is null => Loading,
        _ when !SyntaxFacts.IsValidIdentifier(name) => "Use letters, digits and _, and start with no digit.",
        _ when _list.Any(autoload => autoload.Name == name) => $"{name} is on the list already.",
        _ when VariantTypes.Names.Contains(name) => $"{name} is a built-in type.",
        _ when SyntaxFacts.GetKeywordKind(name) != SyntaxKind.None => $"{name} is a C# keyword.",
        _ when _project.IsEngineClass(name) => $"{name} is an engine class.",
        _ => null,
    };
}
