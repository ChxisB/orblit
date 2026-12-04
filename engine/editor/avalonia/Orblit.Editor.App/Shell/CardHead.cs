using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>
/// The top of a dialog or a popover: the title with the engine's name beside it in small dim mono, a line on what
/// it is for, and a cross at the top right. The owner decides what the cross does.
/// </summary>
internal sealed class CardHead : DockPanel
{
    const double PopoverTitleSize = 14;

    readonly TextBlock _engine;

    public CardHead(string title, string why)
    {
        Heading = new TextBlock { Text = title, FontWeight = FontWeight.SemiBold, TextWrapping = TextWrapping.Wrap };
        _engine = new TextBlock { FontFamily = EditorTheme.Mono, FontSize = 10.5, Foreground = EditorBrushes.Unit, VerticalAlignment = VerticalAlignment.Center, IsVisible = false };
        Why = new TextBlock { Text = why, FontSize = 12, Foreground = EditorBrushes.TextDim, Margin = new Thickness(0, Gaps.Joined, 0, 0), TextWrapping = TextWrapping.Wrap };
        CloseButton = Parts.IconButton("Close", "Close", 14);
        CloseButton.VerticalAlignment = VerticalAlignment.Top;
        Margin = new Thickness(Gaps.Dialog, Gaps.Group, Gaps.Group, 0);
        SetDock(CloseButton, Dock.Right);
        Children.Add(CloseButton);
        Children.Add(new StackPanel { Children = { new WrapPanel { ItemSpacing = Gaps.Item, Children = { Heading, _engine } }, Why } });
    }

    /// <summary>The engine's name for what the card does. Empty shows none.</summary>
    internal string EngineName
    {
        get => _engine.Text ?? "";
        set
        {
            _engine.Text = value;
            _engine.IsVisible = value != "";
        }
    }

    internal TextBlock Heading { get; }

    internal TextBlock Why { get; }

    internal Button CloseButton { get; }

    /// <summary>A popover of this width with the head over the body. The cross closes it.</summary>
    public static Flyout Popover(string title, string why, double width, Control body)
    {
        var head = new CardHead(title, why);
        // The board's popover has a 14 pixel title and 16 pixels over it, a step under the dialog's.
        head.Heading.FontSize = PopoverTitleSize;
        head.Margin = new Thickness(Gaps.Dialog, Gaps.Dialog, Gaps.Group, 0);
        var popover = new Flyout
        {
            FlyoutPresenterClasses = { EditorTheme.Flush },
            Content = new StackPanel { Width = width, Children = { head, new Border { Padding = new Thickness(Gaps.Dialog, Gaps.Group), Child = body } } },
        };
        head.CloseButton.Click += (_, _) => popover.Hide();
        return popover;
    }
}
