using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;

namespace Orblit.Editor.App.Shell;

/// <summary>
/// Children in a row that wraps, as a web flex row does. Each child is as wide as its Basis, or as it wants.
/// A child marked Grow shares what is left of its row, up to its MaxWidth. A grower states its width as a Basis
/// and not as a Width, because a Width would stop it growing. A child that stretches fills its row, and any other sits in its middle.
/// </summary>
internal sealed class FlexRow : Panel
{
    public static readonly AttachedProperty<bool> GrowProperty = AvaloniaProperty.RegisterAttached<FlexRow, Control, bool>("Grow");

    public static readonly AttachedProperty<double> BasisProperty = AvaloniaProperty.RegisterAttached<FlexRow, Control, double>("Basis", double.NaN);

    public static readonly StyledProperty<double> SpacingProperty = AvaloniaProperty.Register<FlexRow, double>(nameof(Spacing));

    static FlexRow()
    {
        AffectsMeasure<FlexRow>(SpacingProperty);
        GrowProperty.Changed.AddClassHandler<Control>((child, _) => (child.Parent as FlexRow)?.InvalidateMeasure());
        BasisProperty.Changed.AddClassHandler<Control>((child, _) => (child.Parent as FlexRow)?.InvalidateMeasure());
    }

    public double Spacing
    {
        get => GetValue(SpacingProperty);
        set => SetValue(SpacingProperty, value);
    }

    public static bool GetGrow(Control child) => child.GetValue(GrowProperty);

    public static void SetGrow(Control child, bool value) => child.SetValue(GrowProperty, value);

    public static double GetBasis(Control child) => child.GetValue(BasisProperty);

    public static void SetBasis(Control child, double value) => child.SetValue(BasisProperty, value);

    /// <summary>The rows the children fall into at this width, each as the width of every child in it.</summary>
    List<double[]> Rows(double width)
    {
        var basis = Children.Where(child => child.IsVisible).Select(child => (child, wide: Wanted(child))).ToList();
        var rows = new List<double[]>();
        for (var at = 0; at < basis.Count;)
        {
            var used = basis[at].wide;
            var end = at + 1;
            while (end < basis.Count && used + Spacing + basis[end].wide <= width)
            {
                used += Spacing + basis[end].wide;
                end++;
            }

            rows.Add(Share(basis.GetRange(at, end - at), width));
            at = end;
        }

        return rows;
    }

    static double Wanted(Control child)
    {
        if (!double.IsNaN(GetBasis(child)))
        {
            return GetBasis(child);
        }

        child.Measure(Size.Infinity);
        return child.DesiredSize.Width;
    }

    // The room left in the row goes to the growers in equal parts. A grower that reaches its MaxWidth gives back the rest.
    double[] Share(List<(Control Child, double Wide)> row, double width)
    {
        var wide = row.Select(item => item.Wide).ToArray();
        // A row measured with no limit has nothing left to share.
        if (double.IsInfinity(width))
        {
            return wide;
        }

        var growing = Enumerable.Range(0, row.Count).Where(at => GetGrow(row[at].Child)).ToList();
        var free = width - wide.Sum() - Spacing * (row.Count - 1);
        while (free > 0.5 && growing.Count > 0)
        {
            var part = free / growing.Count;
            free = 0;
            foreach (var at in growing.ToArray())
            {
                var room = row[at].Child.MaxWidth - wide[at];
                wide[at] += Math.Min(part, room);
                if (part > room)
                {
                    free += part - room;
                    growing.Remove(at);
                }
            }
        }

        return wide;
    }

    protected override Size MeasureOverride(Size availableSize)
    {
        var rows = Rows(availableSize.Width);
        var shown = Children.Where(child => child.IsVisible).ToList();
        double height = 0, widest = 0;
        var at = 0;
        foreach (var row in rows)
        {
            double tall = 0;
            foreach (var wide in row)
            {
                shown[at].Measure(new Size(wide, double.PositiveInfinity));
                tall = Math.Max(tall, shown[at].DesiredSize.Height);
                at++;
            }

            height += tall + (height > 0 ? Spacing : 0);
            widest = Math.Max(widest, row.Sum() + Spacing * (row.Length - 1));
        }

        return new Size(widest, height);
    }

    protected override Size ArrangeOverride(Size finalSize)
    {
        var shown = Children.Where(child => child.IsVisible).ToList();
        double top = 0;
        var at = 0;
        foreach (var row in Rows(finalSize.Width))
        {
            // The row is as tall as its tallest child, measured at the width the child was given.
            var first = at;
            double tall = 0;
            foreach (var wide in row)
            {
                shown[at].Measure(new Size(wide, double.PositiveInfinity));
                tall = Math.Max(tall, shown[at].DesiredSize.Height);
                at++;
            }

            double left = 0;
            for (var each = first; each < at; each++)
            {
                var wide = row[each - first];
                // A child that stretches fills its row, as a web flex row's items do. Any other child keeps its own height, in the middle.
                var high = shown[each].VerticalAlignment == VerticalAlignment.Stretch ? tall : shown[each].DesiredSize.Height;
                shown[each].Arrange(new Rect(left, top + (tall - high) / 2, wide, high));
                left += wide + Spacing;
            }

            top += tall + Spacing;
        }

        return finalSize;
    }
}
