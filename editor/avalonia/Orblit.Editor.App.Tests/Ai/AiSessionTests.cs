using System.Net.Http.Headers;
using System.Text;
using Orblit.Editor.App.Ai;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class AiSessionTests : IDisposable
{
    readonly string _folder = Directory.CreateTempSubdirectory("ai-session").FullName;
    readonly FakeScene _fake = new();
    readonly EditHistory _history = new(TimeProvider.System);
    readonly AiSession _session;
    readonly string _record;

    public AiSessionTests()
    {
        _record = LinkRecord.PathFor(_folder, "/projects/hero");
        _session = new AiSession(() => new AiCatalogue(new UndoableScene(_fake, _history), _history), _record, "1.7.test", TimeProvider.System);
    }

    public void Dispose()
    {
        _session.Dispose();
        Directory.Delete(_folder, true);
    }

    static async Task<string> Post(LinkRecord record, string body)
    {
        using var client = new HttpClient();
        using var request = new HttpRequestMessage(HttpMethod.Post, $"http://localhost:{record.Port}/")
        {
            Content = new StringContent(body, Encoding.UTF8, "application/json"),
        };
        request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", record.Token);
        using var response = await client.SendAsync(request);
        return await response.Content.ReadAsStringAsync();
    }

    const string ListTools = """{"jsonrpc":"2.0","id":1,"method":"tools/list"}""";

    [Fact]
    public void A_session_is_off_until_it_is_turned_on()
    {
        Assert.False(_session.IsOn);
        Assert.False(File.Exists(_record));
    }

    [Fact]
    public async Task Turning_it_on_writes_the_record_of_a_link_that_answers()
    {
        _session.TurnOn();

        var record = LinkRecord.Read(_record)!;
        Assert.True(_session.IsOn);
        Assert.Contains("entity_add", await Post(record, ListTools));
    }

    [Fact]
    public void Turning_it_on_twice_keeps_the_one_link()
    {
        _session.TurnOn();
        var first = LinkRecord.Read(_record);

        _session.TurnOn();

        Assert.Equal(first, LinkRecord.Read(_record));
    }

    [Fact]
    public async Task Turning_it_off_closes_the_link_and_removes_the_record()
    {
        _session.TurnOn();
        var record = LinkRecord.Read(_record)!;

        _session.TurnOff();

        Assert.False(_session.IsOn);
        Assert.False(File.Exists(_record));
        await Assert.ThrowsAnyAsync<HttpRequestException>(() => Post(record, ListTools));
    }

    [Fact]
    public void It_can_be_turned_on_again_after_it_was_turned_off()
    {
        _session.TurnOn();
        _session.TurnOff();

        _session.TurnOn();

        Assert.True(_session.IsOn);
        Assert.True(File.Exists(_record));
    }

    [Fact]
    public void Turning_it_off_leaves_the_record_of_another_editor()
    {
        _session.TurnOn();
        var other = new LinkRecord(1, "another-editors-token");
        other.Write(_record);

        _session.TurnOff();

        Assert.Equal(other, LinkRecord.Read(_record));
    }

    [Fact]
    public async Task A_call_is_logged_by_name_and_outcome_and_nothing_else()
    {
        _session.TurnOn();
        var record = LinkRecord.Read(_record)!;

        await Post(record, """{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"entity_get","arguments":{"path":"Secret"}}}""");

        var call = Assert.Single(_session.Log.Recent());
        Assert.Equal("entity_get", call.Tool);
        Assert.False(call.Ok);
        Assert.DoesNotContain("Secret", call.ToString());
    }

    [Fact]
    public void A_record_that_cannot_be_written_leaves_no_link_open()
    {
        var blocked = Path.Combine(_folder, "blocked");
        File.WriteAllText(blocked, "a file where the link folder should be");
        using var session = new AiSession(() => new AiCatalogue(new UndoableScene(_fake, _history), _history), Path.Combine(blocked, "link.json"), "1.7.test", TimeProvider.System);

        Assert.ThrowsAny<IOException>(session.TurnOn);

        Assert.False(session.IsOn);
    }

    [Fact]
    public void A_failure_of_any_kind_while_starting_leaves_the_session_off()
    {
        using var session = new AiSession(() => new AiCatalogue(new UndoableScene(_fake, _history), _history), "bad\0path", "1.7.test", TimeProvider.System);

        Assert.ThrowsAny<ArgumentException>(session.TurnOn);

        Assert.False(session.IsOn);
    }
}
