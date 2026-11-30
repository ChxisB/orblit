using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App;

/// <summary>The line that picks a key, a mouse button, a joypad button or a joypad axis, and the keys held with it.</summary>
internal sealed class InputBindingForm
{
    const string KeyKind = "Key";
    const string MouseKind = "Mouse button";
    const string JoypadKind = "Joypad button";
    const string AxisKind = "Joypad axis";
    const string ListenWord = "Press a key";
    const string ListeningWord = "Press a key now";

    static readonly string[] s_kinds = [KeyKind, MouseKind, JoypadKind, AxisKind];

    static readonly (KeyModifiers Held, Modifiers Tick)[] s_held =
    [
        (KeyModifiers.Shift, Modifiers.Shift),
        (KeyModifiers.Control, Modifiers.Ctrl),
        (KeyModifiers.Alt, Modifiers.Alt),
        (KeyModifiers.Meta, Modifiers.Meta),
    ];

    static readonly string[] s_devices = ["All devices", .. Enumerable.Range(0, InputBinding.DeviceCount).Select(number => $"Device {number}")];

    bool _listening;
    // The key whose release the button must not read as a click, since its press was taken to pick the key.
    Key _heard;

    public InputBindingForm()
    {
        KindBox = new ComboBox { ItemsSource = s_kinds, SelectedIndex = 0, MinWidth = 130 };
        ValueBox = new ComboBox { PlaceholderText = "Pick one", MinWidth = 150, MaxDropDownHeight = 280 };
        ListenButton = new Button { Content = ListenWord, Margin = new Thickness(Gaps.Item, 0, 0, 0), Classes = { EditorTheme.TextButton } };
        DeviceBox = new ComboBox { ItemsSource = s_devices, SelectedIndex = 0, MinWidth = 120 };
        Ticks = new Dictionary<Modifiers, CheckBox>
        {
            [Modifiers.Shift] = Tick("Shift"),
            [Modifiers.Ctrl] = Tick("Ctrl"),
            [Modifiers.Alt] = Tick("Alt"),
            [Modifiers.Meta] = Tick("Meta"),
        };
        new HoverCard("Kind", "What to listen for.").On(KindBox);
        new HoverCard("Input", "The key or button to listen for.").On(ValueBox);
        new HoverCard("Press a key", "Then press the key on your keyboard to pick it, with Shift, Ctrl, Alt or Meta if you hold one. Pick a mouse or joypad button from the lists.").On(ListenButton);
        new HoverCard("Device", "Listen to every joypad, or to one of them by its number. A second joypad is device 1.").On(DeviceBox);
        ListenButton.Click += (_, _) => Listen(true);
        ListenButton.LostFocus += (_, _) =>
        {
            Listen(false);
            _heard = Key.None;
        };
        // The tunnel comes first, so a key the button would act on, such as Space, is taken before it can click.
        ListenButton.AddHandler(InputElement.KeyDownEvent, (_, e) => Heard(e), RoutingStrategies.Tunnel);
        ListenButton.AddHandler(InputElement.KeyUpEvent, (_, e) => Released(e), RoutingStrategies.Tunnel);
        KindBox.SelectionChanged += (_, _) => ShowKind();
        ValueBox.SelectionChanged += (_, _) => Changed?.Invoke();
        DeviceBox.SelectionChanged += (_, _) => Changed?.Invoke();
        ShowKind();
    }

    public ComboBox KindBox { get; }

    public ComboBox ValueBox { get; }

    public Button ListenButton { get; }

    public ComboBox DeviceBox { get; }

    public IReadOnlyDictionary<Modifiers, CheckBox> Ticks { get; }

    /// <summary>The controls in a row, in reading order.</summary>
    public IEnumerable<Control> Controls => [KindBox, ValueBox, ListenButton, DeviceBox, .. Ticks.Values];

    /// <summary>Raised when the pick changes, so the button that adds it can follow.</summary>
    public event Action? Changed;

    /// <summary>What the line picks now, or null while no key or button is picked.</summary>
    public InputBinding? Binding()
    {
        var name = ValueBox.SelectedItem as string;
        var held = Ticks.Where(tick => tick.Value.IsChecked == true).Aggregate(Modifiers.None, (all, tick) => all | tick.Key);
        var device = DeviceBox.SelectedIndex - 1;
        return name is null ? null : KindBox.SelectedItem switch
        {
            KeyKind => InputBinding.Key(EngineKeys.All.First(key => key.Name == name).Code, held, device),
            MouseKind => InputBinding.Mouse(EngineButtons.Mouse.First(button => button.Name == name).Index, held, device),
            JoypadKind => InputBinding.JoypadButton(EngineButtons.Joypad.First(button => button.Name == name).Index, device),
            _ => AxisBinding(name, device),
        };
    }

    static InputBinding AxisBinding(string name, int device)
    {
        var push = EngineButtons.Axes.First(axis => axis.Name == name);
        return InputBinding.JoypadAxis(push.Axis, push.Sign, device);
    }

    void Listen(bool on)
    {
        _listening = on;
        ListenButton.Content = on ? ListeningWord : ListenWord;
    }

    // A key the list lacks is not picked, and the button goes on listening.
    void Heard(KeyEventArgs e)
    {
        if (!_listening)
        {
            return;
        }

        e.Handled = true;
        _heard = e.Key;
        if (EngineKeys.NameOf(e.PhysicalKey) is not { } name)
        {
            return;
        }

        KindBox.SelectedItem = KeyKind;
        ValueBox.SelectedItem = name;
        var alone = name is "Shift" or "Ctrl" or "Alt" or "Meta";
        foreach (var (held, tick) in s_held)
        {
            Ticks[tick].IsChecked = !alone && e.KeyModifiers.HasFlag(held);
        }

        Listen(false);
    }

    void Released(KeyEventArgs e)
    {
        if (e.Key == _heard)
        {
            e.Handled = true;
            _heard = Key.None;
        }
    }

    static CheckBox Tick(string word)
    {
        var tick = new CheckBox { Content = word, Margin = new Thickness(Gaps.Item, 0, 0, 0) };
        return new HoverCard(word, $"Needs {word} held down with it.").On(tick);
    }

    // A list of cases, so it is data.
    void ShowKind()
    {
        ValueBox.ItemsSource = KindBox.SelectedItem switch
        {
            KeyKind => EngineKeys.All.Select(key => key.Name).ToList(),
            MouseKind => EngineButtons.Mouse.Select(button => button.Name).ToList(),
            JoypadKind => EngineButtons.Joypad.Select(button => button.Name).ToList(),
            _ => EngineButtons.Axes.Select(axis => axis.Name).ToList(),
        };
        var held = KindBox.SelectedItem is KeyKind or MouseKind;
        foreach (var tick in Ticks.Values)
        {
            tick.IsVisible = held;
            tick.IsChecked = false;
        }

        // A key or a mouse event carries the device of the keyboard or the mouse, which a number here would never match.
        DeviceBox.IsVisible = !held;
        DeviceBox.SelectedIndex = 0;
    }
}
