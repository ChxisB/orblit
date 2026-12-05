using Avalonia.Media;

namespace Orblit.Editor.App.Theme;

/// <summary>
/// The editor's colors. Every brush and style in the shell is made from these. The tones that depend on the palette
/// read the one in use each time, so a palette change moves them all. The status, axis, script and syntax colors are
/// the same in every palette.
/// </summary>
internal static class EditorColors
{
    /// <summary>The colour a fraction of the way from one to another, in each channel.</summary>
    internal static Color Mix(Color from, Color to, double amount) => Color.FromArgb(
        255,
        (byte)Math.Round(from.R + ((to.R - from.R) * amount)),
        (byte)Math.Round(from.G + ((to.G - from.G) * amount)),
        (byte)Math.Round(from.B + ((to.B - from.B) * amount)));

    internal static Color WithAlpha(this Color color, byte alpha) => Color.FromArgb(alpha, color.R, color.G, color.B);

    // Surfaces, darkest first. The ground shows in the gaps between the islands.
    public static Color Window => Palette.Current.Window;
    public static Color Field => Palette.Current.Field;
    public static Color ClassBar => Mix(Field, Panel, 0.5);
    public static Color Panel => Palette.Current.Panel;

    // The island fill at 90 percent, for the pills that float over the viewport.
    public static Color Floating => Panel.WithAlpha(0xE6);

    public static Color Popover => Palette.Current.Popover;
    public static Color Raised => Palette.Current.Raised;
    public static Color Lifted => Palette.Current.Lifted;

    // An island's edge and the fill under a pointer are one tone, so a hover reads as the edge coming forward.
    public static Color Line => Palette.Current.Line;
    public static Color Hover => Line;
    public static Color LineStrong => Palette.Current.LineStrong;

    // The edge of a field or a button at rest, and the same edge when the pointer is over it. A lit secondary fill
    // is the step over Lifted.
    public static Color ControlEdge => Palette.Current.ControlEdge;
    public static Color ControlEdgeLit => Palette.Current.ControlEdgeLit;
    public static Color LiftedLit => Palette.Current.LiftedLit;

    public static Color Text => Palette.Current.Text;
    public static Color TextSoft => Palette.Current.TextSoft;
    public static Color TextDim => Palette.Current.TextDim;

    public static Color Unit => Palette.Current.ControlEdge;
    public static Color Disabled => Mix(Palette.Current.ControlEdge, Window, 0.35);

    // The one accent. Its soft step fills a lit tool and a chosen row, so accent text on it stays readable.
    public static Color Accent => Palette.Current.Accent;
    public static Color AccentSoft => Accent.WithAlpha(0x29);

    // The 3 pixel ring round a field with the keys, a step stronger than the soft accent.
    public static Color AccentRing => Accent.WithAlpha(0x38);

    // A primary button under the pointer and while pressed.
    public static Color AccentLit => Palette.Current.AccentLit;
    public static Color AccentPressed => Palette.Current.AccentPressed;

    // A chip in the accent: the text, the edge and the fill.
    public static Color AccentText => Palette.Current.AccentText;
    public static Color AccentTintEdge => Palette.Current.AccentTintEdge;
    public static Color AccentTintFill => Palette.Current.AccentTintFill;

    public static readonly Color AxisX = Color.Parse("#FF6B78");
    public static readonly Color AxisY = Color.Parse("#8BD450");
    public static readonly Color AxisZ = Color.Parse("#5AA2FF");

    public static readonly Color Warn = Color.Parse("#FFC81E");

    // A job that went through and one that did not. A danger button takes the fault in a lighter text and a faint edge.
    public static readonly Color Done = Color.Parse("#4CC38A");
    public static readonly Color DoneSoft = Color.Parse("#1F4CC38A");
    public static readonly Color Fault = Color.Parse("#FF4D6D");
    public static readonly Color FaultText = Color.Parse("#FF8FA3");
    public static readonly Color FaultEdge = Color.Parse("#55FF4D6D");

    // The ring round a field with a fault, as the soft accent rings a focused one.
    public static readonly Color FaultSoft = Color.Parse("#22FF4D6D");

    // The colour of a 3D class and a 2D class where a dialog marks which kind a root or a base is.
    public static readonly Color Spatial = Color.Parse("#F27D8A");
    public static readonly Color Planar = Color.Parse("#6FA8FF");

    // A scene file where a list mixes it with other rows, such as the command palette.
    public static Color SceneIcon => Palette.Current.SceneIcon;

    // A C# script and a graph script where a list mixes them with scenes, such as the Files dock.
    public static readonly Color ScriptIcon = Color.Parse("#8DB8FF");
    public static readonly Color GraphIcon = Color.Parse("#7FD4C1");

    // Text on an accent fill. White on the orange reads too thin.
    public static Color OnAccent => Palette.Current.OnAccent;

    // A key cap on an accent button. A gray cap would dull the orange, so this darkens what is under it.
    public static readonly Color Shade = Color.Parse("#1F000000");

    // The shade over the editor behind a dialog. The design draws none, so this one is ours.
    public static Color Veil => Palette.Current.Veil;

    // The tree icons keep the colour they are drawn in, and a folder is that colour times the accent.
    public static Color TreeIcon => Mix(TextSoft, Text, 0.4);
    public static Color FolderIcon => Palette.Current.AccentPressed;

    // The lines that join a tree row to its parent. The lit ones follow the path to the selected row.
    public static Color Guide => Line;
    public static Color GuideStub => LineStrong;
    public static Color GuideLit => Mix(LineStrong, Palette.Current.ControlEdge, 0.3);

    // The rulers of the 2D view. A major tick is as strong as off text, and the labels take the unit colour.
    public static Color Ruler => Mix(Field, Panel, 0.3);
    public static Color RulerEdge => Mix(Line, LineStrong, 0.5);
    public static Color RulerTick => GuideLit;
    public static Color RulerMajor => Disabled;

    // The grid of the 2D view, with its two world axes in the axis colors at the grid's strength.
    public static Color GridLine => RulerEdge.WithAlpha(0x66);
    public static readonly Color GridAxisX = Color.Parse("#66FF6B78");
    public static readonly Color GridAxisY = Color.Parse("#668BD450");

    // What fills the 2D view while it says the scene has nothing for it.
    public static Color Stage => Mix(Panel, Popover, 0.2);

    // The script text area sits deeper than its island, and the line with the caret lifts by a trace of white.
    public static Color Code => Field;
    public static readonly Color CodeLine = Color.Parse("#08FFFFFF");

    // The colors of C# text. A type shares the graph mark's teal and a function the script mark's blue.
    public static readonly Color CodeKeyword = Color.Parse("#FF9E64");
    public static Color CodeType => GraphIcon;
    public static readonly Color CodeString = Color.Parse("#B5D67A");
    public static Color CodeNumber => Warn;
    public static Color CodeComment => Mix(Palette.Current.ControlEdge, Window, 0.15);
    public static Color CodeFunction => ScriptIcon;
    public static readonly Color CodeAttribute = Color.Parse("#C792EA");
}
