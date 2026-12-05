using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Controls.Primitives;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Launcher;

/// <summary>
/// The page a first visit lands on: what to do first, the three words a new project uses, and the guide. It
/// holds no project of its own. New project and Open a folder… are the launcher's own buttons, passed in.
/// </summary>
internal sealed class StartPage : ScrollViewer
{
    // The words a new project uses, each with its icon and what it is.
    static readonly (string Icon, string Word, string Line)[] s_words =
    [
        ("PageFile", "Scene", "A level, a menu or a part you reuse."),
        ("Nodes", "Script", "Join steps with wires, no code needed. Or write C#."),
        ("Play", "Play", "Run your game and watch it while it runs."),
    ];

    public StartPage(Button newButton, Button openButton)
    {
        Guide = new Button
        {
            Content = new StackPanel
            {
                Orientation = Orientation.Horizontal,
                Spacing = Gaps.Item,
                Children = { new TextBlock { Text = "Read the guide on orblitengine.com", VerticalAlignment = VerticalAlignment.Center }, new EditorIcon("ExternalLink") { Width = 14, Height = 14 } },
            },
            HorizontalAlignment = HorizontalAlignment.Left,
            Classes = { EditorTheme.TextButton, EditorTheme.Ghost },
            Foreground = EditorBrushes.AccentText,
            FontSize = 15,
        };
        var ways = new FlexRow { Spacing = Gaps.Group, Children = { newButton, openButton } };
        var words = new FlexRow { Spacing = Gaps.Group };
        words.Children.AddRange(s_words.Select(Word));
        var column = new StackPanel
        {
            Spacing = 36,
            MaxWidth = 660,
            VerticalAlignment = VerticalAlignment.Center,
            Children = { Heading(), ways, Section(words), Guide },
        };
        // The design pads this page more than the projects, and sits its column in the middle.
        Content = new Border { Padding = new Thickness(48, 56), Child = column };
        HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
    }

    /// <summary>Opens the guide on the web.</summary>
    internal Button Guide { get; }

    // A subclass finds no theme under its own type, and without the scroll viewer's theme it never scrolls.
    protected override Type StyleKeyOverride => typeof(ScrollViewer);

    static StackPanel Heading() => new()
    {
        Spacing = 16,
        Children =
        {
            new TextBlock { Text = "Let's make your first game.", FontSize = 48, FontWeight = FontWeight.SemiBold, LetterSpacing = -1.2, LineHeight = 52, TextWrapping = TextWrapping.Wrap },
            new TextBlock
            {
                Text = "A project holds your scenes, scripts and settings. Pick a start and give it a name. Orblit sets up the rest.",
                FontSize = 18,
                Foreground = EditorBrushes.TextSoft,
                TextWrapping = TextWrapping.Wrap,
                MaxWidth = 540,
                HorizontalAlignment = HorizontalAlignment.Left,
            },
        },
    };

    static StackPanel Section(Control words) => new()
    {
        Spacing = 14,
        Children = { Caps("Three words you will see"), words },
    };

    /// <summary>A small label in capitals, over a block of the page.</summary>
    internal static TextBlock Caps(string text) => new()
    {
        Text = text.ToUpperInvariant(),
        FontSize = 12,
        FontWeight = FontWeight.SemiBold,
        LetterSpacing = 1,
        Foreground = EditorBrushes.TextDim,
    };

    static Border Word((string Icon, string Word, string Line) word)
    {
        var mark = new EditorIcon(word.Icon) { Width = 18, Height = 18 };
        TextElement.SetForeground(mark, EditorBrushes.Accent);
        var card = new Border
        {
            Padding = new Thickness(18),
            CornerRadius = new CornerRadius(16),
            Background = EditorBrushes.Popover,
            BorderBrush = EditorBrushes.Line,
            BorderThickness = new Thickness(1),
            Child = new StackPanel
            {
                Spacing = 10,
                Children =
                {
                    new Border { Width = 34, Height = 34, CornerRadius = new CornerRadius(10), Background = EditorBrushes.AccentSoft, HorizontalAlignment = HorizontalAlignment.Left, Child = mark },
                    new TextBlock { Text = word.Word, FontSize = 16, FontWeight = FontWeight.SemiBold },
                    new TextBlock { Text = word.Line, FontSize = 14, Foreground = EditorBrushes.TextSoft, TextWrapping = TextWrapping.Wrap },
                },
            },
        };
        FlexRow.SetBasis(card, 180);
        FlexRow.SetGrow(card, true);
        return card;
    }
}
