using System.Text.Json.Nodes;
using Orblit.Editor.App.Shell;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Ai;

// The edit tools. Each takes an action and the arguments that action reads, and runs as one graph undo step.
internal sealed partial class GraphTools
{
    const double Column = 260;

    static readonly AiArg s_function = Optional("function", "string", "The function the edit applies to. The one on show when left out.");
    static readonly AiArg s_save = Optional("save", "boolean", "Write the script to its file after the edit. False when left out.");
    static readonly AiArg s_name = Optional("name", "string", "The name the action works on.");
    static readonly AiArg s_newName = Optional("new_name", "string", "The new name, for rename.");

    static readonly Dictionary<string, Func<IGraphFile, ToolArgs, JsonNode>> s_stepActions = new()
    {
        ["add"] = AddStep,
        ["remove"] = RemoveStep,
        ["move"] = MoveStep,
        ["set"] = SetParameter,
        ["pins"] = SetPins,
    };

    static readonly Dictionary<string, Func<IGraphFile, ToolArgs, JsonNode>> s_wireActions = new()
    {
        ["connect"] = (file, args) => Wire(file, args, (source, wire) => source.Connect(wire)),
        ["disconnect"] = (file, args) => Wire(file, args, (source, wire) => source.Disconnect(wire)),
    };

    static readonly Dictionary<string, Func<IGraphFile, ToolArgs, JsonNode>> s_functionActions = new()
    {
        ["add"] = (file, args) => Declare(file, args, name => file.AddFunction(name)),
        ["remove"] = (file, args) => Declare(file, args, name => file.RemoveFunction(name)),
        ["rename"] = (file, args) => Declare(file, args, name => file.RenameFunction(name, args.Text("new_name"))),
    };

    static readonly Dictionary<string, Func<IGraphFile, ToolArgs, JsonNode>> s_variableActions = new()
    {
        ["add"] = (file, args) => Variable(file, args, name => file.AddVariable(name, TypeNumber(args.Text("type")))),
        ["remove"] = (file, args) => Variable(file, args, name => file.RemoveVariable(name)),
        ["rename"] = (file, args) => Variable(file, args, name => file.RenameVariable(name, args.Text("new_name"))),
        ["type"] = (file, args) => Variable(file, args, name => file.SetVariableType(name, TypeNumber(args.Text("type")))),
        ["default"] = (file, args) => Variable(file, args, name => file.SetVariableDefault(name, ValueText(args.Raw("value"), "value", IsQuoted(VariableOf(file, name).Default)))),
        ["exported"] = (file, args) => Variable(file, args, name => file.SetVariableExported(name, args.Flag("exported", true))),
        ["info"] = (file, args) => Variable(file, args, name => SetInfo(file, name, args)),
    };

    static readonly Dictionary<string, Func<IGraphFile, ToolArgs, JsonNode>> s_signalActions = new()
    {
        ["add"] = (file, args) => Declare(file, args, name => file.AddSignal(name)),
        ["remove"] = (file, args) => Declare(file, args, name => file.RemoveSignal(name)),
        ["rename"] = (file, args) => Declare(file, args, name => file.RenameSignal(name, args.Text("new_name"))),
        ["arguments"] = (file, args) => Declare(file, args, name => file.SetSignalArguments(name, SignalArguments(args))),
    };

    IEnumerable<AiTool> Edits() =>
    [
        Editing("graph_step", "Adds, removes, moves or changes a step of a function. add takes a kind, optional x and y, and optional parameters, and answers the step with its ports. Parameters are Variant text such as 2.5 or Vector2(1, 2). Plain text for a parameter that holds text is quoted for you. set changes one parameter. pins sets how many pins a growing step has. A function's arguments, locals, returns and description are the parameters of its entry step.", s_stepActions,
            Optional("kind", "string", "The step kind, for add. graph_steps_find lists kinds."),
            Optional("id", "integer", "The step's id, for remove, move, set and pins."),
            Optional("x", "number", "The step's x, for add and move. New steps go right of the others when left out."),
            Optional("y", "number", "The step's y, for add and move."),
            Optional("parameters", "object", "Parameter names mapped to values, for add."),
            Optional("parameter", "string", "The parameter's name, for set."),
            Optional("value", "string", "The new value, for set. A number or true or false is also taken."),
            Optional("count", "integer", "The number of pins, for pins.")),
        Editing("graph_wire", "Connects or disconnects two ports. A port is its name or its index, both as graph_read shows them. A flow wire sets the order steps run in. A data wire carries a value. An input takes one wire.", s_wireActions,
            Optional("from_step", "integer", "The id of the step the wire leaves."),
            Optional("from_port", "string", "The output port's name or index."),
            Optional("to_step", "integer", "The id of the step the wire enters."),
            Optional("to_port", "string", "The input port's name or index.")),
        Editing("graph_function", "Adds, removes or renames a function. A new function has an entry step with id 1.", s_functionActions, s_name, s_newName),
        Editing("graph_variable", "Adds, removes or changes a variable. default is Variant text, and plain text for a String variable is quoted for you. exported shows the variable in the Inspector.", s_variableActions, s_name, s_newName,
            new AiArg("type", "string", "The type, for add and type.") { Optional = true, Choices = VariantTypes.Names },
            Optional("value", "string", "The default, for default."),
            Optional("exported", "boolean", "Whether it shows in the Inspector, for exported. True when left out."),
            Optional("category", "string", "The Inspector group, for info."),
            Optional("description", "string", "The text shown on hover, for info.")),
        Editing("graph_signal", "Adds, removes or renames a signal, or sets the arguments it carries.", s_signalActions, s_name, s_newName,
            Optional("arguments", "array", "The arguments, for arguments, each with a name and a type name.", new JsonObject
            {
                ["type"] = "object",
                ["properties"] = new JsonObject
                {
                    ["name"] = new JsonObject { ["type"] = "string", ["description"] = "The argument's name." },
                    ["type"] = new JsonObject { ["type"] = "string", ["description"] = "The type's name, such as Float." },
                },
                ["required"] = new JsonArray("name", "type"),
            })),
    ];

    static AiArg Optional(string name, string type, string description, JsonObject? items = null) =>
        new(name, type, description) { Optional = true, Items = items };

    AiTool Editing(string name, string description, Dictionary<string, Func<IGraphFile, ToolArgs, JsonNode>> actions, params AiArg[] more)
    {
        AiArg[] schema =
        [
            s_path,
            s_function,
            new("action", "string", "What to do.") { Choices = [.. actions.Keys] },
            .. more,
            s_save,
        ];
        return new(name, description, AiSchema.Of(schema), AiKind.Graph, args => Edit(args, actions));
    }

    JsonNode Edit(ToolArgs args, Dictionary<string, Func<IGraphFile, ToolArgs, JsonNode>> actions)
    {
        var action = args.Text("action");
        if (!actions.TryGetValue(action, out var change))
        {
            throw new AiToolException("bad_argument", $"There is no action {action}. The actions are {string.Join(", ", actions.Keys)}.");
        }
        var file = Open(args.Text("path"));
        if (args.Optional("function") is { } name)
        {
            file.OpenFunction(Named(file.Document, name).Name);
        }
        return Atomic(file, () =>
        {
            var result = change(file, args);
            if (args.Flag("save", false))
            {
                file.Save();
            }
            return result;
        });
    }

    // One history entry for the whole call. A failure puts the script back before the group ends, so the
    // history never sees the half-made edit.
    static JsonNode Atomic(IGraphFile file, Func<JsonNode> edit)
    {
        var before = file.GetSnapshot();
        JsonNode? result = null;
        file.History.Group(() =>
        {
            try
            {
                result = edit();
            }
            catch
            {
                if (file.GetSnapshot() != before)
                {
                    file.Restore(before);
                }
                throw;
            }
        });
        return result!;
    }

    static JsonNode AddStep(IGraphFile file, ToolArgs args)
    {
        var id = file.NextStepId();
        var x = args.Number("x") ?? NextColumn(file);
        Taken(file.AddStep(id, args.Text("kind")));
        Taken(file.MoveStep(id, x, args.Number("y") ?? 0));
        var added = StepOf(file, id);
        foreach (var (parameter, value) in args.OptionalObject("parameters") ?? [])
        {
            Taken(file.SetStepParameter(id, parameter, ValueText(value, parameter, HoldsText(added, parameter))));
        }
        return StepResult(file, id);
    }

    static JsonNode RemoveStep(IGraphFile file, ToolArgs args)
    {
        var id = StepOf(file, args.RequiredWhole("id")).Id;
        Taken(file.RemoveStep(id));
        return new JsonObject { ["removed"] = id };
    }

    static JsonNode MoveStep(IGraphFile file, ToolArgs args)
    {
        var id = StepOf(file, args.RequiredWhole("id")).Id;
        Taken(file.MoveStep(id, args.RequiredNumber("x"), args.RequiredNumber("y")));
        return StepResult(file, id);
    }

    static JsonNode SetParameter(IGraphFile file, ToolArgs args)
    {
        var step = StepOf(file, args.RequiredWhole("id"));
        var parameter = args.Text("parameter");
        Taken(file.SetStepParameter(step.Id, parameter, ValueText(args.Raw("value"), parameter, HoldsText(step, parameter))));
        return StepResult(file, step.Id);
    }

    static JsonNode SetPins(IGraphFile file, ToolArgs args)
    {
        var id = StepOf(file, args.RequiredWhole("id")).Id;
        Taken(file.SetStepPins(id, args.RequiredWhole("count")));
        return StepResult(file, id);
    }

    static JsonNode Wire(IGraphFile file, ToolArgs args, Func<IGraphFile, GraphWire, GraphEditResult> edit)
    {
        var from = StepOf(file, args.RequiredWhole("from_step"));
        var to = StepOf(file, args.RequiredWhole("to_step"));
        var wire = new GraphWire(from.Id, PortIndex(from, true, args), to.Id, PortIndex(to, false, args));
        Taken(edit(file, wire));
        return GraphShapes.Wire(wire, new Dictionary<int, GraphStep> { [from.Id] = from, [to.Id] = to });
    }

    static JsonNode Declare(IGraphFile file, ToolArgs args, Func<string, GraphEditResult> edit)
    {
        var name = args.Text("name");
        Taken(edit(name));
        return new JsonObject { ["name"] = args.Optional("new_name") is { } renamed && args.Text("action") == "rename" ? renamed : name };
    }

    static JsonNode Variable(IGraphFile file, ToolArgs args, Func<string, GraphEditResult> edit)
    {
        var name = args.Text("name");
        Taken(edit(name));
        var now = args.Text("action") == "rename" ? args.Text("new_name") : name;
        return file.Document.Variables.FirstOrDefault(variable => variable.Name == now) is { } found
            ? new JsonObject { ["variable"] = GraphShapes.Variable(found) }
            : new JsonObject { ["removed"] = name };
    }

    static GraphEditResult SetInfo(IGraphFile file, string name, ToolArgs args)
    {
        var variable = VariableOf(file, name);
        return file.SetVariableInfo(name, args.Optional("category") ?? variable.Category, args.Optional("description") ?? variable.Description);
    }

    static IReadOnlyList<GraphTyped> SignalArguments(ToolArgs args) =>
    [
        .. args.Array("arguments").Select(item =>
        {
            var typed = new ToolArgs(item as JsonObject ?? throw new AiToolException("bad_argument", "Each argument needs a name and a type."));
            return new GraphTyped(typed.Text("name"), TypeNumber(typed.Text("type")));
        }),
    ];

    static JsonNode StepResult(IGraphFile file, int id) => new JsonObject { ["step"] = GraphShapes.Step(StepOf(file, id)) };

    static GraphStep StepOf(IGraphFile file, int id)
    {
        var function = file.Function ?? throw new AiToolException("not_found", "The script has no function. Add one with graph_function.");
        return function.Steps.FirstOrDefault(step => step.Id == id)
            ?? throw new AiToolException("not_found", $"There is no step {id} in {function.Name}. It has steps {string.Join(", ", function.Steps.Select(step => step.Id))}.");
    }

    static GraphVariable VariableOf(IGraphFile file, string name) =>
        file.Document.Variables.FirstOrDefault(variable => variable.Name == name)
        ?? throw new AiToolException("not_found", $"There is no variable {name}. The script has {string.Join(", ", file.Document.Variables.Select(variable => variable.Name))}.");

    // shortcut: a step with no place given goes in a row to the right of the others, so a model that places nothing
    // still gets a line a person can read. A model that wants a layout gives x and y.
    static double NextColumn(IGraphFile file) =>
        file.Function is { Steps.Count: > 0 } function ? function.Steps.Max(step => step.X) + Column : 0;

    static int PortIndex(GraphStep step, bool output, ToolArgs args)
    {
        var argument = output ? "from_port" : "to_port";
        var ports = output ? step.Outputs : step.Inputs;
        var given = args.Raw(argument)?.ToString() ?? throw new AiToolException("bad_argument", $"The argument {argument} is missing.");
        var at = ports.ToList().FindIndex(port => port.Name == given);
        if (at < 0)
        {
            at = int.TryParse(given, out var index) && index < ports.Count ? index : -1;
        }
        return at >= 0
            ? at
            : throw new AiToolException("bad_argument", $"Step {step.Id} ({step.Kind}) has no {(output ? "output" : "input")} port {given}. Its ports are {string.Join(", ", ports.Select(port => port.Name))}.");
    }

    // A new step has no parameters yet, so a text parameter is known by the type of the input it feeds as well as by its value.
    static bool HoldsText(GraphStep step, string parameter) =>
        IsQuoted(step.Parameters.GetValueOrDefault(parameter)) || step.Inputs.Any(port => port.Parameter == parameter && port.Type == StringType);

    static bool IsQuoted(string? current) => current is not null && current.StartsWith('"');

    // The engine reads Variant text. A parameter that holds text is text, so a plain string given for it is quoted.
    static string ValueText(JsonNode? value, string name, bool holdsText)
    {
        var text = value switch
        {
            JsonValue scalar when scalar.TryGetValue<string>(out var words) => words,
            JsonValue scalar => scalar.ToJsonString(),
            _ => throw new AiToolException("bad_argument", $"The value of {name} must be text, a number, or true or false. Variant text such as Vector2(1, 2) is given as a string."),
        };
        return holdsText && !text.StartsWith('"') ? VariantText.Quote(text) : text;
    }
}
