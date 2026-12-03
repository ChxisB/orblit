using System.Collections.Concurrent;
using System.Net;
using System.Net.Http.Headers;
using System.Text;
using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class LiveLinkTests : IDisposable
{
    const string Token = "test-token";

    readonly FakeScene _fake = new();
    readonly EditHistory _history = new(TimeProvider.System);
    readonly OwnerThread _owner = new();
    readonly AiCatalogue _catalogue;
    readonly LiveLink _link;
    readonly HttpClient _client = new();

    public LiveLinkTests()
    {
        _catalogue = new AiCatalogue(new UndoableScene(_fake, _history), _history, new AiHost { OnOwner = _owner.Run });
        _link = new LiveLink(new McpServer(_catalogue, "1.7.test"), Token);
    }

    public void Dispose()
    {
        _client.Dispose();
        _link.Dispose();
        _catalogue.Dispose();
        _owner.Dispose();
    }

    static string Call(string tool, string arguments = "{}") =>
        """{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"TOOL","arguments":ARGUMENTS}}"""
            .Replace("TOOL", tool).Replace("ARGUMENTS", arguments);

    async Task<HttpResponseMessage> Post(string body, string? token = Token, string? origin = null)
    {
        var request = new HttpRequestMessage(HttpMethod.Post, $"http://localhost:{_link.Port}/")
        {
            Content = new StringContent(body, Encoding.UTF8, "application/json"),
        };
        if (token is not null)
        {
            request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", token);
        }
        if (origin is not null)
        {
            request.Headers.TryAddWithoutValidation("Origin", origin);
        }
        return await _client.SendAsync(request);
    }

    [Fact]
    public void The_link_listens_on_the_loopback_and_on_no_other_address()
    {
        Assert.False(LiveLink.BoundBeyondLoopback(_link.Port));
    }

    [Fact]
    public void The_loopback_check_sees_a_listener_on_every_address()
    {
        using var open = new System.Net.Sockets.TcpListener(IPAddress.Any, 0);
        open.Start();

        Assert.True(LiveLink.BoundBeyondLoopback(((IPEndPoint)open.LocalEndpoint).Port));
    }

    [Fact]
    public async Task A_call_with_no_token_is_refused_and_runs_nothing()
    {
        var response = await Post(Call("scene_outline"), token: null);

        Assert.Equal(HttpStatusCode.Unauthorized, response.StatusCode);
        Assert.Equal(0, _owner.Runs);
    }

    [Fact]
    public async Task A_call_with_the_wrong_token_is_refused_and_runs_nothing()
    {
        var response = await Post(Call("scene_outline"), token: "test-tokex");

        Assert.Equal(HttpStatusCode.Unauthorized, response.StatusCode);
        Assert.Equal(0, _owner.Runs);
    }

    [Fact]
    public async Task A_call_with_an_origin_header_is_refused_even_with_the_right_token()
    {
        var response = await Post(Call("scene_outline"), origin: "https://example.com");

        Assert.Equal(HttpStatusCode.Forbidden, response.StatusCode);
        Assert.Equal(0, _owner.Runs);
    }

    [Fact]
    public async Task A_call_that_names_another_host_is_not_answered_even_with_the_right_token()
    {
        var request = new HttpRequestMessage(HttpMethod.Post, $"http://localhost:{_link.Port}/")
        {
            Content = new StringContent(Call("scene_outline"), Encoding.UTF8, "application/json"),
        };
        request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", Token);
        request.Headers.Host = $"rebound.example:{_link.Port}";

        var response = await _client.SendAsync(request);

        Assert.Equal(HttpStatusCode.NotFound, response.StatusCode);
        Assert.Equal(0, _owner.Runs);
    }

    [Fact]
    public async Task A_client_that_stops_sending_its_body_does_not_hold_the_link()
    {
        using var quick = new LiveLink(new McpServer(_catalogue, "1.7.test"), Token, TimeSpan.FromMilliseconds(300));
        using var stalled = new System.Net.Sockets.TcpClient();
        await stalled.ConnectAsync("localhost", quick.Port);
        var head = $"POST / HTTP/1.1\r\nHost: localhost:{quick.Port}\r\nAuthorization: Bearer {Token}\r\nContent-Length: 100\r\n\r\n{{\"jsonrpc\"";
        await stalled.GetStream().WriteAsync(Encoding.ASCII.GetBytes(head));

        var request = new HttpRequestMessage(HttpMethod.Post, $"http://localhost:{quick.Port}/")
        {
            Content = new StringContent(Call("scene_outline"), Encoding.UTF8, "application/json"),
        };
        request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", Token);
        using var limit = new CancellationTokenSource(TimeSpan.FromSeconds(10));
        var response = await _client.SendAsync(request, limit.Token);

        Assert.Equal(HttpStatusCode.OK, response.StatusCode);
    }

    [Fact]
    public async Task A_get_is_refused()
    {
        var request = new HttpRequestMessage(HttpMethod.Get, $"http://localhost:{_link.Port}/");
        request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", Token);

        var response = await _client.SendAsync(request);

        Assert.Equal(HttpStatusCode.MethodNotAllowed, response.StatusCode);
    }

    [Fact]
    public async Task A_call_with_the_token_answers_with_the_tools_json_rpc_result()
    {
        var response = await Post(Call("scene_outline"));

        Assert.Equal(HttpStatusCode.OK, response.StatusCode);
        var answer = JsonNode.Parse(await response.Content.ReadAsStringAsync())!;
        Assert.False(answer["result"]!["isError"]!.GetValue<bool>());
    }

    [Fact]
    public async Task A_notification_gets_an_empty_accepted_answer()
    {
        var response = await Post("""{"jsonrpc":"2.0","method":"notifications/initialized"}""");

        Assert.Equal(HttpStatusCode.Accepted, response.StatusCode);
        Assert.Equal("", await response.Content.ReadAsStringAsync());
    }

    [Fact]
    public async Task A_call_runs_on_the_thread_that_owns_the_scene_and_not_on_the_listeners()
    {
        await Post(Call("scene_outline"));

        Assert.Equal([_owner.ThreadId], _owner.RanOn);
    }

    [Fact]
    public async Task The_owner_is_told_which_tool_runs()
    {
        await Post(Call("entity_add", """{"class":"Marker3D"}"""));

        var tool = Assert.Single(_owner.Tools);
        Assert.Equal(("entity_add", AiKind.Edit), (tool.Name, tool.Kind));
    }

    [Fact]
    public async Task A_tool_that_does_not_exist_never_takes_the_owner_thread()
    {
        var response = await Post(Call("no_such_tool"));

        Assert.Equal(HttpStatusCode.OK, response.StatusCode);
        Assert.Equal(0, _owner.Runs);
    }

    [Fact]
    public async Task A_slow_tool_never_takes_the_owner_thread()
    {
        await Post(Call("script_check"));

        Assert.Equal(0, _owner.Runs);
    }

    [Fact]
    public async Task One_undo_takes_back_one_call()
    {
        await Post(Call("entity_add", """{"class":"Marker3D","name":"Spot"}"""));
        Assert.Contains(_fake.Outline()!.Children, child => child.Name == "Spot");

        _history.GoTo(_history.Done - 1);

        Assert.DoesNotContain(_fake.Outline()!.Children, child => child.Name == "Spot");
        Assert.Equal("AI: entity_add", _history.Steps[0].Label);
    }

    [Fact]
    public async Task After_the_link_is_disposed_it_no_longer_answers()
    {
        var port = _link.Port;
        _link.Dispose();

        await Assert.ThrowsAsync<HttpRequestException>(() => _client.PostAsync($"http://localhost:{port}/", new StringContent("{}")));
    }

    /// <summary>A thread that owns the scene, as the editor's interface thread does.</summary>
    sealed class OwnerThread : IDisposable
    {
        readonly BlockingCollection<Action> _work = [];
        readonly Thread _thread;
        readonly ConcurrentQueue<int> _ranOn = new();
        readonly ConcurrentQueue<AiTool> _tools = new();
        int _runs;

        public OwnerThread()
        {
            _thread = new Thread(() =>
            {
                foreach (var item in _work.GetConsumingEnumerable())
                {
                    item();
                }
            })
            { IsBackground = true };
            _thread.Start();
        }

        public int ThreadId => _thread.ManagedThreadId;

        public int Runs => Volatile.Read(ref _runs);

        public IReadOnlyList<int> RanOn => [.. _ranOn];

        public IReadOnlyList<AiTool> Tools => [.. _tools];

        public AiResult Run(AiTool tool, Func<AiResult> work)
        {
            Interlocked.Increment(ref _runs);
            _tools.Enqueue(tool);
            var done = new TaskCompletionSource<AiResult>();
            _work.Add(() =>
            {
                _ranOn.Enqueue(Environment.CurrentManagedThreadId);
                done.SetResult(work());
            });
            return done.Task.GetAwaiter().GetResult();
        }

        public void Dispose() => _work.CompleteAdding();
    }
}

public sealed class LinkRecordTests : IDisposable
{
    readonly string _folder = Path.Combine(Path.GetTempPath(), $"orblit-link-{Guid.NewGuid():N}");

    public void Dispose()
    {
        if (Directory.Exists(_folder))
        {
            Directory.Delete(_folder, true);
        }
    }

    [Fact]
    public void A_record_reads_back_what_was_written()
    {
        var file = LinkRecord.PathFor(_folder, "/games/ember");
        new LinkRecord(4242, "abc").Write(file);

        Assert.Equal(new LinkRecord(4242, "abc"), LinkRecord.Read(file));
    }

    [Fact]
    public void A_record_that_is_missing_or_not_json_reads_as_nothing()
    {
        var file = LinkRecord.PathFor(_folder, "/games/ember");
        Assert.Null(LinkRecord.Read(file));

        Directory.CreateDirectory(Path.GetDirectoryName(file)!);
        File.WriteAllText(file, "not json");

        Assert.Null(LinkRecord.Read(file));
    }

    [Fact]
    public void The_record_file_can_be_read_by_its_owner_only()
    {
        // Windows keeps a per-user folder private by its access list, not by a mode.
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        var file = LinkRecord.PathFor(_folder, "/games/ember");

        new LinkRecord(4242, "abc").Write(file);

        Assert.Equal(UnixFileMode.UserRead | UnixFileMode.UserWrite, File.GetUnixFileMode(file));
    }

    [Fact]
    public void Two_projects_get_two_files_and_a_trailing_separator_does_not_make_a_third()
    {
        var ember = LinkRecord.PathFor(_folder, "/games/ember");

        Assert.NotEqual(ember, LinkRecord.PathFor(_folder, "/games/frost"));
        Assert.Equal(ember, LinkRecord.PathFor(_folder, "/games/ember/"));
    }

    [Fact]
    public void Tokens_are_long_and_never_repeat()
    {
        var first = LinkRecord.NewToken();

        Assert.Equal(64, first.Length);
        Assert.NotEqual(first, LinkRecord.NewToken());
    }
}

public sealed class CallLogTests
{
    [Fact]
    public void A_call_through_the_catalogue_is_logged_by_name_and_outcome_only()
    {
        var history = new EditHistory(TimeProvider.System);
        using var catalog = new AiCatalogue(new UndoableScene(new FakeScene(), history), history);
        var log = new CallLog(TimeProvider.System);
        catalog.Called += log.Add;

        catalog.Call("scene_outline", []);
        catalog.Call("no_such_tool", []);

        Assert.Equal([("scene_outline", true), ("no_such_tool", false)], log.Recent().Select(call => (call.Tool, call.Ok)));
    }

    [Fact]
    public void The_log_keeps_the_newest_calls_and_drops_the_oldest()
    {
        var log = new CallLog(TimeProvider.System, 2);

        log.Add("a", true);
        log.Add("b", true);
        log.Add("c", false);

        Assert.Equal(["b", "c"], log.Recent().Select(call => call.Tool));
    }

    [Fact]
    public void A_listener_hears_of_each_call_after_it_is_in_the_log()
    {
        var log = new CallLog(TimeProvider.System);
        var seen = new List<int>();
        log.Added += () => seen.Add(log.Recent().Count);

        log.Add("scene_outline", true);
        log.Add("entity_add", false);

        Assert.Equal([1, 2], seen);
    }
}
