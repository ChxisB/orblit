namespace Orblit.Editor.Bridge;

/// <summary>What the engine says about an autoload's name and about the file ID an entry may hold.</summary>
public sealed class EngineAutoloads(EngineHost host)
{
    /// <summary>The res:// path of a reference, which may be a uid:// one. A reference the engine does not know stays.</summary>
    public string PathOf(string reference)
    {
        var path = host.ResourceUidEnsurePath(host.Singleton("ResourceUID"), reference);
        return path.Length > 0 ? path : reference;
    }

    public bool IsClass(string name) => host.ClassRegistryClassExists(host.Singleton("ClassRegistry"), name);
}
