using System.Text.Json.Nodes;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// Writes graph script parts as the JSON an assistant reads. Keys are snake case, a type is its name and a wire
/// names its ports, so what a read shows can be given back to a wire tool as it is.
/// </summary>
internal static class GraphShapes
{
    public static JsonObject Summary(GraphDocument document)
    {
        var shape = new JsonObject { ["base_type"] = document.BaseType };
        if (document.Error.Length > 0)
        {
            shape["error"] = document.Error;
        }
        shape["variables"] = new JsonArray([.. document.Variables.Select(Variable)]);
        shape["signals"] = new JsonArray([.. document.Signals.Select(Signal)]);
        shape["functions"] = new JsonArray([.. document.Functions.Select(FunctionHead)]);
        return shape;
    }

    public static JsonObject Function(GraphFunction function)
    {
        var steps = function.Steps.ToDictionary(step => step.Id);
        var shape = FunctionHead(function);
        shape["steps"] = new JsonArray([.. function.Steps.Select(Step)]);
        shape["wires"] = new JsonArray([.. function.Wires.Select(wire => Wire(wire, steps))]);
        shape["frames"] = new JsonArray([.. function.Frames.Select(Frame)]);
        return shape;
    }

    public static JsonObject Step(GraphStep step)
    {
        var shape = new JsonObject
        {
            ["id"] = step.Id,
            ["kind"] = step.Kind,
            ["x"] = step.X,
            ["y"] = step.Y,
            ["parameters"] = new JsonObject([.. step.Parameters.Select(pair => KeyValuePair.Create(pair.Key, (JsonNode?)pair.Value))]),
            ["inputs"] = Ports(step.Inputs),
            ["outputs"] = Ports(step.Outputs),
        };
        if (!step.Known)
        {
            shape["known"] = false;
        }
        if (step.Problem.Length > 0)
        {
            shape["problem"] = step.Problem;
        }
        if (step.Growth.Side != GraphGrowthSide.None)
        {
            shape["growth"] = new JsonObject
            {
                ["side"] = Lower(step.Growth.Side),
                ["minimum"] = step.Growth.Minimum,
                ["count"] = step.Growth.Count,
                ["maximum"] = step.Growth.Maximum,
            };
        }
        return shape;
    }

    public static JsonObject Entry(GraphStepEntry entry) => new()
    {
        ["kind"] = entry.Kind,
        ["group"] = entry.Group,
        ["label"] = entry.Label,
        ["parameters"] = new JsonObject([.. entry.Parameters.Select(pair => KeyValuePair.Create(pair.Key, (JsonNode?)pair.Value))]),
        ["inputs"] = Ports(entry.Inputs),
        ["outputs"] = Ports(entry.Outputs),
    };

    public static JsonObject Warning(GraphWarning warning) => new()
    {
        ["kind"] = warning.Kind,
        ["function"] = warning.Function,
        ["step"] = warning.Step,
        ["name"] = warning.Name,
        ["text"] = warning.Text,
    };

    public static JsonObject Typed(GraphTyped typed) => new() { ["name"] = typed.Name, ["type"] = VariantTypes.NameOf(typed.Type) };

    /// <summary>Every reason the script does not compile: the file's own error, a function's and each step's.</summary>
    public static IEnumerable<JsonNode> Problems(GraphDocument document)
    {
        if (document.Error.Length > 0)
        {
            yield return new JsonObject { ["problem"] = document.Error };
        }
        foreach (var function in document.Functions)
        {
            if (function.Error.Length > 0)
            {
                yield return new JsonObject { ["function"] = function.Name, ["problem"] = function.Error };
            }
            foreach (var step in function.Steps.Where(step => step.Problem.Length > 0))
            {
                yield return new JsonObject { ["function"] = function.Name, ["step"] = step.Id, ["kind"] = step.Kind, ["problem"] = step.Problem };
            }
        }
    }

    static JsonObject FunctionHead(GraphFunction function)
    {
        var shape = new JsonObject { ["name"] = function.Name, ["steps"] = function.Steps.Count };
        if (function.Error.Length > 0)
        {
            shape["error"] = function.Error;
        }
        return shape;
    }

    public static JsonObject Variable(GraphVariable variable) => new()
    {
        ["name"] = variable.Name,
        ["type"] = VariantTypes.NameOf(variable.Type),
        ["default"] = variable.Default,
        ["exported"] = variable.Exported,
        ["category"] = variable.Category,
        ["description"] = variable.Description,
    };

    static JsonObject Signal(GraphSignal signal) => new()
    {
        ["name"] = signal.Name,
        ["arguments"] = new JsonArray([.. signal.Arguments.Select(Typed)]),
    };

    static JsonObject Frame(GraphFrame frame) => new()
    {
        ["id"] = frame.Id,
        ["title"] = frame.Title,
        ["x"] = frame.X,
        ["y"] = frame.Y,
        ["width"] = frame.Width,
        ["height"] = frame.Height,
        ["collapsed"] = frame.Collapsed,
    };

    static JsonArray Ports(IReadOnlyList<GraphPort> ports) => new([.. ports.Select(Port)]);

    static JsonObject Port(GraphPort port, int index)
    {
        var shape = new JsonObject
        {
            ["index"] = index,
            ["name"] = port.Name,
            ["sort"] = Lower(port.Sort),
            ["type"] = VariantTypes.NameOf(port.Type),
        };
        if (port.Parameter.Length > 0)
        {
            shape["parameter"] = port.Parameter;
        }
        if (port.Optional)
        {
            shape["optional"] = true;
        }
        return shape;
    }

    public static JsonObject Wire(GraphWire wire, Dictionary<int, GraphStep> steps) => new()
    {
        ["from_step"] = wire.FromStep,
        ["from_port"] = steps.GetValueOrDefault(wire.FromStep)?.Outputs.ElementAtOrDefault(wire.FromPort)?.Name ?? wire.FromPort.ToString(),
        ["to_step"] = wire.ToStep,
        ["to_port"] = steps.GetValueOrDefault(wire.ToStep)?.Inputs.ElementAtOrDefault(wire.ToPort)?.Name ?? wire.ToPort.ToString(),
    };

    static string Lower<T>(T value) where T : Enum => value.ToString().ToLowerInvariant();
}
