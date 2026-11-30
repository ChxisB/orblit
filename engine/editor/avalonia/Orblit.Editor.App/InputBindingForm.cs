using Avalonia;
using Avalonia.Controls;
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

    static readonly string[] s_kinds = [KeyKind, MouseKind, JoypadKind, AxisKind];

    public InputBindingForm()
    {
        KindBox = new ComboBox { ItemsSource = s_kinds, SelectedIndex = 0, MinWidth = 130 };
        ValueBox = new ComboBox { PlaceholderText = "Pick one", MinWidth = 150, MaxDropDownHeight = 280 };
        Ticks = new Dictionary<Modifiers, CheckBox>
        {
            [Modifiers.Shift] = Tick("Shift"),
            [Modifiers.Ctrl] = Tick("Ctrl"),
            [Modifiers.Alt] = Tick("Alt"),
            [Modifiers.Meta] = Tick("Meta"),
        };
        new HoverCard("Kind", "What to listen for.").On(KindBox);
        new HoverCard("Input", "The key or button to listen for.").On(ValueBox);
        KindBox.SelectionChanged += (_, _) => ShowKind();
        ValueBox.SelectionChanged += (_, _) => Changed?.Invoke();
        ShowKind();
    }

    public ComboBox KindBox { get; }

    public ComboBox ValueBox { get; }

    public IReadOnlyDictionary<Modifiers, CheckBox> Ticks { get; }

    /// <summary>The controls in a row, in reading order.</summary>
    public IEnumerable<Control> Controls => [KindBox, ValueBox, .. Ticks.Values];

    /// <summary>Raised when the pick changes, so the button that adds it can follow.</summary>
    public event Action? Changed;

    /// <summary>What the line picks now, or null while no key or button is picked.</summary>
    public InputBinding? Binding()
    {
        var name = ValueBox.SelectedItem as string;
        var held = Ticks.Where(tick => tick.Value.IsChecked == true).Aggregate(Modifiers.None, (all, tick) => all | tick.Key);
        return name is null ? null : KindBox.SelectedItem switch
        {
            KeyKind => InputBinding.Key(EngineKeys.All.First(key => key.Name == name).Code, held),
            MouseKind => InputBinding.Mouse(EngineButtons.Mouse.First(button => button.Name == name).Index, held),
            JoypadKind => InputBinding.JoypadButton(EngineButtons.Joypad.First(button => button.Name == name).Index),
            _ => AxisBinding(name),
        };
    }

    static InputBinding AxisBinding(string name)
    {
        var push = EngineButtons.Axes.First(axis => axis.Name == name);
        return InputBinding.JoypadAxis(push.Axis, push.Sign);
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
    }
}
