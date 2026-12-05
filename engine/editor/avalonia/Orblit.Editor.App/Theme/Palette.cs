using Avalonia.Media;

namespace Orblit.Editor.App.Theme;

/// <summary>
/// One colour set of the editor. It holds the tokens the design board lists for a palette. The tones the board
/// does not list, such as the fill of a ruler, are mixed from these in <see cref="EditorColors"/>. The status,
/// axis and script colors are the same in every palette, so they are not here.
/// </summary>
internal sealed class Palette
{
    /// <summary>The palette every new editor opens in.</summary>
    internal static readonly Palette Ember = new()
    {
        Name = "Ember",
        Window = Color.Parse("#0C0908"),
        Field = Color.Parse("#100C0A"),
        Panel = Color.Parse("#17120F"),
        Popover = Color.Parse("#1C1612"),
        Raised = Color.Parse("#221B16"),
        Lifted = Color.Parse("#2F251F"),
        Line = Color.Parse("#261E19"),
        LineStrong = Color.Parse("#32271F"),
        ControlEdge = Color.Parse("#807266"),
        ControlEdgeLit = Color.Parse("#44352A"),
        LiftedLit = Color.Parse("#3A2E26"),
        Text = Color.Parse("#F3EEEA"),
        TextSoft = Color.Parse("#C4B8AE"),
        TextDim = Color.Parse("#A89A90"),
        Accent = Color.Parse("#FF7A00"),
        AccentLit = Color.Parse("#FF8D26"),
        AccentPressed = Color.Parse("#E56D00"),
        AccentText = Color.Parse("#FF9A3D"),
        AccentTintEdge = Color.Parse("#6B3A10"),
        AccentTintFill = Color.Parse("#2B1A0C"),
        OnAccent = Color.Parse("#1A0A00"),
        SceneIcon = Color.Parse("#F0A365"),
        Veil = Color.FromArgb(0xA8, 8, 6, 5),
    };

    internal static readonly Palette Graphite = new()
    {
        Name = "Graphite",
        Window = Color.Parse("#090A0A"),
        Field = Color.Parse("#0C0C0D"),
        Panel = Color.Parse("#131314"),
        Popover = Color.Parse("#171718"),
        Raised = Color.Parse("#1C1D1E"),
        Lifted = Color.Parse("#272729"),
        Line = Color.Parse("#1F2021"),
        LineStrong = Color.Parse("#282A2B"),
        ControlEdge = Color.Parse("#737477"),
        ControlEdgeLit = Color.Parse("#37383A"),
        LiftedLit = Color.Parse("#2F3132"),
        Text = Color.Parse("#EEEFF0"),
        TextSoft = Color.Parse("#B9BABC"),
        TextDim = Color.Parse("#9B9D9F"),
        Accent = Color.Parse("#E4E7EC"),
        AccentLit = Color.Parse("#F6F8FA"),
        AccentPressed = Color.Parse("#C5CAD2"),
        AccentText = Color.Parse("#F1F3F6"),
        AccentTintEdge = Color.Parse("#5A616C"),
        AccentTintFill = Color.Parse("#242830"),
        OnAccent = Color.Parse("#0B0D11"),
        SceneIcon = Color.Parse("#B2B4B8"),
        Veil = Color.FromArgb(0xA8, 6, 7, 7),
    };

    internal static readonly Palette Orchid = new()
    {
        Name = "Orchid",
        Window = Color.Parse("#0B090C"),
        Field = Color.Parse("#0F0B12"),
        Panel = Color.Parse("#16111A"),
        Popover = Color.Parse("#1B151F"),
        Raised = Color.Parse("#211A26"),
        Lifted = Color.Parse("#2D2334"),
        Line = Color.Parse("#241D2A"),
        LineStrong = Color.Parse("#302438"),
        ControlEdge = Color.Parse("#7E6F89"),
        ControlEdgeLit = Color.Parse("#42324C"),
        LiftedLit = Color.Parse("#382B40"),
        Text = Color.Parse("#F2EDF4"),
        TextSoft = Color.Parse("#C1B7C8"),
        TextDim = Color.Parse("#A598AD"),
        Accent = Color.Parse("#BE86FF"),
        AccentLit = Color.Parse("#C694FF"),
        AccentPressed = Color.Parse("#B16DFF"),
        AccentText = Color.Parse("#CC9EFF"),
        AccentTintEdge = Color.Parse("#5E279C"),
        AccentTintFill = Color.Parse("#291242"),
        OnAccent = Color.Parse("#140822"),
        SceneIcon = Color.Parse("#CAA3F6"),
        Veil = Color.FromArgb(0xA8, 7, 6, 8),
    };

    internal static readonly Palette Tide = new()
    {
        Name = "Tide",
        Window = Color.Parse("#080A0C"),
        Field = Color.Parse("#0B0D11"),
        Panel = Color.Parse("#101318"),
        Popover = Color.Parse("#13171D"),
        Raised = Color.Parse("#171C23"),
        Lifted = Color.Parse("#202830"),
        Line = Color.Parse("#1A2128"),
        LineStrong = Color.Parse("#212A35"),
        ControlEdge = Color.Parse("#697684"),
        ControlEdgeLit = Color.Parse("#2C3948"),
        LiftedLit = Color.Parse("#28313D"),
        Text = Color.Parse("#ECEFF4"),
        TextSoft = Color.Parse("#B1BBC7"),
        TextDim = Color.Parse("#939DAA"),
        Accent = Color.Parse("#1BA7FF"),
        AccentLit = Color.Parse("#3AB3FF"),
        AccentPressed = Color.Parse("#0095F1"),
        AccentText = Color.Parse("#4FBCFF"),
        AccentTintEdge = Color.Parse("#1A4A69"),
        AccentTintFill = Color.Parse("#0C202C"),
        OnAccent = Color.Parse("#051016"),
        SceneIcon = Color.Parse("#69BCF0"),
        Veil = Color.FromArgb(0xA8, 5, 6, 8),
    };

    /// <summary>The four palettes in the order the picker lists them.</summary>
    internal static readonly Palette[] All = [Ember, Graphite, Orchid, Tide];

    /// <summary>The palette in use. The brushes and the theme follow it.</summary>
    internal static Palette Current { get; private set; } = Ember;

    /// <summary>The palette with this name, or Ember when the name is blank or unknown, as a file may hold one.</summary>
    internal static Palette Named(string? name) => All.FirstOrDefault(each => each.Name == name) ?? Ember;

    /// <summary>Raised after the palette changes and the brushes hold its colors.</summary>
    internal static event Action? Changed;

    /// <summary>Makes a palette the one in use. The brushes take its colors first, then the listeners redraw.</summary>
    internal static void Use(Palette palette)
    {
        if (palette == Current)
        {
            return;
        }

        Current = palette;
        EditorBrushes.Refresh();
        Changed?.Invoke();
    }

    public required string Name { get; init; }

    public required Color Window { get; init; }

    public required Color Field { get; init; }

    public required Color Panel { get; init; }

    public required Color Popover { get; init; }

    public required Color Raised { get; init; }

    public required Color Lifted { get; init; }

    public required Color Line { get; init; }

    public required Color LineStrong { get; init; }

    /// <summary>The edge of a field or a button the pointer is not over, and the base of the unit and off tones.</summary>
    public required Color ControlEdge { get; init; }

    public required Color ControlEdgeLit { get; init; }

    public required Color LiftedLit { get; init; }

    public required Color Text { get; init; }

    public required Color TextSoft { get; init; }

    public required Color TextDim { get; init; }

    public required Color Accent { get; init; }

    public required Color AccentLit { get; init; }

    public required Color AccentPressed { get; init; }

    public required Color AccentText { get; init; }

    public required Color AccentTintEdge { get; init; }

    public required Color AccentTintFill { get; init; }

    public required Color OnAccent { get; init; }

    public required Color SceneIcon { get; init; }

    public required Color Veil { get; init; }
}
