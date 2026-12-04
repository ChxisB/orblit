using System.Text.Json;
using System.Text.Json.Nodes;
using System.Text.Json.Serialization;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// What a tool does to the project. A read changes nothing. An edit changes the open scene, so the catalog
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
    // A property can hold NaN or Infinity, which plain JSON cannot write. They go out as the words NaN and Infinity.
    static readonly JsonSerializerOptions s_wire = new() { NumberHandling = JsonNumberHandling.AllowNamedFloatingPointLiterals };

    public static AiResult Failed(string code, string message) =>
        new(true, new JsonObject { ["error"] = code, ["message"] = message });

    /// <summary>
    /// The answer as text, and the picture it holds under image, as an object with mime_type and data. The picture stays
    /// out of the text, so a reader does not take a screenful of base64 for words.
    /// </summary>
    public (string Text, JsonObject? Picture) Parts()
    {
        if (Content is not JsonObject answer || answer["image"] is not JsonObject picture)
        {
            return (Content.ToJsonString(s_wire), null);
        }

        var rest = new JsonObject([.. answer.Where(property => property.Key != "image").Select(property => KeyValuePair.Create(property.Key, property.Value?.DeepClone()))]);
        return (rest.ToJsonString(s_wire), picture);
    }
}

/// <summary>
/// A call that cannot go ahead, with a code an assistant can act on: no_scene, not_found, bad_argument,
/// unknown_tool, refused or io. The catalog adds internal for a failure nobody planned for. The message says what to do next.
/// </summary>
internal sealed class AiToolException(string code, string message, Exception? inner = null) : Exception(message, inner)
{
    public string Code { get; } = code;
}
