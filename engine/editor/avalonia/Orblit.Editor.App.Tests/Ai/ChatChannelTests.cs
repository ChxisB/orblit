using System.Net;
using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai.Chat;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class ChatChannelTests
{
    const string Key = "sk-secret-0123456789";

    readonly FakeService _service = new();

    ChatChannel Channel() => new(new HttpClient(_service), "Claude", () => Key);

    // Every service puts the words of a failure at error.message.
    static string Said(string message) => new JsonObject { ["error"] = new JsonObject { ["message"] = message } }.ToJsonString();

    async Task<ChatException> Failure(HttpStatusCode status, string body)
    {
        _service.Reply(body, status);
        return await Assert.ThrowsAsync<ChatException>(() => Channel().Post(new HttpRequestMessage(HttpMethod.Post, "https://example.test/x"), default));
    }

    [Fact]
    public async Task An_answer_is_read_as_JSON()
    {
        _service.Reply("""{"ok":true}""");

        var answer = await Channel().Post(new HttpRequestMessage(HttpMethod.Post, "https://example.test/x"), default);

        Assert.True((bool)answer["ok"]!);
    }

    [Theory]
    [InlineData(HttpStatusCode.Unauthorized)]
    [InlineData(HttpStatusCode.Forbidden)]
    public async Task A_refused_key_is_worded_by_the_editor_and_never_quotes_the_service(HttpStatusCode status)
    {
        var error = await Failure(status, Said($"Incorrect API key provided: {Key}"));

        Assert.Equal("Claude refused the key. Check it in Project settings, AI.", error.Message);
    }

    [Fact]
    public async Task A_limit_shows_the_service_words_with_the_key_taken_out()
    {
        var error = await Failure(HttpStatusCode.TooManyRequests, Said($"Slow down, {Key}."));

        Assert.Equal("Claude is limiting this key. Slow down, (key).", error.Message);
    }

    [Fact]
    public async Task A_long_reason_is_cut()
    {
        var error = await Failure(HttpStatusCode.BadRequest, Said(new string('x', 1000)));

        Assert.True(error.Message.Length < 300);
        Assert.EndsWith("...", error.Message);
    }

    [Fact]
    public async Task A_server_fault_says_to_try_again_and_quotes_nothing()
    {
        var error = await Failure(HttpStatusCode.BadGateway, "<html>proxy page</html>");

        Assert.Equal("Claude had a problem (502). Try again in a moment.", error.Message);
    }

    [Fact]
    public async Task A_refusal_with_no_JSON_body_still_gets_a_message()
    {
        var error = await Failure(HttpStatusCode.BadRequest, "not json");

        Assert.Equal("Claude refused the request (400).", error.Message);
    }

    [Fact]
    public async Task An_answer_that_is_not_JSON_is_a_fault()
    {
        _service.Reply("<html>");

        var error = await Assert.ThrowsAsync<ChatException>(() => Channel().Post(new HttpRequestMessage(HttpMethod.Post, "https://example.test/x"), default));

        Assert.Contains("not JSON", error.Message);
    }

    [Fact]
    public async Task A_network_fault_names_the_service_and_holds_no_body()
    {
        _service.Fail(new HttpRequestException($"connection to host failed with {Key}"));

        var error = await Assert.ThrowsAsync<ChatException>(() => Channel().Post(new HttpRequestMessage(HttpMethod.Post, "https://example.test/x"), default));

        Assert.Equal("Could not reach Claude. Check the connection.", error.Message);
    }

    [Fact]
    public async Task A_timeout_is_a_fault_and_a_stop_is_not()
    {
        _service.Fail(new TaskCanceledException());
        var slow = await Assert.ThrowsAsync<ChatException>(() => Channel().Post(new HttpRequestMessage(HttpMethod.Post, "https://example.test/x"), default));
        using var stop = new CancellationTokenSource();
        await stop.CancelAsync();
        _service.Reply("{}");

        await Assert.ThrowsAnyAsync<OperationCanceledException>(() => Channel().Post(new HttpRequestMessage(HttpMethod.Post, "https://example.test/x"), stop.Token));

        Assert.Contains("took too long", slow.Message);
    }

    [Fact]
    public async Task The_key_is_read_for_each_request()
    {
        var key = "first";
        var channel = new ChatChannel(new HttpClient(_service), "Claude", () => key);

        key = "second";

        Assert.Equal("second", channel.Key);
        await Task.CompletedTask;
    }
}
