using Orblit.Editor.App.Shell;

namespace Orblit.Editor.App.Ai;

/// <summary>What a host with a window gives the catalog. A host with none leaves each part out.</summary>
internal sealed record AiHost
{
    /// <summary>
    /// Runs a call of a tool on the thread that owns the scene, for a host that calls from another thread. A tool
    /// marked slow, or one that does not exist, does not go through it.
    /// </summary>
    public Func<AiTool, Func<AiResult>, AiResult>? OnOwner { get; init; }

    /// <summary>
    /// Opens a graph script for a host that keeps its own copy open, so a tool and a person edit the same one. The
    /// host owns the file, and the catalog never drops it.
    /// </summary>
    public Func<string, IGraphFile>? OpenGraph { get; init; }

    /// <summary>
    /// Whether the open scene has edits that are not saved, whoever made them. It is read from any thread. A host
    /// that leaves it out gets the edits the tools made since the last save.
    /// </summary>
    public Func<bool>? SceneEdited { get; init; }

    /// <summary>The program that draws a scene for render_scene. A host leaves it out for the engine program.</summary>
    public IEngineRunner? Runner { get; init; }
}
