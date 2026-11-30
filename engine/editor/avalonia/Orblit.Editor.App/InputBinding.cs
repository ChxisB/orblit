using System.Globalization;
using System.Text.RegularExpressions;

namespace Orblit.Editor.App;

[Flags]
internal enum Modifiers
{
    None = 0,
    Shift = 1,
    Ctrl = 2,
    Alt = 4,
    Meta = 8,
}

/// <summary>
/// One key or button an action answers to. It holds the engine's own text for the event, so a kind this screen
/// cannot show is still kept and written back as it was.
/// </summary>
internal sealed partial record InputBinding(string Text)
{
    /// <summary>The device number that matches every device.</summary>
    public const int AllDevices = -1;

    const string Prefix = "Object(";

    // The order a person reads them in.
    static readonly Modifiers[] s_inOrder = [Modifiers.Ctrl, Modifiers.Alt, Modifiers.Shift, Modifiers.Meta];

    public static InputBinding Key(long physicalKeycode, Modifiers modifiers, int device = AllDevices) =>
        Make("InputEventKey", device, [.. Pressed(modifiers), ("physical_keycode", Whole(physicalKeycode))]);

    public static InputBinding Mouse(long button, Modifiers modifiers, int device = AllDevices) =>
        Make("InputEventMouseButton", device, [.. Pressed(modifiers), ("button_index", Whole(button))]);

    public static InputBinding JoypadButton(long button, int device = AllDevices) =>
        Make("InputEventJoypadButton", device, [("button_index", Whole(button))]);

    public static InputBinding JoypadAxis(int axis, int sign, int device = AllDevices) =>
        Make("InputEventJoypadMotion", device, [("axis", Whole(axis)), ("axis_value", sign.ToString("0.0", CultureInfo.InvariantCulture))]);

    /// <summary>What a person reads, such as Shift+W (physical) or A (joypad).</summary>
    public string Words
    {
        get
        {
            var properties = Properties();
            var words = Type switch
            {
                "InputEventKey" => KeyWords(properties),
                "InputEventMouseButton" => $"{ModifierWords(properties)}{EngineButtons.MouseName(Number(properties, "button_index"))} (mouse)",
                "InputEventJoypadButton" => $"{EngineButtons.JoypadName(Number(properties, "button_index"))} (joypad)",
                "InputEventJoypadMotion" => $"{EngineButtons.AxisName(Number(properties, "axis"), Math.Sign(Fraction(properties, "axis_value")))} (joypad)",
                _ => Type,
            };
            return properties.ContainsKey("device") && Number(properties, "device") is >= 0 and < DeviceCount ? $"{words}, device {Number(properties, "device")}" : words;
        }
    }

    /// <summary>The devices a person can pick by number. A file can name a higher one, which is kept and not shown.</summary>
    public const int DeviceCount = 8;

    string Type => Text[Prefix.Length..Text.IndexOfAny([',', ')'], Prefix.Length)].Trim();

    static string Whole(long number) => number.ToString(CultureInfo.InvariantCulture);

    static InputBinding Make(string type, int device, IEnumerable<(string Name, string Value)> properties) =>
        new($"{Prefix}{type},\"device\":{Whole(device)},{string.Join(',', properties.Select(property => $"\"{property.Name}\":{property.Value}"))},\"script\":null)");

    static string PressedName(Modifiers modifier) => $"{modifier.ToString().ToLowerInvariant()}_pressed";

    static IEnumerable<(string, string)> Pressed(Modifiers modifiers) =>
        s_inOrder.Where(modifier => modifiers.HasFlag(modifier)).Select(modifier => (PressedName(modifier), "true"));

    static string ModifierWords(Dictionary<string, string> properties) =>
        (properties.GetValueOrDefault("command_or_control_autoremap") == "true" ? "Ctrl or Cmd+" : "")
        + string.Concat(s_inOrder.Where(modifier => properties.GetValueOrDefault(PressedName(modifier)) == "true").Select(modifier => $"{modifier}+"));

    static string KeyWords(Dictionary<string, string> properties)
    {
        var physical = Number(properties, "physical_keycode");
        var code = Number(properties, "keycode");
        var name = EngineKeys.NameOf(physical != 0 ? physical : code != 0 ? code : Number(properties, "key_label"));
        return $"{ModifierWords(properties)}{name}{(physical != 0 && code == 0 ? " (physical)" : "")}";
    }

    static long Number(Dictionary<string, string> properties, string name) =>
        long.TryParse(properties.GetValueOrDefault(name), CultureInfo.InvariantCulture, out var number) ? number : 0;

    static decimal Fraction(Dictionary<string, string> properties, string name) =>
        decimal.TryParse(properties.GetValueOrDefault(name), CultureInfo.InvariantCulture, out var number) ? number : 0;

    Dictionary<string, string> Properties()
    {
        var found = new Dictionary<string, string>();
        foreach (Match match in Property().Matches(Text))
        {
            found[match.Groups[1].Value] = match.Groups[2].Value;
        }

        return found;
    }

    // "name": value, where the value is a number, a word or a string. A vector or a nested object does not match.
    [GeneratedRegex("\"(\\w+)\"\\s*:\\s*(-?\\d+(?:\\.\\d+)?|true|false|null|\"[^\"]*\")")]
    private static partial Regex Property();
}
