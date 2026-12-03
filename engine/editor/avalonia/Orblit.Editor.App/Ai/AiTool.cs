using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// What a tool does to the project. A read changes nothing. An edit changes the open scene, so the catalogue
/// makes it one undo step. A graph edit changes an open graph script, which has its own history, so a batch of
/// scene edits will not run it. A file tool writes the disk or swaps the open scene, so it has no undo and a
/// batch will not run it either.
/// </summary>
internal enum AiKind
{
    Read,
    Edit,
    Graph,
    File,
}

/// <summary>One thing an assistant can ask the editor to do. The schema is JSON Schema for its arguments.</summary>
internal sealed record AiTool(string Name, string Description, JsonObject Schema, AiKind Kind, Func<ToolArgs, JsonNode> Run)
{
    /// <summary>Whether the tool blocks for long, so a host that owns a UI thread must not run it there.</summary>
    public bool Slow { get; init; }
}

/// <summary>What a tool answered. A failure holds an error code and a message in plain words.</summary>
internal sealed record AiResult(bool IsError, JsonNode Content)
{
    public static AiResult Failed(string code, string message) =>
        new(true, new JsonObject { ["error"] = code, ["message"] = message });
}

/// <summary>
/// A call that cannot go ahead, with a code an assistant can act on: no_scene, not_found, bad_argument,
/// unknown_tool, refused or io. The catalogue adds internal for a failure nobody planned for. The message says what to do next.
/// </summary>
internal sealed class AiToolException(string code, string message, Exception? inner = null) : Exception(message, inner)
{
    public string Code { get; } = code;
}
