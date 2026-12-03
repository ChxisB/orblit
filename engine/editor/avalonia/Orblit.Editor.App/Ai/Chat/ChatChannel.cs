using System.Net;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai.Chat;

/// <summary>
/// Sends one request to a service and reads its JSON answer. It is the only code that touches the network, and it
/// words every failure so the chat can show it. The key is read for each request, so a key typed in Project settings
/// is used at once. It is never part of a message.
/// </summary>
internal sealed class ChatChannel(HttpClient http, string service, Func<string> key)
{
    const int ShownError = 240;

    public string Service => service;

    public string Key => key();

    /// <summary>The answer body. A refusal, a limit or a network fault becomes a <see cref="ChatException"/>.</summary>
    public async Task<JsonObject> Post(HttpRequestMessage request, CancellationToken token)
    {
        try
        {
            using var reply = await http.SendAsync(request, token);
            return Read(reply.StatusCode, await reply.Content.ReadAsStringAsync(token));
        }
        catch (HttpRequestException error)
        {
            throw new ChatException($"Could not reach {service}. Check the connection.", error);
        }
        // A timeout ends the request the same way a stop does. Only a stop that the person asked for passes through.
        catch (OperationCanceledException error) when (!token.IsCancellationRequested)
        {
            throw new ChatException($"{service} took too long to answer. Try again.", error);
        }
    }

    /// <summary>A JSON body for a request.</summary>
    public static StringContent Json(JsonNode body) => new(body.ToJsonString(), Encoding.UTF8, "application/json");

    JsonObject Read(HttpStatusCode status, string body)
    {
        if ((int)status is >= 200 and < 300)
        {
            return Parse(body) ?? throw new ChatException($"{service} sent an answer that is not JSON.");
        }

        throw new ChatException(Describe(status, body));
    }

    string Describe(HttpStatusCode status, string body) => status switch
    {
        // A service may quote part of the key it refused, so its own words are left out here.
        HttpStatusCode.Unauthorized or HttpStatusCode.Forbidden => $"{service} refused the key. Check it in Project settings, AI.",
        HttpStatusCode.TooManyRequests => $"{service} is limiting this key. {Detail(body)}".TrimEnd(),
        >= HttpStatusCode.InternalServerError => $"{service} had a problem ({(int)status}). Try again in a moment.",
        _ => $"{service} refused the request ({(int)status}). {Detail(body)}".TrimEnd(),
    };

    // Every service puts the words of a failure at error.message. The key is taken out in case the words quote it.
    string Detail(string body)
    {
        var text = (Parse(body)?["error"] as JsonObject)?["message"] is JsonValue words && words.TryGetValue<string>(out var said) ? said : "";
        var secret = Key;
        if (secret.Length > 0)
        {
            text = text.Replace(secret, "(key)", StringComparison.Ordinal);
        }

        return text.Length > ShownError ? text[..ShownError] + "..." : text;
    }

    static JsonObject? Parse(string body)
    {
        try
        {
            return JsonNode.Parse(body) as JsonObject;
        }
        catch (JsonException)
        {
            return null;
        }
    }
}
