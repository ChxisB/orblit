using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Ai.Chat;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;
using static Orblit.Editor.App.Tests.Ai.Turns;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class AiViewTests : IDisposable
{
    readonly string _folder = Directory.CreateTempSubdirectory("ai-view").FullName;
    readonly ManualTime _time = new();
    readonly FakeAssistantLink _link;
    readonly EditorSettings _store;
    readonly ClientConfig _clients;
    readonly ChatSession _chat = new(() => new FakeProvider("Claude", () => new ChatTurn("Hello", [])), () => new FakeTools());
    readonly List<(string Text, string What)> _copied = [];

    public AiViewTests()
    {
        _link = new FakeAssistantLink(_time);
        _store = new EditorSettings(Path.Combine(_folder, "editor_settings.cfg"));
        _clients = new ClientConfig(Path.Combine(_folder, "home"), Path.Combine(_folder, "settings"), new EditorLaunch("/apps/orblit", []), "/games/Hero");
    }

    public void Dispose() => Directory.Delete(_folder, true);

    AiView Open(bool attach = true, bool remembered = false, ChatSession? chat = null)
    {
        var button = Parts.IconButton("Sparkle", "AI link", 13);
        var view = new AiView(button, _time, (text, what) => _copied.Add((text, what)));
        new Window { Width = 400, Height = 300, Content = button }.Show();
        if (remembered)
        {
            new AiSettings(_store).SetLinkOn(true);
        }

        if (attach)
        {
            view.Attach(new AssistantParts(_link, new AiSettings(_store), new AiChoice("/no/project"), _clients, chat ?? _chat));
        }

        return view;
    }

    static void Click(Control control) => control.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

    static void Flip(AiView view)
    {
        view.Switch.IsChecked = view.Switch.IsChecked != true;
        Click(view.Switch);
    }

    static Button ButtonOf(AiView view, string client) =>
        view.Card.GetVisualDescendants().OfType<Button>().Single(each => Equals(each.Tag, $"ai:client:{client}"));

    static string Press(AiView view) => (string)ButtonOf(view, "Cursor").Content!;

    [Fact]
    public void Each_state_has_its_own_words()
    {
        var words = new[] { AiLinkState.Off, AiLinkState.Listening, AiLinkState.Calling }.Select(AiView.StateText).ToArray();

        Assert.Equal(3, words.Distinct().Count());
        Assert.StartsWith("Off", words[0]);
        Assert.StartsWith("On", words[1]);
        Assert.Contains("working", words[2]);
    }

    [Fact]
    public void Before_the_link_is_attached_the_popover_says_so_and_the_switch_is_off_limits()
    {
        UiThread.Run(() =>
        {
            var view = Open(attach: false);

            Assert.Contains("not available", view.StateLine);
            Assert.False(view.Switch.IsEnabled);
        });
    }

    [Fact]
    public void A_new_install_starts_with_the_link_off_and_a_quiet_dot()
    {
        UiThread.Run(() =>
        {
            var view = Open();

            Assert.False(_link.IsOn);
            Assert.False(view.Switch.IsChecked);
            Assert.Equal(AiView.StateText(AiLinkState.Off), view.StateLine);
        });
    }

    [Fact]
    public void A_link_left_on_starts_when_the_view_is_attached()
    {
        UiThread.Run(() =>
        {
            var view = Open(remembered: true);

            Assert.True(_link.IsOn);
            Assert.True(view.Switch.IsChecked);
            Assert.Equal(AiView.StateText(AiLinkState.Listening), view.StateLine);
        });
    }

    [Fact]
    public void The_switch_turns_the_link_on_and_off_and_keeps_the_choice()
    {
        UiThread.Run(() =>
        {
            var view = Open();

            Flip(view);
            Assert.True(_link.IsOn);
            Assert.True(new AiSettings(_store).LinkOn());

            Flip(view);
            Assert.False(_link.IsOn);
            Assert.False(new AiSettings(_store).LinkOn());
        });
    }

    [Fact]
    public void A_link_that_cannot_start_shows_why_and_leaves_the_switch_off()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            _link.Refuses = new IOException("The record could not be written.");

            Flip(view);

            Assert.Equal("The record could not be written.", view.Fault);
            Assert.False(view.Switch.IsChecked);
            Assert.False(new AiSettings(_store).LinkOn());

            _link.Refuses = null;
            Flip(view);

            Assert.Null(view.Fault);
            Assert.True(view.Switch.IsChecked);
        });
    }

    [Fact]
    public void Any_start_failure_is_shown_and_never_escapes()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            _link.Refuses = new System.Net.Sockets.SocketException();

            Flip(view);

            Assert.NotNull(view.Fault);
            Assert.False(_link.IsOn);
        });
    }

    [Fact]
    public void A_remembered_link_that_cannot_start_shows_why_and_keeps_the_choice_for_next_time()
    {
        UiThread.Run(() =>
        {
            _link.Refuses = new IOException("No room for the record.");

            var view = Open(remembered: true);

            Assert.Equal("No room for the record.", view.Fault);
            Assert.False(_link.IsOn);
            Assert.True(new AiSettings(_store).LinkOn());
        });
    }

    [Fact]
    public void The_icon_opens_the_popover_and_a_second_click_shuts_it()
    {
        UiThread.Run(() =>
        {
            var button = Parts.IconButton("Sparkle", "AI link", 13);
            var view = new AiView(button, _time, (_, _) => { });
            new Window { Content = button }.Show();

            Click(button);
            Assert.True(view.Popup.IsOpen);

            Click(button);
            Assert.False(view.Popup.IsOpen);
        });
    }

    [Fact]
    public void The_popover_is_drawn_in_the_window_and_a_click_inside_it_leaves_it_open()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            var icon = (Button)view.Popup.PlacementTarget!;

            Click(icon);
            Dispatcher.UIThread.RunJobs();

            Assert.NotNull(TopLevel.GetTopLevel(view.Card));
            Click(ButtonOf(view, "Cursor"));
            Click(view.Switch);
            Assert.True(view.Popup.IsOpen);
        });
    }

    // The icon sits at the bottom right of a window, as in the status bar, so the popover opens above it.
    (AiView View, Window Window, Point Icon) Anchored()
    {
        var button = Parts.IconButton("Sparkle", "AI link", 14);
        button.HorizontalAlignment = HorizontalAlignment.Right;
        button.VerticalAlignment = VerticalAlignment.Bottom;
        var view = new AiView(button, _time, (_, _) => { });
        var window = new Window { Width = 600, Height = 400, Content = button };
        window.Show();
        window.UpdateLayout();
        return (view, window, button.TranslatePoint(new Point(button.Bounds.Width / 2, button.Bounds.Height / 2), window)!.Value);
    }

    static void Tap(Window window, Point at)
    {
        window.MouseDown(at, MouseButton.Left);
        window.MouseUp(at, MouseButton.Left);
        Dispatcher.UIThread.RunJobs();
    }

    [Fact]
    public void A_real_press_on_the_icon_opens_the_popover_and_the_next_press_shuts_it_for_good()
    {
        UiThread.Run(() =>
        {
            var (view, window, icon) = Anchored();

            Tap(window, icon);
            Assert.True(view.Popup.IsOpen);

            // The press that dismisses the popover must not also reach the icon, or the popover would open again.
            Tap(window, icon);
            Assert.False(view.Popup.IsOpen);
        });
    }

    [Fact]
    public void A_real_press_outside_the_popover_shuts_it()
    {
        UiThread.Run(() =>
        {
            var (view, window, icon) = Anchored();
            Tap(window, icon);

            Tap(window, new Point(5, 5));

            Assert.False(view.Popup.IsOpen);
        });
    }

    [Fact]
    public void Escape_shuts_the_popover()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            view.Popup.IsOpen = true;

            view.Card.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.Escape });

            Assert.False(view.Popup.IsOpen);
        });
    }

    [Fact]
    public void The_dot_lights_for_a_call_and_settles_when_the_call_is_no_longer_recent()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            Flip(view);
            var quiet = view.Dot;

            _link.Log.Add("scene_outline", true);
            view.Refresh();
            var calling = view.Dot;
            Assert.Equal(AiView.StateText(AiLinkState.Calling), view.StateLine);

            _time.Advance(TimeSpan.FromSeconds(4));
            view.Refresh();

            Assert.NotEqual(quiet, calling);
            Assert.Equal(AiView.StateText(AiLinkState.Listening), view.StateLine);
            Assert.Equal(quiet, view.Dot);
        });
    }

    [Fact]
    public void The_calls_list_shows_the_newest_first_with_its_time_and_a_hint_when_empty()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            Assert.Equal("No calls yet.", Assert.IsType<TextBlock>(Assert.Single(view.Calls)).Text);

            _link.Log.Add("scene_outline", true);
            _time.Advance(TimeSpan.FromSeconds(5));
            _link.Log.Add("entity_add", false);
            view.Refresh();

            var rows = view.Calls.Select(row => row.GetVisualDescendants().OfType<TextBlock>().Select(text => text.Text!).ToArray()).ToArray();
            Assert.Equal(["16:33:05", "entity_add"], rows[0]);
            Assert.Equal(["16:33:00", "scene_outline"], rows[1]);
        });
    }

    [Fact]
    public void The_list_keeps_only_the_last_eight_calls()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            foreach (var number in Enumerable.Range(1, 12))
            {
                _link.Log.Add($"tool_{number}", true);
            }

            view.Refresh();

            Assert.Equal(8, view.Calls.Count);
        });
    }

    [Fact]
    public void Connect_writes_the_entry_in_the_client_file_and_Remove_takes_it_out()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            Assert.Equal("Connect", Press(view));

            Click(ButtonOf(view, "Cursor"));
            Assert.Equal("Remove", Press(view));
            Assert.True(_clients.IsConnected(ClientConfig.Clients.Single(each => each.Name == "Cursor")));

            Click(ButtonOf(view, "Cursor"));
            Assert.Equal("Connect", Press(view));
            Assert.Null(view.Fault);
        });
    }

    [Fact]
    public void A_client_file_that_cannot_be_changed_shows_why_and_is_left_alone()
    {
        UiThread.Run(() =>
        {
            var file = _clients.FileOf(ClientConfig.Clients.Single(each => each.Name == "Cursor"))!;
            Directory.CreateDirectory(Path.GetDirectoryName(file)!);
            File.WriteAllText(file, "{ // a comment\n}");
            var view = Open();

            Click(ButtonOf(view, "Cursor"));

            Assert.Contains("Add the command by hand", view.Fault);
            Assert.Equal("{ // a comment\n}", File.ReadAllText(file));
        });
    }

    [Fact]
    public void A_client_with_no_file_copies_its_command_and_names_it()
    {
        UiThread.Run(() =>
        {
            var view = Open();

            Click(ButtonOf(view, "Claude Code"));
            Click(ButtonOf(view, "other"));

            Assert.Equal(("claude mcp add orblit -- /apps/orblit --mcp --attach --project /games/Hero", "the command for Claude Code"), _copied[0]);
            Assert.Equal(("/apps/orblit --mcp --attach --project /games/Hero", "the command"), _copied[1]);
        });
    }

    [Fact]
    public void The_popover_opens_on_the_chat_and_Connect_shows_the_link()
    {
        UiThread.Run(() =>
        {
            var view = Open();

            Click((Button)view.Popup.PlacementTarget!);

            Assert.Equal(0, view.Tabs.SelectedIndex);
            Assert.True(view.ChatPage.IsVisible);
            Assert.False(view.ConnectPage.IsVisible);
            view.Tabs.SelectedIndex = 1;
            Assert.False(view.ChatPage.IsVisible);
            Assert.True(view.ConnectPage.IsVisible);
            view.Tabs.SelectedIndex = 0;
            Assert.True(view.ChatPage.IsVisible);
        });
    }

    [Fact]
    public void Before_the_chat_is_attached_the_chat_page_says_it_is_not_available()
    {
        UiThread.Run(() =>
        {
            var view = Open(attach: false);

            Assert.Null(view.Chat);
            Assert.True(view.ChatPage.IsVisible);
        });
    }

    [Fact]
    public void The_cursor_goes_to_the_chat_box_when_the_popover_opens()
    {
        UiThread.Run(() =>
        {
            var view = Open();

            Click((Button)view.Popup.PlacementTarget!);
            Dispatcher.UIThread.RunJobs();

            Assert.True(view.Chat!.Input.IsFocused);
        });
    }

    [Fact]
    public void The_dot_warns_while_the_chat_waits_for_a_yes_even_when_the_popover_is_shut()
    {
        UiThread.Run(() =>
        {
            var view = Open(chat: new ChatSession(() => new FakeProvider("Claude", Calls(("script_write", Args("path", "Player.cs")))), () => new FakeTools()));
            var quiet = view.Dot;
            view.Chat!.Input.Text = "write it";

            view.Chat.Input.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.Enter });

            Assert.False(view.Popup.IsOpen);
            Assert.True(view.Chat.Asking);
            Assert.Equal(EditorBrushes.Warn, view.Dot);
            Click(view.Chat.Decline);
            Assert.Equal(quiet, view.Dot);
        });
    }
}
