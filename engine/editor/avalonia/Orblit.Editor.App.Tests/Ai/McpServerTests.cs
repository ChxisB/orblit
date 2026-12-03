using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class McpServerTests
{
    readonly FakeScene _fake = new();
    readonly EditHistory _history = new(TimeProvider.System);
    readonly AiCatalogue _catalogue;
    readonly McpServer _server;

    public McpServerTests()
    {
        _catalogue = new AiCatalogue(new UndoableScene(_fake, _history), _history);
        _server = new McpServer(_catalogue, "1.7.test");
    }

    JsonObject Send(string line)
    {
        var answer = _server.Handle(line);
        Assert.NotNull(answer);
        return JsonNode.Parse(answer)!.AsObject();
    }

    JsonObject Result(string line)
    {
        var answer = Send(line);
        Assert.Null(answer["error"]);
        return answer["result"]!.AsObject();
    }

    // A plain literal and Replace, because the closing braces of the template run together and an interpolated one cannot hold them.
    static string Call(string tool, string arguments = "{}") =>
        """{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"TOOL","arguments":ARGUMENTS}}"""
            .Replace("TOOL", tool).Replace("ARGUMENTS", arguments);

    static JsonObject Body(JsonObject result) => JsonNode.Parse(result["content"]![0]!["text"]!.GetValue<string>())!.AsObject();

    [Fact]
    public void Initialize_answers_with_the_clients_version_the_tools_capability_and_who_the_server_is()
    {
        var answer = Result("""{"jsonrpc":"2.0","id":0,"method":"initialize","params":{"protocolVersion":"2025-03-26","capabilities":{},"clientInfo":{"name":"test","version":"1"}}}""");

        Assert.Equal("2025-03-26", answer["protocolVersion"]!.GetValue<string>());
        Assert.NotNull(answer["capabilities"]!["tools"]);
        Assert.Equal("orblit-editor", answer["serverInfo"]!["name"]!.GetValue<string>());
        Assert.Equal("1.7.test", answer["serverInfo"]!["version"]!.GetValue<string>());
        Assert.Contains("guide", answer["instructions"]!.GetValue<string>());
    }

    [Fact]
    public void Initialize_with_a_version_the_server_does_not_know_answers_with_its_newest()
    {
        var answer = Result("""{"jsonrpc":"2.0","id":0,"method":"initialize","params":{"protocolVersion":"1999-01-01"}}""");

        Assert.Equal("2025-06-18", answer["protocolVersion"]!.GetValue<string>());
    }

    [Fact]
    public void The_id_comes_back_as_it_was_sent_whether_a_number_or_text()
    {
        Assert.Equal(7, Send("""{"jsonrpc":"2.0","id":7,"method":"ping"}""")["id"]!.GetValue<int>());
        Assert.Equal("abc", Send("""{"jsonrpc":"2.0","id":"abc","method":"ping"}""")["id"]!.GetValue<string>());
    }

    [Fact]
    public void A_notification_gets_no_answer()
    {
        Assert.Null(_server.Handle("""{"jsonrpc":"2.0","method":"notifications/initialized"}"""));
        Assert.Null(_server.Handle("""{"jsonrpc":"2.0","method":"notifications/nobody-knows-this"}"""));
    }

    [Fact]
    public void Ping_answers_with_an_empty_result()
    {
        Assert.Empty(Result("""{"jsonrpc":"2.0","id":1,"method":"ping"}"""));
    }

    [Fact]
    public void The_tool_list_holds_every_tool_with_its_words_and_schema()
    {
        var tools = Result("""{"jsonrpc":"2.0","id":1,"method":"tools/list"}""")["tools"]!.AsArray();

        Assert.Equal(_catalogue.Tools.Count, tools.Count);
        Assert.All(tools, tool =>
        {
            Assert.False(string.IsNullOrWhiteSpace(tool!["name"]!.GetValue<string>()));
            Assert.False(string.IsNullOrWhiteSpace(tool["description"]!.GetValue<string>()));
            Assert.Equal("object", tool["inputSchema"]!["type"]!.GetValue<string>());
        });
        Assert.Contains(tools, tool => tool!["name"]!.GetValue<string>() == "guide");
    }

    [Fact]
    public void A_call_answers_with_the_tools_JSON_as_text_and_is_not_an_error()
    {
        var result = Result(Call("guide"));

        Assert.False(result["isError"]!.GetValue<bool>());
        Assert.Equal("text", result["content"]![0]!["type"]!.GetValue<string>());
        Assert.Contains("workflow", Body(result)["topics"]!.AsArray().Select(topic => topic!.GetValue<string>()));
    }

    [Fact]
    public void A_call_with_no_arguments_runs_with_none()
    {
        var result = Result("""{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"guide"}}""");

        Assert.False(result["isError"]!.GetValue<bool>());
    }

    [Fact]
    public void A_tool_that_fails_answers_as_a_result_marked_as_an_error_with_its_code()
    {
        var result = Result(Call("entity_get", """{"path":"Nowhere"}"""));

        Assert.True(result["isError"]!.GetValue<bool>());
        Assert.Equal("not_found", Body(result)["error"]!.GetValue<string>());
    }

    [Fact]
    public void An_unknown_tool_answers_as_an_error_result_that_says_so()
    {
        var result = Result(Call("make_coffee"));

        Assert.True(result["isError"]!.GetValue<bool>());
        Assert.Equal("unknown_tool", Body(result)["error"]!.GetValue<string>());
    }

    [Theory]
    [InlineData("""{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"arguments":{}}}""")]
    [InlineData("""{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"guide","arguments":[1]}}""")]
    [InlineData("""{"jsonrpc":"2.0","id":1,"method":"tools/call"}""")]
    public void A_call_that_is_not_shaped_right_is_a_protocol_error_for_its_parameters(string line)
    {
        var answer = Send(line);

        Assert.Equal(-32602, answer["error"]!["code"]!.GetValue<int>());
        Assert.Equal(1, answer["id"]!.GetValue<int>());
    }

    [Fact]
    public void An_unknown_method_is_a_protocol_error()
    {
        var answer = Send("""{"jsonrpc":"2.0","id":3,"method":"resources/list"}""");

        Assert.Equal(-32601, answer["error"]!["code"]!.GetValue<int>());
        Assert.Contains("resources/list", answer["error"]!["message"]!.GetValue<string>());
    }

    [Fact]
    public void A_line_that_is_not_JSON_is_a_parse_error_with_no_id()
    {
        var answer = Send("{not json");

        Assert.Equal(-32700, answer["error"]!["code"]!.GetValue<int>());
        Assert.Null(answer["id"]);
    }

    [Theory]
    [InlineData("[1, 2]")]
    [InlineData("\"hello\"")]
    [InlineData("""{"jsonrpc":"2.0","id":1}""")]
    [InlineData("""{"jsonrpc":"2.0","id":null,"method":"tools/call","params":{"name":"scene_save"}}""")]
    public void A_line_that_is_JSON_but_no_request_is_an_invalid_request(string line)
    {
        var answer = Send(line);

        Assert.Equal(-32600, answer["error"]!["code"]!.GetValue<int>());
    }

    [Fact]
    public void Run_answers_each_request_on_its_own_line_and_skips_blank_lines_and_notifications()
    {
        var input = string.Join('\n',
            """{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}}""",
            "",
            """{"jsonrpc":"2.0","method":"notifications/initialized"}""",
            """{"jsonrpc":"2.0","id":2,"method":"tools/list"}""",
            Call("guide")) + "\n";
        var output = new StringWriter { NewLine = "\n" };

        _server.Run(new StringReader(input), output);

        var lines = output.ToString().Split('\n', StringSplitOptions.RemoveEmptyEntries);
        Assert.Equal(3, lines.Length);
        Assert.All(lines, line => Assert.NotNull(JsonNode.Parse(line)!["result"]));
    }

    [Fact]
    public void Run_keeps_going_after_a_line_it_cannot_read()
    {
        var output = new StringWriter { NewLine = "\n" };

        _server.Run(new StringReader("{broken\n{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}\n"), output);

        var lines = output.ToString().Split('\n', StringSplitOptions.RemoveEmptyEntries);
        Assert.Equal(2, lines.Length);
        Assert.NotNull(JsonNode.Parse(lines[0])!["error"]);
        Assert.NotNull(JsonNode.Parse(lines[1])!["result"]);
    }

    [Fact]
    public void A_property_that_holds_NaN_is_answered_and_does_not_stop_the_server()
    {
        _fake.SetProperty(1, "position", new System.Numerics.Vector3(float.NaN, float.PositiveInfinity, 0));

        var result = Result(Call("entity_get", """{"path":"Lamp"}"""));

        Assert.False(result["isError"]!.GetValue<bool>());
        Assert.Contains("NaN", result["content"]![0]!["text"]!.GetValue<string>());
        Assert.False(Result(Call("guide"))["isError"]!.GetValue<bool>());
    }

    [Fact]
    public void A_tool_that_breaks_in_a_way_nobody_planned_for_does_not_stop_the_server()
    {
        _fake.CheckFault = new InvalidDataException("the build output was not text");

        var result = Result(Call("script_check"));

        Assert.True(result["isError"]!.GetValue<bool>());
        Assert.Equal("internal", Body(result)["error"]!.GetValue<string>());
        Assert.Contains("script_check", Body(result)["message"]!.GetValue<string>());
        Assert.False(Result(Call("guide"))["isError"]!.GetValue<bool>());
    }
}
