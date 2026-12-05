using System.Text.Json.Nodes;
using System.Text.RegularExpressions;
using Orblit.Editor.App.Ai;

namespace Orblit.Editor.App.Tests.Ai;

public sealed partial class GuideToolsTests
{
    readonly FakeScene _fake = new();
    readonly EditHistory _history = new(TimeProvider.System);
    readonly AiCatalogue _catalogue;

    public GuideToolsTests() => _catalogue = new AiCatalogue(new UndoableScene(_fake, _history), _history);

    AiResult Call(string arguments = "{}") => _catalogue.Call("guide", JsonNode.Parse(arguments)!.AsObject());

    JsonObject Ok(string arguments = "{}")
    {
        var result = Call(arguments);
        Assert.False(result.IsError, result.Content.ToJsonString());
        return result.Content.AsObject();
    }

    string[] Topics() => [.. Ok()["topics"]!.AsArray().Select(topic => topic!.GetValue<string>())];

    [GeneratedRegex(@"`((?:scene|entity|signal|graph|script|project)_[a-z_]+)`")]
    private static partial Regex ToolName();

    [Fact]
    public void The_guide_is_a_read_tool_in_the_catalogue()
    {
        var guide = Assert.Single(_catalogue.Tools, tool => tool.Name == "guide");

        Assert.Equal(AiKind.Read, guide.Kind);
    }

    [Fact]
    public void With_no_topic_the_guide_lists_the_topics_and_says_how_to_read_one()
    {
        var answer = Ok();

        Assert.Equal(["workflow", "scenes", "scripts", "graphs", "saving", "multiplayer", "classes"], Topics());
        Assert.Contains("topic", answer["next"]!.GetValue<string>());
    }

    [Fact]
    public void Every_listed_topic_answers_with_text()
    {
        foreach (var topic in Topics())
        {
            var answer = Ok($$"""{"topic":"{{topic}}"}""");

            Assert.Equal(topic, answer["topic"]!.GetValue<string>());
            Assert.False(string.IsNullOrWhiteSpace(answer["text"]!.GetValue<string>()), topic);
        }
    }

    [Fact]
    public void An_unknown_topic_is_refused_and_the_valid_ones_are_named()
    {
        var result = Call("""{"topic":"cooking"}""");

        Assert.True(result.IsError);
        Assert.Equal("bad_argument", result.Content["error"]!.GetValue<string>());
        Assert.Contains("workflow", result.Content["message"]!.GetValue<string>());
    }

    [Fact]
    public void The_classes_topic_lists_what_the_engine_can_add()
    {
        var text = Ok("""{"topic":"classes"}""")["text"]!.GetValue<string>();

        Assert.Contains("Camera3D", text);
        Assert.Contains("ColorRect", text);
        Assert.Contains("Timer", text);
    }

    [Fact]
    public void The_guide_states_the_facts_a_model_would_guess()
    {
        var text = string.Join('\n', Topics().Select(topic => Ok($$"""{"topic":"{{topic}}"}""")["text"]!.GetValue<string>()));

        Assert.Contains(".oscn", text);
        Assert.Contains(".ograph", text);
        Assert.Contains("entry step", text);
        Assert.Contains("quoted", text);
        Assert.Contains("scene_save", text);
    }

    [Fact]
    public void Every_tool_the_guide_names_is_in_the_catalogue()
    {
        var known = _catalogue.Tools.Select(tool => tool.Name).ToHashSet();
        var text = string.Join('\n', Topics().Select(topic => Ok($$"""{"topic":"{{topic}}"}""")["text"]!.GetValue<string>()));

        var named = ToolName().Matches(text).Select(match => match.Groups[1].Value).Distinct().ToList();

        Assert.True(named.Count > 20, "The guide should name most tools.");
        Assert.All(named, name => Assert.Contains(name, known));
    }

    [Fact]
    public void The_project_file_for_assistants_names_only_tools_in_the_catalogue()
    {
        var known = _catalogue.Tools.Select(tool => tool.Name).ToHashSet();

        var notes = Launcher.NewProject.AssistantNotes;
        var named = ToolName().Matches(notes).Select(match => match.Groups[1].Value).Distinct().ToList();

        Assert.NotEmpty(named);
        Assert.All(named, name => Assert.Contains(name, known));
        Assert.Contains("`guide`", notes);
    }
}
