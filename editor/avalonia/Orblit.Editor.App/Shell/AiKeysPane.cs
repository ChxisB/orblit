using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Layout;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>
/// The AI section of Project settings. The project holds the service and the model. Each service's API key is
/// typed here and kept on this computer only, so it never reaches the project file. A key shows as dots until
/// Show is ticked, and it is saved when the box loses focus or Enter is pressed.
/// </summary>
internal sealed class AiKeysPane
{
    const double NameWidth = 70;

    readonly AiSettings _keys;
    readonly AiChoice _choice;
    readonly Segments _provider = new([.. AiProvider.All.Select(provider => provider.Name)]);
    readonly TextBox _model = new() { Classes = { EditorTheme.Field } };
    readonly TextBlock _note = Parts.Hint("");
    readonly TextBlock _fault = Parts.FaultLine();
    readonly Dictionary<string, TextBox> _boxes = [];

    public AiKeysPane(AiSettings keys, AiChoice choice)
    {
        (_keys, _choice) = (keys, choice);
        _provider.SelectedIndex = AiProvider.All.ToList().IndexOf(choice.Provider());
        _model.Text = choice.Model(Picked());
        // The handlers attach after the first values are set, so a new pane writes nothing.
        _provider.Changed += PickProvider;
        _model.LostFocus += (_, _) => SaveModel();
        _model.KeyDown += (_, e) => Enter(e, SaveModel);
        View = new StackPanel
        {
            Spacing = Gaps.Group,
            Margin = new Thickness(Gaps.Group, 0, 0, 0),
            Children =
            {
                Parts.Labeled("Service for the chat in this project", _provider),
                Parts.Labeled("Model", _model),
                Parts.Labeled("API keys, kept on this computer only", [.. AiProvider.All.Select(KeyRow)]),
                _note,
                _fault,
                Parts.Hint("A key is never written to the project. A variable such as ANTHROPIC_API_KEY fills an empty box and is never saved."),
            },
        };
    }

    internal Control View { get; }

    internal Segments Provider => _provider;

    internal TextBox Model => _model;

    internal TextBox KeyBox(AiProvider provider) => _boxes[provider.Id];

    internal string Note => _note.Text ?? "";

    internal string? Fault => _fault.IsVisible ? _fault.Text : null;

    AiProvider Picked() => AiProvider.All[_provider.SelectedIndex];

    void PickProvider() => Attempt(() =>
    {
        _choice.SetProvider(Picked());
        _model.Text = _choice.Model(Picked());
    }, "Service saved.");

    void SaveModel()
    {
        if ((_model.Text ?? "").Trim() != _choice.Model(Picked()))
        {
            Attempt(() => _choice.SetModel(Picked(), _model.Text ?? ""), "Model saved.");
        }

        _model.Text = _choice.Model(Picked());
    }

    Control KeyRow(AiProvider provider)
    {
        var box = new TextBox { PasswordChar = '•', Text = _keys.StoredKey(provider), Classes = { EditorTheme.Field }, VerticalAlignment = VerticalAlignment.Center };
        _boxes[provider.Id] = box;
        Describe(provider, box);
        box.LostFocus += (_, _) => SaveKey(provider, box);
        box.KeyDown += (_, e) => Enter(e, () => SaveKey(provider, box));
        var show = new CheckBox { Content = "Show" };
        show.IsCheckedChanged += (_, _) => box.RevealPassword = show.IsChecked == true;
        var clear = new Button { Content = "Clear", Classes = { EditorTheme.TextButton, EditorTheme.Ghost } };
        clear.Click += (_, _) =>
        {
            box.Text = "";
            SaveKey(provider, box);
        };
        var name = new TextBlock { Text = provider.Name, Width = NameWidth, FontSize = 12, VerticalAlignment = VerticalAlignment.Center };
        var tools = new StackPanel { Orientation = Orientation.Horizontal, Spacing = Gaps.Item, Margin = new Thickness(Gaps.Item, 0, 0, 0), Children = { show, clear } };
        DockPanel.SetDock(name, Dock.Left);
        DockPanel.SetDock(tools, Dock.Right);
        return new DockPanel { Children = { name, tools, box } };
    }

    void SaveKey(AiProvider provider, TextBox box)
    {
        if (AiSettings.Clean(box.Text ?? "") != _keys.StoredKey(provider))
        {
            Attempt(() => _keys.SetKey(provider, box.Text ?? ""), $"{provider.Name} key saved on this computer.");
        }

        box.Text = _keys.StoredKey(provider);
        Describe(provider, box);
    }

    // An empty box says where its key comes from, so a person knows whether the chat can start.
    void Describe(AiProvider provider, TextBox box) =>
        box.PlaceholderText = _keys.UsesVariable(provider) ? $"Using {provider.KeyVariable}" : "Paste a key";

    // A fault names the file and never the text that was typed.
    void Attempt(Action change, string saved)
    {
        try
        {
            change();
            _fault.IsVisible = false;
            _note.Text = saved;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            _fault.Text = error.Message;
            _fault.IsVisible = true;
            _note.Text = "";
        }
    }

    static void Enter(KeyEventArgs e, Action save)
    {
        if (e.Key == Key.Enter)
        {
            save();
            e.Handled = true;
        }
    }
}
