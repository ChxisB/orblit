using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai.Chat;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class GeminiProviderTests
{
    const string Key = "AIza-secret";

    readonly FakeService _service = new();

    GeminiProvider Provider() => new(new ChatChannel(new HttpClient(_service), "Gemini", () => Key), "gemini-test");

    Task<ChatTurn> Ask(params ChatMessage[] messages) => Provider().Send(messages, [FakeTools.Tool("scene_outline")], default);

    const string ToolReply = """
        {"candidates":[{"content":{"role":"model","parts":[
          {"thought":true,"text":"thinking"},
          {"text":"Looking."},
          {"functionCall":{"name":"scene_outline","args":{"path":"a"}}}]}}]}
        """;

    [Fact]
    public async Task A_request_goes_to_the_model_with_the_key_in_a_header_and_never_in_the_address()
    {
        _service.Reply("""{"candidates":[{"content":{"parts":[{"text":"Hello"}]}}]}""");

        await Ask(ChatMessage.FromPerson("hi"));

        var request = Assert.Single(_service.Requests);
        Assert.Equal("https://generativelanguage.googleapis.com/v1beta/models/gemini-test:generateContent", request.Uri.ToString());
        Assert.Equal(Key, request.Headers["x-goog-api-key"]);
        Assert.DoesNotContain(Key, request.Uri + request.Text);
        Assert.Equal(ChatPrompt.System, (string)request.Body["systemInstruction"]!["parts"]![0]!["text"]!);
        Assert.Equal("user", (string)request.Body["contents"]![0]!["role"]!);
        Assert.Equal("hi", (string)request.Body["contents"]![0]!["parts"]![0]!["text"]!);
    }

    [Fact]
    public async Task A_tool_goes_as_a_JSON_schema_so_free_form_objects_stay_as_they_are()
    {
        _service.Reply("""{"candidates":[{"content":{"parts":[{"text":"Hello"}]}}]}""");

        await Ask(ChatMessage.FromPerson("hi"));

        var declaration = _service.Requests[0].Body["tools"]![0]!["functionDeclarations"]![0]!;
        Assert.Equal("scene_outline", (string)declaration["name"]!);
        Assert.Equal("object", (string)declaration["parametersJsonSchema"]!["type"]!);
        Assert.Null(declaration["parameters"]);
    }

    [Fact]
    public async Task A_model_with_an_odd_name_cannot_change_the_address()
    {
        _service.Reply("""{"candidates":[{"content":{"parts":[{"text":"Hello"}]}}]}""");
        var odd = new GeminiProvider(new ChatChannel(new HttpClient(_service), "Gemini", () => Key), "a/b?c=d");

        await odd.Send([ChatMessage.FromPerson("hi")], [], default);

        Assert.Equal("/v1beta/models/a%2Fb%3Fc%3Dd:generateContent", _service.Requests[0].Uri.AbsolutePath);
        Assert.Equal("", _service.Requests[0].Uri.Query);
    }

    [Fact]
    public async Task A_reply_hides_its_thinking_numbers_its_calls_and_keeps_every_part_for_the_next_request()
    {
        _service.Reply(ToolReply);

        var turn = await Ask(ChatMessage.FromPerson("hi"));

        Assert.Equal("Looking.", turn.Text);
        var call = Assert.Single(turn.Calls);
        Assert.Equal(("call_0", "scene_outline"), (call.Id, call.Name));
        Assert.Equal("a", (string)call.Args["path"]!);
        Assert.Equal(3, turn.Echo!.AsArray().Count);
    }

    [Fact]
    public async Task A_blocked_request_is_a_fault_with_the_reason()
    {
        _service.Reply("""{"promptFeedback":{"blockReason":"SAFETY"}}""");

        var error = await Assert.ThrowsAsync<ChatException>(() => Ask(ChatMessage.FromPerson("hi")));

        Assert.Contains("SAFETY", error.Message);
    }

    [Fact]
    public async Task Answers_follow_as_function_responses_and_a_picture_as_inline_data()
    {
        _service.Reply(ToolReply).Reply("""{"candidates":[{"content":{"parts":[{"text":"Done"}]}}]}""");
        var first = await Ask(ChatMessage.FromPerson("hi"));
        var results = new[]
        {
            new ToolAnswer("call_0", "render_scene", "ok", false, new ChatImage("image/png", "AAAA")),
            new ToolAnswer("call_1", "scene_save", "no scene", true),
        };

        await Ask(ChatMessage.FromPerson("hi"), ChatMessage.FromModel(first), ChatMessage.FromTools(results));

        var contents = _service.Requests[1].Body["contents"]!;
        Assert.Equal("model", (string)contents[1]!["role"]!);
        Assert.True(JsonNode.DeepEquals(first.Echo, contents[1]!["parts"]));
        var parts = contents[2]!["parts"]!;
        Assert.Equal("render_scene", (string)parts[0]!["functionResponse"]!["name"]!);
        Assert.Equal("ok", (string)parts[0]!["functionResponse"]!["response"]!["result"]!);
        Assert.Equal("no scene", (string)parts[1]!["functionResponse"]!["response"]!["error"]!);
        Assert.Equal("AAAA", (string)parts[2]!["inlineData"]!["data"]!);
    }

    [Fact]
    public async Task A_reply_built_in_code_goes_back_as_text_and_function_call_parts()
    {
        _service.Reply("""{"candidates":[{"content":{"parts":[{"text":"Done"}]}}]}""");
        var made = new ChatTurn("Looking.", [new ToolRequest("c1", "scene_outline", new JsonObject { ["path"] = "a" })]);

        await Ask(ChatMessage.FromPerson("hi"), ChatMessage.FromModel(made));

        var parts = _service.Requests[0].Body["contents"]![1]!["parts"]!;
        Assert.Equal("Looking.", (string)parts[0]!["text"]!);
        Assert.Equal("a", (string)parts[1]!["functionCall"]!["args"]!["path"]!);
    }
}
