using Avalonia.Input;

namespace Orblit.Editor.App;

/// <summary>A key the engine knows, by the name a person reads and the code a project file holds.</summary>
internal sealed record EngineKey(string Name, long Code);

/// <summary>The keys an action can name. A letter or digit holds its ASCII code. The rest count up from a high bit.</summary>
internal static class EngineKeys
{
    const long Special = 1L << 22;

    public static readonly IReadOnlyList<EngineKey> All =
    [
        .. Enumerable.Range('A', 26).Select(code => new EngineKey(((char)code).ToString(), code)),
        .. Enumerable.Range('0', 10).Select(code => new EngineKey(((char)code).ToString(), code)),
        .. Enumerable.Range(1, 12).Select(number => new EngineKey($"F{number}", Special | (0x1B + number))),
        new("Space", ' '),
        new("Enter", Special | 0x05),
        new("Escape", Special | 0x01),
        new("Tab", Special | 0x02),
        new("Backspace", Special | 0x04),
        new("Insert", Special | 0x07),
        new("Delete", Special | 0x08),
        new("Home", Special | 0x0D),
        new("End", Special | 0x0E),
        new("Page up", Special | 0x13),
        new("Page down", Special | 0x14),
        new("Left", Special | 0x0F),
        new("Up", Special | 0x10),
        new("Right", Special | 0x11),
        new("Down", Special | 0x12),
        new("Shift", Special | 0x15),
        new("Ctrl", Special | 0x16),
        new("Alt", Special | 0x18),
        new("Meta", Special | 0x17),
        new("Caps lock", Special | 0x19),
        new("Pause", Special | 0x09),
        new("Menu", Special | 0x42),
        new("Apostrophe", '\''),
        new("Comma", ','),
        new("Minus", '-'),
        new("Period", '.'),
        new("Slash", '/'),
        new("Semicolon", ';'),
        new("Equals", '='),
        new("Left bracket", '['),
        new("Backslash", '\\'),
        new("Right bracket", ']'),
        new("Backtick", '`'),
        .. Enumerable.Range(0, 10).Select(number => new EngineKey($"Keypad {number}", Special | (0x86 + number))),
        new("Keypad enter", Special | 0x06),
        new("Keypad plus", Special | 0x85),
        new("Keypad minus", Special | 0x83),
        new("Keypad times", Special | 0x81),
        new("Keypad divide", Special | 0x82),
        new("Keypad period", Special | 0x84),
    ];

    // The keys whose name in the list differs from the name Avalonia gives the place on the keyboard.
    static readonly Dictionary<PhysicalKey, string> s_spelled = new()
    {
        [PhysicalKey.PageUp] = "Page up",
        [PhysicalKey.PageDown] = "Page down",
        [PhysicalKey.ArrowLeft] = "Left",
        [PhysicalKey.ArrowUp] = "Up",
        [PhysicalKey.ArrowRight] = "Right",
        [PhysicalKey.ArrowDown] = "Down",
        [PhysicalKey.ShiftLeft] = "Shift",
        [PhysicalKey.ShiftRight] = "Shift",
        [PhysicalKey.ControlLeft] = "Ctrl",
        [PhysicalKey.ControlRight] = "Ctrl",
        [PhysicalKey.AltLeft] = "Alt",
        [PhysicalKey.AltRight] = "Alt",
        [PhysicalKey.MetaLeft] = "Meta",
        [PhysicalKey.MetaRight] = "Meta",
        [PhysicalKey.CapsLock] = "Caps lock",
        [PhysicalKey.ContextMenu] = "Menu",
        [PhysicalKey.Quote] = "Apostrophe",
        [PhysicalKey.Equal] = "Equals",
        [PhysicalKey.BracketLeft] = "Left bracket",
        [PhysicalKey.BracketRight] = "Right bracket",
        [PhysicalKey.Backquote] = "Backtick",
        [PhysicalKey.NumPadEnter] = "Keypad enter",
        [PhysicalKey.NumPadAdd] = "Keypad plus",
        [PhysicalKey.NumPadSubtract] = "Keypad minus",
        [PhysicalKey.NumPadMultiply] = "Keypad times",
        [PhysicalKey.NumPadDivide] = "Keypad divide",
        [PhysicalKey.NumPadDecimal] = "Keypad period",
    };

    /// <summary>
    /// The name in the list of the key at this place on the keyboard, or null for a key the list lacks. A place and
    /// not a letter, because the engine's physical key code is a place too.
    /// </summary>
    public static string? NameOf(PhysicalKey place) => s_spelled.TryGetValue(place, out var spelled) ? spelled : place.ToString() switch
    {
        ['D', 'i', 'g', 'i', 't', var digit] => digit.ToString(),
        ['N', 'u', 'm', 'P', 'a', 'd', var digit] when char.IsDigit(digit) => $"Keypad {digit}",
        var name when All.Any(key => key.Name == name) => name,
        _ => null,
    };

    /// <summary>The code of the key at this place on the keyboard, or null for a key the list lacks.</summary>
    public static long? CodeOf(PhysicalKey place) => NameOf(place) is { } name ? All.First(key => key.Name == name).Code : null;

    /// <summary>The name of a key code, or the code itself for one the list lacks.</summary>
    public static string NameOf(long code) => All.FirstOrDefault(key => key.Code == code)?.Name ?? $"Key {code}";
}
