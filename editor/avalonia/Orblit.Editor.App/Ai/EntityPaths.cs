using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// Names an entity by where it sits, so an assistant never holds a handle. The scene root is a dot. Its child
/// Field and that one's child Lamp are Field and Field/Lamp.
/// </summary>
internal static class EntityPaths
{
    public const string Root = ".";

    /// <summary>The entity at a path. A name that is not there throws not_found and lists what the last entity found does hold.</summary>
    public static OutlineNode Find(OutlineNode root, string path)
    {
        var node = root;
        var walked = new List<string>();
        foreach (var name in path.Split('/', StringSplitOptions.RemoveEmptyEntries).Where(name => name != Root))
        {
            node = node.Children.FirstOrDefault(child => child.Name == name)
                ?? throw NotFound(path, walked.Count == 0 ? Root : string.Join('/', walked), node);
            walked.Add(name);
        }
        return node;
    }

    public static nint Resolve(OutlineNode root, string path) => Find(root, path).Handle;

    /// <summary>The path of a child, given the path of its parent.</summary>
    public static string Child(string parent, string name) => parent == Root ? name : $"{parent}/{name}";

    /// <summary>The path of the entity with this handle.</summary>
    public static string Of(OutlineNode root, nint handle)
    {
        var way = root.PathTo(handle);
        if (way.Count == 0)
        {
            throw new AiToolException("not_found", "That entity is no longer in the scene.");
        }
        return way.Count == 1 ? Root : string.Join('/', way.Skip(1).Select(node => node.Name));
    }

    static AiToolException NotFound(string path, string last, OutlineNode node)
    {
        var holds = node.Children.Count == 0 ? "has no children" : $"has {string.Join(", ", node.Children.Select(child => child.Name))}";
        return new AiToolException("not_found", $"There is no entity at \"{path}\". \"{last}\" {holds}.");
    }
}
