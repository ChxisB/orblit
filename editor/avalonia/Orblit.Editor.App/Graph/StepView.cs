using System.Globalization;
using Avalonia;
using Avalonia.Media;
using Avalonia.Media.Immutable;
using Orblit.Editor.App.Theme;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Graph;

internal enum StepPart
{
    Header,
    Body,
    Pin,
    Value,
    Grow,
    Shrink,
    Margin,
}

/// <summary>What the canvas has marked on a step, drawn on and around it.</summary>
[Flags]
internal enum StepMarks
{
    None = 0,
    Selected = 1,
    Bookmarked = 2,
    Breakpoint = 4,
    Warning = 8,
    Current = 16,
}

/// <summary>What a point lands on in a step. A pin hit says which pin and a value hit says which parameter.</summary>
internal readonly record struct StepHit(StepPart Part, PinRef Pin = default, string Parameter = "");

/// <summary>
/// One step as the canvas shows it: a header, a row for each pair of pins, a row for each parameter no pin holds,
/// and a plus and a minus when the step grows pins. Every place is worked out from the step alone, so a point can
/// be asked about without a layout pass. A reroute is a small dot with an input and an output.
/// </summary>
internal sealed class StepView
{
    internal const double Width = 190;
    internal const double HeaderHeight = 26;
    internal const double RowHeight = 22;
    internal const double RerouteSize = 16;

    const double PinRadius = 5;
    const double PinGrab = 9;
    const double Corner = 10;
    // The card is drawn, not laid out, so these place its text, buttons and marks by geometry.
    const double TextInset = 14;
    const double NumberGap = 6;
    const double ValueInset = 8;
    const double ButtonWidth = 24;
    const double BookmarkInset = 12;
    const double BookmarkWidth = 10;
    const double BookmarkHeight = 14;
    const double ButtonGap = 6;
    const double MarginWidth = 14;
    const double MarginGap = 2;
    const double BreakpointRadius = 6;
    const double WarningInset = 36;
    const double WarningRadius = 5;
    const double CurrentOutset = 3;
    // shortcut: a value box beside an input ends at a fixed place, so a long output name on the same row can
    // touch it. Measure the output name and end the box before it when a step needs it.
    const double InputValueLeft = Width * 0.28;
    const double InputValueRight = Width * 0.55;
    const double ValueMinWidth = 36;
    const double ValueGap = 6;
    const string ParameterOfPins = "pins";
    const string RerouteKind = "reroute";
    const string FlowSuffix = "flow";

    static readonly IBrush s_body = EditorBrushes.Popover;
    static readonly IBrush s_field = EditorBrushes.Field;
    static readonly IBrush s_dim = EditorBrushes.TextDim;
    static readonly IBrush s_problem = Fill("#e0605a");
    static readonly IBrush s_breakpoint = EditorBrushes.Fault;
    static readonly IBrush s_warning = EditorBrushes.Warn;
    static readonly IPen s_current = new Pen(Fill("#f2d34f"), 3).ToImmutable();
    static readonly IPen s_border = new Pen(EditorBrushes.LineStrong, 1);
    static readonly IPen s_rule = new Pen(EditorBrushes.Line, 1);
    static readonly IPen s_selected = new Pen(EditorBrushes.Accent, 2);
    static readonly IPen s_broken = new Pen(s_problem, 2).ToImmutable();
    static readonly Typeface s_face = new(EditorTheme.Font);
    static readonly Typeface s_bold = new(EditorTheme.Font, FontStyle.Normal, FontWeight.SemiBold);
    // The canvas tints a header from the left and fades it out. The category picks one of its five step tints.
    // Two of the five follow the palette, so a new palette makes them again.
    static IBrush[] s_categories = Categories();

    static StepView() => Palette.Changed += () => s_categories = Categories();

    readonly GraphStep _step;
    readonly IReadOnlySet<PinRef> _wired;
    readonly List<Row> _rows;
    List<Label>? _labels;

    /// <summary>One line: an input and an output that share it, or one parameter. A note is a line of words.</summary>
    readonly record struct Row(GraphPort? Input, GraphPort? Output, string Parameter, string Value, string Note, double ValueLeft = ValueInset);

    readonly record struct Label(FormattedText Text, Point At);

    public StepView(GraphStep step, IReadOnlySet<PinRef> wired)
    {
        _step = step;
        _wired = wired;
        IsReroute = step.Kind.StartsWith(RerouteKind, StringComparison.Ordinal);
        _rows = IsReroute ? [] : BuildRows();
    }

    public int Id => _step.Id;

    public GraphStep Step => _step;

    public bool IsReroute { get; }

    /// <summary>How far a drag has moved the step on show. The engine does not move the step until the drag ends.</summary>
    public Vector Offset { get; set; }

    public Point Origin => new(_step.X + Offset.X, _step.Y + Offset.Y);

    public double Height => IsReroute ? RerouteSize : HeaderHeight + (RowHeight * (_rows.Count + (HasGrowth ? 1 : 0)));

    public Rect Bounds => new(Origin, new Size(IsReroute ? RerouteSize : Width, Height));

    /// <summary>The name of the step with its underscores as spaces.</summary>
    public string Title => char.ToUpperInvariant(_step.Kind[0]) + _step.Kind[1..].Replace('_', ' ');

    /// <summary>The strip beside the header where a click sets a breakpoint.</summary>
    Rect MarginRect => new(Origin.X - MarginGap - MarginWidth, Origin.Y, MarginWidth, HeaderHeight);

    bool HasGrowth => _step.Growth.Side != GraphGrowthSide.None;

    public Point PinCenter(bool isInput, int port)
    {
        var origin = Origin;
        var x = isInput ? origin.X : origin.X + (IsReroute ? RerouteSize : Width);
        var y = IsReroute ? origin.Y + (RerouteSize / 2) : origin.Y + HeaderHeight + (RowHeight * (port + 0.5));
        return new Point(x, y);
    }

    public PinRef? PinAt(Point point)
    {
        PinRef? best = null;
        var nearest = PinGrab;
        for (var side = 0; side < 2; side++)
        {
            var isInput = side == 0;
            var count = isInput ? _step.Inputs.Count : _step.Outputs.Count;
            for (var port = 0; port < count; port++)
            {
                var distance = Distance(PinCenter(isInput, port), point);
                if (distance <= nearest)
                {
                    nearest = distance;
                    best = new PinRef(_step.Id, port, isInput);
                }
            }
        }
        return best;
    }

    public StepHit? HitAt(Point point)
    {
        if (PinAt(point) is { } pin)
        {
            return new StepHit(StepPart.Pin, pin);
        }
        if (!IsReroute && MarginRect.Contains(point))
        {
            return new StepHit(StepPart.Margin);
        }
        if (!Bounds.Contains(point))
        {
            return null;
        }
        if (IsReroute)
        {
            return new StepHit(StepPart.Body);
        }
        var local = point - Origin;
        return local.Y < HeaderHeight ? new StepHit(StepPart.Header) : HitBelowHeader(local);
    }

    /// <summary>The place a parameter is edited, in graph coordinates. Empty for a parameter the step does not show.</summary>
    public Rect ValueRect(string parameter)
    {
        var row = _rows.FindIndex(candidate => candidate.Parameter == parameter);
        return row < 0 ? default : FieldOf(_rows[row], row);
    }

    public string ValueOf(string parameter) => _rows.Find(candidate => candidate.Parameter == parameter).Value ?? "";

    public void Draw(DrawingContext context, StepMarks marks)
    {
        var selected = marks.HasFlag(StepMarks.Selected);
        if (IsReroute)
        {
            DrawReroute(context, selected);
            return;
        }
        var bounds = Bounds;
        var border = selected ? s_selected : !_step.Known || _step.Problem.Length > 0 ? s_broken : s_border;
        context.DrawRectangle(s_body, border, new RoundedRect(bounds, Corner));
        var header = new Rect(bounds.X, bounds.Y, bounds.Width, HeaderHeight);
        context.DrawRectangle(CategoryBrush(_step.Category), null, new RoundedRect(header, new CornerRadius(Corner, Corner, 0, 0)));
        context.DrawLine(s_rule, new Point(header.X, header.Bottom - 0.5), new Point(header.Right, header.Bottom - 0.5));
        DrawRows(context);
        foreach (var label in Labels())
        {
            context.DrawText(label.Text, new Point(Origin.X + label.At.X, Origin.Y + label.At.Y));
        }
        DrawMarks(context, bounds, marks);
    }

    void DrawMarks(DrawingContext context, Rect bounds, StepMarks marks)
    {
        if (marks.HasFlag(StepMarks.Bookmarked))
        {
            context.DrawRectangle(EditorBrushes.Accent, null, new Rect(bounds.Right - BookmarkInset - BookmarkWidth, bounds.Y - 2, BookmarkWidth, BookmarkHeight));
        }
        if (marks.HasFlag(StepMarks.Warning))
        {
            context.DrawEllipse(s_warning, null, new Point(bounds.Right - WarningInset, bounds.Y + (HeaderHeight / 2)), WarningRadius, WarningRadius);
        }
        if (marks.HasFlag(StepMarks.Breakpoint))
        {
            context.DrawEllipse(s_breakpoint, null, MarginRect.Center, BreakpointRadius, BreakpointRadius);
        }
        if (marks.HasFlag(StepMarks.Current))
        {
            context.DrawRectangle(null, s_current, new RoundedRect(bounds.Inflate(CurrentOutset), Corner + CurrentOutset));
        }
    }

    static IBrush Fill(string color) => new ImmutableSolidColorBrush(Color.Parse(color));

    static IBrush[] Categories() =>
        [.. new[] { EditorColors.Accent, Color.Parse("#8DB8FF"), Color.Parse("#7FD4C1"), Color.Parse("#C792EA"), EditorColors.TextSoft }.Select(HeaderFill)];

    static IBrush HeaderFill(Color tint) => new LinearGradientBrush
    {
        StartPoint = new RelativePoint(0, 0.5, RelativeUnit.Relative),
        EndPoint = new RelativePoint(1, 0.5, RelativeUnit.Relative),
        GradientStops = { new GradientStop(Color.FromArgb(0x24, tint.R, tint.G, tint.B), 0), new GradientStop(Colors.Transparent, 1) },
    }.ToImmutable();

    static IBrush CategoryBrush(string category) => s_categories[category.Sum(letter => letter) % s_categories.Length];

    static double Distance(Point a, Point b) => Math.Sqrt(((a.X - b.X) * (a.X - b.X)) + ((a.Y - b.Y) * (a.Y - b.Y)));

    static FormattedText Text(string text, double size, IBrush brush, bool bold = false) =>
        new(text, CultureInfo.InvariantCulture, FlowDirection.LeftToRight, bold ? s_bold : s_face, size, brush);

    List<Row> BuildRows()
    {
        var rows = new List<Row>();
        var count = Math.Max(_step.Inputs.Count, _step.Outputs.Count);
        for (var i = 0; i < count; i++)
        {
            var input = i < _step.Inputs.Count ? _step.Inputs[i] : null;
            var output = i < _step.Outputs.Count ? _step.Outputs[i] : null;
            var parameter = ValueParameter(input, i);
            rows.Add(new Row(input, output, parameter, ValueText(parameter), "", ValueLeftOf(input, parameter)));
        }
        var held = _step.Inputs.Select(port => port.Parameter).ToHashSet();
        foreach (var (name, value) in _step.Parameters.OrderBy(pair => pair.Key, StringComparer.Ordinal))
        {
            if (name != ParameterOfPins && !held.Contains(name))
            {
                rows.Add(new Row(null, null, name, value, ""));
            }
        }
        if (!_step.Known || _step.Problem.Length > 0)
        {
            rows.Add(new Row(null, null, "", "", _step.Known ? _step.Problem : "Unknown step"));
        }
        return rows;
    }

    // The box starts after the input's name, so a long name does not run into it.
    static double ValueLeftOf(GraphPort? input, string parameter) =>
        input is null || parameter.Length == 0 ? ValueInset : Math.Max(InputValueLeft, TextInset + Text(input.Name, 11, EditorBrushes.Text).Width + ValueGap);

    // A data input with no wire holds its own value, so it is edited in place.
    string ValueParameter(GraphPort? input, int port) =>
        input is { Sort: GraphPortSort.Data, Parameter.Length: > 0 } && !_wired.Contains(new PinRef(_step.Id, port, true)) ? input.Parameter : "";

    string ValueText(string parameter) => parameter.Length > 0 ? _step.Parameters.GetValueOrDefault(parameter, "") : "";

    Rect FieldOf(Row row, int index)
    {
        var top = Origin.Y + HeaderHeight + (RowHeight * index) + 2;
        var left = row.ValueLeft;
        var right = row.Input is null || row.Output is null ? Width - ValueInset : Math.Max(InputValueRight, left + ValueMinWidth);
        return new Rect(Origin.X + left, top, right - left, RowHeight - 4);
    }

    StepHit HitBelowHeader(Vector local)
    {
        var row = (int)((local.Y - HeaderHeight) / RowHeight);
        if (row < _rows.Count)
        {
            var hit = FieldOf(_rows[row], row).Contains(new Point(Origin.X + local.X, Origin.Y + local.Y));
            return hit && _rows[row].Parameter.Length > 0 ? new StepHit(StepPart.Value, Parameter: _rows[row].Parameter) : new StepHit(StepPart.Body);
        }
        var growth = _step.Growth;
        var center = Width / 2;
        if (local.X >= center - ButtonGap - ButtonWidth && local.X <= center - ButtonGap && growth.Count < growth.Maximum)
        {
            return new StepHit(StepPart.Grow);
        }
        var shrinks = local.X >= center + ButtonGap && local.X <= center + ButtonGap + ButtonWidth && growth.Count > growth.Minimum;
        return new StepHit(shrinks ? StepPart.Shrink : StepPart.Body);
    }

    // The labels are made when the step is first drawn, so a step that is never on screen costs no text layout.
    List<Label> Labels()
    {
        if (_labels is not null)
        {
            return _labels;
        }
        // The number lets "step 4" in Problems, the stack and the step panel be found on the graph.
        var number = Text($"{_step.Id}", 11, s_dim);
        _labels =
        [
            new Label(number, new Point(TextInset, 6)),
            new Label(Text(Title, 12, EditorBrushes.Text, bold: true), new Point(TextInset + number.Width + NumberGap, 5)),
        ];
        for (var i = 0; i < _rows.Count; i++)
        {
            AddRowLabels(_rows[i], HeaderHeight + (RowHeight * i) + 4);
        }
        if (HasGrowth)
        {
            AddGrowthLabels(HeaderHeight + (RowHeight * _rows.Count) + 2);
        }
        return _labels;
    }

    void AddRowLabels(Row row, double y)
    {
        if (row.Note.Length > 0)
        {
            _labels!.Add(new Label(Text(row.Note, 11, s_problem), new Point(TextInset, y)));
            return;
        }
        if (row.Input is not null)
        {
            _labels!.Add(new Label(Text(row.Input.Name, 11, EditorBrushes.Text), new Point(TextInset, y)));
        }
        if (row.Output is not null)
        {
            var text = Text(row.Output.Name, 11, EditorBrushes.Text);
            _labels!.Add(new Label(text, new Point(Width - TextInset - text.Width, y)));
        }
        if (row.Parameter.Length > 0)
        {
            AddValueLabel(row, y);
        }
    }

    void AddValueLabel(Row row, double y)
    {
        var shown = row.Value.Length > 0 ? row.Value : "empty";
        var brush = row.Value.Length > 0 ? EditorBrushes.Text : s_dim;
        var text = row.Input is null ? $"{row.Parameter}   {shown}" : shown;
        _labels!.Add(new Label(Text(text, 11, brush), new Point(row.ValueLeft + 4, y)));
    }

    void AddGrowthLabels(double top)
    {
        var center = Width / 2;
        _labels!.Add(new Label(Text("+", 13, EditorBrushes.Text, bold: true), new Point(center - ButtonGap - (ButtonWidth / 2) - 4, top)));
        _labels.Add(new Label(Text("−", 13, EditorBrushes.Text, bold: true), new Point(center + ButtonGap + (ButtonWidth / 2) - 4, top)));
    }

    void DrawRows(DrawingContext context)
    {
        for (var i = 0; i < _rows.Count; i++)
        {
            var row = _rows[i];
            if (row.Parameter.Length > 0)
            {
                context.DrawRectangle(s_field, null, new RoundedRect(FieldOf(row, i), 3));
            }
            DrawPin(context, row.Input, new PinRef(_step.Id, i, true));
            DrawPin(context, row.Output, new PinRef(_step.Id, i, false));
        }
        if (HasGrowth)
        {
            DrawGrowthButtons(context);
        }
    }

    void DrawPin(DrawingContext context, GraphPort? port, PinRef pin)
    {
        if (port is null)
        {
            return;
        }
        var center = PinCenter(pin.IsInput, pin.Port);
        var brush = PinColors.Of(port);
        var filled = _wired.Contains(pin);
        if (port.Sort == GraphPortSort.Flow)
        {
            context.DrawGeometry(filled ? brush : null, new Pen(brush, 1.5).ToImmutable(), Triangle(center));
            return;
        }
        context.DrawEllipse(filled ? brush : s_body, new Pen(brush, 1.5).ToImmutable(), center, PinRadius, PinRadius);
    }

    void DrawGrowthButtons(DrawingContext context)
    {
        var top = Origin.Y + HeaderHeight + (RowHeight * _rows.Count) + 2;
        var center = Origin.X + (Width / 2);
        var plus = new Rect(center - ButtonGap - ButtonWidth, top, ButtonWidth, RowHeight - 4);
        var minus = new Rect(center + ButtonGap, top, ButtonWidth, RowHeight - 4);
        context.DrawRectangle(s_field, s_border, new RoundedRect(plus, 3));
        context.DrawRectangle(s_field, s_border, new RoundedRect(minus, 3));
    }

    void DrawReroute(DrawingContext context, bool selected)
    {
        var brush = _step.Kind.EndsWith(FlowSuffix, StringComparison.Ordinal) ? PinColors.Flow : PinColors.Any;
        context.DrawEllipse(s_body, selected ? s_selected : new Pen(brush, 2).ToImmutable(), Bounds.Center, RerouteSize / 2, RerouteSize / 2);
    }

    static StreamGeometry Triangle(Point center)
    {
        var geometry = new StreamGeometry();
        using var context = geometry.Open();
        context.BeginFigure(new Point(center.X - 4, center.Y - 5), true);
        context.LineTo(new Point(center.X + 5, center.Y));
        context.LineTo(new Point(center.X - 4, center.Y + 5));
        context.EndFigure(true);
        return geometry;
    }
}
