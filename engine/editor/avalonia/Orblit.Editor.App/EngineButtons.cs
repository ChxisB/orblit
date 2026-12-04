namespace Orblit.Editor.App;

/// <summary>A mouse button or a joypad button the engine counts by number.</summary>
internal sealed record EngineButton(string Name, long Index);

/// <summary>One way to push a joypad axis, which is the axis and the sign of its value.</summary>
internal sealed record EngineAxis(string Name, int Axis, int Sign);

/// <summary>The mouse buttons, joypad buttons and joypad axes an action can name, numbered as the engine numbers them.</summary>
internal static class EngineButtons
{
    public static readonly IReadOnlyList<EngineButton> Mouse =
    [
        new("Left button", 1),
        new("Right button", 2),
        new("Middle button", 3),
        new("Wheel up", 4),
        new("Wheel down", 5),
        new("Wheel left", 6),
        new("Wheel right", 7),
        new("Extra button 1", 8),
        new("Extra button 2", 9),
    ];

    public static readonly IReadOnlyList<EngineButton> Joypad =
    [
        new("A", 0),
        new("B", 1),
        new("X", 2),
        new("Y", 3),
        new("Back", 4),
        new("Guide", 5),
        new("Start", 6),
        new("Left stick press", 7),
        new("Right stick press", 8),
        new("Left shoulder", 9),
        new("Right shoulder", 10),
        new("D-pad up", 11),
        new("D-pad down", 12),
        new("D-pad left", 13),
        new("D-pad right", 14),
        new("Touchpad", 20),
    ];

    public static readonly IReadOnlyList<EngineAxis> Axes =
    [
        new("Left stick left", 0, -1),
        new("Left stick right", 0, 1),
        new("Left stick up", 1, -1),
        new("Left stick down", 1, 1),
        new("Right stick left", 2, -1),
        new("Right stick right", 2, 1),
        new("Right stick up", 3, -1),
        new("Right stick down", 3, 1),
        new("Left trigger", 4, 1),
        new("Right trigger", 5, 1),
    ];

    public static string MouseName(long index) => Mouse.FirstOrDefault(button => button.Index == index)?.Name ?? $"Button {index}";

    public static string JoypadName(long index) => Joypad.FirstOrDefault(button => button.Index == index)?.Name ?? $"Button {index}";

    public static string AxisName(long axis, long sign) => Axes.FirstOrDefault(push => push.Axis == axis && push.Sign == sign)?.Name ?? $"Axis {axis}";
}
