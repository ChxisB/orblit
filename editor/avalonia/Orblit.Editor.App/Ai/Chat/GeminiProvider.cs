using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai.Chat;

/// <summary>
/// A Gemini model, over generateContent. The tool schemas go as JSON Schema, so an object with free-form properties
/// stays as it is. The reply goes back as the service sent it, which keeps the signatures of its thoughts.
/// </summary>
internal sealed class GeminiProvider(ChatChannel channel, string model) : IChatProvider
{
    public const string Host = "https://generativelanguage.googleapis.com";

    public string Service => channel.Service;

    public async Task<ChatTurn> Send(IReadOnlyList<ChatMessage> messages, IReadOnlyCollection<AiTool> tools, CancellationToken token)
    {
        var body = new JsonObject
        {
            ["systemInstruction"] = new JsonObject { ["parts"] = new JsonArray(new JsonObject { ["text"] = ChatPrompt.System }) },
            ["contents"] = new JsonArray([.. messages.Select(Wire)]),
            ["tools"] = new JsonArray(new JsonObject { ["functionDeclarations"] = new JsonArray([.. tools.Select(Declare)]) }),
        };
        // The key is a header and never part of the address, so no log of an address can hold it.
        using var request = new HttpRequestMessage(HttpMethod.Post, $"{Host}/v1beta/models/{Uri.EscapeDataString(model)}:generateContent") { Content = ChatChannel.Json(body) };
        request.Headers.Add("x-goog-api-key", channel.Key);
        return Read(await channel.Post(request, token));
    }

    static JsonNode Declare(AiTool tool) => new JsonObject
    {
        ["name"] = tool.Name,
        ["description"] = tool.Description,
        ["parametersJsonSchema"] = tool.Schema.DeepClone(),
    };

    static JsonNode Wire(ChatMessage message) => message.Role switch
    {
        ChatRole.User => Content("user", new JsonObject { ["text"] = message.Text }),
        ChatRole.Assistant => new JsonObject { ["role"] = "model", ["parts"] = Parts(message.Turn!) },
        _ => new JsonObject { ["role"] = "user", ["parts"] = new JsonArray([.. message.Results!.Select(Answer).Concat(Pictures(message.Results!))]) },
    };

    static JsonObject Content(string role, JsonNode part) => new() { ["role"] = role, ["parts"] = new JsonArray(part) };

    // The service's own parts when there are some. A turn built in code has only its text and calls.
    static JsonNode Parts(ChatTurn turn)
    {
        if (turn.Echo is not null)
        {
            return turn.Echo.DeepClone();
        }

        var parts = new JsonArray();
        if (turn.Text.Length > 0)
        {
            parts.Add(new JsonObject { ["text"] = turn.Text });
        }

        foreach (var call in turn.Calls)
        {
            parts.Add(new JsonObject { ["functionCall"] = new JsonObject { ["name"] = call.Name, ["args"] = call.Args.DeepClone() } });
        }

        return parts;
    }

    // An answer is matched to its call by name and by order, because a call has no id.
    static JsonNode Answer(ToolAnswer result) => new JsonObject
    {
        ["functionResponse"] = new JsonObject
        {
            ["name"] = result.Name,
            ["response"] = new JsonObject { [result.IsError ? "error" : "result"] = result.Text },
        },
    };

    static IEnumerable<JsonNode> Pictures(IReadOnlyList<ToolAnswer> results) =>
        results.Where(result => result.Image is not null).Select(result => (JsonNode)new JsonObject
        {
            ["inlineData"] = new JsonObject { ["mimeType"] = result.Image!.MimeType, ["data"] = result.Image.Data },
        });

    static ChatTurn Read(JsonObject reply)
    {
        if ((reply["promptFeedback"] as JsonObject)?["blockReason"] is JsonValue reason)
        {
            throw new ChatException($"Gemini refused the request ({reason}).");
        }

        var parts = ((reply["candidates"] as JsonArray)?.FirstOrDefault()?["content"] as JsonObject)?["parts"] as JsonArray ?? [];
        var shown = parts.OfType<JsonObject>().Where(part => part["thought"]?.GetValue<bool>() != true).ToList();
        var text = string.Concat(shown.Select(part => (string?)part["text"]));
        var calls = shown.Where(part => part["functionCall"] is JsonObject)
            .Select((part, at) => new ToolRequest($"call_{at}", (string?)part["functionCall"]!["name"] ?? "", part["functionCall"]!["args"] as JsonObject ?? []));
        return new ChatTurn(text, [.. calls], parts.DeepClone());
    }
}
