using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Controls.Primitives;
using Avalonia.Controls.Shapes;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Styling;
using Avalonia.VisualTree;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>The three places the header offers. Each holds one or two of the engine's workspaces.</summary>
internal enum WorkspaceGroup
{
    World,
    Logic,
    Game,
}

/// <summary>
/// The top strip: the logo, the Menu button and the project, the workspace group in the middle with the mode of the
/// group beside it, then Search and the run buttons at the right. One row holds all of it.
/// </summary>
internal sealed class TitleBar : Grid
{
    // 44 high content with 6 clear above and below it, which makes the 12 the board leaves between the header and the islands.
    internal const double BarHeight = 56;

    // The system draws the traffic lights over the left of the bar, so the heading starts after them.
    const double TitleLeft = 92;

    const double SearchWidth = 140;

    /// <summary>The name of the workspace that edits the scene in the viewport with a 3D camera.</summary>
    internal const string Spatial = "3D";

    /// <summary>The name of the workspace that edits the 2D entities of the scene in the viewport.</summary>
    internal const string Planar = "2D";

    /// <summary>The name of the workspace that edits the C# files of the project.</summary>
    internal const string Script = "Script";

    /// <summary>The name of the workspace that edits the graph scripts of the project.</summary>
    internal const string Graph = "Graph";

    /// <summary>The name of the workspace that runs the project and stops it.</summary>
    internal const string Game = "Game";

    // Name, icon, the word the mode pill shows, what the card says the workspace is for, and the engine's name where it differs.
    static readonly (string Name, string Icon, string Word, string Line, string? Engine)[] Modes =
    [
        (Planar, "2D", "2D", "Make 2D scenes, menus and buttons.", null),
        (Spatial, "3D", "3D", "Build and arrange your 3D world.", null),
        (Graph, "Nodes", "Visual", "Join steps to make things happen. No code needed.", "Visual script editor"),
        (Script, "Code", "Code", "Write C# code for your things.", null),
    ];

    // Group, name, icon and what the card says the place is for. The number key of each is its place in this list.
    static readonly (WorkspaceGroup Group, string Name, string Icon, string Line)[] Places =
    [
        (WorkspaceGroup.World, "World", "World", "Build and arrange your world, in 2D or 3D."),
        (WorkspaceGroup.Logic, "Logic", "Nodes", "Join steps to make things happen. Or write C#."),
        (WorkspaceGroup.Game, Game, "Game", "Play the game and watch it while it runs."),
    ];

    readonly WorkspaceTab[] _modes;
    readonly WorkspaceTab[] _groups;

    // The mode each group opens when its header tab is pressed, which is the one it showed last.
    string _worldMode = Spatial;
    string _logicMode = Graph;

    public TitleBar(Button play, Button playScene, Button stop, KeyModifiers command)
    {
        Height = BarHeight;
        Background = EditorBrushes.Window;
        ColumnDefinitions = new ColumnDefinitions("*,Auto,*");
        Heading = ProjectHeading();
        MenuButton = MenuOpener();
        // A short window cuts the project's name and keeps the Menu button whole.
        var start = new Grid
        {
            ColumnDefinitions = new ColumnDefinitions("Auto,Auto,*"),
            ColumnSpacing = Gaps.Group,
            HorizontalAlignment = HorizontalAlignment.Left,
            VerticalAlignment = VerticalAlignment.Center,
            Margin = new Thickness(TitleLeft, 0, 0, 0),
            Children = { Logo, MenuButton, Heading },
        };
        SetColumn(MenuButton, 1);
        SetColumn(Heading, 2);
        _groups = [.. Places.Select((place, at) => Place(place, Parts.KeyText(new KeyGesture(Key.D1 + at, command))))];
        _modes = [.. Modes.Select(Mode)];
        var planar = _modes[0];
        var spatial = _modes[1];
        var graph = _modes[2];
        var script = _modes[3];
        // The Game tab of the header is also the Game workspace, so Tabs lists the five workspaces the engine has.
        Tabs = [planar, spatial, script, graph, _groups[2]];
        ModePill = new ModePill([planar, spatial], [graph, script]);
        Mark(Spatial);
        Switcher = Parts.TabGroup(_groups);
        SetColumn(Switcher, 1);
        Run = RunButtons(play, playScene, stop, command);
        SearchButton = Search(command);
        var end = new StackPanel
        {
            Orientation = Orientation.Horizontal,
            Spacing = Gaps.Item,
            HorizontalAlignment = HorizontalAlignment.Right,
            VerticalAlignment = VerticalAlignment.Center,
            Margin = new Thickness(0, 0, Gaps.Group, 0),
            Children = { SearchButton, Run },
        };
        SetColumn(end, 2);
        // The mode pill starts the right half and the buttons end it, so the group stays centered while the pill comes and goes.
        var right = new Grid
        {
            ColumnDefinitions = new ColumnDefinitions("Auto,*,Auto"),
            VerticalAlignment = VerticalAlignment.Center,
            Margin = new Thickness(Gaps.Item, 0, 0, 0),
            Children = { ModePill, end },
        };
        SetColumn(right, 2);
        Children.Add(start);
        Children.Add(Switcher);
        Children.Add(right);
        PointerPressed += BeginMove;
    }

    /// <summary>Raised with the name of a workspace after its tab lights.</summary>
    public event Action<string>? WorkspaceChosen;

    /// <summary>The project's name, the scene after a slash, and the dot for edits. A press opens the menu.</summary>
    internal Button Heading { get; }

    internal Ellipse Logo { get; } = Parts.LogoMark(24);

    readonly TextBlock _project = new() { FontSize = 13, FontWeight = FontWeight.Medium, Foreground = EditorBrushes.TextSoft, VerticalAlignment = VerticalAlignment.Center, TextTrimming = TextTrimming.CharacterEllipsis };

    readonly TextBlock _slash = new() { Text = "/", Foreground = EditorBrushes.Disabled, VerticalAlignment = VerticalAlignment.Center };

    readonly TextBlock _scene = new() { Foreground = EditorBrushes.TextSoft, VerticalAlignment = VerticalAlignment.Center, MaxWidth = 200, TextTrimming = TextTrimming.CharacterEllipsis };

    /// <summary>Shown while the scene has edits that are not saved.</summary>
    internal Ellipse EditedDot { get; } = new() { Width = 7, Height = 7, Fill = EditorBrushes.Accent, VerticalAlignment = VerticalAlignment.Center, IsVisible = false };

    /// <summary>Opens the menu sheet that holds every command of the window.</summary>
    internal Button MenuButton { get; }

    internal Button MoreButton { get; } = new HoverCard("More ways to play", "Play the scene you are in, or the whole game.").On(Parts.IconButton("GuiDropdown", "More ways to play"));

    /// <summary>The group of header tabs: World, Logic and Game.</summary>
    internal Border Switcher { get; }

    /// <summary>The pill beside the group that picks 2D or 3D under World and Visual or Code under Logic.</summary>
    internal ModePill ModePill { get; }

    /// <summary>The play buttons: Play with its dropdown, or Stop while the game runs.</summary>
    internal StackPanel Run { get; }

    internal Button SearchButton { get; }

    /// <summary>The tabs of the header's group, in order. Pressing one chooses its group's last mode.</summary>
    internal IReadOnlyList<WorkspaceTab> Groups => _groups;

    /// <summary>The five workspaces of the engine: 2D, 3D, Script, Graph and Game. The first four sit in the mode pill.</summary>
    internal IReadOnlyList<WorkspaceTab> Tabs { get; }

    /// <summary>The place of the header that holds the workspace.</summary>
    internal static WorkspaceGroup GroupOf(string name) => name switch
    {
        Planar or Spatial => WorkspaceGroup.World,
        Script or Graph => WorkspaceGroup.Logic,
        _ => WorkspaceGroup.Game,
    };

    /// <summary>Shows the project, the scene file when there is one, and the dot while the scene has edits.</summary>
    internal void Show(string project, string? scene, bool edited)
    {
        _project.Text = project;
        _scene.Text = scene;
        _slash.IsVisible = _scene.IsVisible = scene is not null;
        EditedDot.IsVisible = edited;
        // Either name may be cut short, so the heading's hover card gives both.
        ToolTip.SetTip(Heading, scene is null ? project : $"{project} / {scene}");
    }

    internal void Choose(string name)
    {
        Mark(name);
        WorkspaceChosen?.Invoke(name);
    }

    // Lights the workspace and its group, and remembers the mode so the group opens on it next time.
    void Mark(string name)
    {
        var group = GroupOf(name);
        if (group == WorkspaceGroup.World)
        {
            _worldMode = name;
        }
        else if (group == WorkspaceGroup.Logic)
        {
            _logicMode = name;
        }

        foreach (var tab in Tabs)
        {
            tab.IsChecked = tab.Label == name;
        }

        for (var at = 0; at < _groups.Length; at++)
        {
            _groups[at].IsChecked = at == (int)group;
        }

        ModePill.Show(group);
    }

    // A short window cuts both names, and the heading's hover card gives them whole. Each part keeps its own gap, so a
    // hidden one leaves none.
    Button ProjectHeading()
    {
        _slash.Margin = _scene.Margin = EditedDot.Margin = new Thickness(Gaps.Item, 0, 0, 0);
        var chevron = new EditorIcon("GuiDropdown") { Width = 12, Height = 12, Margin = new Thickness(Gaps.Item, 0, 0, 0), VerticalAlignment = VerticalAlignment.Center };
        TextElement.SetForeground(chevron, EditorBrushes.TextDim);
        DockPanel.SetDock(chevron, Dock.Right);
        DockPanel.SetDock(EditedDot, Dock.Right);
        return new Button
        {
            HorizontalAlignment = HorizontalAlignment.Left,
            HorizontalContentAlignment = HorizontalAlignment.Left,
            Padding = new Thickness(Gaps.Group, 0),
            Classes = { EditorTheme.TextButton, EditorTheme.Ghost },
            Content = new DockPanel { Children = { chevron, EditedDot, new NamePair(_project, _slash, _scene) } },
        };
    }

    static Button MenuOpener() => new HoverCard("Menu", "Files, edits, view, play and help.").On(new Button
    {
        Content = "Menu",
        Padding = new Thickness(Gaps.Group + 2, 0),
        Classes = { EditorTheme.TextButton },
    });

    // Play and Stop keep their words, as the one action every user looks for. Their keys are on their cards.
    static void Worded(Button button, string icon, HoverCard card, string kind)
    {
        button.Content = Parts.Worded(icon, card.Title);
        button.Classes.Add(EditorTheme.TextButton);
        button.Classes.Add(kind);
        button.Padding = new Thickness(Gaps.Group + Gaps.Tight, 0);
        card.On(button);
    }

    // Play and its dropdown are one split button in the accent. While the game runs, Stop takes the place of both.
    // Play this scene lives in the dropdown alone. No Pause, because the game runs in its own process and the editor
    // cannot pause it.
    StackPanel RunButtons(Button play, Button playScene, Button stop, KeyModifiers command)
    {
        string Keys(Key key) => Parts.KeyText(new KeyGesture(key, command));

        var playCard = new HoverCard("Play", "Starts the scene Play settings pick, in its own window.", Keys(Key.B), "Run Project");
        playCard.SaysWhyOff(play, "Open a scene first.");
        var stopCard = new HoverCard("Stop", "Closes the game window.", Keys(Key.OemPeriod));
        Worded(play, "MainPlay", playCard, EditorTheme.Primary);
        Worded(stop, "Stop", stopCard, EditorTheme.Secondary);
        play.CornerRadius = new CornerRadius(EditorTheme.ControlCorners.TopLeft, 0, 0, EditorTheme.ControlCorners.BottomLeft);
        MoreButton.Classes.Add(EditorTheme.TextButton);
        MoreButton.Classes.Add(EditorTheme.Primary);
        MoreButton.Width = Parts.IconButtonSize + Gaps.Item;
        MoreButton.Height = EditorTheme.ButtonHeight;
        MoreButton.Padding = new Thickness(0);
        MoreButton.CornerRadius = new CornerRadius(0, EditorTheme.ControlCorners.TopRight, EditorTheme.ControlCorners.BottomRight, 0);
        MoreButton.Flyout = new MenuFlyout
        {
            Placement = PlacementMode.BottomEdgeAlignedRight,
            Items =
            {
                Parts.PressItem("Play the game", play, new KeyGesture(Key.B, command), "Starts the scene Play settings pick"),
                Parts.PressItem("Play this scene", playScene, new KeyGesture(Key.R, command), "Starts from the scene you are in"),
            },
        };
        // Stop is on while a game runs, and only then.
        void Swap(bool playing)
        {
            play.IsVisible = MoreButton.IsVisible = !playing;
            stop.IsVisible = playing;
        }

        stop.PropertyChanged += (_, e) =>
        {
            if (e.Property == IsEnabledProperty)
            {
                Swap(stop.IsEnabled);
            }
        };
        Swap(stop.IsEnabled);
        return new StackPanel { Orientation = Orientation.Horizontal, Spacing = Gaps.Tight, VerticalAlignment = VerticalAlignment.Center, Children = { play, MoreButton, stop } };
    }

    // Drawn as a field with its key, because it opens the command palette's search.
    static Button Search(KeyModifiers command)
    {
        var icon = Parts.SearchIcon();
        icon.Margin = new Thickness(0, 0, Gaps.Item, 0);
        DockPanel.SetDock(icon, Dock.Left);
        var keys = Parts.KeyText(new KeyGesture(Key.K, command));
        var key = Parts.Kbd(keys);
        key.Margin = new Thickness(Gaps.Item, 0, 0, 0);
        DockPanel.SetDock(key, Dock.Right);
        var button = new Button
        {
            Width = SearchWidth,
            Height = EditorTheme.ButtonHeight,
            Padding = new Thickness(Gaps.Group, 0),
            Background = EditorBrushes.Field,
            BorderBrush = EditorBrushes.Line,
            BorderThickness = new Thickness(1),
            CornerRadius = EditorTheme.ControlCorners,
            Foreground = EditorBrushes.TextDim,
            HorizontalContentAlignment = HorizontalAlignment.Stretch,
            VerticalContentAlignment = VerticalAlignment.Center,
            Content = new DockPanel { Children = { icon, key, new TextBlock { Text = "Search", VerticalAlignment = VerticalAlignment.Center } } },
        };
        return new HoverCard("Search", "Finds any file, thing, setting or action.", keys).On(button);
    }

    WorkspaceTab Place((WorkspaceGroup Group, string Name, string Icon, string Line) place, string key)
    {
        var tab = new HoverCard(place.Name, place.Line, key).On(WorkspaceTab.Header(place.Icon, place.Name, key));
        // A group opens on the mode it showed last. Game has only itself.
        tab.Click += (_, _) => Choose(place.Group switch { WorkspaceGroup.World => _worldMode, WorkspaceGroup.Logic => _logicMode, _ => Game });
        return tab;
    }

    WorkspaceTab Mode((string Name, string Icon, string Word, string Line, string? Engine) mode)
    {
        var tab = new HoverCard(mode.Word, mode.Line, null, mode.Engine).On(WorkspaceTab.Mode(mode.Icon, mode.Name, mode.Word));
        tab.Click += (_, _) => Choose(mode.Name);
        return tab;
    }

    // A bar with nothing under the pointer is the place to take hold of the window.
    void BeginMove(object? sender, PointerPressedEventArgs e)
    {
        if (e.Source == this && e.GetCurrentPoint(this).Properties.IsLeftButtonPressed && TopLevel.GetTopLevel(this) is Window window)
        {
            window.BeginMoveDrag(e);
        }
    }
}
