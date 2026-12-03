using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai.Chat;

/// <summary>What the chat needs of the tools: their list and one call. It is declared here, beside the one class that calls it.</summary>
internal interface IChatTools
{
    IReadOnlyCollection<AiTool> Tools { get; }

    AiResult Call(string name, JsonObject args);
}

internal enum ChatLineKind
{
    Person,
    Assistant,
    Tool,
    Notice,
    Fault,
}

/// <summary>One line the chat shows. For a tool line, Ok says whether the tool did its work.</summary>
internal sealed record ChatLine(ChatLineKind Kind, string Text, bool Ok = true);

/// <summary>
/// One conversation with a language model that builds in the editor. It sends the messages, runs each tool the
/// model asks for and sends the answers back, until the model answers in words. Nothing is written to disk. A change
/// that undo cannot bring back waits for the person's yes.
/// </summary>
internal sealed class ChatSession(Func<IChatProvider> provider, Func<IChatTools> tools)
{
    public const int StepLimit = 25;

    // Scene and graph edits are one undo step each. These write over a script, make a file or change a setting, which
    // undo cannot bring back. A save writes what the person already sees, so it goes straight through.
    static readonly HashSet<string> s_asks = ["script_write", "script_patch", "script_create", "graph_create", "scene_create"];

    static readonly string[] s_targets = ["action", "path", "scene", "name"];

    readonly List<ChatMessage> _messages = [];
    readonly List<ChatLine> _lines = [];
    string? _service;

    public IReadOnlyList<ChatLine> Lines => _lines;

    public bool Busy { get; private set; }

    /// <summary>Raised when a line is added or the chat is cleared or its busy state changes. It runs on the thread that called.</summary>
    public event Action? Changed;

    /// <summary>Starts again with nothing said. A chat that is answering is left alone.</summary>
    public void Clear()
    {
        if (Busy)
        {
            return;
        }

        _messages.Clear();
        _lines.Clear();
        _service = null;
        Changed?.Invoke();
    }

    /// <summary>
    /// Says the words to the model and carries on until it answers. The confirm function gets a plain line for a change
    /// that needs a yes, and answers whether it was given. A failure is a line in the chat and never an exception.
    /// </summary>
    public async Task Send(string text, Func<string, Task<bool>> confirm, CancellationToken token)
    {
        if (Busy || text.Trim().Length == 0)
        {
            return;
        }

        Busy = true;
        Add(ChatLineKind.Person, text);
        try
        {
            var model = provider();
            Begin(model.Service);
            _messages.Add(ChatMessage.FromPerson(text));
            await Converse(model, confirm, token);
        }
        catch (ChatException error)
        {
            Add(ChatLineKind.Fault, error.Message);
        }
        // A timeout is a ChatException, so only a stop that the person asked for ends here.
        catch (OperationCanceledException) when (token.IsCancellationRequested)
        {
            Add(ChatLineKind.Notice, "Stopped.");
        }
        // A reply of an unexpected shape must end the turn in a line, because the view calls this from an event handler.
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            Add(ChatLineKind.Fault, $"The chat stopped on an unexpected error. {error.Message}");
        }
        finally
        {
            Busy = false;
            Changed?.Invoke();
        }
    }

    // A service reads only the messages it wrote itself, so a new service starts a new conversation.
    void Begin(string service)
    {
        if (_service is not null && _service != service)
        {
            _messages.Clear();
            Add(ChatLineKind.Notice, $"New conversation with {service}. It has not seen the messages above.");
        }

        _service = service;
    }

    async Task Converse(IChatProvider model, Func<string, Task<bool>> confirm, CancellationToken token)
    {
        var catalog = tools();
        for (var step = 0; step < StepLimit; step++)
        {
            var turn = await model.Send(_messages, catalog.Tools, token);
            if (turn.Text.Length == 0 && turn.Calls.Count == 0)
            {
                // A service refuses an empty reply when it comes back in the history, so it is not kept.
                Add(ChatLineKind.Notice, $"{model.Service} sent no words.");
                return;
            }

            if (turn.Text.Length > 0)
            {
                Add(ChatLineKind.Assistant, turn.Text);
            }

            if (turn.Calls.Count == 0)
            {
                _messages.Add(ChatMessage.FromModel(turn));
                return;
            }

            // The turn and its answers go in together. A throw while asking leaves no call without an answer.
            var answers = await Respond(catalog, turn.Calls, confirm, token);
            _messages.Add(ChatMessage.FromModel(turn));
            _messages.Add(ChatMessage.FromTools(answers));
            token.ThrowIfCancellationRequested();
        }

        Add(ChatLineKind.Notice, $"Stopped after {StepLimit} steps. Say continue to go on.");
    }

    // Every call gets an answer, even after a stop, because a service refuses a history with a call that has none.
    async Task<List<ToolAnswer>> Respond(IChatTools catalog, IReadOnlyList<ToolRequest> calls, Func<string, Task<bool>> confirm, CancellationToken token)
    {
        var results = new List<ToolAnswer>();
        foreach (var call in calls)
        {
            results.Add(await Run(catalog, call, confirm, token));
        }

        return results;
    }

    async Task<ToolAnswer> Run(IChatTools catalog, ToolRequest call, Func<string, Task<bool>> confirm, CancellationToken token)
    {
        if (token.IsCancellationRequested)
        {
            return Declined(call, "stopped", "The person stopped the chat before this ran.");
        }

        if (Asks(call) && !await confirm(Describe(call)))
        {
            return Declined(call, "refused", "The person declined this change.");
        }

        var result = await Call(catalog, call);
        Add(ChatLineKind.Tool, result.IsError ? $"{call.Name}: {Message(result)}" : call.Name, !result.IsError);
        return Wire(call, result);
    }

    // A tool may wait for the interface thread or draw a picture, so it never runs on the thread that shows the chat. A
    // call with no answer would make every service refuse the history from then on, so a throw becomes a failed answer.
    static async Task<AiResult> Call(IChatTools catalog, ToolRequest call)
    {
        try
        {
            return await Task.Run(() => catalog.Call(call.Name, call.Args), CancellationToken.None);
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            return AiResult.Failed("internal", $"{call.Name} failed with {error.GetType().Name}. {error.Message}");
        }
    }

    ToolAnswer Declined(ToolRequest call, string code, string message)
    {
        Add(ChatLineKind.Tool, $"{call.Name}: {message}", false);
        return Wire(call, AiResult.Failed(code, message));
    }

    static ToolAnswer Wire(ToolRequest call, AiResult result)
    {
        var (text, picture) = result.Parts();
        var image = picture is null ? null : new ChatImage(Text(picture, "mime_type"), Text(picture, "data"));
        return new ToolAnswer(call.Id, call.Name, text, result.IsError, image);
    }

    static string Message(AiResult result) => result.Content is JsonObject answer ? Text(answer, "message") : "";

    static bool Asks(ToolRequest call) =>
        s_asks.Contains(call.Name) || (call.Name == "project_settings" && Text(call.Args, "action") is "set" or "reset");

    // What the person is asked to allow: the tool, then what it works on. The text it would write is not shown.
    static string Describe(ToolRequest call) =>
        string.Join(' ', s_targets.Select(key => Text(call.Args, key)).Where(text => text.Length > 0).Prepend(call.Name));

    static string Text(JsonObject values, string key) =>
        values[key] is JsonValue value && value.TryGetValue<string>(out var text) ? text : "";

    void Add(ChatLineKind kind, string text, bool ok = true)
    {
        _lines.Add(new ChatLine(kind, text, ok));
        Changed?.Invoke();
    }
}
