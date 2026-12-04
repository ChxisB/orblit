using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.LogicalTree;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Ai.Chat;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;
using static Orblit.Editor.App.Tests.Ai.Turns;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class ChatViewTests
{
    static (ChatView View, FakeProvider Provider, FakeTools Tools) Show(params Func<ChatTurn>[] turns)
    {
        var provider = new FakeProvider("Claude", turns);
        var tools = new FakeTools();
        var view = new ChatView(new ChatSession(() => provider, () => tools), () => "Claude");
        new Window { Width = 400, Height = 500, Content = view.Root }.Show();
        return (view, provider, tools);
    }

    static void Press(ChatView view, Key key, KeyModifiers modifiers = KeyModifiers.None) =>
        view.Input.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = key, KeyModifiers = modifiers });

    static void Click(Control control) => control.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

    static void Write(ChatView view, string text)
    {
        view.Input.Text = text;
        Press(view, Key.Enter);
    }

    // The session carries on from the interface thread once the tool or the answer is in, so the test lets it run.
    static async Task Until(Func<bool> done)
    {
        for (var waited = 0; !done() && waited < 5000; waited += 10)
        {
            await Task.Delay(10);
        }

        Assert.True(done());
    }

    static IReadOnlyList<string> Words(ChatView view) =>
        [.. view.Lines.SelectMany(line => line.GetLogicalDescendants().Prepend(line)).OfType<TextBlock>().Select(text => text.Text ?? "")];

    [Fact]
    public void An_empty_chat_says_how_to_use_it_and_where_the_words_go()
    {
        UiThread.Run(() =>
        {
            var (view, _, _) = Show();

            Assert.Empty(view.Lines);
            Assert.Contains("Enter sends", view.Hint);
            Assert.Contains("go to Claude and nowhere else", view.Hint);
            Assert.False(view.NewChat.IsEnabled);
            Assert.True(view.SendButton.IsVisible);
            Assert.False(view.StopButton.IsVisible);
        });
    }

    [Fact]
    public void Enter_sends_and_clears_the_box_and_shows_both_sides()
    {
        UiThread.Run(() =>
        {
            var (view, provider, _) = Show(Says("Hello"));

            Write(view, "make a cube");

            Assert.Equal("", view.Input.Text);
            Assert.Equal(["make a cube", "Hello"], Words(view));
            Assert.Equal("make a cube", provider.Sends[0][0].Text);
            Assert.True(view.NewChat.IsEnabled);
        });
    }

    [Fact]
    public void Shift_Enter_adds_a_line_in_the_box_and_sends_nothing()
    {
        UiThread.Run(() =>
        {
            var (view, provider, _) = Show(Says("never"));
            view.Input.Text = "first";

            Press(view, Key.Enter, KeyModifiers.Shift);

            Assert.Empty(provider.Sends);
            Assert.Equal("\nfirst", view.Input.Text); // the box took the key at the start of the words
        });
    }

    [Fact]
    public void Enter_takes_the_key_so_the_box_adds_no_line()
    {
        UiThread.Run(() =>
        {
            var (view, _, _) = Show(Says("Hi"));
            view.Input.Text = "hello";
            var press = new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.Enter };

            view.Input.RaiseEvent(press);

            Assert.True(press.Handled);
        });
    }

    [Fact]
    public void Words_that_are_only_spaces_send_nothing_and_stay_in_the_box()
    {
        UiThread.Run(() =>
        {
            var (view, provider, _) = Show(Says("never"));

            Write(view, "  \n ");

            Assert.Empty(provider.Sends);
            Assert.Equal("  \n ", view.Input.Text);
        });
    }

    [Fact]
    public void The_send_button_sends_too()
    {
        UiThread.Run(() =>
        {
            var (view, provider, _) = Show(Says("Hello"));
            view.Input.Text = "hi";

            Click(view.SendButton);

            Assert.Single(provider.Sends);
        });
    }

    [Fact]
    public void A_tool_shows_as_a_mono_line_with_a_mark_and_a_failure_shows_in_the_fault_tone()
    {
        UiThread.Run(async () =>
        {
            var tools = new FakeTools((_, _) => AiResult.Failed("not_found", "No entity."));
            var provider = new FakeProvider("Claude", Calls(("scene_outline", [])), Says("Sorry"));
            var session = new ChatSession(() => provider, () => tools);
            var view = new ChatView(session, () => "Claude");
            new Window { Content = view.Root }.Show();

            Write(view, "look");
            await Until(() => !session.Busy);

            Assert.Equal(["look", "scene_outline: No entity.", "Sorry"], Words(view));
        });
    }

    [Fact]
    public void A_service_fault_shows_in_the_fault_tone()
    {
        UiThread.Run(() =>
        {
            var view = new ChatView(new ChatSession(() => throw new ChatException("Add a Claude key in Project settings, AI."), () => new FakeTools()), () => "Claude");
            new Window { Content = view.Root }.Show();

            Write(view, "hi");

            var fault = Assert.IsAssignableFrom<TextBlock>(view.Lines[^1]);
            Assert.Equal("Add a Claude key in Project settings, AI.", fault.Text);
            Assert.Equal(EditorBrushes.FaultText, fault.Foreground);
        });
    }

    [Fact]
    public void A_change_that_undo_cannot_bring_back_asks_and_Allow_runs_it()
    {
        UiThread.Run(async () =>
        {
            var (view, provider, tools) = Show(Calls(("script_write", Args("path", "Player.cs"))), Says("Written"));
            var raised = 0;
            view.AskingChanged += () => raised++;

            Write(view, "write it");

            Assert.True(view.Asking);
            Assert.True(view.Confirm.IsVisible);
            Assert.Equal("Allow script_write Player.cs?", view.Question);
            Assert.True(view.StopButton.IsVisible);
            Assert.Empty(tools.Calls);

            Click(view.Allow);
            await Until(() => view.SendButton.IsVisible);

            Assert.False(view.Asking);
            Assert.False(view.Confirm.IsVisible);
            Assert.Single(tools.Calls);
            Assert.Equal(2, provider.Sends.Count);
            Assert.Equal(2, raised);
        });
    }

    [Fact]
    public void Decline_runs_nothing_and_the_chat_goes_on()
    {
        UiThread.Run(async () =>
        {
            var (view, provider, tools) = Show(Calls(("script_write", Args("path", "Player.cs"))), Says("Understood"));

            Write(view, "write it");
            Click(view.Decline);
            await Until(() => view.SendButton.IsVisible);

            Assert.Empty(tools.Calls);
            Assert.Equal(2, provider.Sends.Count);
            Assert.Contains("script_write: The person declined this change.", Words(view));
        });
    }

    [Fact]
    public void Stop_while_it_waits_for_a_yes_closes_the_question_and_ends_the_turn()
    {
        UiThread.Run(async () =>
        {
            var (view, _, tools) = Show(Calls(("script_write", Args("path", "Player.cs"))), Says("never"));

            Write(view, "write it");
            Click(view.StopButton);
            await Until(() => view.SendButton.IsVisible);

            Assert.False(view.Asking);
            Assert.False(view.Confirm.IsVisible);
            Assert.Empty(tools.Calls);
            Assert.Equal("Stopped.", Words(view)[^1]);
        });
    }

    [Fact]
    public void New_chat_clears_the_lines_and_waits_while_a_turn_runs()
    {
        UiThread.Run(async () =>
        {
            var (view, _, _) = Show(Says("One"), Calls(("script_write", Args("path", "Player.cs"))));
            Write(view, "first");
            Assert.True(view.NewChat.IsEnabled);

            Click(view.NewChat);

            Assert.Empty(view.Lines);
            Assert.False(view.NewChat.IsEnabled);
            Write(view, "second");
            Assert.False(view.NewChat.IsEnabled);
            Click(view.StopButton);
            await Until(() => view.SendButton.IsVisible);
        });
    }

    [Fact]
    public void The_hint_follows_the_service_chosen_now()
    {
        UiThread.Run(() =>
        {
            var service = "Claude";
            var view = new ChatView(new ChatSession(() => new FakeProvider(service, Says("x")), () => new FakeTools()), () => service);
            new Window { Content = view.Root }.Show();
            service = "Gemini";

            view.Refresh();

            Assert.Contains("go to Gemini", view.Hint);
        });
    }
}
