using Orblit.Editor.Bridge;

namespace Orblit.Editor.App;

/// <summary>Sets the handles of a path so that it runs through its points in smooth bends.</summary>
internal static class CurveSmoothing
{
    // A sixth of the chord between the two neighbors is the handle of the cubic that passes through the points.
    // An end point has itself for the neighbor it lacks.
    const float HandleShare = 1f / 6f;

    public static IReadOnlyList<CurvePoint> Rounded(IReadOnlyList<CurvePoint> points) =>
    [
        .. points.Select((point, at) =>
        {
            var chord = points[Math.Min(at + 1, points.Count - 1)].Position - points[Math.Max(at - 1, 0)].Position;
            return point with { In = -chord * HandleShare, Out = chord * HandleShare };
        }),
    ];
}
