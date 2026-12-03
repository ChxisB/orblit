using System.Globalization;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Controls.Primitives;
using Avalonia.Controls.Primitives.PopupPositioning;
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

/// <summary>What the AI popover needs of the link. It is declared here, beside the one view that calls it.</summary>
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
/// while the chat waits for a yes. The icon opens one popover with two pages. Chat talks to the model the project
/// chose. Connect holds the switch, the buttons that connect an assistant program, and the last calls it made. A
/// second click, Escape and a click outside close it. The popover is over the editor, so it takes no room from any panel.
/// </summary>
internal sealed class AiView
{
    const double CardWidth = 380;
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
    readonly Segments _tabs = new("Chat", "Connect");
    readonly Border _chatPage = new() { Child = Parts.Hint("The AI chat is not available in this window.") };
    readonly StackPanel _connectPage = new() { Spacing = Gaps.Group, IsVisible = false };
    readonly Border _card;
    readonly Popup _popup;
    AssistantParts? _parts;
    ChatView? _chat;

    /// <summary>The button is the status bar's AI icon. The copy action puts a text on the clipboard and names it.</summary>
    public AiView(Button button, TimeProvider time, Action<string, string> copy)
    {
        (_button, _time, _copy) = (button, time, copy);
        var icon = (Control)button.Content!;
        button.Content = null;
        AutomationProperties.SetName(_switch, "AI link");
        _switch.Click += (_, _) => SetOn(_switch.IsChecked == true);
        _tabs.Changed += ShowPage;
        _card = BuildCard();
        _popup = new Popup
        {
            PlacementTarget = button,
            Placement = PlacementMode.AnchorAndGravity,
            PlacementAnchor = PopupAnchor.TopRight,
            PlacementGravity = PopupGravity.TopLeft,
            VerticalOffset = -Gaps.Tight,
            IsLightDismissEnabled = true,
            Child = _card,
        };
        // A popup with no parent never opens and takes no theme, so it sits in the icon's own grid.
        button.Content = new Grid { Children = { icon, _dot, _popup } };
        // The popup's tree takes focus only after it is laid out, which is the turn after Opened.
        _popup.Opened += (_, _) => Dispatcher.UIThread.Post(Focus, DispatcherPriority.Input);
        // A click on a button in the card bubbles to the popup's parent, so only the icon's own click toggles.
        button.Click += (_, e) =>
        {
            if (e.Source == button)
            {
                Toggle();
            }
        };
        Refresh();
    }

    internal Popup Popup => _popup;

    internal Border Card => _card;

    internal ToggleSwitch Switch => _switch;

    internal Segments Tabs => _tabs;

    internal Control ChatPage => _chatPage;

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
    /// the popover and leaves the link off. It is called once, after the engine has started.
    /// </summary>
    internal void Attach(AssistantParts parts)
    {
        _parts = parts;
        _chat = new ChatView(parts.Chat, () => parts.Choice.Provider().Name);
        _chat.AskingChanged += Refresh;
        _chatPage.Child = _chat.Root;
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

    void Toggle()
    {
        if (_popup.IsOpen)
        {
            _popup.IsOpen = false;
            return;
        }

        Refresh();
        RebuildClients();
        _chat?.Refresh();
        _popup.IsOpen = true;
    }

    // The popover opens on the chat, with the cursor in the box that takes the next message.
    void Focus()
    {
        if (_tabs.SelectedIndex == 0 && _chat is not null)
        {
            _chat.Focus();
            return;
        }

        _card.Focus();
    }

    void ShowPage()
    {
        _chatPage.IsVisible = _tabs.SelectedIndex == 0;
        _connectPage.IsVisible = !_chatPage.IsVisible;
        Focus();
    }

    void OnKey(object? sender, KeyEventArgs e)
    {
        if (e.Key == Key.Escape)
        {
            _popup.IsOpen = false;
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

    // The link and the client files are optional, so whatever stops one is shown in the popover and never ends the editor.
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

    Border BuildCard()
    {
        DockPanel.SetDock(_switch, Dock.Right);
        var title = new StackPanel { Children = { new TextBlock { Text = "AI link", FontSize = 13, FontWeight = FontWeight.SemiBold }, _state } };
        var card = new Border
        {
            Width = CardWidth,
            Padding = new Thickness(Gaps.Group),
            CornerRadius = EditorTheme.PopoverCorners,
            Background = EditorBrushes.Popover,
            BorderBrush = EditorBrushes.LineStrong,
            BorderThickness = new Thickness(1),
            Focusable = true,
            Child = new StackPanel { Spacing = Gaps.Group, Children = { _tabs, _chatPage, _connectPage } },
        };
        _connectPage.Children.AddRange(
        [
            new DockPanel { Children = { _switch, title } },
            _fault,
            Parts.Labeled("Connect an assistant", _clients),
            Parts.Labeled("Recent calls", _calls),
            Parts.Hint("Only programs on this computer can call. The log keeps tool names and nothing you typed."),
        ]);
        card.KeyDown += OnKey;
        return card;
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

    static Button ActionButton(string label, string tag, Action click)
    {
        var button = new Button { Content = label, Tag = tag, Classes = { EditorTheme.TextButton, EditorTheme.Small } };
        button.Click += (_, _) => click();
        return button;
    }
}
