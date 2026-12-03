using System.Text.Json.Nodes;
using Orblit.Editor.App.Shell;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// The tools that read and change graph scripts. A script is named by its res:// path and stays open between calls,
/// so many edits cost one load. Each edit goes through the engine's own rules: one it refuses comes back as
/// refused with the engine's code and words, and the script is as it was. A graph script has its own undo history,
/// so these tools never touch the scene's. A host that keeps scripts open for a person gives them out by path, and
/// then the tools edit that copy and leave it open.
/// </summary>
internal sealed partial class GraphTools(IGraphFiles files, Func<string, IGraphFile>? shared = null) : IDisposable
{
    const int SearchLimit = 40;
    const int StringType = 4;

    static readonly AiArg s_path = new("path", "string", "The graph script's path under res://, ending in .ograph.");

    readonly Dictionary<string, IGraphFile> _open = [];

    public IEnumerable<AiTool> All() => Reads().Concat(Edits());

    /// <summary>Lets the engine drop its copy of every script a tool opened. An edit that was not saved is gone.</summary>
    public void Dispose()
    {
        foreach (var file in _open.Values)
        {
            file.Dispose();
        }
        _open.Clear();
    }

    IEnumerable<AiTool> Reads() =>
    [
        new("graph_list", "Lists the graph scripts of the project by path.", AiSchema.Of(), AiKind.Read, List),
        new("graph_create", "Writes a new, empty graph script that extends a class, such as Entity3D. Add a function with graph_function before steps.", AiSchema.Of(s_path, new AiArg("base_type", "string", "The class the script extends. The classes tool lists them.")), AiKind.File, Create),
        new("graph_read", "Reads a graph script: its base class, variables, signals and the name and step count of each function. Give a function to read its steps with their named ports, parameters and wires.", AiSchema.Of(s_path, new AiArg("function", "string", "The function whose steps and wires to read.") { Optional = true }), AiKind.Read, Read),
        new("graph_steps_find", "Searches the steps a function can have, by text. Say which side of a wire you hold to list only steps that fit it: output when you hold an output port and need a step to wire it into, input for a step that feeds an input port.", AiSchema.Of(s_path, new AiArg("text", "string", "Part of the step's label. Every step when left out.") { Optional = true }, new AiArg("side", "string", "The side of the wire you hold. none when left out.") { Optional = true, Choices = ["none", "input", "output"] }, new AiArg("type", "string", "The type of the value on the wire you hold. Any when left out.") { Optional = true, Choices = VariantTypes.Names }, new AiArg("sort", "string", "Whether the wire carries the order steps run in or a value. flow when left out.") { Optional = true, Choices = ["flow", "data"] }), AiKind.Read, Find),
        new("graph_check", "Asks the engine whether the script compiles. Answers every problem with its function and step, and the warnings. Call it after a run of edits.", AiSchema.Of(s_path), AiKind.Read, Check),
        new("graph_save", "Writes the open script to its file. Edits stay in memory until this runs or an edit asks to save.", AiSchema.Of(s_path), AiKind.File, Save),
    ];

    JsonNode List(ToolArgs args) => new JsonObject { ["graphs"] = new JsonArray([.. files.GraphScripts().Select(path => (JsonNode)path)]) };

    JsonNode Create(ToolArgs args)
    {
        var path = args.Text("path");
        files.CreateGraph(path, args.Text("base_type"));
        return new JsonObject { ["path"] = path };
    }

    JsonNode Read(ToolArgs args)
    {
        var document = Open(args.Text("path")).Document;
        var shape = GraphShapes.Summary(document);
        if (args.Optional("function") is { } name)
        {
            shape["function"] = GraphShapes.Function(Named(document, name));
        }
        return shape;
    }

    JsonNode Find(ToolArgs args)
    {
        var found = Open(args.Text("path")).FindSteps(
            args.Optional("text") ?? "",
            Choice(args, "side", GraphDraggedSide.None),
            args.Optional("type") is { } type ? TypeNumber(type) : 0,
            Choice(args, "sort", GraphPortSort.Flow));
        return new JsonObject
        {
            ["total"] = found.Count,
            ["steps"] = new JsonArray([.. found.Take(SearchLimit).Select(GraphShapes.Entry)]),
        };
    }

    JsonNode Check(ToolArgs args)
    {
        var document = Open(args.Text("path")).Document;
        var problems = GraphShapes.Problems(document).ToList();
        return new JsonObject
        {
            ["ok"] = problems.Count == 0,
            ["problems"] = new JsonArray([.. problems]),
            ["warnings"] = new JsonArray([.. document.Warnings.Select(GraphShapes.Warning)]),
        };
    }

    JsonNode Save(ToolArgs args)
    {
        var path = args.Text("path");
        Open(path).Save();
        return new JsonObject { ["saved"] = path };
    }

    IGraphFile Open(string path)
    {
        if (shared is not null)
        {
            return shared(path);
        }
        if (!_open.TryGetValue(path, out var file))
        {
            file = files.OpenGraph(path);
            _open[path] = file;
        }
        return file;
    }

    static GraphFunction Named(GraphDocument document, string name) =>
        document.Functions.FirstOrDefault(function => function.Name == name)
        ?? throw new AiToolException("not_found", $"There is no function {name}. The script has {string.Join(", ", document.Functions.Select(function => function.Name))}.");

    static T Choice<T>(ToolArgs args, string name, T fallback) where T : struct, Enum
    {
        var given = args.Optional(name);
        if (given is null)
        {
            return fallback;
        }
        return Enum.TryParse<T>(given, true, out var choice) && Enum.IsDefined(choice)
            ? choice
            : throw new AiToolException("bad_argument", $"{given} is not a choice for {name}. The choices are {string.Join(", ", Enum.GetNames<T>().Select(option => option.ToLowerInvariant()))}.");
    }

    static int TypeNumber(string name)
    {
        var at = VariantTypes.Names.ToList().FindIndex(known => known.Equals(name, StringComparison.OrdinalIgnoreCase));
        return at >= 0
            ? at
            : throw new AiToolException("bad_argument", $"{name} is not a type name. The names are {string.Join(", ", VariantTypes.Names)}.");
    }

    // An edit the engine refused changed nothing, so the message is all there is to hand back.
    static void Taken(GraphEditResult result)
    {
        if (!result.Ok)
        {
            throw new AiToolException("refused", $"{result.Reason} (engine code {result.Code})");
        }
    }
}
