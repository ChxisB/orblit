using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Ai.Chat;
using static Orblit.Editor.App.Tests.Ai.Turns;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class ChatSessionTests
{
    static readonly Func<string, Task<bool>> s_yes = _ => Task.FromResult(true);

    readonly FakeTools _tools = new();

    ChatSession Session(IChatProvider provider, FakeTools? tools = null) => new(() => provider, () => tools ?? _tools);

    [Fact]
    public async Task A_text_answer_shows_the_person_and_the_assistant()
    {
        var chat = Session(new FakeProvider("Claude", Says("Hello")));

        await chat.Send("hi", s_yes, default);

        Assert.Equal([(ChatLineKind.Person, "hi"), (ChatLineKind.Assistant, "Hello")], chat.Lines.Select(line => (line.Kind, line.Text)));
        Assert.False(chat.Busy);
    }

    [Fact]
    public async Task A_tool_call_runs_the_tool_and_sends_its_answer_back()
    {
        var provider = new FakeProvider("Claude", Calls(("scene_outline", Args("path", "a"))), Says("Done"));
        var chat = Session(provider);

        await chat.Send("look", s_yes, default);

        var call = Assert.Single(_tools.Calls);
        Assert.Equal(("scene_outline", "a"), (call.Name, (string)call.Args["path"]!));
        var answer = Assert.Single(provider.Sends[1][^1].Results!);
        Assert.Equal(("c0", "scene_outline", false), (answer.CallId, answer.Name, answer.IsError));
        Assert.Contains("true", answer.Text);
        Assert.Equal((ChatLineKind.Tool, "scene_outline", true), (chat.Lines[1].Kind, chat.Lines[1].Text, chat.Lines[1].Ok));
        Assert.Equal("Done", chat.Lines[^1].Text);
    }

    [Fact]
    public async Task A_failed_tool_shows_its_message_and_the_model_gets_the_error()
    {
        var tools = new FakeTools((_, _) => AiResult.Failed("not_found", "No entity at /Nope."));
        var provider = new FakeProvider("Claude", Calls(("scene_outline", Args("path", "/Nope"))), Says("Sorry"));
        var chat = Session(provider, tools);

        await chat.Send("look", s_yes, default);

        Assert.Equal((ChatLineKind.Tool, "scene_outline: No entity at /Nope.", false), (chat.Lines[1].Kind, chat.Lines[1].Text, chat.Lines[1].Ok));
        var answer = Assert.Single(provider.Sends[1][^1].Results!);
        Assert.True(answer.IsError);
        Assert.Contains("not_found", answer.Text);
    }

    [Fact]
    public async Task A_tool_that_throws_is_answered_as_a_failure_so_the_next_send_still_works()
    {
        var tools = new FakeTools((_, _) => throw new InvalidOperationException("The dispatcher is gone."));
        var provider = new FakeProvider("Claude", Calls(("scene_outline", Args("path", "/"))), Says("Sorry"), Says("Fine"));
        var chat = Session(provider, tools);

        await chat.Send("look", s_yes, default);
        await chat.Send("again", s_yes, default);

        var answer = Assert.Single(provider.Sends[1][^1].Results!);
        Assert.True(answer.IsError);
        Assert.Contains("internal", answer.Text);
        Assert.Contains("InvalidOperationException", chat.Lines[1].Text);
        Assert.Equal("Fine", chat.Lines[^1].Text);
    }

    [Fact]
    public async Task A_picture_from_a_tool_goes_to_the_model_as_an_image_and_not_as_text()
    {
        var tools = new FakeTools((_, _) => new AiResult(false, new JsonObject
        {
            ["saved"] = true,
            ["image"] = new JsonObject { ["mime_type"] = "image/png", ["data"] = "AAAA" },
        }));
        var provider = new FakeProvider("Claude", Calls(("render_scene", [])), Says("Looks good"));
        var chat = Session(provider, tools);

        await chat.Send("show me", s_yes, default);

        var answer = Assert.Single(provider.Sends[1][^1].Results!);
        Assert.Equal(new ChatImage("image/png", "AAAA"), answer.Image);
        Assert.DoesNotContain("AAAA", answer.Text);
    }

    [Fact]
    public async Task A_model_that_never_stops_calling_is_stopped_after_the_limit()
    {
        var provider = new FakeProvider("Claude", Calls(("scene_outline", [])));
        var chat = Session(provider);

        await chat.Send("go", s_yes, default);

        Assert.Equal(ChatSession.StepLimit, provider.Sends.Count);
        Assert.Equal(ChatSession.StepLimit, _tools.Calls.Count);
        Assert.Equal(ChatLineKind.Notice, chat.Lines[^1].Kind);
        Assert.Contains("25 steps", chat.Lines[^1].Text);
    }

    [Theory]
    [InlineData("script_write", "path", "Player.cs", "script_write Player.cs")]
    [InlineData("script_patch", "path", "Player.cs", "script_patch Player.cs")]
    [InlineData("script_create", "path", "Player.cs", "script_create Player.cs")]
    [InlineData("graph_create", "path", "Player.ograph", "graph_create Player.ograph")]
    [InlineData("scene_create", "scene", "Level.oscn", "scene_create Level.oscn")]
    public async Task A_change_undo_cannot_bring_back_asks_first_and_names_what_it_works_on(string tool, string key, string value, string asked)
    {
        var provider = new FakeProvider("Claude", Calls((tool, Args(key, value))), Says("Done"));
        var chat = Session(provider);
        var questions = new List<string>();

        await chat.Send("write it", line =>
        {
            questions.Add(line);
            return Task.FromResult(true);
        }, default);

        Assert.Equal([asked], questions);
        Assert.Single(_tools.Calls);
    }

    [Fact]
    public async Task A_refusal_runs_nothing_and_tells_the_model()
    {
        var provider = new FakeProvider("Claude", Calls(("script_write", Args("path", "Player.cs"))), Says("Understood"));
        var chat = Session(provider);

        await chat.Send("write it", _ => Task.FromResult(false), default);

        Assert.Empty(_tools.Calls);
        var answer = Assert.Single(provider.Sends[1][^1].Results!);
        Assert.True(answer.IsError);
        Assert.Contains("declined", answer.Text);
        Assert.False(chat.Lines[1].Ok);
    }

    [Theory]
    [InlineData("scene_add_entity")]
    [InlineData("graph_add_step")]
    [InlineData("scene_save")]
    public async Task A_scene_or_graph_edit_runs_without_asking(string tool)
    {
        var provider = new FakeProvider("Claude", Calls((tool, [])), Says("Done"));
        var chat = Session(provider);

        await chat.Send("go", _ => throw new InvalidOperationException("must not ask"), default);

        Assert.Single(_tools.Calls);
    }

    [Theory]
    [InlineData("get", false)]
    [InlineData("list", false)]
    [InlineData("set", true)]
    [InlineData("reset", true)]
    public async Task A_project_setting_asks_only_when_it_changes(string action, bool asks)
    {
        var provider = new FakeProvider("Claude", Calls(("project_settings", Args("action", action))), Says("Done"));
        var chat = Session(provider);
        var asked = false;

        await chat.Send("settings", _ =>
        {
            asked = true;
            return Task.FromResult(true);
        }, default);

        Assert.Equal(asks, asked);
    }

    [Fact]
    public async Task A_stop_between_calls_answers_the_rest_so_the_history_stays_whole()
    {
        using var stop = new CancellationTokenSource();
        var tools = new FakeTools((_, _) =>
        {
            stop.Cancel();
            return new AiResult(false, new JsonObject());
        });
        var provider = new FakeProvider("Claude", Calls(("scene_outline", []), ("scene_outline", []), ("scene_outline", [])), Says("Back"));
        var chat = Session(provider, tools);

        await chat.Send("go", s_yes, stop.Token);
        await chat.Send("again", s_yes, default);

        Assert.Single(tools.Calls);
        Assert.Equal("Stopped.", chat.Lines.Single(line => line.Kind == ChatLineKind.Notice).Text);
        var answers = provider.Sends[1].Single(message => message.Role == ChatRole.Tool).Results!;
        Assert.Equal(["c0", "c1", "c2"], answers.Select(answer => answer.CallId));
        Assert.Equal([false, true, true], answers.Select(answer => answer.IsError));
        Assert.Contains("stopped", answers[2].Text);
        Assert.Equal(ChatRole.User, provider.Sends[1][^1].Role);
    }

    [Fact]
    public async Task A_question_that_throws_leaves_no_call_without_an_answer_in_the_history()
    {
        var provider = new FakeProvider("Claude", Calls(("script_write", Args("path", "Player.cs"))), Says("Back"));
        var chat = Session(provider);

        await chat.Send("write it", _ => throw new InvalidOperationException("gone"), default);
        await chat.Send("again", s_yes, default);

        Assert.Contains("gone", chat.Lines.Single(line => line.Kind == ChatLineKind.Fault).Text);
        Assert.Equal([ChatRole.User, ChatRole.User], provider.Sends[1].Select(message => message.Role));
    }

    [Fact]
    public async Task A_stop_during_a_request_ends_with_a_notice_and_no_fault()
    {
        using var stop = new CancellationTokenSource();
        await stop.CancelAsync();
        var chat = Session(new FakeProvider("Claude", Says("never")));

        await chat.Send("go", s_yes, stop.Token);

        Assert.Equal([ChatLineKind.Person, ChatLineKind.Notice], chat.Lines.Select(line => line.Kind));
    }

    [Fact]
    public async Task A_service_fault_is_a_fault_line_and_the_chat_can_go_on()
    {
        var failing = true;
        var chat = Session(new FakeProvider("Claude", () => failing ? throw new ChatException("Claude refused the key.") : new ChatTurn("Back", [])));

        await chat.Send("hi", s_yes, default);
        failing = false;
        await chat.Send("again", s_yes, default);

        Assert.Equal((ChatLineKind.Fault, "Claude refused the key."), (chat.Lines[1].Kind, chat.Lines[1].Text));
        Assert.Equal("Back", chat.Lines[^1].Text);
    }

    [Fact]
    public async Task A_reply_the_provider_cannot_read_is_a_fault_line_and_never_an_exception()
    {
        var chat = Session(new FakeProvider("Claude", () => throw new InvalidOperationException("No content.")));

        await chat.Send("hi", s_yes, default);

        Assert.Equal(ChatLineKind.Fault, chat.Lines[^1].Kind);
        Assert.Contains("No content.", chat.Lines[^1].Text);
        Assert.False(chat.Busy);
    }

    [Fact]
    public async Task A_missing_key_is_a_fault_line_that_keeps_what_the_person_wrote()
    {
        var chat = new ChatSession(() => throw new ChatException("Add a Claude key in Project settings, AI."), () => _tools);

        await chat.Send("hi", s_yes, default);

        Assert.Equal([(ChatLineKind.Person, "hi"), (ChatLineKind.Fault, "Add a Claude key in Project settings, AI.")], chat.Lines.Select(line => (line.Kind, line.Text)));
    }

    [Fact]
    public async Task A_new_service_starts_a_new_conversation_and_says_so()
    {
        var claude = new FakeProvider("Claude", Says("One"));
        var gemini = new FakeProvider("Gemini", Says("Two"));
        var current = (IChatProvider)claude;
        var chat = new ChatSession(() => current, () => _tools);
        await chat.Send("first", s_yes, default);

        current = gemini;
        await chat.Send("second", s_yes, default);

        Assert.Equal([ChatRole.User], gemini.Sends[0].Select(message => message.Role));
        Assert.Contains(chat.Lines, line => line.Kind == ChatLineKind.Notice && line.Text.StartsWith("New conversation with Gemini"));
    }

    [Fact]
    public async Task The_same_service_keeps_the_conversation()
    {
        var claude = new FakeProvider("Claude", Says("One"), Says("Two"));
        var chat = Session(claude);

        await chat.Send("first", s_yes, default);
        await chat.Send("second", s_yes, default);

        Assert.Equal([ChatRole.User, ChatRole.Assistant, ChatRole.User], claude.Sends[1].Select(message => message.Role));
    }

    [Fact]
    public async Task An_empty_reply_is_a_notice_and_is_not_kept_in_the_history()
    {
        var claude = new FakeProvider("Claude", Says(""), Says("Now"));
        var chat = Session(claude);

        await chat.Send("first", s_yes, default);
        await chat.Send("second", s_yes, default);

        Assert.Contains(chat.Lines, line => line.Kind == ChatLineKind.Notice && line.Text == "Claude sent no words.");
        Assert.DoesNotContain(claude.Sends[1], message => message.Role == ChatRole.Assistant);
    }

    [Fact]
    public async Task A_second_send_while_one_is_running_is_ignored()
    {
        var release = new TaskCompletionSource<bool>();
        var provider = new FakeProvider("Claude", Calls(("script_write", Args("path", "Player.cs"))), Says("Done"));
        var chat = Session(provider);

        var first = chat.Send("first", _ => release.Task, default);
        Assert.True(chat.Busy);
        await chat.Send("second", s_yes, default);
        release.SetResult(true);
        await first;

        Assert.Equal(2, provider.Sends.Count);
        Assert.DoesNotContain(chat.Lines, line => line.Text == "second");
    }

    [Fact]
    public async Task Words_that_are_only_spaces_are_not_sent()
    {
        var provider = new FakeProvider("Claude", Says("never"));
        var chat = Session(provider);

        await chat.Send("  \n ", s_yes, default);

        Assert.Empty(provider.Sends);
        Assert.Empty(chat.Lines);
    }

    [Fact]
    public async Task Clearing_starts_again_with_nothing_said()
    {
        var provider = new FakeProvider("Claude", Says("One"), Says("Two"));
        var chat = Session(provider);
        await chat.Send("first", s_yes, default);

        chat.Clear();
        await chat.Send("second", s_yes, default);

        Assert.Equal(["second", "Two"], chat.Lines.Select(line => line.Text));
        Assert.Single(provider.Sends[1]);
    }

    [Fact]
    public async Task The_view_is_told_about_each_line_and_when_the_chat_is_free()
    {
        var chat = Session(new FakeProvider("Claude", Says("Hello")));
        var seen = new List<(int Lines, bool Busy)>();
        chat.Changed += () => seen.Add((chat.Lines.Count, chat.Busy));

        await chat.Send("hi", s_yes, default);

        Assert.Equal((2, false), seen[^1]);
        Assert.Contains((1, true), seen);
    }

    [Fact]
    public async Task A_tool_runs_off_the_thread_that_shows_the_chat()
    {
        var caller = -1;
        var ran = -1;
        var tools = new FakeTools((_, _) =>
        {
            ran = Environment.CurrentManagedThreadId;
            return new AiResult(false, new JsonObject());
        });
        var chat = Session(new FakeProvider("Claude", Calls(("scene_outline", [])), Says("Done")), tools);

        // A thread of its own stands for the interface thread, so no pool thread can be the same one.
        await Task.Factory.StartNew(() =>
        {
            caller = Environment.CurrentManagedThreadId;
            return chat.Send("go", s_yes, default);
        }, default, TaskCreationOptions.LongRunning, TaskScheduler.Default).Unwrap();

        Assert.NotEqual(caller, ran);
        Assert.NotEqual(-1, ran);
    }
}
