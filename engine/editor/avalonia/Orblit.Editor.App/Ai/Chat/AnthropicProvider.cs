using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai.Chat;

/// <summary>Claude, over the Messages API. The reply goes back as the service sent it, so its thinking is kept.</summary>
internal sealed class AnthropicProvider(ChatChannel channel, string model) : IChatProvider
{
    public static readonly Uri Endpoint = new("https://api.anthropic.com/v1/messages");

    const string Version = "2023-06-01";

    // A script or a long scene can run to several thousand tokens in one reply.
    const int MaxTokens = 8192;

    public string Service => channel.Service;

    public async Task<ChatTurn> Send(IReadOnlyList<ChatMessage> messages, IReadOnlyCollection<AiTool> tools, CancellationToken token)
    {
        var body = new JsonObject
        {
            ["model"] = model,
            ["max_tokens"] = MaxTokens,
            ["system"] = ChatPrompt.System,
            ["tools"] = new JsonArray([.. tools.Select(Declare)]),
            ["messages"] = new JsonArray([.. messages.Select(Wire)]),
        };
        using var request = new HttpRequestMessage(HttpMethod.Post, Endpoint) { Content = ChatChannel.Json(body) };
        request.Headers.Add("x-api-key", channel.Key);
        request.Headers.Add("anthropic-version", Version);
        return Read(await channel.Post(request, token));
    }

    static JsonNode Declare(AiTool tool) => new JsonObject
    {
        ["name"] = tool.Name,
        ["description"] = tool.Description,
        ["input_schema"] = tool.Schema.DeepClone(),
    };

    static JsonNode Wire(ChatMessage message) => message.Role switch
    {
        ChatRole.User => new JsonObject { ["role"] = "user", ["content"] = message.Text },
        ChatRole.Assistant => new JsonObject { ["role"] = "assistant", ["content"] = Blocks(message.Turn!) },
        _ => new JsonObject { ["role"] = "user", ["content"] = new JsonArray([.. message.Results!.Select(Result)]) },
    };

    // The service's own blocks when there are some. A turn built in code has only its text and calls.
    static JsonNode Blocks(ChatTurn turn)
    {
        if (turn.Echo is not null)
        {
            return turn.Echo.DeepClone();
        }

        var blocks = new JsonArray();
        if (turn.Text.Length > 0)
        {
            blocks.Add(new JsonObject { ["type"] = "text", ["text"] = turn.Text });
        }

        foreach (var call in turn.Calls)
        {
            blocks.Add(new JsonObject { ["type"] = "tool_use", ["id"] = call.Id, ["name"] = call.Name, ["input"] = call.Args.DeepClone() });
        }

        return blocks;
    }

    static JsonNode Result(ToolAnswer result)
    {
        var content = new JsonArray(new JsonObject { ["type"] = "text", ["text"] = result.Text });
        if (result.Image is { } image)
        {
            content.Add(new JsonObject
            {
                ["type"] = "image",
                ["source"] = new JsonObject { ["type"] = "base64", ["media_type"] = image.MimeType, ["data"] = image.Data },
            });
        }

        return new JsonObject { ["type"] = "tool_result", ["tool_use_id"] = result.CallId, ["content"] = content, ["is_error"] = result.IsError };
    }

    static ChatTurn Read(JsonObject reply)
    {
        var blocks = reply["content"] as JsonArray ?? [];
        var text = string.Concat(blocks.OfType<JsonObject>().Where(block => (string?)block["type"] == "text").Select(block => (string?)block["text"]));
        var calls = blocks.OfType<JsonObject>().Where(block => (string?)block["type"] == "tool_use")
            .Select(block => new ToolRequest((string?)block["id"] ?? "", (string?)block["name"] ?? "", block["input"] as JsonObject ?? []))
            .ToList();
        // A reply cut off at the limit can end inside a call, and that call would run with half its arguments.
        if ((string?)reply["stop_reason"] == "max_tokens" && calls.Count > 0)
        {
            throw new ChatException("The reply was cut off before it finished. Ask for a smaller change.");
        }

        return new ChatTurn(text, calls, blocks.DeepClone());
    }
}
