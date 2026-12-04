using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai.Chat;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class OpenAiProviderTests
{
    const string Key = "sk-openai-secret";

    readonly FakeService _service = new();

    OpenAiProvider Provider() => new(new ChatChannel(new HttpClient(_service), "OpenAI", () => Key), "gpt-test");

    Task<ChatTurn> Ask(params ChatMessage[] messages) => Provider().Send(messages, [FakeTools.Tool("scene_outline")], default);

    static string Calling(string arguments) => new JsonObject
    {
        ["choices"] = new JsonArray(new JsonObject
        {
            ["message"] = new JsonObject
            {
                ["content"] = null,
                ["tool_calls"] = new JsonArray(new JsonObject
                {
                    ["id"] = "call_1",
                    ["type"] = "function",
                    ["function"] = new JsonObject { ["name"] = "scene_outline", ["arguments"] = arguments },
                }),
            },
        }),
    }.ToJsonString();

    [Fact]
    public async Task A_request_has_the_prompt_first_then_the_tools_and_keeps_the_key_in_a_header()
    {
        _service.Reply("""{"choices":[{"message":{"content":"Hello"}}]}""");

        await Ask(ChatMessage.FromPerson("hi"));

        var request = Assert.Single(_service.Requests);
        Assert.Equal(OpenAiProvider.Endpoint, request.Uri);
        Assert.Equal($"Bearer {Key}", request.Headers["Authorization"]);
        Assert.Equal("gpt-test", (string)request.Body["model"]!);
        Assert.Equal("system", (string)request.Body["messages"]![0]!["role"]!);
        Assert.Equal(ChatPrompt.System, (string)request.Body["messages"]![0]!["content"]!);
        Assert.Equal("user", (string)request.Body["messages"]![1]!["role"]!);
        Assert.Equal("function", (string)request.Body["tools"]![0]!["type"]!);
        Assert.Equal("object", (string)request.Body["tools"]![0]!["function"]!["parameters"]!["type"]!);
        Assert.DoesNotContain(Key, request.Uri + request.Text);
    }

    [Fact]
    public async Task A_reply_gives_its_words()
    {
        _service.Reply("""{"choices":[{"message":{"content":"Hello"}}]}""");

        var turn = await Ask(ChatMessage.FromPerson("hi"));

        Assert.Equal("Hello", turn.Text);
        Assert.Empty(turn.Calls);
    }

    [Fact]
    public async Task A_call_arrives_with_its_arguments_as_text_and_is_read_as_an_object()
    {
        _service.Reply(Calling("""{"path":"a"}"""));

        var turn = await Ask(ChatMessage.FromPerson("hi"));

        var call = Assert.Single(turn.Calls);
        Assert.Equal(("call_1", "scene_outline"), (call.Id, call.Name));
        Assert.Equal("a", (string)call.Args["path"]!);
    }

    [Fact]
    public async Task Arguments_that_were_cut_short_become_an_empty_object_for_the_tool_to_report()
    {
        _service.Reply(Calling("""{"path":"a"""));

        var turn = await Ask(ChatMessage.FromPerson("hi"));

        Assert.Empty(Assert.Single(turn.Calls).Args);
    }

    [Fact]
    public async Task A_reply_with_no_choice_is_a_fault()
    {
        _service.Reply("""{"choices":[]}""");

        var error = await Assert.ThrowsAsync<ChatException>(() => Ask(ChatMessage.FromPerson("hi")));

        Assert.Contains("no answer", error.Message);
    }

    [Fact]
    public async Task Answers_follow_as_tool_messages_and_the_picture_comes_after_them_in_a_user_message()
    {
        _service.Reply(Calling("""{"path":"a"}""")).Reply("""{"choices":[{"message":{"content":"Done"}}]}""");
        var first = await Ask(ChatMessage.FromPerson("hi"));
        var results = new[]
        {
            new ToolAnswer("call_1", "render_scene", """{"ok":true}""", false, new ChatImage("image/png", "AAAA")),
            new ToolAnswer("call_2", "scene_save", "{}", true),
        };

        await Ask(ChatMessage.FromPerson("hi"), ChatMessage.FromModel(first), ChatMessage.FromTools(results));

        var messages = _service.Requests[1].Body["messages"]!.AsArray();
        Assert.Equal(["system", "user", "assistant", "tool", "tool", "user"], messages.Select(each => (string)each!["role"]!));
        Assert.Equal("a", JsonNode.Parse((string)messages[2]!["tool_calls"]![0]!["function"]!["arguments"]!)!["path"]!.ToString());
        Assert.Equal("call_1", (string)messages[3]!["tool_call_id"]!);
        Assert.Equal("data:image/png;base64,AAAA", (string)messages[5]!["content"]![1]!["image_url"]!["url"]!);
    }

    [Fact]
    public async Task A_reply_with_words_only_goes_back_with_no_tool_calls_key()
    {
        _service.Reply("""{"choices":[{"message":{"content":"Done"}}]}""");

        await Ask(ChatMessage.FromPerson("hi"), ChatMessage.FromModel(new ChatTurn("Earlier.", [])));

        var assistant = _service.Requests[0].Body["messages"]![2]!;
        Assert.Equal("Earlier.", (string)assistant["content"]!);
        Assert.Null(assistant["tool_calls"]);
    }
}
