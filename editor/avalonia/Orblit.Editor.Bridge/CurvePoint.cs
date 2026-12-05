using System.Numerics;

namespace Orblit.Editor.Bridge;

/// <summary>
/// One point of a 3D curve. The in and out handles are offsets from the position, as the engine keeps them, so a
/// point that moves takes its handles along. A zero handle gives a straight run.
/// </summary>
public sealed record CurvePoint(Vector3 Position, Vector3 In, Vector3 Out, double Tilt);
