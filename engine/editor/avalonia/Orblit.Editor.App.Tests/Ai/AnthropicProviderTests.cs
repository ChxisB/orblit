using System.Net;
using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai.Chat;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class AnthropicProviderTests
{
    const string Key = "sk-ant-secret";

    readonly FakeService _service = new();

    AnthropicProvider Provider() => new(new ChatChannel(new HttpClient(_service), "Claude", () => Key), "claude-test");

    Task<ChatTurn> Ask(params ChatMessage[] messages) => Provider().Send(messages, [FakeTools.Tool("scene_outline")], default);

    const string ToolReply = """
        {"content":[
          {"type":"thinking","thinking":"hm","signature":"abc"},
          {"type":"text","text":"I will look."},
          {"type":"tool_use","id":"toolu_1","name":"scene_outline","input":{"path":"a"}}]}
        """;

    [Fact]
    public async Task A_request_names_the_model_the_prompt_and_every_tool_and_keeps_the_key_in_a_header()
    {
        _service.Reply("""{"content":[{"type":"text","text":"Hello"}]}""");

        await Ask(ChatMessage.FromPerson("hi"));

        var request = Assert.Single(_service.Requests);
        Assert.Equal(AnthropicProvider.Endpoint, request.Uri);
        Assert.Equal(Key, request.Headers["x-api-key"]);
        Assert.Equal("2023-06-01", request.Headers["anthropic-version"]);
        Assert.Equal("claude-test", (string)request.Body["model"]!);
        Assert.Equal(ChatPrompt.System, (string)request.Body["system"]!);
        Assert.Equal("scene_outline", (string)request.Body["tools"]![0]!["name"]!);
        Assert.Equal("object", (string)request.Body["tools"]![0]!["input_schema"]!["type"]!);
        Assert.Equal("user", (string)request.Body["messages"]![0]!["role"]!);
        Assert.Equal("hi", (string)request.Body["messages"]![0]!["content"]!);
        Assert.DoesNotContain(Key, request.Uri + request.Text);
    }

    [Fact]
    public async Task A_reply_gives_its_words_its_calls_and_its_own_blocks()
    {
        _service.Reply(ToolReply);

        var turn = await Ask(ChatMessage.FromPerson("hi"));

        Assert.Equal("I will look.", turn.Text);
        var call = Assert.Single(turn.Calls);
        Assert.Equal(("toolu_1", "scene_outline"), (call.Id, call.Name));
        Assert.Equal("a", (string)call.Args["path"]!);
        Assert.True(JsonNode.DeepEquals(JsonNode.Parse(ToolReply)!["content"], turn.Echo));
    }

    [Fact]
    public async Task A_reply_cut_off_at_the_limit_with_a_call_in_it_is_a_fault_and_the_call_never_runs()
    {
        _service.Reply(ToolReply.Replace("""{"content":""", """{"stop_reason":"max_tokens","content":"""));

        var error = await Assert.ThrowsAsync<ChatException>(() => Ask(ChatMessage.FromPerson("hi")));

        Assert.Contains("cut off", error.Message);
    }

    [Fact]
    public async Task A_reply_cut_off_at_the_limit_with_words_only_is_kept()
    {
        _service.Reply("""{"stop_reason":"max_tokens","content":[{"type":"text","text":"Half"}]}""");

        var turn = await Ask(ChatMessage.FromPerson("hi"));

        Assert.Equal("Half", turn.Text);
    }

    [Fact]
    public async Task The_reply_goes_back_as_it_came_and_the_answers_follow_as_tool_results_with_the_picture_inside()
    {
        _service.Reply(ToolReply).Reply("""{"content":[{"type":"text","text":"Done"}]}""");
        var first = await Ask(ChatMessage.FromPerson("hi"));
        var results = new[]
        {
            new ToolAnswer("toolu_1", "render_scene", """{"ok":true}""", false, new ChatImage("image/png", "AAAA")),
            new ToolAnswer("toolu_2", "scene_save", "{}", true),
        };

        await Ask(ChatMessage.FromPerson("hi"), ChatMessage.FromModel(first), ChatMessage.FromTools(results));

        var messages = _service.Requests[1].Body["messages"]!;
        Assert.True(JsonNode.DeepEquals(first.Echo, messages[1]!["content"]));
        Assert.Equal("user", (string)messages[2]!["role"]!);
        var block = messages[2]!["content"]![0]!;
        Assert.Equal("tool_result", (string)block["type"]!);
        Assert.Equal("toolu_1", (string)block["tool_use_id"]!);
        Assert.Equal("image", (string)block["content"]![1]!["type"]!);
        Assert.Equal("AAAA", (string)block["content"]![1]!["source"]!["data"]!);
        Assert.Equal("image/png", (string)block["content"]![1]!["source"]!["media_type"]!);
        Assert.True((bool)messages[2]!["content"]![1]!["is_error"]!);
    }

    [Fact]
    public async Task A_reply_built_in_code_goes_back_as_text_and_tool_use_blocks()
    {
        _service.Reply("""{"content":[{"type":"text","text":"Done"}]}""");
        var made = new ChatTurn("Looking.", [new ToolRequest("c1", "scene_outline", new JsonObject { ["path"] = "a" })]);

        await Ask(ChatMessage.FromPerson("hi"), ChatMessage.FromModel(made));

        var blocks = _service.Requests[0].Body["messages"]![1]!["content"]!;
        Assert.Equal("text", (string)blocks[0]!["type"]!);
        Assert.Equal("tool_use", (string)blocks[1]!["type"]!);
        Assert.Equal("a", (string)blocks[1]!["input"]!["path"]!);
    }

    [Fact]
    public async Task A_refused_key_is_a_chat_fault()
    {
        _service.Reply("{}", HttpStatusCode.Unauthorized);

        var error = await Assert.ThrowsAsync<ChatException>(() => Ask(ChatMessage.FromPerson("hi")));

        Assert.Contains("refused the key", error.Message);
    }
}
