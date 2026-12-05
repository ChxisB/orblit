using System.Numerics;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Tests;

public sealed class CurveSmoothingTests
{
    static CurvePoint At(float x, float z, double tilt = 0) => new(new Vector3(x, 0, z), Vector3.Zero, Vector3.Zero, tilt);

    [Fact]
    public void A_straight_run_gets_handles_along_the_line_and_the_ends_use_their_one_neighbour()
    {
        var rounded = CurveSmoothing.Rounded([At(0, 0), At(0, -6), At(0, -12)]);

        Assert.Equal(
            [(new Vector3(0, 0, 1), new Vector3(0, 0, -1)), (new Vector3(0, 0, 2), new Vector3(0, 0, -2)), (new Vector3(0, 0, 1), new Vector3(0, 0, -1))],
            rounded.Select(point => (point.In, point.Out)));
    }

    [Fact]
    public void Positions_and_tilt_stay_as_they_were()
    {
        var points = new[] { At(0, 0, 0.25), At(3, -6, -0.5), At(0, -12, 1) };

        var rounded = CurveSmoothing.Rounded(points);

        Assert.Equal(points.Select(point => (point.Position, point.Tilt)), rounded.Select(point => (point.Position, point.Tilt)));
    }

    [Fact]
    public void A_bend_leans_the_handles_toward_the_chord_between_the_neighbours()
    {
        var rounded = CurveSmoothing.Rounded([At(0, 0), At(6, -6), At(12, 0)]);

        Assert.Equal((new Vector3(-2, 0, 0), new Vector3(2, 0, 0)), (rounded[1].In, rounded[1].Out));
    }

    [Fact]
    public void Rounding_twice_gives_the_same_handles()
    {
        var once = CurveSmoothing.Rounded([At(0, 0), At(2, -5), At(0, -9), At(-3, -14)]);

        Assert.Equal(once, CurveSmoothing.Rounded(once));
    }

    [Fact]
    public void A_lone_point_keeps_zero_handles()
    {
        var rounded = CurveSmoothing.Rounded([At(1, 1)]);

        Assert.Equal((Vector3.Zero, Vector3.Zero), (rounded[0].In, rounded[0].Out));
    }
}
