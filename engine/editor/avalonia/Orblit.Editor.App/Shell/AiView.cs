using System.Globalization;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Threading;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Ai.Chat;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>What the AI link is doing, as the icon's dot shows it.</summary>
internal enum AiLinkState
{
    Off,
    Listening,
    Calling,
}

/// <summary>What the AI link panel needs of the link. It is declared here, beside the one view that calls it.</summary>
internal interface IAssistantLink
{
    bool IsOn { get; }

    CallLog Log { get; }

    void TurnOn();

    void TurnOff();
}

/// <summary>The link, the person's saved choices and keys, the project's choice of service, the client files and the chat, handed over once the editor has them.</summary>
internal sealed record AssistantParts(IAssistantLink Link, AiSettings Settings, AiChoice Choice, ClientConfig Clients, ChatSession Chat);

/// <summary>
/// The AI as a small icon in the status bar. A dot on the icon shows the link state, and turns to the warning tone
/// while the chat waits for a yes. The chat talks to the model the project chose. The settings button swaps it for the
/// link: the switch, the buttons that connect an assistant program, and the last calls it made. Both start in a popover
/// over the editor. A button in the header docks them as one panel, which the dock moves, floats or hides as any other,
/// and the same place on the panel puts them back in the popover. The header is the same in both. The popover is a
/// layer in the window and not a popup window, so a click on the icon reaches it the same way in every window system.
/// </summary>
internal sealed class AiView
{
    const double CardWidth = 380;
    const double CardHeight = 520;
    const double CardLeast = 240;
    const double DotSize = 7;
    const int ShownCalls = 8;

    // Long enough to see a call land, short enough that the dot is not stuck while the assistant thinks.
    static readonly TimeSpan s_recent = TimeSpan.FromSeconds(3);

    // The dot's colour for each state, in the order of AiLinkState. A list of cases, so it is data.
    static readonly IBrush[] s_dots = [EditorBrushes.TextDim, EditorBrushes.Done, EditorBrushes.Accent];

    readonly Button _button;
    readonly TimeProvider _time;
    readonly Action<string, string> _copy;
    readonly Border _dot = new()
    {
        Width = DotSize,
        Height = DotSize,
        CornerRadius = new CornerRadius(999),
        HorizontalAlignment = HorizontalAlignment.Right,
        VerticalAlignment = VerticalAlignment.Bottom,
        // The icon is 13 wide, so a dot inset by 3 pixels sits on its corner without the button growing.
        Margin = new Thickness(0, 0, -3, -3),
        IsHitTestVisible = false,
    };

    readonly TextBlock _state = new() { FontSize = 11, Foreground = EditorBrushes.TextDim, TextWrapping = TextWrapping.Wrap };
    readonly ToggleSwitch _switch = new() { OnContent = null, OffContent = null, MinWidth = 0, VerticalAlignment = VerticalAlignment.Center };
    readonly TextBlock _fault = Parts.FaultLine();
    readonly StackPanel _clients = new() { Spacing = Gaps.Tight };
    readonly StackPanel _calls = new() { Spacing = Gaps.Joined };
    readonly Border _chatPanel = new() { Padding = new Thickness(Gaps.Item), Child = Parts.Hint("The AI chat is not available in this window.") };
    readonly StackPanel _connectPage = new() { Spacing = Gaps.Group };
    readonly ToggleButton _settings = Parts.IconToggle("Sliders", "AI link and connected assistants");
    // The chat or the link, whichever the settings button picked.
    readonly Border _body = new();
    // The header and the body, which sit in the popover's card or in the dock's panel. A control has one parent, so
    // the one view is in one place at a time.
    readonly Control _view;
    readonly Border _card;
    readonly Border _seat = new();
    readonly Button _dock;
    readonly Button _pop;
    readonly ScrollViewer _linkPanel;
    AssistantParts? _parts;
    ChatView? _chat;

    /// <summary>The button is the status bar's AI icon. The copy action puts a text on the clipboard and names it.</summary>
    public AiView(Button button, TimeProvider time, Action<string, string> copy)
    {
        (_button, _time, _copy) = (button, time, copy);
        var icon = (Control)button.Content!;
        button.Content = null; // a control has one parent, so the icon leaves the button before the grid takes it
        button.Content = new Grid { Children = { icon, _dot } };
        AutomationProperties.SetName(_switch, "AI link");
        _switch.Click += (_, _) => SetOn(_switch.IsChecked == true);
        _linkPanel = BuildLinkPanel();
        (_dock, _pop) = (HeaderButton("DockRight", "Dock as panel", "ai:dock", DockAsPanel), HeaderButton("Popover", "Back to popover", "ai:pop", BackToPopover));
        AutomationProperties.SetName(_settings, "AI link");
        _settings.IsCheckedChanged += (_, _) =>
        {
            ShowView();
            Focus();
        };
        _view = BuildView();
        _card = BuildCard();
        Popover = new Grid { IsVisible = false, Background = Brushes.Transparent, Children = { _card } };
        // The layer covers the window while it is open, so a press outside the card lands on it and closes it, and the
        // press on the icon is that same press.
        Popover.PointerPressed += (_, e) =>
        {
            if (e.Source == Popover)
            {
                Close();
                e.Handled = true;
            }
        };
        Popover.KeyDown += OnKey;
        ShowView();
        Place();
        button.Click += (_, _) =>
        {
            if (Docked)
            {
                Requested?.Invoke();
            }
            else
            {
                Toggle();
            }
        };
        Refresh();
    }

    /// <summary>Raised when the person clicks the icon while the chat is docked. The window shows or hides the panels.</summary>
    public event Action? Requested;

    /// <summary>Raised when the person chooses to dock the chat. The window shows the panels.</summary>
    public event Action? DockRequested;

    /// <summary>Raised when the person chooses to put the chat back in the popover. The window hides the panels.</summary>
    public event Action? PopRequested;

    /// <summary>The layer the window puts over everything else, which holds the popover while it is open.</summary>
    public Control Popover { get; }

    /// <summary>The chat and the link, for the dock to hold.</summary>
    public Control Seat => _seat;

    /// <summary>Whether the chat sits in the dock's panels and not in the popover.</summary>
    internal bool Docked { get; private set; }

    internal bool IsOpen => Popover.IsVisible;

    internal Border Card => _card;

    internal ToggleButton Settings => _settings;

    internal Control ChatBody => _chatPanel;

    internal Control LinkBody => _linkPanel;

    internal ToggleSwitch Switch => _switch;

    internal Control ConnectPage => _connectPage;

    internal ChatView? Chat => _chat;

    internal string StateLine => _state.Text ?? "";

    internal string? Fault => _fault.IsVisible ? _fault.Text : null;

    internal IBrush Dot => _dot.Background!; // Refresh sets it in the constructor

    internal IReadOnlyList<Control> Calls => [.. _calls.Children.OfType<Control>()];

    internal static string StateText(AiLinkState state) => state switch
    {
        AiLinkState.Off => "Off. No assistant can reach this editor.",
        AiLinkState.Listening => "On. An assistant on this computer can connect.",
        _ => "On. An assistant is working in this editor now.",
    };

    /// <summary>
    /// Gives the view the link and starts it when the person left it on at the last run. A start that fails shows in
    /// the link panel and leaves the link off. It is called once, after the engine has started.
    /// </summary>
    internal void Attach(AssistantParts parts)
    {
        _parts = parts;
        _chat = new ChatView(parts.Chat, () => parts.Choice.Provider().Name);
        _chat.AskingChanged += Refresh;
        _chatPanel.Child = _chat.Root;
        parts.Link.Log.Added += () => Dispatcher.UIThread.Post(Touched);
        if (parts.Settings.LinkOn())
        {
            Attempt(parts.Link.TurnOn);
        }

        Refresh();
        RebuildClients();
    }

    /// <summary>Shows the link's state in the dot, the words, the switch and the list of calls.</summary>
    internal void Refresh()
    {
        var state = LinkState();
        _dot.Background = _chat is { Asking: true } ? EditorBrushes.Warn : s_dots[(int)state];
        _state.Text = _parts is null ? "The AI link is not available in this window." : StateText(state);
        _switch.IsEnabled = _parts is not null;
        _switch.IsChecked = state != AiLinkState.Off;
        RebuildCalls();
    }

    AiLinkState LinkState()
    {
        if (_parts is not { Link.IsOn: true } parts)
        {
            return AiLinkState.Off;
        }

        var calls = parts.Link.Log.Recent();
        return calls.Count > 0 && _time.GetLocalNow() - calls[^1].At < s_recent ? AiLinkState.Calling : AiLinkState.Listening;
    }

    // A call came in on the link's thread. The dot lights now and settles when the call is no longer recent.
    void Touched()
    {
        Refresh();
        DispatcherTimer.RunOnce(Refresh, s_recent);
    }

    /// <summary>Puts the cursor in the box that takes the next message.</summary>
    internal void FocusChat() => _chat?.Focus();

    /// <summary>Shows what the chat and the clients hold now. It runs when the popover or the panels open.</summary>
    internal void Reload()
    {
        Refresh();
        RebuildClients();
        _chat?.Refresh();
    }

    /// <summary>Puts the chat and the link in the dock's panel or in the popover. The window calls it as the panel shows and hides.</summary>
    internal void Hold(bool docked)
    {
        if (docked == Docked)
        {
            return;
        }

        Docked = docked;
        if (docked)
        {
            Close();
        }

        Place();
    }

    // The view leaves both places before one takes it, as a control has one parent. The button that moves it shows the
    // way it can go.
    void Place()
    {
        _card.Child = _seat.Child = null;
        (Docked ? _seat : _card).Child = _view;
        _dock.IsVisible = !Docked;
        _pop.IsVisible = Docked;
    }

    void ShowView()
    {
        _body.Child = _settings.IsChecked == true ? _linkPanel : _chatPanel;
    }

    void Toggle()
    {
        if (IsOpen)
        {
            Close();
        }
        else
        {
            Open();
        }
    }

    void Open()
    {
        Reload();
        Anchor();
        Popover.IsVisible = true;
        // The popover takes focus only after it is laid out, which is the turn after it shows.
        Dispatcher.UIThread.Post(Focus, DispatcherPriority.Input);
    }

    void Close() => Popover.IsVisible = false;

    void DockAsPanel()
    {
        DockRequested?.Invoke();
        Hold(true);
    }

    void BackToPopover()
    {
        PopRequested?.Invoke();
        Hold(false);
        Open();
    }

    // The card sits over the editor with its lower right corner just above the icon's upper right corner. The layer is
    // hidden until now and has no size, so the margins come from the panel that holds it, which the layer fills.
    void Anchor()
    {
        if (Popover.Parent is not Control host || _button.TranslatePoint(new Point(_button.Bounds.Width, 0), host) is not { } corner)
        {
            return;
        }

        _card.Margin = new Thickness(0, 0, Math.Max(0, host.Bounds.Width - corner.X), Math.Max(0, host.Bounds.Height - corner.Y + Gaps.Tight));
        _card.Height = Math.Clamp(corner.Y - Gaps.Dialog, CardLeast, CardHeight);
    }

    // The popover opens on the chat, with the cursor in the box that takes the next message.
    void Focus()
    {
        if (_settings.IsChecked != true && _chat is not null)
        {
            _chat.Focus();
            return;
        }

        _card.Focus();
    }

    void OnKey(object? sender, KeyEventArgs e)
    {
        if (e.Key == Key.Escape)
        {
            Close();
            _button.Focus();
            e.Handled = true;
        }
    }

    void SetOn(bool on)
    {
        Attempt(() =>
        {
            if (on)
            {
                _parts!.Link.TurnOn(); // the switch is disabled until the parts are set
            }
            else
            {
                _parts!.Link.TurnOff();
            }

            _parts.Settings.SetLinkOn(on);
        });
        Refresh();
    }

    // The link and the client files are optional, so whatever stops one is shown in the link panel and never ends the editor.
    void Attempt(Action change)
    {
        try
        {
            change();
            _fault.IsVisible = false;
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            _fault.Text = error.Message;
            _fault.IsVisible = true;
        }
    }

    // The header holds the settings button and the button that moves the view between the popover and the dock, at the
    // right. It keeps a margin on every side but the bottom, so the buttons never sit against the edge of a panel.
    Control BuildView()
    {
        var tools = new StackPanel
        {
            Orientation = Orientation.Horizontal,
            Spacing = Gaps.Tight,
            HorizontalAlignment = HorizontalAlignment.Right,
            Margin = new Thickness(Gaps.Item, Gaps.Item, Gaps.Item, 0),
            Children = { _settings, _dock, _pop },
        };
        DockPanel.SetDock(tools, Dock.Top);
        return new DockPanel { Children = { tools, _body } };
    }

    static Border BuildCard() => new()
    {
        Width = CardWidth,
        Height = CardHeight,
        HorizontalAlignment = HorizontalAlignment.Right,
        VerticalAlignment = VerticalAlignment.Bottom,
        CornerRadius = EditorTheme.PopoverCorners,
        Background = EditorBrushes.Popover,
        BorderBrush = EditorBrushes.LineStrong,
        BorderThickness = new Thickness(1),
        Focusable = true,
    };

    ScrollViewer BuildLinkPanel()
    {
        DockPanel.SetDock(_switch, Dock.Right);
        var title = new StackPanel { Children = { new TextBlock { Text = "AI link", FontSize = 13, FontWeight = FontWeight.SemiBold }, _state } };
        _connectPage.Children.AddRange(
        [
            new DockPanel { Children = { _switch, title } },
            _fault,
            Parts.Labeled("Connect an assistant", _clients),
            Parts.Labeled("Recent calls", _calls),
            Parts.Hint("Only programs on this computer can call. The log keeps tool names and nothing you typed."),
        ]);
        return new ScrollViewer
        {
            VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
            Content = new Border { Padding = new Thickness(Gaps.Group), Child = _connectPage },
        };
    }

    void RebuildClients()
    {
        _clients.Children.Clear();
        if (_parts is null)
        {
            return;
        }

        _clients.Children.AddRange(ClientConfig.Clients.Select(ClientRow));
        _clients.Children.Add(Row("Any other client", ActionButton("Copy command", "ai:client:other", () => Copy(_parts.Clients.CommandLine(), "the command"))));
    }

    Control ClientRow(AiClient client)
    {
        var tag = $"ai:client:{client.Name}";
        if (client.File is null)
        {
            return Row(client.Name, ActionButton("Copy command", tag, () => Copy(_parts!.Clients.PasteText(client), $"the command for {client.Name}")));
        }

        var connected = _parts!.Clients.IsConnected(client);
        return Row(client.Name, ActionButton(connected ? "Remove" : "Connect", tag, () => Change(client, connected)));
    }

    void Change(AiClient client, bool connected)
    {
        Attempt(() =>
        {
            if (connected)
            {
                _parts!.Clients.Disconnect(client);
            }
            else
            {
                _parts!.Clients.Connect(client);
            }
        });
        RebuildClients();
    }

    void Copy(string text, string what) => _copy(text, what);

    void RebuildCalls()
    {
        _calls.Children.Clear();
        var recent = _parts?.Link.Log.Recent() ?? [];
        if (recent.Count == 0)
        {
            _calls.Children.Add(Parts.Hint("No calls yet."));
            return;
        }

        _calls.Children.AddRange(recent.TakeLast(ShownCalls).Reverse().Select(CallRow));
    }

    static StackPanel CallRow(AiCall call)
    {
        var mark = new EditorIcon(call.Ok ? "Tick" : "FaultCircle") { Width = 12, Height = 12, VerticalAlignment = VerticalAlignment.Center };
        TextElement.SetForeground(mark, call.Ok ? EditorBrushes.Done : EditorBrushes.Fault);
        return new StackPanel
        {
            Orientation = Orientation.Horizontal,
            Spacing = Gaps.Item,
            Children =
            {
                Mono(call.At.ToString("HH:mm:ss", CultureInfo.InvariantCulture), EditorBrushes.TextDim),
                Mono(call.Tool, EditorBrushes.TextSoft),
                mark,
            },
        };
    }

    static TextBlock Mono(string text, IBrush tint) => new()
    {
        Text = text,
        FontFamily = EditorTheme.Mono,
        FontSize = 11,
        Foreground = tint,
        VerticalAlignment = VerticalAlignment.Center,
    };

    // A name at the left and the one button for it at the right.
    static DockPanel Row(string name, Button action)
    {
        DockPanel.SetDock(action, Dock.Right);
        return new DockPanel { Children = { action, new TextBlock { Text = name, FontSize = 12, VerticalAlignment = VerticalAlignment.Center } } };
    }

    static Button HeaderButton(string icon, string tip, string tag, Action click)
    {
        var button = Parts.IconButton(icon, tip);
        button.Tag = tag;
        AutomationProperties.SetName(button, tip);
        button.Click += (_, _) => click();
        return button;
    }

    static Button ActionButton(string label, string tag, Action click)
    {
        var button = new Button { Content = label, Tag = tag, Classes = { EditorTheme.TextButton, EditorTheme.Small } };
        button.Click += (_, _) => click();
        return button;
    }
}
