using System.Numerics;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App;

/// <summary>
/// The points of a path, one row each with a button that removes it, then a button that adds a point and one
/// that rounds the bends. It raises <see cref="Entered"/> with the whole list after each change, and the rows
/// already show it. A path keeps two points at least. With no list to show it has no height.
/// </summary>
internal sealed class CurveRows : StackPanel
{
    const int MinPoints = 2;
    const double PointLabelWidth = 56;
    const float FallbackStep = 4;

    // Variant type 24 is an object and hint 17 names the resource class it takes.
    const int ObjectType = 24;
    const int ResourceHint = 17;

    readonly StackPanel _list = new() { Spacing = Gaps.Tight };
    readonly Grid _actions = new() { ColumnDefinitions = new ColumnDefinitions("*,*"), ColumnSpacing = Gaps.Tight, Margin = new Thickness(0, Gaps.Tight, 0, Gaps.Item) };
    IReadOnlyList<CurvePoint> _shown = [];

    public CurveRows()
    {
        AddButton = ActionButton("Add", "Add a point", Add);
        RoundButton = ActionButton("Curve", "Round the bends", () => Apply(CurveSmoothing.Rounded(_shown)));
        Grid.SetColumn(RoundButton, 1);
        _actions.Children.AddRange([AddButton, RoundButton]);
        Children.AddRange([_list, _actions]);
        Show(null);
    }

    /// <summary>Raised with the points the user chose. The rows already show them.</summary>
    public event Action<IReadOnlyList<CurvePoint>>? Entered;

    internal Button AddButton { get; }

    internal Button RoundButton { get; }

    internal IReadOnlyList<VectorRow> Points => [.. _list.Children.Select(row => ((Grid)row).Children.OfType<VectorRow>().Single())];

    internal IReadOnlyList<Button> RemoveButtons => [.. _list.Children.Select(row => ((Grid)row).Children.OfType<Button>().Single())];

    /// <summary>Whether the inspector edits this property as a path: a Curve3D resource.</summary>
    public static bool Edits(EntityProperty property) => property is { Type: ObjectType, Hint: ResourceHint, HintString: "Curve3D" };

    /// <summary>Shows the points. Null hides the rows. Points the rows already show leave them alone, so a box with the caret keeps it.</summary>
    public void Show(IReadOnlyList<CurvePoint>? points)
    {
        _list.IsVisible = _actions.IsVisible = points is not null;
        if (points is null || points.SequenceEqual(_shown))
        {
            return;
        }
        _shown = points;
        Rebuild();
    }

    void Rebuild()
    {
        _list.Children.Clear();
        for (var at = 0; at < _shown.Count; at++)
        {
            _list.Children.Add(PointAt(at));
        }
        RoundButton.IsEnabled = _shown.Count > MinPoints;
    }

    Grid PointAt(int at)
    {
        var row = new Grid { ColumnDefinitions = new ColumnDefinitions("*,Auto") };
        var position = new VectorRow($"Point {at + 1}", "m", labelWidth: PointLabelWidth);
        position.Show(_shown[at].Position);
        position.Entered += value => Change(_shown.Select((point, each) => each == at ? point with { Position = value } : point));
        var remove = Parts.IconButton("Remove", "Remove this point");
        remove.IsEnabled = _shown.Count > MinPoints;
        remove.Click += (_, _) => Apply([.. _shown.Where((_, each) => each != at)]);
        Grid.SetColumn(remove, 1);
        row.Children.AddRange([position, remove]);
        return row;
    }

    // A box keeps its caret while its own edit goes out, so the rows stay as they are.
    void Change(IEnumerable<CurvePoint> points)
    {
        _shown = [.. points];
        Entered?.Invoke(_shown);
    }

    void Apply(IReadOnlyList<CurvePoint> points)
    {
        if (points.SequenceEqual(_shown))
        {
            return;
        }
        Change(points);
        Rebuild();
    }

    // The new point repeats the last step of the path, so the path keeps its heading.
    void Add()
    {
        var last = _shown.Count == 0 ? Vector3.Zero : _shown[^1].Position;
        var step = _shown.Count < 2 ? Vector3.Zero : last - _shown[^2].Position;
        Apply([.. _shown, new CurvePoint(last + (step == Vector3.Zero ? new Vector3(0, 0, -FallbackStep) : step), Vector3.Zero, Vector3.Zero, 0)]);
    }

    static Button ActionButton(string icon, string text, Action run)
    {
        var button = new Button { Content = Parts.Worded(icon, text), HorizontalAlignment = HorizontalAlignment.Stretch, HorizontalContentAlignment = HorizontalAlignment.Center, MinHeight = 0, Height = 28 };
        button.Click += (_, _) => run();
        return button;
    }
}
