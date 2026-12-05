using Avalonia;
using Avalonia.Controls;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>
/// The columns under the title bar: a side, a splitter, the middle, a splitter and a side. The middle keeps its least
/// width, so a side made wide on a large window gives room back when the window shrinks, the wider side first. It
/// takes its width again when the window has room.
/// </summary>
internal sealed class SideColumns : Grid
{
    /// <summary>The width the left side starts with.</summary>
    internal const double LeftStart = 280;

    /// <summary>The width the right side starts with.</summary>
    internal const double RightStart = 316;

    const int Left = 0;
    const int Right = 4;

    // The width each side asked for, and the width it got. A width that is neither came from a splitter.
    readonly Dictionary<int, double> _asked = [];
    readonly Dictionary<int, double> _got = [];

    // The least widths of the three columns fit the smallest window together.
    public SideColumns()
    {
        ColumnDefinitions =
        [
            new(LeftStart, GridUnitType.Pixel) { MinWidth = 220 },
            new(Gaps.Island, GridUnitType.Pixel),
            new(GridLength.Star),
            new(Gaps.Island, GridUnitType.Pixel),
            new(RightStart, GridUnitType.Pixel) { MinWidth = 260 },
        ];
        foreach (var side in new[] { Left, Right })
        {
            _asked[side] = _got[side] = ColumnDefinitions[side].Width.Value;
        }
    }

    /// <summary>The narrowest the middle may get, as what it shows needs.</summary>
    public double LeastMiddle
    {
        set => ColumnDefinitions[2].MinWidth = value;
    }

    /// <summary>The width a side asked for, which it takes again when the window has room.</summary>
    public double Asked(Control side)
    {
        var at = GetColumn(side);
        var column = ColumnDefinitions[at];
        // A width that is not the one given came from a splitter and is not measured yet.
        return column.MinWidth > 0 && column.Width.Value != _got[at] ? column.Width.Value : _asked[at];
    }

    /// <summary>Gives a side that is open a width to ask for.</summary>
    public void Ask(Control side, double width)
    {
        var at = GetColumn(side);
        _asked[at] = _got[at] = width;
        ColumnDefinitions[at].Width = new GridLength(width);
    }

    protected override Size MeasureOverride(Size constraint)
    {
        // A side with nothing open takes no width, and keeps what it asked for until something opens.
        var open = new[] { Left, Right }.Where(side => ColumnDefinitions[side].MinWidth > 0).ToArray();
        foreach (var side in open.Where(side => ColumnDefinitions[side].Width.Value != _got[side]))
        {
            _asked[side] = ColumnDefinitions[side].Width.Value;
        }

        double Wanted(ColumnDefinition column, int at) =>
            open.Contains(at) ? _asked[at] : column.Width.IsAbsolute ? column.Width.Value : column.MinWidth;

        var over = ColumnDefinitions.Select(Wanted).Sum() - constraint.Width;
        foreach (var side in open.OrderByDescending(side => _asked[side]))
        {
            var column = ColumnDefinitions[side];
            var give = Math.Max(0, Math.Min(over, _asked[side] - column.MinWidth));
            column.Width = new GridLength(_got[side] = _asked[side] - give);
            over -= give;
        }

        return base.MeasureOverride(constraint);
    }
}
