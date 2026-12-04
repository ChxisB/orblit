using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai;

/// <summary>One argument of a tool. Type is a JSON Schema type. An array names the schema of its items.</summary>
internal sealed record AiArg(string Name, string Type, string Description)
{
    public bool Optional { get; init; }

    public JsonObject? Items { get; init; }

    /// <summary>The only values a string argument takes. Left out when any string is allowed.</summary>
    public IReadOnlyList<string>? Choices { get; init; }
}

/// <summary>Builds the JSON Schema of a tool's arguments, which a model reads to know what to send.</summary>
internal static class AiSchema
{
    public static JsonObject Of(params AiArg[] args)
    {
        var properties = new JsonObject();
        foreach (var arg in args)
        {
            var property = new JsonObject { ["type"] = arg.Type, ["description"] = arg.Description };
            if (arg.Items is not null)
            {
                property["items"] = arg.Items.DeepClone();
            }
            if (arg.Choices is not null)
            {
                property["enum"] = new JsonArray([.. arg.Choices.Select(choice => (JsonNode)choice)]);
            }
            properties[arg.Name] = property;
        }
        var schema = new JsonObject { ["type"] = "object", ["properties"] = properties };
        // A schema with no required arguments leaves the list out, because some services refuse an empty one.
        if (args.Any(arg => !arg.Optional))
        {
            schema["required"] = new JsonArray([.. args.Where(arg => !arg.Optional).Select(arg => (JsonNode)arg.Name)]);
        }

        return schema;
    }
}
