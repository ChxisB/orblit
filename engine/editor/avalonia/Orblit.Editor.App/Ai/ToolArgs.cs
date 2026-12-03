using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai;

/// <summary>The arguments of one call. Each read throws bad_argument and names the argument when it is missing or of the wrong kind.</summary>
internal sealed class ToolArgs(JsonObject json)
{
    public string Text(string name) => Optional(name) ?? throw Missing(name);

    public string? Optional(string name) => json[name] switch
    {
        null => null,
        JsonValue value when value.TryGetValue<string>(out var text) => text,
        _ => throw Wrong(name, "a string"),
    };

    public bool Flag(string name, bool fallback) => json[name] switch
    {
        null => fallback,
        JsonValue value when value.TryGetValue<bool>(out var flag) => flag,
        _ => throw Wrong(name, "true or false"),
    };

    public int? Whole(string name) => json[name] switch
    {
        null => null,
        JsonValue value when value.TryGetValue<int>(out var number) => number,
        _ => throw Wrong(name, "a whole number"),
    };

    public JsonObject Object(string name) => json[name] switch
    {
        null => throw Missing(name),
        JsonObject found => found,
        _ => throw Wrong(name, "an object"),
    };

    public JsonArray Array(string name) => json[name] switch
    {
        null => throw Missing(name),
        JsonArray found => found,
        _ => throw Wrong(name, "an array"),
    };

    static AiToolException Missing(string name) => new("bad_argument", $"The argument {name} is missing.");

    static AiToolException Wrong(string name, string kind) => new("bad_argument", $"The argument {name} must be {kind}.");
}
