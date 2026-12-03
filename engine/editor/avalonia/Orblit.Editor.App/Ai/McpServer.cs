using System.Text.Json;
using System.Text.Json.Nodes;
using System.Text.Json.Serialization;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// Serves the catalogue as Model Context Protocol tools over lines of JSON-RPC, one message to a line. It is
/// written by hand with System.Text.Json, because the four calls a client needs are smaller than a package.
/// It never writes anything but protocol lines to the writer.
/// </summary>
internal sealed class McpServer(AiCatalogue catalogue, string version)
{
    const int ParseError = -32700;
    const int InvalidRequest = -32600;
    const int NoMethod = -32601;
    const int BadParameters = -32602;
    const int InternalError = -32603;

    // A property can hold NaN or Infinity, which plain JSON cannot write. They go out as the words NaN and Infinity.
    static readonly JsonSerializerOptions s_wire = new() { NumberHandling = JsonNumberHandling.AllowNamedFloatingPointLiterals };

    // Newest first. A client that asks for one the server does not know gets the newest.
    static readonly string[] s_versions = ["2025-06-18", "2025-03-26", "2024-11-05"];

    /// <summary>Answers each line from the reader until it ends. A line it cannot read gets an error and the loop goes on.</summary>
    public void Run(TextReader input, TextWriter output)
    {
        for (var line = input.ReadLine(); line is not null; line = input.ReadLine())
        {
            if (!string.IsNullOrWhiteSpace(line) && Handle(line) is { } answer)
            {
                output.WriteLine(answer);
                output.Flush();
            }
        }
    }

    /// <summary>The answer to one line, or null for a notification, which gets none.</summary>
    public string? Handle(string line)
    {
        JsonNode? message;
        try
        {
            message = JsonNode.Parse(line);
        }
        catch (JsonException)
        {
            return Error(null, ParseError, "The line is not JSON.");
        }
        if (message is not JsonObject request || request["method"] is not JsonValue method || !method.TryGetValue<string>(out var name))
        {
            return Error(null, InvalidRequest, "A request is a JSON object with a method.");
        }
        var id = request["id"];
        try
        {
            var result = Dispatch(name, request["params"]);
            return id is null ? null : Reply(id, result);
        }
        catch (McpError e)
        {
            return id is null ? null : Error(id, e.Code, e.Message);
        }
        // One request that breaks in a way nobody planned for must not end the server or the link.
        catch (Exception e) when (e is not OutOfMemoryException)
        {
            return id is null ? null : Error(id, InternalError, $"The request failed with {e.GetType().Name}.");
        }
    }

    JsonNode Dispatch(string method, JsonNode? parameters) => method switch
    {
        "initialize" => Initialize(parameters),
        "ping" => new JsonObject(),
        "tools/list" => List(),
        "tools/call" => CallTool(parameters),
        _ => throw new McpError(NoMethod, $"There is no method {method}."),
    };

    JsonNode Initialize(JsonNode? parameters)
    {
        var asked = parameters is JsonObject given && given["protocolVersion"] is JsonValue value && value.TryGetValue<string>(out var text) ? text : "";
        return new JsonObject
        {
            ["protocolVersion"] = s_versions.Contains(asked) ? asked : s_versions[0],
            ["capabilities"] = new JsonObject { ["tools"] = new JsonObject() },
            ["serverInfo"] = new JsonObject { ["name"] = "orblit-editor", ["version"] = version },
            ["instructions"] = "Call the guide tool first. It lists what to read before you build a scene or a script.",
        };
    }

    JsonNode List() => new JsonObject
    {
        ["tools"] = new JsonArray([.. catalogue.Tools.Select(tool => (JsonNode)new JsonObject
        {
            ["name"] = tool.Name,
            ["description"] = tool.Description,
            ["inputSchema"] = tool.Schema.DeepClone(),
        })]),
    };

    JsonNode CallTool(JsonNode? parameters)
    {
        if (parameters is not JsonObject given || given["name"] is not JsonValue value || !value.TryGetValue<string>(out var name))
        {
            throw new McpError(BadParameters, "tools/call needs the name of a tool.");
        }
        var args = given["arguments"] switch
        {
            null => new JsonObject(),
            JsonObject arguments => arguments,
            _ => throw new McpError(BadParameters, "The arguments of a call must be an object."),
        };
        var result = catalogue.Call(name, args);
        return new JsonObject { ["content"] = ContentOf(result), ["isError"] = result.IsError };
    }

    /// <summary>
    /// The content blocks of an answer: its text, and a picture as an image block when it holds one under image. The
    /// picture stays out of the text, so a client does not read a screenful of base64.
    /// </summary>
    internal static JsonArray ContentOf(AiResult result)
    {
        var picture = (result.Content as JsonObject)?["image"] as JsonObject;
        var text = picture is null
            ? result.Content
            : new JsonObject([.. ((JsonObject)result.Content).Where(property => property.Key != "image").Select(property => KeyValuePair.Create(property.Key, property.Value?.DeepClone()))]);
        var content = new JsonArray(new JsonObject { ["type"] = "text", ["text"] = text.ToJsonString(s_wire) });
        if (picture is not null)
        {
            content.Add(new JsonObject { ["type"] = "image", ["data"] = picture["data"]?.DeepClone(), ["mimeType"] = picture["mime_type"]?.DeepClone() });
        }

        return content;
    }

    static string Reply(JsonNode id, JsonNode result) =>
        new JsonObject { ["jsonrpc"] = "2.0", ["id"] = id.DeepClone(), ["result"] = result }.ToJsonString();

    static string Error(JsonNode? id, int code, string message) => new JsonObject
    {
        ["jsonrpc"] = "2.0",
        ["id"] = id?.DeepClone(),
        ["error"] = new JsonObject { ["code"] = code, ["message"] = message },
    }.ToJsonString();

    sealed class McpError(int code, string message) : Exception(message)
    {
        public int Code { get; } = code;
    }
}
