using System.Globalization;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App;

/// <summary>What the Keys and buttons dialog asks of the open project.</summary>
internal interface IInputMap
{
    /// <summary>The actions of project.orblit, in file order. Throws <see cref="IOException"/> when it cannot be read.</summary>
    IReadOnlyList<InputAction> InputActions();

    /// <summary>Writes the actions in place of the ones there. Throws <see cref="IOException"/> when it cannot.</summary>
    void SetInputActions(IReadOnlyList<InputAction> actions);

    /// <summary>The actions the engine holds before a project adds its own, such as ui_accept, in name order.</summary>
    IReadOnlyList<InputAction> BuiltInActions();
}

/// <summary>The controls of one action in the list.</summary>
internal sealed record InputRow(TextBox Name, TextBox Deadzone, Button Remove, IReadOnlyList<string> Inputs, IReadOnlyList<Button> RemoveInput);

/// <summary>The controls of one built-in action in the list.</summary>
internal sealed record BuiltInRow(Button Edit, IReadOnlyList<string> Inputs);

/// <summary>
/// The Keys and buttons dialog: the names a game asks for, such as jump, and the keys and buttons that answer to
/// them. A change is written as it is made.
/// </summary>
internal sealed class InputMapTool
{
    const double ListHeight = 300;
    const double NameBoxWidth = 170;
    const double DeadzoneBoxWidth = 64;
    const double InputLineWidth = 380;
    const string Loading = "The project is still loading. Close this and open it again in a moment.";
    const string BadCharacter = "A name cannot hold / : = \\ or \" or a control character.";

    readonly StackPanel _rows = new() { Spacing = Gaps.Group };
    readonly TextBlock _empty = new() { Text = "No keys or buttons are named yet. Type a name below, such as jump, and press Add action.", FontSize = 12, Foreground = EditorBrushes.TextDim, TextWrapping = TextWrapping.Wrap };
    readonly TextBox _newName = new() { PlaceholderText = "New action, such as jump", Classes = { EditorTheme.Field } };
    readonly Button _addAction = new() { Content = "Add action", Margin = new Thickness(Gaps.Item, 0, 0, 0), Classes = { EditorTheme.TextButton } };
    readonly ComboBox _actionBox = new() { PlaceholderText = "Pick an action", MinWidth = 150 };
    readonly InputBindingForm _form = new();
    readonly Button _addInput = new() { Content = "Add key or button", Margin = new Thickness(Gaps.Item, 0, 0, 0), Classes = { EditorTheme.TextButton } };
    readonly TextBlock _status = new() { FontSize = 12, Foreground = EditorBrushes.TextDim, TextWrapping = TextWrapping.Wrap, MaxWidth = 460, VerticalAlignment = VerticalAlignment.Center };
    readonly Button _undo = new() { Content = "Undo", Classes = { EditorTheme.TextButton } };
    readonly Button _redo = new() { Content = "Redo", Margin = new Thickness(Gaps.Item, 0, 0, 0), Classes = { EditorTheme.TextButton } };
    readonly CheckBox _showBuiltIns = new() { Content = "Show built-in actions", VerticalAlignment = VerticalAlignment.Center };
    readonly OrderedDictionary<string, InputRow> _shown = [];
    readonly OrderedDictionary<string, BuiltInRow> _builtInShown = [];
    readonly Stack<IReadOnlyList<InputAction>> _undone = [];
    readonly Stack<IReadOnlyList<InputAction>> _redone = [];
    IReadOnlyList<InputAction> _list = [];
    IReadOnlyList<InputAction> _builtIns = [];
    IInputMap? _project;

    public InputMapTool()
    {
        var adding = new DockPanel { Margin = new Thickness(0, Gaps.Group, 0, 0), Children = { Docked(_addAction, Dock.Right), _newName } };
        var picking = new WrapPanel { Children = { _actionBox } };
        picking.Children.AddRange(_form.Controls);
        picking.Children.Add(_addInput);
        var steps = new DockPanel { Margin = new Thickness(0, 0, 0, Gaps.Tight), Children = { Docked(new StackPanel { Orientation = Orientation.Horizontal, Children = { _undo, _redo } }, Dock.Right), _showBuiltIns } };
        var list = new ScrollViewer { Height = ListHeight, Content = new StackPanel { Children = { _empty, _rows } } };
        var giving = new TextBlock { Text = "Give a key or button to an action", FontSize = 12, Foreground = EditorBrushes.TextDim, Margin = new Thickness(0, Gaps.Group, 0, Gaps.Tight) };
        var body = new StackPanel { Children = { steps, list, adding, giving, picking } };
        Dialog = new Dialog("Keys and buttons", "A script asks for an action by name. Any key or button on its list answers.", body) { MainText = "Done", EngineName = "Input Map", CardWidth = 780, Hint = _status };
        Dialog.CancelButton.IsVisible = false;
        Dialog.MainButton.Click += (_, _) => Dialog.Close();
        new HoverCard("Name", "What a script calls it. A game reads it with Input.IsActionPressed.").On(_newName);
        var addAction = new HoverCard("Add action", "Adds it to the list with no keys yet.");
        addAction.SaysWhyOff(_addAction, "Type a name that is not on the list yet.");
        addAction.On(_addAction).IsEnabled = false;
        var addInput = new HoverCard("Add key or button", "Makes the picked key or button answer to the action.");
        addInput.SaysWhyOff(_addInput, "Pick an action and a key or button first.");
        addInput.On(_addInput).IsEnabled = false;
        new HoverCard("Action", "The action to give a key or button to.").On(_actionBox);
        var undo = new HoverCard("Undo", "Takes back the last change to the list.");
        undo.SaysWhyOff(_undo, "Nothing to undo yet.");
        undo.On(_undo).IsEnabled = false;
        var redo = new HoverCard("Redo", "Puts back the change you took back.");
        redo.SaysWhyOff(_redo, "Nothing to redo yet.");
        redo.On(_redo).IsEnabled = false;
        new HoverCard("Show built-in actions", "Lists the actions the engine gives every game, such as ui_accept. Press Edit on one to change its keys for this project.").On(_showBuiltIns);
        _showBuiltIns.IsCheckedChanged += (_, _) => ShowRows();
        _undo.Click += (_, _) => Step(_undone, _redone);
        _redo.Click += (_, _) => Step(_redone, _undone);
        _addAction.Click += (_, _) => AddAction();
        _addInput.Click += (_, _) => AddInput();
        _actionBox.SelectionChanged += (_, _) => JudgeInput();
        _form.Changed += JudgeInput;
        // The property changes as the text is set. The TextChanged event waits for a render.
        _newName.PropertyChanged += (_, e) =>
        {
            if (e.Property == TextBox.TextProperty)
            {
                JudgeName();
            }
        };
    }

    internal Dialog Dialog { get; }

    internal TextBox NewName => _newName;

    internal Button AddActionButton => _addAction;

    internal ComboBox ActionBox => _actionBox;

    internal InputBindingForm Form => _form;

    internal Button AddInputButton => _addInput;

    internal Button UndoButton => _undo;

    internal Button RedoButton => _redo;

    internal CheckBox ShowBuiltIns => _showBuiltIns;

    internal TextBlock Status => _status;

    internal TextBlock Empty => _empty;

    /// <summary>The lines shown now, by name, in file order.</summary>
    internal IReadOnlyDictionary<string, InputRow> Rows => _shown;

    /// <summary>The built-in actions shown now, by name. The project's own answer for a name shows in <see cref="Rows"/> instead.</summary>
    internal IReadOnlyDictionary<string, BuiltInRow> BuiltInRows => _builtInShown;

    public void Show(IInputMap project) => _project = project;

    /// <summary>Opens the dialog on the actions as the project file holds them now.</summary>
    public void Open()
    {
        _list = [];
        _builtIns = _project?.BuiltInActions() ?? [];
        _undone.Clear();
        _redone.Clear();
        _newName.Text = "";
        _status.Text = _project is null ? Loading : "";
        try
        {
            _list = _project?.InputActions() ?? [];
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            _status.Text = error.Message;
        }

        ShowRows();
        Dialog.Open();
    }

    static Control Docked(Control control, Dock side)
    {
        DockPanel.SetDock(control, side);
        return control;
    }

    void ShowRows()
    {
        _shown.Clear();
        _builtInShown.Clear();
        _rows.Children.Clear();
        _rows.Children.AddRange(_list.Select(Row));
        if (_showBuiltIns.IsChecked == true)
        {
            _rows.Children.AddRange(_builtIns.Where(built => !_list.Any(action => action.Name == built.Name)).Select(BuiltIn));
        }

        _empty.IsVisible = _list.Count == 0;
        _undo.IsEnabled = _undone.Count > 0;
        _redo.IsEnabled = _redone.Count > 0;
        var picked = _actionBox.SelectedItem as string;
        _actionBox.ItemsSource = _list.Select(action => action.Name).ToList();
        _actionBox.SelectedItem = _list.Any(action => action.Name == picked) ? picked : null;
        JudgeInput();
    }

    Control Row(InputAction action)
    {
        var name = action.Name;
        var nameBox = Field(name, NameBoxWidth, "Name", "What a script calls it. Press Enter to change it.", text => Rename(name, text));
        var deadzone = Field(action.Deadzone.ToString(CultureInfo.InvariantCulture), DeadzoneBoxWidth, "Dead zone", "How far a stick must move before it counts, from 0 to 1.", text => Retune(name, text));
        var standsIn = IsBuiltIn(name);
        var remove = RowButton(
            standsIn ? "Reset" : "Remove",
            standsIn ? $"Takes {name} off the list, so the built-in keys answer to it again." : "Takes the action and its keys off the list.",
            () => Write([.. _list.Where(other => other.Name != name)]));
        var removeInput = action.Bindings.Select((binding, at) => RowButton("Remove", $"Takes {binding.Words} off {name}.", () => RemoveInput(name, at))).ToList();
        _shown[name] = new InputRow(nameBox, deadzone, remove, [.. action.Bindings.Select(binding => binding.Words)], removeInput);

        var head = new DockPanel { Children = { Docked(remove, Dock.Right), new StackPanel { Orientation = Orientation.Horizontal, Children = { nameBox, Label("Dead zone"), deadzone } } } };
        var inputs = new StackPanel { Margin = new Thickness(Gaps.Group, Gaps.Tight, 0, 0), Spacing = Gaps.Tight };
        inputs.Children.AddRange(action.Bindings.Select((binding, at) => Line(removeInput[at], new TextBlock { Text = binding.Words, VerticalAlignment = VerticalAlignment.Center })));
        if (action.Bindings.Count == 0)
        {
            inputs.Children.Add(new TextBlock { Text = "No key or button yet. Pick one below.", FontSize = 12, Foreground = EditorBrushes.TextDim });
        }

        return new StackPanel { Children = { head, inputs } };
    }

    // shortcut: Edit copies the keys this computer's platform gives the action, so a project edited on one system keeps those keys on another. Add an entry per platform by hand when a team needs that.
    Control BuiltIn(InputAction action)
    {
        var edit = RowButton("Edit", $"Copies the keys of {action.Name} into this project so you can change them.", () => Write([.. _list, action]));
        var words = action.Bindings.Select(binding => binding.Words).ToList();
        _builtInShown[action.Name] = new BuiltInRow(edit, words);

        var head = new DockPanel { Children = { Docked(edit, Dock.Right), new TextBlock { Text = action.Name, Foreground = EditorBrushes.TextDim, VerticalAlignment = VerticalAlignment.Center } } };
        var inputs = new TextBlock { Text = string.Join(", ", words), FontSize = 12, Foreground = EditorBrushes.TextDim, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(Gaps.Group, Gaps.Tight, 0, 0) };
        return new StackPanel { Children = { head, inputs } };
    }

    bool IsBuiltIn(string name) => _builtIns.Any(built => built.Name == name);

    static DockPanel Line(Button button, TextBlock words) => new() { Width = InputLineWidth, HorizontalAlignment = HorizontalAlignment.Left, Children = { Docked(button, Dock.Right), words } };

    static TextBlock Label(string text) => new() { Text = text, FontSize = 12, Foreground = EditorBrushes.TextDim, Margin = new Thickness(Gaps.Group, 0, Gaps.Tight, 0), VerticalAlignment = VerticalAlignment.Center };

    // A box commits when the person leaves it or presses Enter. Both can fire, so a commit that changes nothing is a no-op.
    static TextBox Field(string text, double width, string title, string does, Action<string> commit)
    {
        var box = new TextBox { Text = text, Width = width, Classes = { EditorTheme.Field } };
        box.LostFocus += (_, _) => commit(box.Text ?? "");
        box.KeyDown += (_, e) =>
        {
            if (e.Key == Key.Enter)
            {
                commit(box.Text ?? "");
            }
        };
        return new HoverCard(title, does).On(box);
    }

    static Button RowButton(string word, string does, Action run)
    {
        var button = new Button { Content = word, Classes = { EditorTheme.TextButton, EditorTheme.Ghost } };
        button.Click += (_, _) => run();
        return new HoverCard(word, does).On(button);
    }

    void AddAction() => Write([.. _list, new InputAction(_newName.Text!, InputAction.DefaultDeadzone, [])], () => _newName.Text = "");

    // shortcut: an input counts as there already only when its text matches, so a key the engine wrote as a key code differs from the same key picked here; compare by key when that shows up.
    void AddInput()
    {
        var name = (string)_actionBox.SelectedItem!;
        var binding = _form.Binding()!;
        var action = _list.First(other => other.Name == name);
        if (action.Bindings.Contains(binding))
        {
            _status.Text = $"{binding.Words} is on {name} already.";
            return;
        }

        Write(Swap(action, action with { Bindings = [.. action.Bindings, binding] }));
    }

    void RemoveInput(string name, int at)
    {
        var action = _list.First(other => other.Name == name);
        Write(Swap(action, action with { Bindings = [.. action.Bindings.Where((_, other) => other != at)] }));
    }

    void Rename(string name, string next)
    {
        var action = _list.FirstOrDefault(other => other.Name == name);
        if (action is null || next == name)
        {
            return;
        }

        var why = WhyNot(next);
        if (why is null)
        {
            Write(Swap(action, action with { Name = next }));
            return;
        }

        _status.Text = why;
        ShowRows();
    }

    void Retune(string name, string text)
    {
        var action = _list.FirstOrDefault(other => other.Name == name);
        if (action is null)
        {
            return;
        }

        if (!double.TryParse(text, NumberStyles.Float, CultureInfo.InvariantCulture, out var deadzone) || deadzone is not (>= 0 and <= 1))
        {
            _status.Text = "The dead zone is a number from 0 to 1.";
            ShowRows();
        }
        else if (deadzone != action.Deadzone)
        {
            Write(Swap(action, action with { Deadzone = deadzone }));
        }
    }

    IReadOnlyList<InputAction> Swap(InputAction old, InputAction next) => [.. _list.Select(action => action.Name == old.Name ? next : action)];

    void Write(IReadOnlyList<InputAction> next, Action? then = null)
    {
        var before = _list;
        if (Store(next))
        {
            _undone.Push(before);
            _redone.Clear();
            then?.Invoke();
            JudgeName();
        }

        ShowRows();
    }

    // shortcut: an action put back by Undo after a removal or a rename goes after the last one in the file, not in its old place. Keep each action's place when that shows up.
    void Step(Stack<IReadOnlyList<InputAction>> from, Stack<IReadOnlyList<InputAction>> to)
    {
        var before = _list;
        if (from.Count > 0 && Store(from.Peek()))
        {
            from.Pop();
            to.Push(before);
            JudgeName();
        }

        ShowRows();
    }

    // A write that fails keeps the list shown, which is the one the file still holds. F5 is broken on purpose: the caller
    // must know at once whether the write took, so the answer comes with the write.
    bool Store(IReadOnlyList<InputAction> next)
    {
        try
        {
            _project!.SetInputActions(next);
            // The file now holds the text just written, which the next write must find in the actions it is given.
            _list = _project.InputActions();
            return true;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            _status.Text = $"The list did not change. {error.Message}";
            return false;
        }
    }

    void JudgeName()
    {
        var name = _newName.Text ?? "";
        var why = name.Length == 0 ? null : WhyNot(name);
        _status.Text = why ?? "";
        _addAction.IsEnabled = why is null && name.Length > 0;
    }

    void JudgeInput() => _addInput.IsEnabled = _actionBox.SelectedItem is not null && _form.Binding() is not null;

    string? WhyNot(string name) => name switch
    {
        _ when _project is null => Loading,
        "" => "An action needs a name.",
        _ when name.Any(letter => letter is '/' or ':' or '=' or '\\' or '"' || char.IsControl(letter)) => BadCharacter,
        _ when _list.Any(action => action.Name == name) => $"{name} is on the list already.",
        _ when IsBuiltIn(name) => $"{name} is a built-in action. Tick Show built-in actions and press Edit to change its keys.",
        _ => null,
    };
}
