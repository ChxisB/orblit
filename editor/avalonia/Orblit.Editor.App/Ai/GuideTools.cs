using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// The guide tool. A model that calls it first learns the editor from text that ships in the assembly, so the text
/// matches the build. The class list is asked of the engine each time, because it depends on the build.
/// </summary>
internal sealed class GuideTools(IEditorScene scene)
{
    const string ClassTopic = "classes";

    static readonly Lazy<IReadOnlyDictionary<string, string>> s_topics = new(Load);

    public IEnumerable<AiTool> All() =>
    [
        new("guide", "Teaches how to use this editor. Call it first with no topic to list the topics, then read the ones you need.", AiSchema.Of(new AiArg("topic", "string", "The topic to read. The topics are listed when left out.") { Optional = true }), AiKind.Read, Guide),
    ];

    JsonNode Guide(ToolArgs args)
    {
        var topics = s_topics.Value;
        if (args.Optional("topic") is not { } topic)
        {
            return new JsonObject { ["topics"] = new JsonArray([.. topics.Keys.Select(name => (JsonNode)name)]), ["next"] = "Call guide again with a topic to read it." };
        }
        if (!topics.TryGetValue(topic, out var text))
        {
            throw new AiToolException("bad_argument", $"There is no topic {topic}. The topics are {string.Join(", ", topics.Keys)}.");
        }
        return new JsonObject { ["topic"] = topic, ["text"] = topic == ClassTopic ? $"{text}\n\n{string.Join(", ", scene.AddableClasses())}" : text };
    }

    // The file is one markdown document. Each level two heading starts a topic named by its text.
    static IReadOnlyDictionary<string, string> Load()
    {
        using var stream = typeof(GuideTools).Assembly.GetManifestResourceStream("Guide.md")
            ?? throw new InvalidOperationException("The guide is not in the assembly.");
        using var reader = new StreamReader(stream);
        var topics = new Dictionary<string, string>();
        foreach (var part in reader.ReadToEnd().ReplaceLineEndings("\n").Split("\n## ", StringSplitOptions.RemoveEmptyEntries))
        {
            var text = part.TrimStart('#', ' ');
            var end = text.IndexOf('\n', StringComparison.Ordinal);
            topics[text[..end]] = text[(end + 1)..].Trim();
        }
        return topics;
    }
}
