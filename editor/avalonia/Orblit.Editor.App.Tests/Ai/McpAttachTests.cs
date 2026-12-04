using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class McpAttachTests : IDisposable
{
    const string Token = "attach-token";

    readonly string _folder = Path.Combine(Path.GetTempPath(), $"orblit-attach-{Guid.NewGuid():N}");
    readonly string _file;
    readonly EditHistory _history = new(TimeProvider.System);
    readonly AiCatalogue _catalogue;
    readonly LiveLink _link;

    public McpAttachTests()
    {
        _file = LinkRecord.PathFor(_folder, "/games/ember");
        _catalogue = new AiCatalogue(new UndoableScene(new FakeScene(), _history), _history);
        _link = new LiveLink(new McpServer(_catalogue, "1.7.test"), Token);
    }

    public void Dispose()
    {
        _link.Dispose();
        _catalogue.Dispose();
        if (Directory.Exists(_folder))
        {
            Directory.Delete(_folder, true);
        }
    }

    static string Request(int id, string method = "ping") => $$"""{"jsonrpc":"2.0","id":{{id}},"method":"{{method}}"}""";

    string[] Attach(params string[] lines)
    {
        var output = new StringWriter { NewLine = "\n" };
        Assert.Equal(0, McpAttach.Run(_file, new StringReader(string.Join('\n', lines)), output));
        return output.ToString().Split('\n', StringSplitOptions.RemoveEmptyEntries);
    }

    [Fact]
    public void A_line_goes_to_the_editor_and_its_answer_comes_back_as_one_line()
    {
        new LinkRecord(_link.Port, Token).Write(_file);

        var answers = Attach(Request(1, "tools/list"), Request(2));

        Assert.Equal(2, answers.Length);
        Assert.Contains(JsonNode.Parse(answers[0])!["result"]!["tools"]!.AsArray(), tool => tool!["name"]!.GetValue<string>() == "scene_outline");
        Assert.Equal(2, JsonNode.Parse(answers[1])!["id"]!.GetValue<int>());
    }

    [Fact]
    public void A_notification_gets_no_answer()
    {
        new LinkRecord(_link.Port, Token).Write(_file);

        Assert.Empty(Attach("""{"jsonrpc":"2.0","method":"notifications/initialized"}"""));
    }

    [Fact]
    public void With_no_editor_a_request_is_answered_with_an_error_that_says_what_to_do()
    {
        var answers = Attach(Request(7));

        var error = JsonNode.Parse(answers[0])!["error"]!;
        Assert.Equal(7, JsonNode.Parse(answers[0])!["id"]!.GetValue<int>());
        Assert.Equal(-32000, error["code"]!.GetValue<int>());
        Assert.Contains("turn the AI link on", error["message"]!.GetValue<string>());
    }

    [Fact]
    public void With_no_editor_a_notification_still_gets_no_answer()
    {
        Assert.Empty(Attach("""{"jsonrpc":"2.0","method":"notifications/initialized"}"""));
    }

    [Fact]
    public void A_record_that_points_at_a_closed_editor_reads_the_same_as_no_editor()
    {
        var port = _link.Port;
        _link.Dispose();
        new LinkRecord(port, Token).Write(_file);

        var answers = Attach(Request(3));

        Assert.Contains("turn the AI link on", JsonNode.Parse(answers[0])!["error"]!["message"]!.GetValue<string>());
    }

    [Fact]
    public void A_wrong_token_is_reported_with_the_status_the_editor_gave()
    {
        new LinkRecord(_link.Port, "stale").Write(_file);

        var answers = Attach(Request(4));

        Assert.Contains("401", JsonNode.Parse(answers[0])!["error"]!["message"]!.GetValue<string>());
    }

    [Fact]
    public void An_editor_opened_after_the_proxy_started_is_found_on_the_next_line()
    {
        var input = new OpensTheEditorAfterTheFirstLine(() => new LinkRecord(_link.Port, Token).Write(_file), Request(1), Request(2));
        var output = new StringWriter { NewLine = "\n" };

        McpAttach.Run(_file, input, output);

        var answers = output.ToString().Split('\n', StringSplitOptions.RemoveEmptyEntries).Select(line => JsonNode.Parse(line)!).ToArray();
        Assert.NotNull(answers[0]["error"]);
        Assert.NotNull(answers[1]["result"]);
    }

    sealed class OpensTheEditorAfterTheFirstLine(Action open, params string[] lines) : TextReader
    {
        int _next;

        public override string? ReadLine()
        {
            if (_next == 1)
            {
                open();
            }
            return _next < lines.Length ? lines[_next++] : null;
        }
    }
}
