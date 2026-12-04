using System.Text.Json;
using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai.Chat;

/// <summary>
/// An OpenAI model, over chat completions. A tool answers in text only, so a picture goes in a message of its own
/// right after the answers.
/// </summary>
internal sealed class OpenAiProvider(ChatChannel channel, string model) : IChatProvider
{
    public static readonly Uri Endpoint = new("https://api.openai.com/v1/chat/completions");

    public string Service => channel.Service;

    public async Task<ChatTurn> Send(IReadOnlyList<ChatMessage> messages, IReadOnlyCollection<AiTool> tools, CancellationToken token)
    {
        var body = new JsonObject
        {
            ["model"] = model,
            ["messages"] = new JsonArray([.. Wire(messages)]),
            ["tools"] = new JsonArray([.. tools.Select(Declare)]),
        };
        using var request = new HttpRequestMessage(HttpMethod.Post, Endpoint) { Content = ChatChannel.Json(body) };
        request.Headers.Authorization = new("Bearer", channel.Key);
        return Read(await channel.Post(request, token));
    }

    static JsonNode Declare(AiTool tool) => new JsonObject
    {
        ["type"] = "function",
        ["function"] = new JsonObject { ["name"] = tool.Name, ["description"] = tool.Description, ["parameters"] = tool.Schema.DeepClone() },
    };

    static IEnumerable<JsonNode> Wire(IReadOnlyList<ChatMessage> messages)
    {
        yield return new JsonObject { ["role"] = "system", ["content"] = ChatPrompt.System };
        foreach (var message in messages)
        {
            foreach (var wire in Wire(message))
            {
                yield return wire;
            }
        }
    }

    static IEnumerable<JsonNode> Wire(ChatMessage message)
    {
        switch (message.Role)
        {
            case ChatRole.User:
                yield return new JsonObject { ["role"] = "user", ["content"] = message.Text };
                break;
            case ChatRole.Assistant:
                yield return Assistant(message.Turn!);
                break;
            default:
                foreach (var wire in Results(message.Results!))
                {
                    yield return wire;
                }

                break;
        }
    }

    static JsonNode Assistant(ChatTurn turn)
    {
        var wire = new JsonObject { ["role"] = "assistant", ["content"] = turn.Text.Length > 0 ? turn.Text : null };
        if (turn.Calls.Count > 0)
        {
            wire["tool_calls"] = new JsonArray([.. turn.Calls.Select(call => (JsonNode)new JsonObject
            {
                ["id"] = call.Id,
                ["type"] = "function",
                ["function"] = new JsonObject { ["name"] = call.Name, ["arguments"] = call.Args.ToJsonString() },
            })]);
        }

        return wire;
    }

    // One message for each answer, then one message holding every picture.
    static IEnumerable<JsonNode> Results(IReadOnlyList<ToolAnswer> results)
    {
        foreach (var result in results)
        {
            yield return new JsonObject { ["role"] = "tool", ["tool_call_id"] = result.CallId, ["content"] = result.Text };
        }

        var pictures = results.Where(result => result.Image is not null).ToList();
        if (pictures.Count > 0)
        {
            var parts = new JsonArray(new JsonObject { ["type"] = "text", ["text"] = "The picture from " + string.Join(", ", pictures.Select(each => each.Name)) + "." });
            foreach (var image in pictures.Select(each => each.Image!))
            {
                parts.Add(new JsonObject { ["type"] = "image_url", ["image_url"] = new JsonObject { ["url"] = $"data:{image.MimeType};base64,{image.Data}" } });
            }

            yield return new JsonObject { ["role"] = "user", ["content"] = parts };
        }
    }

    static ChatTurn Read(JsonObject reply)
    {
        var message = (reply["choices"] as JsonArray)?.FirstOrDefault()?["message"] as JsonObject
            ?? throw new ChatException("OpenAI sent no answer.");
        var calls = (message["tool_calls"] as JsonArray ?? []).OfType<JsonObject>()
            .Select(call => new ToolRequest((string?)call["id"] ?? "", (string?)call["function"]?["name"] ?? "", Arguments((string?)call["function"]?["arguments"])));
        return new ChatTurn((string?)message["content"] ?? "", [.. calls]);
    }

    // The arguments arrive as text. A reply that was cut short is not JSON, and the tool then reports what is missing.
    static JsonObject Arguments(string? text)
    {
        try
        {
            return text is null ? [] : JsonNode.Parse(text) as JsonObject ?? [];
        }
        catch (JsonException)
        {
            return [];
        }
    }
}
