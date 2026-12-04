namespace Orblit.Editor.Bridge;

/// <summary>
/// One of the project's settings: its engine name, its Variant type number and its value. A kind the editor
/// cannot hold has no value. The hint and its string are the engine's edit hints, as for a property.
/// </summary>
public sealed record ProjectSetting(string Name, int Type, object? Value)
{
    public int Hint { get; init; }

    public string HintString { get; init; } = "";

    /// <summary>The value an unset setting holds, or null when the engine names none.</summary>
    public object? Default { get; init; }

    /// <summary>Whether the engine shows the setting without being asked for all of them.</summary>
    public bool Basic { get; init; }

    public bool NeedsRestart { get; init; }
}
