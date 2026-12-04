namespace Orblit.Editor.App;

/// <summary>A name a script asks for, such as jump, and the keys and buttons that answer to it.</summary>
internal sealed record InputAction(string Name, double Deadzone, IReadOnlyList<InputBinding> Bindings)
{
    /// <summary>What the engine gives a new action, and what the C++ editor does.</summary>
    public const double DefaultDeadzone = 0.2;

    /// <summary>The lines the file held for it. An action that still matches them is written back as it was.</summary>
    public string Written { get; init; } = "";
}
