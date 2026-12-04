using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Controls.Primitives;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Launcher;

/// <summary>The pages the launcher shows beside its nav.</summary>
internal enum LauncherPage
{
    Start,
    Projects,
}

/// <summary>The launcher's left column: the logo, the places it can show, and the version at the foot.</summary>
internal sealed class Nav : DockPanel
{
    // Each place is 44 high and 12 round, with the icon and word 12 apart, as the design draws them.
    const double ItemHeight = 44;
    const double ItemGap = 12;
    const double ItemCorners = 12;

    readonly EditorIcon _startIcon = new("Home");
    readonly EditorIcon _projectsIcon = new("FolderLine");

    public Nav(Action openLearn, Action copyVersion, Action openSettings, string settingsKey)
    {
        var logo = new StackPanel
        {
            Orientation = Orientation.Horizontal,
            Spacing = Gaps.Item + Gaps.Joined,
            Margin = new Thickness(Gaps.Item, 0, 0, 28),
            Children =
            {
                new EditorIcon("Orblit") { Width = 28, Height = 28, VerticalAlignment = VerticalAlignment.Center },
                new TextBlock { FontSize = 21, FontWeight = FontWeight.SemiBold, VerticalAlignment = VerticalAlignment.Center, Inlines = new InlineCollection { new Run("Orb"), new Run("lit") { Foreground = EditorBrushes.Accent } } },
            },
        };
        Start = new HoverCard("Start", "Where a first project begins.").On(Place(_startIcon, "Start"));
        Projects = new HoverCard("Projects", "Every project you made or opened here.").On(Place(_projectsIcon, "Projects"));
        // The arrow says the guide opens outside the app.
        var arrow = new EditorIcon("ExternalLink") { Width = 14, Height = 14, VerticalAlignment = VerticalAlignment.Center };
        TextElement.SetForeground(arrow, EditorBrushes.TextDim);
        Learn = new HoverCard("Learn", "Opens the guide on orblitengine.com in your browser.").On(Place(new EditorIcon("Book"), "Learn", arrow));
        Learn.Click += (_, _) => openLearn();
        Settings = new HoverCard("Settings", SettingsSheet.Holds, settingsKey).On(Place(new EditorIcon("Sliders"), "Settings", Parts.KeyLabel(settingsKey)));
        Settings.Click += (_, _) => openSettings();
        Version = new Button
        {
            HorizontalAlignment = HorizontalAlignment.Stretch,
            HorizontalContentAlignment = HorizontalAlignment.Stretch,
            CornerRadius = new CornerRadius(ItemCorners),
            Classes = { EditorTheme.TextButton, EditorTheme.Card },
            Content = new StackPanel
            {
                Spacing = Gaps.Joined,
                Children =
                {
                    new TextBlock { Text = $"Orblit {BottomBar.Version}", FontSize = 13, FontWeight = FontWeight.SemiBold },
                    new TextBlock { Text = "Click to copy the version for a bug report.", FontSize = 12, Foreground = EditorBrushes.TextDim, TextWrapping = TextWrapping.Wrap },
                },
            },
        };
        Version.Click += (_, _) => copyVersion();
        SetDock(logo, Dock.Top);
        SetDock(Version, Dock.Bottom);
        Children.Add(logo);
        Children.Add(Version);
        Children.Add(new StackPanel { Spacing = Gaps.Tight, Children = { Start, Projects, Learn, Settings } });
        Show(LauncherPage.Start);
    }

    internal Button Start { get; }

    internal Button Projects { get; }

    internal Button Learn { get; }

    /// <summary>Opens Settings, which holds where new projects go and the sheet of every key.</summary>
    internal Button Settings { get; }

    /// <summary>The version card. A click copies the version.</summary>
    internal Button Version { get; }

    /// <summary>Marks the place the launcher shows: lifted, with its icon in the accent.</summary>
    internal void Show(LauncherPage page)
    {
        Mark(Start, _startIcon, page == LauncherPage.Start);
        Mark(Projects, _projectsIcon, page == LauncherPage.Projects);
    }

    static void Mark(Button place, EditorIcon icon, bool on)
    {
        // A local value beats the button's own states, so an unmarked place clears it to get them back.
        if (on)
        {
            place.Background = EditorBrushes.Raised;
            place.Foreground = EditorBrushes.Text;
            TextElement.SetForeground(icon, EditorBrushes.Accent);
        }
        else
        {
            place.ClearValue(TemplatedControl.BackgroundProperty);
            place.ClearValue(TemplatedControl.ForegroundProperty);
            icon.ClearValue(TextElement.ForegroundProperty);
        }
    }

    static Button Place(EditorIcon icon, string word, Control? tail = null)
    {
        icon.Width = 18;
        icon.Height = 18;
        var worded = new StackPanel
        {
            Orientation = Orientation.Horizontal,
            Spacing = ItemGap,
            Children = { icon, new TextBlock { Text = word, VerticalAlignment = VerticalAlignment.Center } },
        };
        // The last child would fill the row, so it does not, and the tail stays at the right edge.
        var content = new DockPanel { LastChildFill = false, Children = { worded } };
        if (tail is not null)
        {
            content.Children.Add(Parts.Right(tail));
        }

        return new Button
        {
            Content = content,
            Height = ItemHeight,
            FontSize = 15,
            Padding = new Thickness(ItemGap, 0),
            CornerRadius = new CornerRadius(ItemCorners),
            HorizontalAlignment = HorizontalAlignment.Stretch,
            HorizontalContentAlignment = HorizontalAlignment.Stretch,
            Classes = { EditorTheme.TextButton, EditorTheme.Ghost },
        };
    }
}
