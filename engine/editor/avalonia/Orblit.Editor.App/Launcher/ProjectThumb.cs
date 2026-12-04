using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Media.Immutable;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Launcher;

/// <summary>
/// The picture on a project card: a sky, a ground and one small shape, a cube for a 3D project and a ball on a bar
/// for a 2D one. A project of neither kind has the sky and the ground alone. Its tones come from the project's place in the list, so a project keeps its look under any search.
/// </summary>
internal sealed class ProjectThumb : Control
{
    // The picture is drawn on a 160 by 100 sheet and scaled to the width it is given.
    const double SheetWidth = 160;
    const double SheetHeight = 100;

    // A sky and the three tones of the shape: a cube's top, left and right faces, or a ball, a bar and a small ball.
    // The ground follows the palette, so only the sky and the shape are listed.
    static readonly (IBrush Sky, IBrush A, IBrush B, IBrush C, double Shift)[] s_solids =
    [
        Tone("#2B2230", "#FF7A00", "#C25D00", "#8F4400", 0),
        Tone("#33271C", "#5AA2FF", "#3A74C4", "#2A5594", 14),
        Tone("#1E2E2A", "#7FD4C1", "#4C9C8A", "#357166", -14),
        Tone("#2E2A1C", "#8BD450", "#62A02F", "#467522", 6),
    ];

    static readonly (IBrush Sky, IBrush A, IBrush B, IBrush C, double Shift)[] s_flats =
    [
        Tone("#1F2A33", "#4CC38A", "#5AA2FF", "#FFC81E", -8),
        Tone("#2A2230", "#F0A365", "#8DB8FF", "#7FD4C1", 10),
    ];

    readonly string? _kind;
    readonly int _tone;

    public ProjectThumb(string? kind, int tone, double radius)
    {
        _kind = kind;
        _tone = tone;
        Radius = radius;
        // The picture keeps its own shape when a row is taller than it.
        VerticalAlignment = VerticalAlignment.Center;
    }

    internal double Radius { get; }

    protected override Size MeasureOverride(Size availableSize)
    {
        var width = double.IsInfinity(availableSize.Width) ? SheetWidth : availableSize.Width;
        return new Size(width, width * SheetHeight / SheetWidth);
    }

    public override void Render(DrawingContext context)
    {
        var tones = _kind == "2D" ? s_flats : s_solids;
        var (sky, a, b, c, shift) = tones[_tone % tones.Length];
        var scale = Bounds.Width / SheetWidth;
        using var rounded = context.PushClip(new RoundedRect(new Rect(Bounds.Size), Radius));
        using var scaled = context.PushTransform(Matrix.CreateScale(scale, scale));
        context.DrawRectangle(sky, null, new Rect(0, 0, SheetWidth, SheetHeight));
        context.DrawRectangle(EditorBrushes.Raised, null, new Rect(0, 66, SheetWidth, SheetHeight - 66));
        using var shifted = context.PushTransform(Matrix.CreateTranslation(shift, 0));
        if (_kind == "2D")
        {
            context.DrawRectangle(b, null, new RoundedRect(new Rect(40, 70, 80, 8), 3));
            context.DrawEllipse(a, null, new Point(80, 60), 9, 9);
            context.DrawEllipse(c, null, new Point(106, 52), 4, 4);
        }
        else if (_kind == "3D")
        {
            context.DrawGeometry(a, null, Face((80, 34), (99, 45), (80, 56), (61, 45)));
            context.DrawGeometry(b, null, Face((61, 45), (80, 56), (80, 80), (61, 69)));
            context.DrawGeometry(c, null, Face((99, 45), (80, 56), (80, 80), (99, 69)));
        }
    }

    static (IBrush, IBrush, IBrush, IBrush, double) Tone(string sky, string a, string b, string c, double shift) =>
        (Brush(sky), Brush(a), Brush(b), Brush(c), shift);

    static ImmutableSolidColorBrush Brush(string color) => new(Color.Parse(color));

    static StreamGeometry Face(params (double X, double Y)[] corners)
    {
        var face = new StreamGeometry();
        using var pen = face.Open();
        pen.BeginFigure(new Point(corners[0].X, corners[0].Y), true);
        foreach (var (x, y) in corners.Skip(1))
        {
            pen.LineTo(new Point(x, y));
        }

        pen.EndFigure(true);
        return face;
    }
}
