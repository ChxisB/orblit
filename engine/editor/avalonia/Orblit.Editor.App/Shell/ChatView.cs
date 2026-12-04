using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Threading;
using Orblit.Editor.App.Ai.Chat;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>
/// The chat panel: the lines said so far, a box to write in, and a row that asks before a change that undo cannot
/// bring back. The lines take the room the panel has, and the box and its buttons keep the bottom. Enter sends and Shift+Enter adds a line. The view holds no words of its own beyond what the
/// session shows, and it writes nothing to disk.
/// </summary>
internal sealed class ChatView
{
    const double BubbleWidth = 270;
    const double InputMaxHeight = 96;

    readonly ChatSession _session;
    readonly Func<string> _asking;
    readonly StackPanel _list = new() { Spacing = Gaps.Item };
    readonly TextBlock _empty = Parts.Hint("");
    readonly ScrollViewer _scroll;
    readonly TextBox _input = new()
    {
        AcceptsReturn = true,
        TextWrapping = TextWrapping.Wrap,
        MaxHeight = InputMaxHeight,
        PlaceholderText = "Ask for a change",
        Margin = new Thickness(0, 0, 0, Gaps.Item),
        Classes = { EditorTheme.Field },
    };

    readonly Button _send = new() { Content = "Send", Classes = { EditorTheme.TextButton, EditorTheme.Primary } };
    readonly Button _stop = new() { Content = "Stop", IsVisible = false, Classes = { EditorTheme.TextButton, EditorTheme.Danger } };
    readonly Button _clear = new() { Content = "New chat", IsEnabled = false, Classes = { EditorTheme.TextButton, EditorTheme.Ghost, EditorTheme.Small } };
    readonly Button _allow = new() { Content = "Allow", Classes = { EditorTheme.TextButton, EditorTheme.Primary, EditorTheme.Small } };
    readonly Button _decline = new() { Content = "Decline", Classes = { EditorTheme.TextButton, EditorTheme.Ghost, EditorTheme.Small } };
    readonly TextBlock _question = new() { FontSize = 12, TextWrapping = TextWrapping.Wrap };
    readonly Border _confirm;
    CancellationTokenSource? _run;
    TaskCompletionSource<bool>? _pending;
    int _shown;

    /// <summary>The session shows its lines here. The asking function names the service the next message goes to.</summary>
    public ChatView(ChatSession session, Func<string> asking)
    {
        (_session, _asking) = (session, asking);
        _scroll = new ScrollViewer
        {
            VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
            Content = new StackPanel { Spacing = Gaps.Item, Margin = new Thickness(Gaps.Item), Children = { _empty, _list } },
        };
        _confirm = BuildConfirm();
        Root = BuildRoot();
        _input.AddHandler(InputElement.KeyDownEvent, OnInputKey, RoutingStrategies.Tunnel);
        _send.Click += (_, _) => Submit();
        _stop.Click += (_, _) => Stop();
        _clear.Click += (_, _) => _session.Clear();
        _allow.Click += (_, _) => Answer(true);
        _decline.Click += (_, _) => Answer(false);
        _session.Changed += Refresh;
        Refresh();
    }

    public Control Root { get; }

    /// <summary>Whether the chat waits for the person to allow or decline a change.</summary>
    public bool Asking => _pending is not null;

    /// <summary>Raised when the chat starts or stops waiting for a yes. The icon shows it while the panel is hidden.</summary>
    public event Action? AskingChanged;

    internal TextBox Input => _input;

    internal Button SendButton => _send;

    internal Button StopButton => _stop;

    internal Button NewChat => _clear;

    internal Button Allow => _allow;

    internal Button Decline => _decline;

    internal Border Confirm => _confirm;

    internal string Question => _question.Text ?? "";

    internal string Hint => _empty.Text ?? "";

    internal IReadOnlyList<Control> Lines => [.. _list.Children.OfType<Control>()];

    public void Focus() => _input.Focus();

    /// <summary>Shows the session's lines, the send or stop button and the hint for the service that is chosen now.</summary>
    public void Refresh()
    {
        if (_session.Lines.Count < _shown)
        {
            _list.Children.Clear();
            _shown = 0;
        }

        _list.Children.AddRange(_session.Lines.Skip(_shown).Select(LineView));
        _shown = _session.Lines.Count;
        _empty.IsVisible = _shown == 0;
        var service = _asking();
        _empty.Text = $"Ask for a scene, a script or a graph. Enter sends and Shift+Enter adds a line. Your messages go to {service} and nowhere else.";
        _send.IsVisible = !_session.Busy;
        _stop.IsVisible = _session.Busy;
        _clear.IsEnabled = !_session.Busy && _shown > 0;
        Dispatcher.UIThread.Post(_scroll.ScrollToEnd, DispatcherPriority.Background); // the new lines have no size until the next layout
    }

    // The box and the buttons dock to the bottom in order, and the lines fill what is left.
    Control BuildRoot()
    {
        var edge = new Border
        {
            Background = EditorBrushes.Field,
            BorderBrush = EditorBrushes.Line,
            BorderThickness = new Thickness(1),
            CornerRadius = new CornerRadius(8),
            Margin = new Thickness(0, 0, 0, Gaps.Item),
            Child = _scroll,
        };
        DockPanel.SetDock(_send, Dock.Right);
        DockPanel.SetDock(_stop, Dock.Right);
        var actions = new DockPanel { Children = { _send, _stop, _clear } };
        _clear.HorizontalAlignment = HorizontalAlignment.Left;
        foreach (var bottom in new Control[] { actions, _input, _confirm })
        {
            DockPanel.SetDock(bottom, Dock.Bottom);
        }

        return new DockPanel { Children = { actions, _input, _confirm, edge } };
    }

    Border BuildConfirm()
    {
        var buttons = new StackPanel
        {
            Orientation = Orientation.Horizontal,
            Spacing = Gaps.Item,
            HorizontalAlignment = HorizontalAlignment.Right,
            Children = { _decline, _allow },
        };
        return new Border
        {
            IsVisible = false,
            Padding = new Thickness(Gaps.Item),
            Margin = new Thickness(0, 0, 0, Gaps.Item),
            CornerRadius = new CornerRadius(8),
            Background = EditorBrushes.AccentSoft,
            Child = new StackPanel { Spacing = Gaps.Item, Children = { _question, buttons } },
        };
    }

    // Enter is taken before the box sees it, so it sends and adds no line. Shift+Enter is left for the box.
    void OnInputKey(object? sender, KeyEventArgs e)
    {
        if (e.Key == Key.Enter && !e.KeyModifiers.HasFlag(KeyModifiers.Shift))
        {
            e.Handled = true;
            Submit();
        }
    }

    // The session turns every failure into a line, so nothing here can throw out of an async void.
    async void Submit()
    {
        var text = _input.Text ?? "";
        if (_session.Busy || text.Trim().Length == 0)
        {
            return;
        }

        _input.Text = "";
        using var run = new CancellationTokenSource();
        _run = run;
        try
        {
            await _session.Send(text, Ask, run.Token);
        }
        finally
        {
            _run = null;
        }
    }

    void Stop()
    {
        _run?.Cancel();
        Answer(false);
    }

    Task<bool> Ask(string what)
    {
        _question.Text = $"Allow {what}?";
        _pending = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
        _confirm.IsVisible = true;
        AskingChanged?.Invoke();
        return _pending.Task;
    }

    void Answer(bool allowed)
    {
        if (_pending is null)
        {
            return;
        }

        var pending = _pending;
        _pending = null;
        _confirm.IsVisible = false;
        pending.SetResult(allowed);
        AskingChanged?.Invoke();
    }

    static Control LineView(ChatLine line) => line.Kind switch
    {
        ChatLineKind.Person => Bubble(line.Text),
        ChatLineKind.Assistant => Words(line.Text, EditorBrushes.Text),
        ChatLineKind.Tool => ToolLine(line),
        ChatLineKind.Notice => Parts.Hint(line.Text),
        _ => Words(line.Text, EditorBrushes.FaultText),
    };

    // shortcut: the model's words show as plain text, so a list or a code fence keeps its marks. Upgrade when people ask for formatting.
    static SelectableTextBlock Words(string text, IBrush tint) => new()
    {
        Text = text,
        FontSize = 12,
        Foreground = tint,
        TextWrapping = TextWrapping.Wrap,
    };

    static Border Bubble(string text) => new()
    {
        MaxWidth = BubbleWidth,
        HorizontalAlignment = HorizontalAlignment.Right,
        Padding = new Thickness(Gaps.Item, Gaps.Tight),
        CornerRadius = new CornerRadius(8),
        Background = EditorBrushes.Raised,
        Child = Words(text, EditorBrushes.Text),
    };

    // A dock panel, so the name wraps at the width the panel has, which a person can narrow.
    static DockPanel ToolLine(ChatLine line)
    {
        var mark = new EditorIcon(line.Ok ? "Tick" : "FaultCircle") { Width = 12, Height = 12, VerticalAlignment = VerticalAlignment.Top, Margin = new Thickness(0, 1, Gaps.Item, 0) };
        TextElement.SetForeground(mark, line.Ok ? EditorBrushes.Done : EditorBrushes.Fault);
        var name = new TextBlock
        {
            Text = line.Text,
            FontFamily = EditorTheme.Mono,
            FontSize = 11,
            Foreground = EditorBrushes.TextSoft,
            TextWrapping = TextWrapping.Wrap,
        };
        return new DockPanel { Children = { mark, name } };
    }
}
