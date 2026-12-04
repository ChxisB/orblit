using Avalonia.Media;

namespace Orblit.Editor.App.Theme;

/// <summary>
/// The fills that a panel or a strip needs, made once from <see cref="EditorColors"/>. A brush is a plain one whose
/// colour <see cref="Refresh"/> sets again when the palette changes, so every control that holds it follows.
/// </summary>
internal static class EditorBrushes
{
    // Declared first, so it exists before the first brush below is made.
    static readonly List<(SolidColorBrush Brush, Func<Color> Color)> s_live = [];

    /// <summary>A brush that takes the colour each time the palette changes. A control that draws one in its own render must also redraw.</summary>
    internal static IBrush Live(Func<Color> color)
    {
        var brush = new SolidColorBrush(color());
        s_live.Add((brush, color));
        return brush;
    }

    /// <summary>Sets every live brush to its colour in the palette in use.</summary>
    internal static void Refresh()
    {
        foreach (var (brush, color) in s_live)
        {
            brush.Color = color();
        }
    }

    public static readonly IBrush Window = Live(() => EditorColors.Window);
    public static readonly IBrush Panel = Live(() => EditorColors.Panel);
    public static readonly IBrush Floating = Live(() => EditorColors.Floating);
    public static readonly IBrush Field = Live(() => EditorColors.Field);
    public static readonly IBrush Popover = Live(() => EditorColors.Popover);
    public static readonly IBrush Raised = Live(() => EditorColors.Raised);
    public static readonly IBrush Lifted = Live(() => EditorColors.Lifted);
    public static readonly IBrush Line = Live(() => EditorColors.Line);
    public static readonly IBrush LineStrong = Live(() => EditorColors.LineStrong);
    public static readonly IBrush Hover = Live(() => EditorColors.Hover);
    public static readonly IBrush Accent = Live(() => EditorColors.Accent);
    public static readonly IBrush ControlEdge = Live(() => EditorColors.ControlEdge);
    public static readonly IBrush ControlEdgeLit = Live(() => EditorColors.ControlEdgeLit);
    public static readonly IBrush LiftedLit = Live(() => EditorColors.LiftedLit);
    public static readonly IBrush AccentLit = Live(() => EditorColors.AccentLit);
    public static readonly IBrush AccentPressed = Live(() => EditorColors.AccentPressed);
    public static readonly IBrush AccentText = Live(() => EditorColors.AccentText);
    public static readonly IBrush AccentTintEdge = Live(() => EditorColors.AccentTintEdge);
    public static readonly IBrush AccentTintFill = Live(() => EditorColors.AccentTintFill);
    public static readonly IBrush AccentSoft = Live(() => EditorColors.AccentSoft);
    public static readonly IBrush Text = Live(() => EditorColors.Text);
    public static readonly IBrush TextSoft = Live(() => EditorColors.TextSoft);
    public static readonly IBrush TextDim = Live(() => EditorColors.TextDim);
    public static readonly IBrush Disabled = Live(() => EditorColors.Disabled);
    public static readonly IBrush Warn = Live(() => EditorColors.Warn);
    public static readonly IBrush Done = Live(() => EditorColors.Done);
    public static readonly IBrush DoneSoft = Live(() => EditorColors.DoneSoft);
    public static readonly IBrush Fault = Live(() => EditorColors.Fault);
    public static readonly IBrush FaultText = Live(() => EditorColors.FaultText);
    public static readonly IBrush FaultEdge = Live(() => EditorColors.FaultEdge);
    public static readonly IBrush FaultSoft = Live(() => EditorColors.FaultSoft);
    public static readonly IBrush OnAccent = Live(() => EditorColors.OnAccent);
    public static readonly IBrush Shade = Live(() => EditorColors.Shade);
    public static readonly IBrush Spatial = Live(() => EditorColors.Spatial);
    public static readonly IBrush Planar = Live(() => EditorColors.Planar);
    public static readonly IBrush Veil = Live(() => EditorColors.Veil);
    public static readonly IBrush TreeIcon = Live(() => EditorColors.TreeIcon);
    public static readonly IBrush FolderIcon = Live(() => EditorColors.FolderIcon);
    public static readonly IBrush SceneIcon = Live(() => EditorColors.SceneIcon);
    public static readonly IBrush ScriptIcon = Live(() => EditorColors.ScriptIcon);
    public static readonly IBrush GraphIcon = Live(() => EditorColors.GraphIcon);
    public static readonly IBrush Unit = Live(() => EditorColors.Unit);
    public static readonly IBrush ClassBar = Live(() => EditorColors.ClassBar);
    public static readonly IBrush Guide = Live(() => EditorColors.Guide);
    public static readonly IBrush GuideStub = Live(() => EditorColors.GuideStub);
    public static readonly IBrush GuideLit = Live(() => EditorColors.GuideLit);
    public static readonly IBrush Ruler = Live(() => EditorColors.Ruler);
    public static readonly IBrush RulerEdge = Live(() => EditorColors.RulerEdge);
    public static readonly IBrush RulerTick = Live(() => EditorColors.RulerTick);
    public static readonly IBrush RulerMajor = Live(() => EditorColors.RulerMajor);
    public static readonly IBrush GridLine = Live(() => EditorColors.GridLine);
    public static readonly IBrush GridAxisX = Live(() => EditorColors.GridAxisX);
    public static readonly IBrush GridAxisY = Live(() => EditorColors.GridAxisY);
    public static readonly IBrush Stage = Live(() => EditorColors.Stage);
    public static readonly IBrush Code = Live(() => EditorColors.Code);
    public static readonly IBrush CodeLine = Live(() => EditorColors.CodeLine);
    public static readonly IBrush CodeKeyword = Live(() => EditorColors.CodeKeyword);
    public static readonly IBrush CodeType = Live(() => EditorColors.CodeType);
    public static readonly IBrush CodeString = Live(() => EditorColors.CodeString);
    public static readonly IBrush CodeNumber = Live(() => EditorColors.CodeNumber);
    public static readonly IBrush CodeComment = Live(() => EditorColors.CodeComment);
    public static readonly IBrush CodeFunction = Live(() => EditorColors.CodeFunction);
    public static readonly IBrush CodeAttribute = Live(() => EditorColors.CodeAttribute);
}
