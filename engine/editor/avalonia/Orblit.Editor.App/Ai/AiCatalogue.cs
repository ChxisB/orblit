using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai.Chat;
using Orblit.Editor.App.Shell;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// Every tool an assistant can call, behind one entry point. The headless server, the live link and the chat all
/// call it, so a tool behaves the same from each. It makes each edit one undo step and takes back a failed one.
/// </summary>
internal sealed class AiCatalogue : IChatTools, IDisposable
{
    // A first draw starts an engine and loads the project, which takes a few seconds on a slow disk.
    static readonly TimeSpan RenderLimit = TimeSpan.FromSeconds(30);

    readonly Dictionary<string, AiTool> _tools;
    readonly EditHistory _history;
    readonly GraphTools _graphs;
    readonly Func<AiTool, Func<AiResult>, AiResult> _onOwner;
    readonly Func<bool> _sceneEdited;
    volatile bool _closed;
    volatile bool _unsaved;

    /// <param name="scene">The scene the tools read and change.</param>
    /// <param name="history">Where each edit becomes one undo step.</param>
    /// <param name="host">What a host with a window gives the catalog. A host with none leaves it out.</param>
    public AiCatalogue(IEditorScene scene, EditHistory history, AiHost? host = null)
    {
        _history = history;
        _onOwner = host?.OnOwner ?? ((_, work) => work());
        _sceneEdited = host?.SceneEdited ?? (() => _unsaved);
        _graphs = new GraphTools(scene, host?.OpenGraph);
        _tools = new GuideTools(scene).All()
            .Concat(new SceneTools(scene).All())
            .Concat(_graphs.All())
            .Concat(new ScriptTools(scene).All())
            .Concat(new ProjectTools(scene).All())
            .Concat(new RenderTools(scene, new SceneRender(host?.Runner ?? new EngineProcess(), RenderLimit), new OpenScene(_sceneEdited, SaveOpenScene)).All())
            .Append(BatchTool())
            .ToDictionary(tool => tool.Name);
    }

    /// <summary>Drops the graph scripts the tools opened. An edit that was not saved is gone.</summary>
    public void Dispose()
    {
        _closed = true;
        _graphs.Dispose();
    }

    public IReadOnlyCollection<AiTool> Tools => _tools.Values;

    /// <summary>Raised after each call with the tool's name and whether it worked. It never carries the arguments or the answer. It runs on the thread that called.</summary>
    public event Action<string, bool>? Called;

    /// <summary>Runs one tool. A failure comes back as an error result and never as an exception.</summary>
    public AiResult Call(string name, JsonObject args)
    {
        var result = _tools.TryGetValue(name, out var tool) && !tool.Slow
            ? _onOwner(tool, () => Guarded(name, args))
            : Guarded(name, args);
        Called?.Invoke(name, !result.IsError);
        return result;
    }

    AiResult Guarded(string name, JsonObject args)
    {
        // A call can wait on the interface thread while the editor closes, and by then the engine is gone.
        if (_closed)
        {
            return AiResult.Failed("refused", "The editor is closing.");
        }
        try
        {
            return new AiResult(false, Run(Find(name), new ToolArgs(args)));
        }
        catch (AiToolException e)
        {
            return AiResult.Failed(e.Code, e.Message);
        }
        // One broken tool must not end the server or the editor that called it.
        catch (Exception e) when (e is not OutOfMemoryException)
        {
            return AiResult.Failed("internal", $"{name} failed with {e.GetType().Name}. {e.Message}");
        }
    }

    AiTool Find(string name) => _tools.TryGetValue(name, out var tool)
        ? tool
        : throw new AiToolException("unknown_tool", $"There is no tool named {name}. The tool list has the names.");

    JsonNode Run(AiTool tool, ToolArgs args)
    {
        if (tool.Kind != AiKind.Edit)
        {
            var answer = Invoke(tool, args);
            Track(tool);
            return answer;
        }
        try
        {
            var result = Invoke(tool, args);
            _history.Commit($"AI: {tool.Name}");
            _unsaved = true;
            return result;
        }
        catch
        {
            _history.Cancel();
            throw;
        }
    }

    // Edits the tools made stay unsaved until a save, and a scene that opens starts with none.
    void Track(AiTool tool)
    {
        if (tool.Name is "scene_save" or "scene_open" or "scene_create")
        {
            _unsaved = false;
        }
    }

    // The tool that calls this runs apart from the owner thread, so the save goes through it like any other call.
    void SaveOpenScene()
    {
        var saved = _onOwner(Find("scene_save"), () => Guarded("scene_save", new JsonObject()));
        if (saved.IsError)
        {
            var failure = (JsonObject)saved.Content;
            throw new AiToolException((string?)failure["error"] ?? "internal", $"The scene could not be saved first. {(string?)failure["message"]}");
        }
    }

    // The scene and the engine report a refused edit as an exception. Each kind gets a code an assistant can act on.
    static JsonNode Invoke(AiTool tool, ToolArgs args)
    {
        try
        {
            return tool.Run(args);
        }
        catch (ArgumentException e)
        {
            throw new AiToolException("bad_argument", Plain(e), e);
        }
        catch (InvalidOperationException e)
        {
            throw new AiToolException("refused", e.Message, e);
        }
        catch (IOException e)
        {
            throw new AiToolException("io", e.Message, e);
        }
    }

    static string Plain(ArgumentException e) =>
        e.ParamName is { } name ? e.Message.Replace($" (Parameter '{name}')", "") : e.Message;

    AiTool BatchTool() => new(
        "batch",
        "Runs calls in order as one undo step. If one fails, every call before it is taken back. Scene file tools, graph script tools and nested batches are refused, because a graph script has its own undo history.",
        AiSchema.Of(new AiArg("calls", "array", "The calls to run, each with a tool name and its args.")
        {
            Items = new JsonObject
            {
                ["type"] = "object",
                ["properties"] = new JsonObject
                {
                    ["tool"] = new JsonObject { ["type"] = "string", ["description"] = "The tool's name." },
                    ["args"] = new JsonObject { ["type"] = "object", ["description"] = "The tool's arguments." },
                },
                ["required"] = new JsonArray("tool"),
            },
        }),
        AiKind.Edit,
        RunBatch);

    JsonNode RunBatch(ToolArgs args)
    {
        var results = new JsonArray();
        var calls = args.Array("calls");
        for (var at = 0; at < calls.Count; at++)
        {
            var call = calls[at] as JsonObject
                ?? throw new AiToolException("bad_argument", $"Call {at + 1} must be an object with a tool and args.");
            var name = new ToolArgs(call).Text("tool");
            try
            {
                var inner = call["args"] switch
                {
                    null => new JsonObject(),
                    JsonObject given => given,
                    _ => throw new AiToolException("bad_argument", "The args of a call must be an object."),
                };
                results.Add(new JsonObject { ["tool"] = name, ["result"] = Invoke(InBatch(name), new ToolArgs(inner)) });
            }
            catch (AiToolException e)
            {
                throw new AiToolException(e.Code, $"Call {at + 1} ({name}) failed and the batch was taken back. {e.Message}", e);
            }
        }
        return new JsonObject { ["results"] = results };
    }

    AiTool InBatch(string name)
    {
        var tool = Find(name);
        if (tool.Slow)
        {
            throw new AiToolException("refused", $"{name} cannot run inside a batch, because it runs apart from the editor.");
        }
        return tool.Kind is AiKind.File or AiKind.Graph || tool.Name == "batch"
            ? throw new AiToolException("refused", $"{name} cannot run inside a batch, because it cannot be taken back.")
            : tool;
    }
}
