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
    Button _icon = null!; // Open sets it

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
        _icon = button;
        new Window { Width = 400, Height = 300, Content = new Panel { Children = { button, view.Popover } } }.Show();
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
        view.ConnectPage.GetVisualDescendants().OfType<Button>().Single(each => Equals(each.Tag, $"ai:client:{client}"));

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
    public void Before_the_link_is_attached_the_panel_says_so_and_the_switch_is_off_limits()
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
    public void The_icon_opens_the_popover_and_the_next_click_closes_it()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            var asked = 0;
            view.Requested += () => asked++;
            Assert.False(view.IsOpen);

            Click(_icon);
            Assert.True(view.IsOpen);

            Click(_icon);
            Assert.False(view.IsOpen);
            Assert.Equal(0, asked);
        });
    }

    [Fact]
    public void While_docked_the_icon_asks_the_window_and_leaves_the_popover_shut()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            var asked = 0;
            view.Requested += () => asked++;
            view.Hold(true);

            Click(_icon);

            Assert.Equal(1, asked);
            Assert.False(view.IsOpen);
        });
    }

    // The layer covers the icon while the popover is open, so the second press must close it and not open it again.
    [Fact]
    public void A_real_press_on_the_icon_opens_the_popover_and_the_next_press_closes_it()
    {
        UiThread.Run(() =>
        {
            var (window, view, icon) = Placed();

            Tap(window, icon);
            Assert.True(view.IsOpen);

            Tap(window, icon);
            Assert.False(view.IsOpen);

            Tap(window, icon);
            Assert.True(view.IsOpen);
        });
    }

    [Fact]
    public void A_press_outside_the_card_closes_the_popover_and_a_press_inside_keeps_it()
    {
        UiThread.Run(() =>
        {
            var (window, view, icon) = Placed();
            Tap(window, icon);
            var inside = view.Card.TranslatePoint(new Point(view.Card.Bounds.Width / 2, 4), window)!.Value;

            Tap(window, inside);
            Assert.True(view.IsOpen);

            Tap(window, new Point(5, 5));
            Assert.False(view.IsOpen);
        });
    }

    [Fact]
    public void Escape_closes_the_popover_and_returns_to_the_icon()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            Click(_icon);

            view.Card.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.Escape });

            Assert.False(view.IsOpen);
        });
    }

    [Fact]
    public void The_popover_card_stays_inside_the_window_above_the_icon()
    {
        UiThread.Run(() =>
        {
            var (window, view, icon) = Placed();

            Tap(window, icon);
            window.UpdateLayout();

            var card = view.Card.TranslatePoint(default, window)!.Value;
            Assert.True(card.X >= 0 && card.Y >= 0);
            Assert.True(card.X + view.Card.Bounds.Width <= window.Bounds.Width);
            Assert.True(card.Y + view.Card.Bounds.Height <= icon.Y);
        });
    }

    [Fact]
    public void The_popover_holds_the_chat_and_the_settings_button_swaps_it_for_the_link_and_back()
    {
        UiThread.Run(() =>
        {
            var view = Open();

            Assert.True(Holds(view.Card, view.ChatBody));
            Assert.False(Holds(view.Card, view.LinkBody));

            view.Settings.IsChecked = true;

            Assert.True(Holds(view.Card, view.LinkBody));
            Assert.False(Holds(view.Card, view.ChatBody));

            view.Settings.IsChecked = false;

            Assert.True(Holds(view.Card, view.ChatBody));
            Assert.False(Holds(view.Card, view.LinkBody));
        });
    }

    [Fact]
    public void The_dock_button_raises_the_request_and_moves_the_view_into_the_seat()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            var asked = 0;
            view.DockRequested += () => asked++;
            Click(_icon);

            Click(Tagged(view.Card, "ai:dock"));

            Assert.Equal(1, asked);
            Assert.True(view.Docked);
            Assert.False(view.IsOpen);
            Assert.True(Holds(view.Seat, view.ChatBody));
            Assert.False(Holds(view.Card, view.ChatBody));
        });
    }

    [Fact]
    public void The_back_button_raises_the_request_and_opens_the_popover_with_the_chat_in_it()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            var asked = 0;
            view.PopRequested += () => asked++;
            view.Hold(true);

            Click(Tagged(view.Seat, "ai:pop"));

            Assert.Equal(1, asked);
            Assert.False(view.Docked);
            Assert.True(view.IsOpen);
            Assert.True(Holds(view.Card, view.ChatBody));
            Assert.False(Holds(view.Seat, view.ChatBody));
        });
    }

    [Fact]
    public void The_header_is_the_same_in_the_card_and_the_seat_and_each_body_has_one_parent()
    {
        UiThread.Run(() =>
        {
            var view = Open();

            Assert.True(Holds(view.Card, view.Settings));
            Assert.True(Tagged(view.Card, "ai:dock").IsVisible);
            Assert.False(Tagged(view.Card, "ai:pop").IsVisible);
            view.Hold(true);

            Assert.True(Holds(view.Seat, view.Settings));
            Assert.False(Tagged(view.Seat, "ai:dock").IsVisible);
            Assert.True(Tagged(view.Seat, "ai:pop").IsVisible);
            view.Hold(false);
            view.Hold(true);
            view.Hold(false);

            Assert.Equal(1, new[] { view.Card, view.Seat }.Count(place => Holds(place, view.ChatBody)));
            Assert.Null(view.LinkBody.Parent);
        });
    }

    [Fact]
    public void The_header_buttons_are_icons_with_a_tip_and_a_gap_above_them()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            view.Hold(true);
            new Window { Content = view.Seat }.Show();
            Dispatcher.UIThread.RunJobs();

            var back = Tagged(view.Seat, "ai:pop");

            Assert.IsType<EditorIcon>(back.Content);
            Assert.IsType<EditorIcon>(view.Settings.Content);
            Assert.Equal("Back to popover", ToolTip.GetTip(back));
            Assert.True(back.TranslatePoint(default, view.Seat)!.Value.Y >= Gaps.Item);
        });
    }

    [Fact]
    public void The_settings_button_works_while_docked_and_keeps_the_view_in_the_seat()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            view.Hold(true);

            view.Settings.IsChecked = true;

            Assert.True(Holds(view.Seat, view.LinkBody));
            Assert.Null(view.ChatBody.Parent);
        });
    }

    static Button Tagged(Control place, string tag) => place.GetVisualDescendants().OfType<Button>().Single(each => Equals(each.Tag, tag));

    static bool Holds(Control place, Control body) => body.GetVisualAncestors().Contains(place);

    // The icon sits at the lower right of the window, as in the status bar, so the card has room above it.
    (Window Window, AiView View, Point Icon) Placed()
    {
        var button = Parts.IconButton("Sparkle", "AI link", 14);
        button.HorizontalAlignment = HorizontalAlignment.Right;
        button.VerticalAlignment = VerticalAlignment.Bottom;
        var view = new AiView(button, _time, (_, _) => { });
        var window = new Window { Width = 600, Height = 700, Content = new Panel { Children = { button, view.Popover } } };
        window.Show();
        window.UpdateLayout();
        var icon = button.TranslatePoint(new Point(button.Bounds.Width / 2, button.Bounds.Height / 2), window)!.Value;
        return (window, view, icon);
    }

    static void Tap(Window window, Point at)
    {
        window.MouseDown(at, MouseButton.Left);
        window.MouseUp(at, MouseButton.Left);
        Dispatcher.UIThread.RunJobs();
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
    public void Before_the_chat_is_attached_the_chat_panel_has_no_chat_and_after_it_holds_it()
    {
        UiThread.Run(() =>
        {
            var view = Open(attach: false);
            Assert.Null(view.Chat);

            view.Attach(new AssistantParts(_link, new AiSettings(_store), new AiChoice("/no/project"), _clients, _chat));

            Assert.Same(view.Chat!.Root, ((Border)view.ChatBody).Child);
        });
    }

    [Fact]
    public void The_cursor_goes_to_the_chat_box_when_the_chat_is_focused()
    {
        UiThread.Run(() =>
        {
            var view = Open();
            view.Hold(true);
            new Window { Content = view.Seat }.Show();

            view.FocusChat();
            Dispatcher.UIThread.RunJobs();

            Assert.True(view.Chat!.Input.IsFocused);
        });
    }

    [Fact]
    public void The_dot_warns_while_the_chat_waits_for_a_yes_even_when_the_panel_is_hidden()
    {
        UiThread.Run(() =>
        {
            var view = Open(chat: new ChatSession(() => new FakeProvider("Claude", Calls(("script_write", Args("path", "Player.cs")))), () => new FakeTools()));
            var quiet = view.Dot;
            view.Chat!.Input.Text = "write it";

            view.Chat.Input.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.Enter });

            Assert.True(view.Chat.Asking);
            Assert.Equal(EditorBrushes.Warn, view.Dot);
            Click(view.Chat.Decline);
            Assert.Equal(quiet, view.Dot);
        });
    }
}
