namespace Orblit.Editor.App.Shell;

/// <summary>
/// A heading of the Add a thing list. A class goes under it when its name holds one of the words, or when it is
/// built on one of the roots.
/// </summary>
internal sealed record KindGroup(string Name, string[] Words, string[] Roots);

/// <summary>
/// Sorts the classes the Add a thing dialog offers under a few plain headings. The rows are data. A name word
/// wins over a root, and of two name words the group higher in the list wins, so Physics sits above Animation
/// to keep a physical bone out of the rigs.
/// </summary>
internal static class KindGroups
{
    static readonly KindGroup s_general = new("General", [], []);

    /// <summary>The headings in the order the dialog shows them.</summary>
    internal static readonly KindGroup[] All =
    [
        s_general,
        new("3D", [], ["Entity3D"]),
        new("2D", [], ["Entity2D"]),
        new("UI", ["CanvasLayer"], ["Control", "Window"]),
        new("Cameras", ["Camera"], []),
        new("Lights and sky", ["Light", "Sky", "WorldEnvironment", "ReflectionProbe", "VoxelGI", "FogVolume"], []),
        new("Sprites", ["Sprite"], []),
        new("Physics", ["Body2D", "Body3D", "Area2D", "Area3D", "CollisionShape", "CollisionPolygon", "RayCast", "ShapeCast", "Joint", "VehicleWheel", "PhysicalBone"], []),
        new("Audio", ["Audio"], []),
        new("Animation", ["Animation", "Skeleton", "Bone", "Modifier3D", "IK3D"], []),
        new("Particles", ["Particles"], []),
        new("Navigation", ["Navigation"], []),
        new("Player controls", ["PersonController3D", "ControllerSwitch", "Sampler"], []),
    ];

    /// <summary>
    /// The classes each with its heading, in the order of the headings and by plain name inside one.
    /// <paramref name="builtOn"/> gives every class built on a root.
    /// </summary>
    internal static IEnumerable<(KindGroup Group, string ClassName)> Place(IEnumerable<string> classes, Func<string, IEnumerable<string>> builtOn)
    {
        var byRoot = All
            .SelectMany(group => group.Roots.SelectMany(root => builtOn(root).Prepend(root)).Select(name => (name, group)))
            .ToDictionary(pair => pair.name, pair => pair.group);
        return classes
            .Select(name => (Group: GroupOf(name, byRoot), ClassName: name))
            .OrderBy(placed => Array.IndexOf(All, placed.Group))
            .ThenBy(placed => PlainNames.NameOf(placed.ClassName), StringComparer.OrdinalIgnoreCase);
    }

    static KindGroup GroupOf(string className, Dictionary<string, KindGroup> byRoot) =>
        All.FirstOrDefault(group => group.Words.Any(word => className.Contains(word, StringComparison.Ordinal)))
        ?? byRoot.GetValueOrDefault(className, s_general);
}
