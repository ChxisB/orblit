using System.Net;
using System.Text;
using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Ai.Chat;

namespace Orblit.Editor.App.Tests.Ai;

/// <summary>One request a service received: where it went, its headers, and its body as text and as JSON.</summary>
internal sealed record Sent(Uri Uri, IReadOnlyDictionary<string, string> Headers, string Text, JsonObject Body);

/// <summary>A service that answers from a queue and keeps every request, so a test reads what was sent.</summary>
internal sealed class FakeService : HttpMessageHandler
{
    readonly Queue<Func<HttpResponseMessage>> _answers = new();

    public List<Sent> Requests { get; } = [];

    public FakeService Reply(string body, HttpStatusCode status = HttpStatusCode.OK) => Queue(() =>
        new HttpResponseMessage(status) { Content = new StringContent(body, Encoding.UTF8, "application/json") });

    public FakeService Fail(Exception error) => Queue(() => throw error);

    FakeService Queue(Func<HttpResponseMessage> answer)
    {
        _answers.Enqueue(answer);
        return this;
    }

    protected override async Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken token)
    {
        var text = request.Content is null ? "" : await request.Content.ReadAsStringAsync(token);
        var headers = request.Headers.ToDictionary(header => header.Key, header => string.Join(",", header.Value), StringComparer.OrdinalIgnoreCase);
        Requests.Add(new Sent(request.RequestUri!, headers, text, text.Length == 0 ? [] : (JsonObject)JsonNode.Parse(text)!));
        token.ThrowIfCancellationRequested();
        return _answers.Dequeue()();
    }
}

/// <summary>A provider that answers each send from a list, and keeps a copy of the messages it was given.</summary>
internal sealed class FakeProvider(string service, params Func<ChatTurn>[] turns) : IChatProvider
{
    int _next;

    public string Service => service;

    public List<IReadOnlyList<ChatMessage>> Sends { get; } = [];

    public Task<ChatTurn> Send(IReadOnlyList<ChatMessage> messages, IReadOnlyCollection<AiTool> tools, CancellationToken token)
    {
        Sends.Add([.. messages]);
        token.ThrowIfCancellationRequested();
        return Task.FromResult(turns[Math.Min(_next++, turns.Length - 1)]());
    }
}

/// <summary>Tools that answer from a function and keep each call, so a test reads what the chat asked for.</summary>
internal sealed class FakeTools(Func<string, JsonObject, AiResult>? answer = null) : IChatTools
{
    public List<(string Name, JsonObject Args)> Calls { get; } = [];

    public IReadOnlyCollection<AiTool> Tools { get; } = [Tool("scene_outline")];

    public static AiTool Tool(string name) =>
        new(name, "Describes the scene.", AiSchema.Of(new AiArg("path", "string", "The path.")), AiKind.Read, _ => new JsonObject());

    public AiResult Call(string name, JsonObject args)
    {
        Calls.Add((name, args));
        return answer?.Invoke(name, args) ?? new AiResult(false, new JsonObject { ["ok"] = true });
    }
}

/// <summary>The turns a fake provider answers with: words, or a list of tool calls.</summary>
internal static class Turns
{
    public static Func<ChatTurn> Says(string text) => () => new ChatTurn(text, []);

    public static Func<ChatTurn> Calls(params (string Name, JsonObject Args)[] calls) =>
        () => new ChatTurn("", [.. calls.Select((call, at) => new ToolRequest($"c{at}", call.Name, call.Args))]);

    public static JsonObject Args(string key, string value) => new() { [key] = value };
}
