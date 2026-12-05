using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Input.Platform;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Media.Immutable;
using Avalonia.VisualTree;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Launcher;

/// <summary>
/// The window the editor opens on when no project is named. Its nav leads to two pages. Start says what a project
/// is, for a first visit. Projects lists the projects in projects.cfg as cards, the latest one large, with a search
/// and a sort over them. Open a folder… adds a project folder from disk and New project writes a new one. Either
/// raises Opening with the folder. Each card has a menu that opens, shows, copies or removes it. Settings in the
/// nav names where new projects go and leads to the sheet of every key.
/// </summary>
internal sealed class LauncherWindow : Window, IAppMenuTarget
{
    const double CardWidth = 250;
    const double CardMenuWidth = 216;
    // Half the gap between cards, as a margin on every side of each.
    const double Half = Gaps.Item;
    const double PagePadding = 40;
    const double PageGap = 28;
    const double FieldFont = 15;

    // The buttons on a card float over its picture, so they keep one dark glass in every palette.
    static readonly IBrush s_glass = new ImmutableSolidColorBrush(Color.FromArgb(0xB8, 12, 9, 8));
    static readonly IBrush s_glassEdge = new ImmutableSolidColorBrush(Color.FromArgb(0x1F, 255, 255, 255));

    // The sorts the menu offers: the name of each, which the button shows while it is in use, and its note.
    static readonly (string Name, string Note)[] s_sorts =
    [
        ("Last opened", "Newest first"),
        ("Name", "A to Z"),
        ("Folder", "A to Z, by where it lives"),
    ];

    // The launcher's own keys, each with the command key, as the sheet of every key lists them.
    static readonly (string Name, Key Key)[] s_keys =
    [
        ("Open a folder…", Key.O),
        ("New project", Key.N),
        ("Find a project", Key.F),
        ("Settings", Key.OemComma),
    ];

    readonly ProjectList _list;
    readonly ILinkOpener _links;
    readonly TimeProvider _time;
    readonly TextBox _search = new() { PlaceholderText = "Find a project by name or folder", InnerLeftContent = Parts.LeadIcon("Lens"), Classes = { EditorTheme.Field, EditorTheme.Large } };
    readonly TextBlock _sortWord = new() { Text = s_sorts[0].Name, VerticalAlignment = VerticalAlignment.Center };
    readonly MenuItem[] _sorts;
    readonly Button _sort;
    readonly Decorator _featured = new();
    readonly UniformGrid _grid = new() { Margin = new Thickness(-Half) };
    readonly Decorator _note = new();
    readonly StackPanel _noMatch = Parts.EmptyState("Search", "", "Search looks at project names and folders. Check the spelling, or open the folder if it is not in the list.");
    readonly TextBlock _fault = Parts.FaultLine();
    readonly Button _open;
    readonly Button _new;
    readonly StartPage _start;
    readonly ScrollViewer _projectsPage;
    readonly NewProjectPanel _panel;
    readonly SettingsSheet _settings;
    readonly KeysSheet _keys = new();
    readonly RenameSheet _rename = new();
    List<ProjectEntry> _projects = [];
    int _order;

    public LauncherWindow(ProjectList list, Action<string> initGit, ILinkOpener? links = null, TimeProvider? time = null)
    {
        _list = list;
        _links = links ?? new WindowLinks(this);
        _time = time ?? TimeProvider.System;
        var settings = list.Settings();
        _panel = new NewProjectPanel(initGit, settings);
        _settings = new SettingsSheet(settings);
        var openKey = Parts.KeyText(new KeyGesture(Key.O, CommandKey));
        var newKey = Parts.KeyText(new KeyGesture(Key.N, CommandKey));
        _open = LauncherButtons.Open(openKey, EditorTheme.LargeHeight, FieldFont);
        _new = LauncherButtons.New(newKey, EditorTheme.LargeHeight, FieldFont);
        // The Start page sets its two buttons a little larger than the toolbar does.
        var startOpen = LauncherButtons.Open(openKey, 52, 16);
        var startNew = LauncherButtons.New(newKey, 52, 16);
        _start = new StartPage(startNew, startOpen);
        NoMatchOpenButton = new Button { Content = Parts.Keyed("Open a folder…", openKey), Classes = { EditorTheme.TextButton, EditorTheme.Small } };
        _search.InnerRightContent = new Border { Margin = new Thickness(0, 0, 14, 0), Child = Parts.KeyLabel(Parts.KeyText(new KeyGesture(Key.F, CommandKey))) };
        _sorts = [.. s_sorts.Select((sort, at) => Parts.ActionItem(sort.Name, () => SortBy(at), note: sort.Note))];
        _sort = SortMenu(_sortWord, _sorts);
        _projectsPage = ProjectsPage();
        Title = "Orblit Engine";
        Icon = EditorIcon.ToWindowIcon("Orblit", 64);
        Width = 1120;
        Height = 740;
        MinWidth = 820;
        MinHeight = 560;
        Background = EditorBrushes.Window;
        Nav = new Nav(() => _links.Open(HelpMenu.Docs), CopyVersion, OpenSettings, Parts.KeyText(new KeyGesture(Key.OemComma, CommandKey)));
        Content = Layout();
        WireSearch();
        WireButtons(startNew, startOpen);
        Load();
        ShowPage(_projects.Count == 0 && !_fault.IsVisible ? LauncherPage.Start : LauncherPage.Projects);
    }

    /// <summary>Raised with a project's folder when it opens. The folder holds a project.orblit.</summary>
    public event Action<string>? Opening;

    internal Nav Nav { get; }

    internal TextBox SearchBox => _search;

    internal Button SortButton => _sort;

    internal IReadOnlyList<MenuItem> SortItems => _sorts;

    /// <summary>Empties the search. It shows while no project matches.</summary>
    internal Button ClearSearchButton { get; } = new() { Content = Parts.Keyed("Clear the search", "esc"), Classes = { EditorTheme.TextButton, EditorTheme.Small } };

    /// <summary>Picks a project folder from disk. It shows while no project matches, as the other way to find one.</summary>
    internal Button NoMatchOpenButton { get; }

    /// <summary>The card menu's item that opens a project's folder, named for this system's file browser.</summary>
    internal static string ShowInFolder { get; } = OperatingSystem.IsMacOS() ? "Show in Finder" : OperatingSystem.IsWindows() ? "Show in Explorer" : "Show in file manager";

    internal KeyModifiers CommandKey => this.GetPlatformSettings()?.HotkeyConfiguration.CommandModifiers ?? KeyModifiers.Control;

    internal TextBlock Fault => _fault;

    internal Button OpenButton => _open;

    internal Button NewButton => _new;

    internal StartPage Start => _start;

    internal NewProjectPanel NewPanel => _panel;

    internal SettingsSheet Settings => _settings;

    internal KeysSheet Keys => _keys;

    internal RenameSheet Rename => _rename;

    /// <summary>The page the window shows beside its nav.</summary>
    internal LauncherPage Page => _start.IsVisible ? LauncherPage.Start : LauncherPage.Projects;

    /// <summary>The projects the cards show: the large card first when there is one, then the grid in its order.</summary>
    internal IEnumerable<ProjectEntry> Shown => Cards.Select(card => card.Tag).OfType<ProjectEntry>();

    /// <summary>The large card of the latest project. It is there only while the search is empty.</summary>
    internal Control? Featured => _featured.Child;

    /// <summary>The project cards, each tagged with its project.</summary>
    internal IEnumerable<Control> Cards => _featured.Child is { } featured ? _grid.Children.Prepend(featured) : _grid.Children;

    /// <summary>Shows a page and marks its place in the nav.</summary>
    internal void ShowPage(LauncherPage page)
    {
        _start.IsVisible = page == LauncherPage.Start;
        _projectsPage.IsVisible = page == LauncherPage.Projects;
        Nav.Show(page);
    }

    /// <summary>
    /// Opens the project in this folder, lists it and marks it opened now. A folder with no project.orblit is said
    /// as a fault.
    /// </summary>
    public void Open(string folder)
    {
        _fault.IsVisible = false;
        var settings = Path.Combine(folder, ProjectEntry.SettingsFile);
        if (!File.Exists(settings))
        {
            ShowFault($"No {ProjectEntry.SettingsFile} in {folder}.");
            return;
        }

        try
        {
            _list.Add(folder);
            // A card says when its project was last opened by this time, as the engine's own project list does.
            File.SetLastWriteTimeUtc(settings, _time.GetUtcNow().UtcDateTime);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            // Both only change what the launcher shows next time, so a failure does not stop the project opening.
        }

        Opening?.Invoke(folder);
    }

    protected override void OnKeyDown(KeyEventArgs e)
    {
        base.OnKeyDown(e);
        // The launcher under a dialog's veil takes no keys until the dialog closes.
        if (e.Handled || e.KeyModifiers != CommandKey || Veiled)
        {
            return;
        }

        if (e.Key == Key.F)
        {
            // The search lives on the Projects page.
            ShowPage(LauncherPage.Projects);
            // A page shown for the first time has no template until a layout pass, and a control outside the tree takes no focus.
            UpdateLayout();
            _search.Focus();
            e.Handled = true;
        }
        else if ((e.Key switch { Key.O => _open, Key.N => _new, Key.OemComma => Nav.Settings, _ => null }) is { } button)
        {
            button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            e.Handled = true;
        }
    }

    // The nav and the page each sit in an island of their own, 20 round, as the design draws them.
    Panel Layout()
    {
        var nav = new Border
        {
            Classes = { EditorTheme.Island },
            CornerRadius = EditorTheme.DialogCorners,
            Padding = new Thickness(14, 22, 14, 16),
            Child = Nav,
        };
        var main = new Border
        {
            Classes = { EditorTheme.Island },
            CornerRadius = EditorTheme.DialogCorners,
            Margin = new Thickness(Gaps.Group, 0, 0, 0),
            Child = new Panel { Children = { _projectsPage, _start } },
        };
        Grid.SetColumn(main, 1);
        // The dialogs lie over the whole window, so a veil covers the pages too.
        return new Panel
        {
            Children =
            {
                new Grid { Margin = new Thickness(Gaps.Dialog), ColumnDefinitions = new ColumnDefinitions("220,*"), Children = { nav, main } },
                _panel.Dialog,
                _settings.Dialog,
                _keys.Dialog,
                _rename.Dialog,
            },
        };
    }

    void WireSearch()
    {
        // The property changes as the text is set. The TextChanged event waits for a render.
        _search.PropertyChanged += (_, e) =>
        {
            if (e.Property == TextBox.TextProperty)
            {
                ShowCards();
            }
        };
        _search.KeyDown += (_, e) =>
        {
            if (e.Key == Key.Escape && _search.Text is { Length: > 0 })
            {
                e.Handled = true;
                _search.Text = "";
            }
        };
        ClearSearchButton.Click += (_, _) => _search.Text = "";
        var ways = new StackPanel { Orientation = Orientation.Horizontal, Spacing = Gaps.Item, Margin = new Thickness(0, Gaps.Item, 0, 0), HorizontalAlignment = HorizontalAlignment.Center, Children = { ClearSearchButton, NoMatchOpenButton } };
        _noMatch.Children.Add(ways);
    }

    void WireButtons(Button startNew, Button startOpen)
    {
        foreach (var button in new[] { _open, startOpen, NoMatchOpenButton })
        {
            button.Click += (_, _) => PickAndOpen();
        }

        foreach (var button in new[] { _new, startNew })
        {
            button.Click += (_, _) => _panel.Start(ProjectTemplate.Spatial);
        }

        Nav.Start.Click += (_, _) => ShowPage(LauncherPage.Start);
        Nav.Projects.Click += (_, _) => ShowPage(LauncherPage.Projects);
        _start.Guide.Click += (_, _) => _links.Open(HelpMenu.Docs);
        _panel.Made += Open;
        _settings.KeysAsked += OpenKeys;
        _rename.Renamed += Load;
    }

    // The editor's menu keys follow, so the sheet shows what waits once a project opens.
    void OpenKeys() => _keys.Open(
    [
        .. s_keys.Select(key => ("In the launcher", key.Name, Parts.KeyText(new KeyGesture(key.Key, CommandKey)))),
        .. EditorMenu.Keys(OperatingSystem.IsMacOS(), CommandKey),
    ]);

    async void PickAndOpen()
    {
        if (await NewProjectPanel.PickFolderAsync(this, "Open a project folder") is { } folder)
        {
            Open(folder);
        }
    }

    bool Veiled => _panel.Dialog.IsVisible || _settings.Dialog.IsVisible || _keys.Dialog.IsVisible || _rename.Dialog.IsVisible;

    // The app menu of macOS stays in reach under a dialog's veil, so its items wait for the dialog to close.
    public void CopyVersion()
    {
        if (!Veiled)
        {
            Copy(BottomBar.Version);
        }
    }

    public void OpenSettings()
    {
        if (!Veiled)
        {
            _settings.Open();
        }
    }

    async void Copy(string text)
    {
        // An async void that throws ends the app, and each platform's clipboard fails with its own type.
        try
        {
            if (Clipboard is { } clipboard)
            {
                await clipboard.SetTextAsync(text);
            }
        }
        catch (Exception error)
        {
            ShowFault(error.Message);
        }
    }

    // shortcut: a listed folder with no project.orblit is hidden and stays in the file. Show it as a missing card with Remove from this list if a hidden line gets in the way.
    void Load()
    {
        _fault.IsVisible = false;
        try
        {
            _projects = [.. _list.Folders().Where(folder => File.Exists(Path.Combine(folder, ProjectEntry.SettingsFile))).Select(ProjectEntry.Read)];
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            ShowFault(error.Message);
        }

        ShowCards();
    }

    // The line sits on the Projects page, so a fault raised from Start moves there to be seen.
    void ShowFault(string message)
    {
        _fault.Text = message;
        _fault.IsVisible = true;
        ShowPage(LauncherPage.Projects);
    }

    // The whole page scrolls, as the design flows it: the heading, the toolbar, the latest project and the rest.
    ScrollViewer ProjectsPage()
    {
        var heading = new StackPanel
        {
            Spacing = Gaps.Item,
            Children =
            {
                new TextBlock { Text = "Your projects", FontSize = 34, FontWeight = FontWeight.SemiBold, LetterSpacing = -0.68, LineHeight = 39 },
                new TextBlock { Text = "Pick one to keep working, or start a new one.", FontSize = 16, Foreground = EditorBrushes.TextSoft, TextWrapping = TextWrapping.Wrap },
            },
        };
        // The search takes what the buttons leave. On a narrow page the buttons drop to a row of their own.
        FlexRow.SetBasis(_search, 280);
        FlexRow.SetGrow(_search, true);
        var toolbar = new FlexRow { Spacing = Gaps.Group, Children = { _search, _sort, _open, _new } };
        var body = new StackPanel
        {
            Spacing = PageGap,
            Margin = new Thickness(PagePadding),
            Children = { heading, toolbar, _fault, _featured, _grid, _note },
        };
        var scroll = new ScrollViewer { Content = body, HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled };
        // The cards fill the row: as many 250 pixel columns as fit, each stretched to share what is left.
        scroll.SizeChanged += (_, e) => _grid.Columns = Math.Max(1, (int)((e.NewSize.Width - 2 * PagePadding + 2 * Half) / (CardWidth + 2 * Half)));
        return scroll;
    }

    // The word of the sort in use, and an arrow that says a menu opens.
    static Button SortMenu(TextBlock word, MenuItem[] sorts)
    {
        var chevron = new EditorIcon("GuiDropdown") { VerticalAlignment = VerticalAlignment.Center };
        TextElement.SetForeground(chevron, EditorBrushes.TextDim);
        foreach (var item in sorts)
        {
            item.ToggleType = MenuItemToggleType.Radio;
        }

        sorts[0].IsChecked = true;
        var label = new TextBlock { Text = "Sort", Foreground = EditorBrushes.TextDim, VerticalAlignment = VerticalAlignment.Center };
        var button = new Button
        {
            FontWeight = FontWeight.Medium,
            Content = new StackPanel { Orientation = Orientation.Horizontal, Spacing = Gaps.Item, Children = { label, word, chevron } },
            Classes = { EditorTheme.TextButton, EditorTheme.Large },
            Flyout = new MenuFlyout { ItemsSource = sorts },
        };
        return new HoverCard("Sort by", "Picks the order of the projects.").On(button);
    }

    void SortBy(int order)
    {
        _order = order;
        _sortWord.Text = s_sorts[order].Name;
        foreach (var (item, at) in _sorts.Select((item, at) => (item, at)))
        {
            item.IsChecked = at == order;
        }

        ShowCards();
    }

    // With no search the latest project is the large card, and the grid holds the others in the order chosen.
    void ShowCards()
    {
        var words = (_search.Text ?? "").Trim();
        var found = _projects.Where(project => words.Length == 0
            || project.Name.Contains(words, StringComparison.OrdinalIgnoreCase)
            || project.Folder.Contains(words, StringComparison.OrdinalIgnoreCase)).ToList();
        var latest = words.Length == 0 ? found.MaxBy(project => project.Edited) : null;
        var rest = Sorted(found.Where(project => !ReferenceEquals(project, latest)));
        _featured.Child = latest is null ? null : LargeCard(latest);
        _featured.IsVisible = latest is not null;
        _grid.Children.Clear();
        _grid.Children.AddRange(rest.Select(Card));
        _grid.IsVisible = rest.Count > 0;
        // The title is the second line of the empty state, under its mark.
        ((TextBlock)_noMatch.Children[1]).Text = $"No project matches \"{words}\"";
        _note.Child = found.Count > 0 ? null
            : _projects.Count == 0 ? Parts.EmptyState("FolderLine", "No projects yet", "New project makes one. Open a folder… adds one from disk.")
            : _noMatch;
        _note.IsVisible = _note.Child is not null;
    }

    List<ProjectEntry> Sorted(IEnumerable<ProjectEntry> projects) => _order switch
    {
        1 => [.. projects.OrderBy(project => project.Name, StringComparer.CurrentCultureIgnoreCase)],
        2 => [.. projects.OrderBy(project => project.Folder, StringComparer.Ordinal)],
        _ => [.. projects.OrderByDescending(project => project.Edited)],
    };

    Border LargeCard(ProjectEntry project)
    {
        var menu = CardMenu(project);
        var more = MoreButton();
        var open = new Button
        {
            Content = "Open project →",
            Padding = new Thickness(18, 0),
            FontWeight = FontWeight.SemiBold,
            HorizontalAlignment = HorizontalAlignment.Left,
            Classes = { EditorTheme.TextButton, EditorTheme.Large, EditorTheme.Secondary },
        };
        open.Click += (_, _) => Open(project.Folder);
        // The tap would rise to the card and open the project twice.
        open.Tapped += (_, e) => e.Handled = true;
        var kind = project.Kind is { } word ? $" · {word} game" : "";
        var text = new StackPanel
        {
            Spacing = Gaps.Group + Gaps.Joined,
            Children =
            {
                new DockPanel { Children = { Parts.Right(more), StartPage.Caps("Continue where you left off") } },
                new TextBlock { Text = project.Name, FontSize = 28, FontWeight = FontWeight.SemiBold, TextTrimming = TextTrimming.CharacterEllipsis },
                new TextBlock { Text = HomeFolder.Shorten(project.Folder), FontFamily = EditorTheme.Mono, FontSize = 13, Foreground = EditorBrushes.TextSoft, TextTrimming = TextTrimming.CharacterEllipsis },
                new TextBlock { Text = OpenedLine(project) + kind, FontSize = 14, Foreground = EditorBrushes.TextSoft },
                open,
            },
        };
        var picture = new ProjectThumb(project.Kind, Tone(project), 14) { MaxWidth = 440 };
        FlexRow.SetBasis(picture, 320);
        FlexRow.SetGrow(picture, true);
        FlexRow.SetBasis(text, 260);
        FlexRow.SetGrow(text, true);
        var card = new Border
        {
            Padding = new Thickness(20),
            CornerRadius = EditorTheme.DialogCorners,
            Child = new FlexRow { Spacing = PageGap, Children = { picture, text } },
        };
        return Dress(card, project, menu, more);
    }

    Border Card(ProjectEntry project)
    {
        var menu = CardMenu(project);
        var more = MoreButton();
        // The button floats over a corner of the picture, 8 in from each side.
        more.Background = s_glass;
        more.BorderBrush = s_glassEdge;
        more.BorderThickness = new Thickness(1);
        more.HorizontalAlignment = HorizontalAlignment.Right;
        more.VerticalAlignment = VerticalAlignment.Top;
        more.Margin = new Thickness(0, Gaps.Item, Gaps.Item, 0);
        var picture = new Panel { Children = { new ProjectThumb(project.Kind, Tone(project), 12), more } };
        var name = new TextBlock { Text = project.Name, FontSize = 16, FontWeight = FontWeight.SemiBold, VerticalAlignment = VerticalAlignment.Center, TextTrimming = TextTrimming.CharacterEllipsis };
        var title = new Grid { ColumnDefinitions = new ColumnDefinitions("*,Auto"), Children = { name } };
        if (project.Kind is { } kind)
        {
            var chip = KindChip(kind);
            Grid.SetColumn(chip, 1);
            title.Children.Add(chip);
        }

        var body = new StackPanel
        {
            Spacing = Gaps.Tight,
            Margin = new Thickness(Gaps.Tight, 0),
            Children =
            {
                title,
                new TextBlock { Text = HomeFolder.Shorten(project.Folder), FontFamily = EditorTheme.Mono, FontSize = 12, Foreground = EditorBrushes.TextSoft, TextTrimming = TextTrimming.CharacterEllipsis },
                new TextBlock { Text = OpenedLine(project), FontSize = 13, Foreground = EditorBrushes.TextDim },
            },
        };
        var card = new Border
        {
            Margin = new Thickness(Half),
            Padding = new Thickness(Gaps.Group, Gaps.Group, Gaps.Group, Gaps.Dialog),
            CornerRadius = EditorTheme.IslandCorners,
            Child = new StackPanel { Spacing = Gaps.Group, Children = { picture, body } },
        };
        return Dress(card, project, menu, more);
    }

    // A card's look and its ways in: a tap opens it, a right-click or More opens its menu, and its keys work when it has focus.
    Border Dress(Border card, ProjectEntry project, ContextMenu menu, Button more)
    {
        card.Tag = project;
        card.Background = EditorBrushes.Popover;
        card.BorderBrush = EditorBrushes.Line;
        card.BorderThickness = new Thickness(1);
        card.Cursor = new Cursor(StandardCursorType.Hand);
        card.Focusable = true;
        card.ContextMenu = menu;
        card.Tapped += (_, _) => Open(project.Folder);
        // A long name or folder is cut short on the card, so its hover card gives both in full.
        new HoverCard(project.Name, HomeFolder.Shorten(project.Folder)).On(card);
        // A context menu opens only on the control that holds it. It opens at the pointer, so by the button.
        more.Click += (_, _) => menu.Open(card);
        // The tap would rise to the card and open the project as well.
        more.Tapped += (_, e) => e.Handled = true;
        card.KeyDown += (_, e) => RunKey(menu, e);
        return card;
    }

    static Button MoreButton()
    {
        var more = new HoverCard("More", "Open, rename, show its folder, copy its path or remove it from this list. Remove leaves the files on disk. A right-click on the card opens the same menu.").On(Parts.IconButton("GuiEllipsis", "More"));
        more.Width = 36;
        more.Height = 36;
        more.Padding = new Thickness(0);
        more.CornerRadius = EditorTheme.ControlCorners;
        return more;
    }

    static Border KindChip(string kind) => new()
    {
        Padding = new Thickness(7, 2),
        CornerRadius = new CornerRadius(7),
        Background = EditorBrushes.Raised,
        Margin = new Thickness(Gaps.Item, 0, 0, 0),
        VerticalAlignment = VerticalAlignment.Center,
        Child = new TextBlock { Text = kind, FontSize = 11, FontWeight = FontWeight.SemiBold, Foreground = EditorBrushes.TextSoft },
    };

    // The folder picks the picture, so a project keeps its look under any search, sort or removal of another.
    static int Tone(ProjectEntry project) => project.Folder.Aggregate(0, (hash, letter) => unchecked(hash * 31 + letter)) & int.MaxValue;

    // A focused card takes the keys its menu shows, so each key works where it is written.
    static void RunKey(ContextMenu menu, KeyEventArgs e)
    {
        if (menu.Items.OfType<MenuItem>().FirstOrDefault(item => item.InputGesture?.Matches(e) == true) is { } item)
        {
            e.Handled = true;
            item.RaiseEvent(new RoutedEventArgs(MenuItem.ClickEvent));
        }
    }

    ContextMenu CardMenu(ProjectEntry project)
    {
        var remove = Parts.ActionItem("Remove from list", () => Remove(project));
        remove.Foreground = EditorBrushes.Fault;
        var menu = new ContextMenu
        {
            Width = CardMenuWidth,
            Items =
            {
                Parts.ActionItem("Open", () => Open(project.Folder), new KeyGesture(Key.Enter)),
                Parts.ActionItem(ShowInFolder, () => _links.Open(new Uri(project.Folder))),
                Parts.ActionItem("Copy folder path", () => Copy(project.Folder), new KeyGesture(Key.C, CommandKey | KeyModifiers.Alt)),
                Parts.ActionItem("Rename…", () => _rename.Open(project)),
                new Separator(),
                remove,
            },
        };
        menu.Classes.Add(EditorTheme.Tall);
        return menu;
    }

    void Remove(ProjectEntry project)
    {
        try
        {
            _list.Remove(project.Folder);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            ShowFault(error.Message);
            return;
        }

        _projects.Remove(project);
        ShowCards();
    }

    // In the local zone, so yesterday is the day before the one on the person's clock.
    string OpenedLine(ProjectEntry project)
    {
        var when = NoScene.Opened(TimeZoneInfo.ConvertTime(new DateTimeOffset(project.Edited), _time.LocalTimeZone), _time.GetLocalNow());
        return char.ToUpperInvariant(when[0]) + when[1..];
    }
}
