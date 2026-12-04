using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Input;
using Avalonia.Input.Platform;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Tests;

public sealed class LauncherTests : IDisposable
{
    readonly string _root = Path.Combine(Path.GetTempPath(), $"orblit_launcher_{Guid.NewGuid():N}");
    readonly List<string> _opened = [];
    readonly List<string> _gitStarted = [];
    readonly List<Uri> _links = [];
    readonly ManualTime _time = new();

    ProjectList List => new(Path.Combine(_root, "data", "projects.cfg"));

    public void Dispose()
    {
        if (Directory.Exists(_root))
        {
            Directory.Delete(_root, true);
        }
    }

    sealed class Links(List<Uri> opened) : ILinkOpener
    {
        public void Open(Uri link) => opened.Add(link);
    }

    // A project folder with these settings, listed, and last opened this many hours before the clock's start.
    string Project(string folderName, string settings, int hoursAgo)
    {
        var folder = Path.Combine(_root, folderName);
        Directory.CreateDirectory(folder);
        var file = Path.Combine(folder, "project.orblit");
        File.WriteAllText(file, settings);
        File.SetLastWriteTimeUtc(file, ManualTime.Start.UtcDateTime.AddHours(-hoursAgo));
        List.Add(folder);
        return folder;
    }

    // The window as it opens, on the page it chooses for itself.
    LauncherWindow Launch()
    {
        var launcher = new LauncherWindow(List, _gitStarted.Add, new Links(_links), _time);
        launcher.Opening += _opened.Add;
        launcher.Show();
        Dispatcher.UIThread.RunJobs();
        return launcher;
    }

    // The window on its Projects page. A page that is not shown has no template yet, so its controls are not in the tree.
    LauncherWindow Open()
    {
        var launcher = Launch();
        launcher.ShowPage(LauncherPage.Projects);
        Dispatcher.UIThread.RunJobs();
        return launcher;
    }

    static string[] Names(LauncherWindow launcher) => [.. launcher.Shown.Select(project => project.Name)];

    static string[] Texts(Control control)
    {
        ((Window)TopLevel.GetTopLevel(control)!).UpdateLayout();
        return [.. control.GetVisualDescendants().OfType<TextBlock>().Select(text => text.Text).OfType<string>()];
    }

    static void Click(Button button) => button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

    static void Press(Control control, Key key, KeyModifiers modifiers = KeyModifiers.None) =>
        control.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = key, KeyModifiers = modifiers });

    static string KeyOf(LauncherWindow launcher, Key key) => Parts.KeyText(new KeyGesture(key, launcher.CommandKey));

    static string? Note(MenuItem item) => item.Header is StackPanel { Children: [_, TextBlock note] } ? note.Text : null;

    static void SortBy(LauncherWindow launcher, string item) =>
        launcher.SortItems.Single(sort => AutomationProperties.GetName(sort) == item).RaiseEvent(new RoutedEventArgs(MenuItem.ClickEvent));

    static MenuItem[] Menu(Control card) => [.. card.ContextMenu!.Items.OfType<MenuItem>()];

    static void Run(Control card, string item) =>
        Menu(card).Single(each => AutomationProperties.GetName(each) == item).RaiseEvent(new RoutedEventArgs(MenuItem.ClickEvent));

    static void ClickOn(Control control)
    {
        var window = (Window)TopLevel.GetTopLevel(control)!;
        window.UpdateLayout();
        var center = control.TranslatePoint(new Point(control.Bounds.Width / 2, control.Bounds.Height / 2), window)!.Value;
        window.MouseDown(center, MouseButton.Left);
        window.MouseUp(center, MouseButton.Left);
    }

    [Fact]
    public void It_shows_each_listed_project_newest_first_with_its_folder_and_when_it_was_opened_and_hides_a_missing_one()
    {
        UiThread.Run(() =>
        {
            Project("crate", "config/name=\"Crate\"\nconfig/tags=PackedStringArray(\"3D\", \"C#\")\n", 5);
            Project("runner", "config/name=\"Runner\"\n", 1);
            List.Add(Path.Combine(_root, "gone"));

            var launcher = Open();

            Assert.Equal(["Runner", "Crate"], Names(launcher));
            var crate = launcher.Cards.Single(card => card.Tag is ProjectEntry { Name: "Crate" });
            Assert.Equal(["Crate", "3D", Path.Combine(_root, "crate"), "Opened 5 hours ago"], Texts(crate)[^4..]);
        });
    }

    [Fact]
    public void Search_keeps_projects_whose_name_or_folder_has_the_words_and_sort_orders_by_name()
    {
        UiThread.Run(() =>
        {
            Project("crate", "config/name=\"Crate\"\n", 5);
            Project("runner", "config/name=\"Runner\"\n", 1);
            Project("boxes", "config/name=\"Alpha\"\n", 3);
            var launcher = Open();

            launcher.SearchBox.Text = "BOX";
            Assert.Equal(["Alpha"], Names(launcher));
            Assert.Null(launcher.Featured);
            launcher.SearchBox.Text = "";
            // The latest project stays the large card under any sort. The grid holds the rest.
            SortBy(launcher, "Name");
            Assert.Equal(["Runner", "Alpha", "Crate"], Names(launcher));
            SortBy(launcher, "Folder");
            Assert.Equal(["Runner", "Alpha", "Crate"], Names(launcher));
            SortBy(launcher, "Last opened");
            Assert.Equal(["Runner", "Alpha", "Crate"], Names(launcher));
            Assert.Same(launcher.Cards.First(), launcher.Featured);
        });
    }

    [Fact]
    public void The_sort_button_names_the_order_in_use_and_each_choice_says_which_way_it_sorts()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            var items = launcher.SortItems;
            Assert.Equal(["Last opened", "Name", "Folder"], items.Select(AutomationProperties.GetName));
            Assert.Equal(["Newest first", "A to Z", "A to Z, by where it lives"], items.Select(Note));
            Assert.Equal(["Sort", "Last opened"], Texts(launcher.SortButton));

            SortBy(launcher, "Folder");

            Assert.Equal([false, false, true], items.Select(item => item.IsChecked));
            Assert.Equal(["Sort", "Folder"], Texts(launcher.SortButton));
        });
    }

    [Fact]
    public void A_search_with_no_match_repeats_the_words_and_offers_the_two_ways_forward()
    {
        UiThread.Run(() =>
        {
            Project("crate", "config/name=\"Crate\"\n", 1);
            var launcher = Open();

            launcher.SearchBox.Text = "spaceship";

            Assert.Empty(launcher.Shown);
            var texts = Texts(launcher);
            Assert.Contains("No project matches \"spaceship\"", texts);
            Assert.Contains("Search looks at project names and folders. Check the spelling, or open the folder if it is not in the list.", texts);
            Assert.Equal(["Clear the search", "esc"], Texts(launcher.ClearSearchButton));
            Assert.Equal(["Open a folder…", KeyOf(launcher, Key.O)], Texts(launcher.NoMatchOpenButton));

            Click(launcher.ClearSearchButton);
            Assert.Equal(["Crate"], Names(launcher));
            launcher.SearchBox.Text = "spaceship";
            Press(launcher.SearchBox, Key.Escape);
            Assert.Equal("", launcher.SearchBox.Text);
        });
    }

    [Fact]
    public void The_head_says_what_the_window_is_for_and_each_button_carries_the_key_that_runs_it()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();

            var texts = Texts(launcher);
            Assert.Contains("Your projects", texts);
            Assert.Contains("Pick one to keep working, or start a new one.", texts);
            Assert.Equal(["Open a folder…", KeyOf(launcher, Key.O)], Texts(launcher.OpenButton));
            Assert.Equal(["New project", KeyOf(launcher, Key.N)], Texts(launcher.NewButton));
            Assert.Equal("Find a project by name or folder", launcher.SearchBox.PlaceholderText);

            Press(launcher, Key.F, launcher.CommandKey);
            Assert.True(launcher.SearchBox.IsFocused);
            Press(launcher, Key.N, launcher.CommandKey);
            Assert.True(launcher.NewPanel.Dialog.IsVisible);
        });
    }

    [Fact]
    public void The_window_opens_on_Start_with_no_projects_and_on_Projects_with_some()
    {
        UiThread.Run(() =>
        {
            var first = Launch();
            Assert.Equal(LauncherPage.Start, first.Page);
            Assert.True(first.Start.IsVisible);
            Click(first.Nav.Projects);
            Assert.Equal(LauncherPage.Projects, first.Page);
            Click(first.Nav.Start);
            Assert.Equal(LauncherPage.Start, first.Page);
            Press(first, Key.F, first.CommandKey);
            Assert.Equal(LauncherPage.Projects, first.Page);
            Assert.True(first.SearchBox.IsFocused);
            first.Close();

            Project("crate", "config/name=\"Crate\"\n", 5);
            var second = Launch();
            Assert.Equal(LauncherPage.Projects, second.Page);
            Assert.False(second.Start.IsVisible);
        });
    }

    [Fact]
    public void The_Start_page_says_what_a_project_is_and_names_the_three_words()
    {
        UiThread.Run(() =>
        {
            var launcher = Launch();

            var texts = Texts(launcher.Start);
            Assert.Contains("Let's make your first game.", texts);
            Assert.Contains("A project holds your scenes, scripts and settings. Pick a start and give it a name. Orblit sets up the rest.", texts);
            Assert.Contains("THREE WORDS YOU WILL SEE", texts);
            foreach (var word in new[] { "Scene", "Script", "Play" })
            {
                Assert.Contains(word, texts);
            }

            Assert.Contains("Read the guide on orblitengine.com", texts);
            Click(launcher.Start.Guide);
            Assert.Equal([HelpMenu.Docs], _links);
        });
    }

    [Fact]
    public void The_Start_page_scrolls_when_the_window_is_too_short_for_it()
    {
        UiThread.Run(() =>
        {
            var launcher = new LauncherWindow(List, _gitStarted.Add, new Links(_links), _time) { Width = 820, Height = 560 };
            launcher.Show();
            Dispatcher.UIThread.RunJobs();
            launcher.UpdateLayout();

            Assert.True(launcher.Start.Viewport.Height < 600, $"The window is {launcher.Start.Viewport.Height} high at the viewport.");
            Assert.True(launcher.Start.Extent.Height > launcher.Start.Viewport.Height);
            Assert.Equal(launcher.Start.Extent.Height, ((Control)launcher.Start.Content!).Bounds.Height);
        });
    }

    [Fact]
    public void The_large_controls_are_48_high_the_nav_places_44_and_the_cards_have_the_design_radii()
    {
        UiThread.Run(() =>
        {
            Project("crate", "config/name=\"Crate\"\n", 5);
            Project("runner", "config/name=\"Runner\"\n", 1);
            var launcher = Open();

            Assert.Equal([48, 48, 48, 48], new[] { launcher.SearchBox, (Control)launcher.SortButton, launcher.OpenButton, launcher.NewButton }.Select(control => control.Bounds.Height));
            Assert.Equal([44, 44, 44, 44], new[] { launcher.Nav.Start, launcher.Nav.Projects, launcher.Nav.Learn, launcher.Nav.Settings }.Select(place => place.Bounds.Height));
            Assert.Equal(20, ((Border)launcher.Featured!).CornerRadius.TopLeft);
            Assert.Equal(18, ((Border)launcher.Cards.Last()).CornerRadius.TopLeft);
            Click(launcher.Nav.Start);
            launcher.UpdateLayout();
            // The Start page asks a little more of its two buttons than the Projects page does.
            Assert.Equal([52, 52], launcher.Start.GetVisualDescendants().OfType<Button>().Where(button => button.Classes.Contains(EditorTheme.Large)).Select(button => button.Bounds.Height));
        });
    }

    [Fact]
    public void The_latest_project_is_the_large_card_until_a_search_starts_and_the_grid_skips_it()
    {
        UiThread.Run(() =>
        {
            Project("crate", "config/name=\"Crate\"\n", 5);
            Project("runner", "config/name=\"Runner\"\nconfig/tags=PackedStringArray(\"2D\")\n", 1);
            var launcher = Open();

            Assert.Equal("Runner", ((ProjectEntry)launcher.Featured!.Tag!).Name);
            Assert.Equal(["Runner", "Crate"], Names(launcher));
            Assert.Equal(["Continue where you left off".ToUpperInvariant(), "Runner"], Texts(launcher.Featured)[..2]);
            Assert.Contains("Open project →", Texts(launcher.Featured));
            Assert.Contains("Opened 1 hour ago · 2D game", Texts(launcher.Featured));

            launcher.SearchBox.Text = "r";
            Assert.Null(launcher.Featured);
            Assert.Equal(["Crate", "Runner"], Names(launcher).Order());
        });
    }

    [Fact]
    public void An_empty_list_says_there_are_no_projects_yet()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();

            Assert.Empty(launcher.Shown);
            Assert.Contains("No projects yet", Texts(launcher));
        });
    }

    [Fact]
    public void A_click_on_a_card_opens_its_project_and_marks_it_opened_now()
    {
        UiThread.Run(() =>
        {
            var crate = Project("crate", "config/name=\"Crate\"\n", 30);
            var launcher = Open();

            ClickOn(launcher.Cards.Single());

            Assert.Equal([crate], _opened);
            Assert.Equal(ManualTime.Start.UtcDateTime, File.GetLastWriteTimeUtc(Path.Combine(crate, "project.orblit")));
        });
    }

    [Fact]
    public void A_fault_raised_on_the_Start_page_moves_to_the_Projects_page_where_it_shows()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            launcher.ShowPage(LauncherPage.Start);
            var empty = Path.Combine(_root, "empty");
            Directory.CreateDirectory(empty);

            launcher.Open(empty);

            Assert.True(launcher.Fault.IsEffectivelyVisible);
        });
    }

    [Fact]
    public void Open_on_a_folder_with_no_project_says_so_and_opens_nothing()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            var empty = Path.Combine(_root, "empty");
            Directory.CreateDirectory(empty);

            launcher.Open(empty);

            Assert.True(launcher.Fault.IsVisible);
            Assert.Equal($"No project.orblit in {empty}.", launcher.Fault.Text);
            Assert.Empty(_opened);
            Assert.Empty(List.Folders());
        });
    }

    [Fact]
    public void New_project_opens_the_panel_and_Create_writes_lists_and_opens_the_project()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            var panel = launcher.NewPanel;
            var folder = Path.Combine(_root, "games", "space-ranger");

            Click(launcher.NewButton);
            panel.Start(ProjectTemplate.Planar);
            Assert.True(panel.Dialog.IsVisible);
            Assert.Equal(NewProjectStep.Kind, panel.Step);
            Assert.True(panel.TemplateCards[1].IsChecked);
            Click(panel.MainButton);
            Assert.Equal(NewProjectStep.Name, panel.Step);
            panel.NameBox.Text = "Space Ranger";
            panel.ScriptChoice.SelectedIndex = 1;
            panel.FolderBox.Text = folder;
            Click(panel.MainButton);

            Assert.False(panel.Dialog.IsVisible);
            Assert.Equal([folder], _opened);
            Assert.Equal([folder], List.Folders());
            Assert.Equal([folder], _gitStarted);
            Assert.Contains("config/tags=PackedStringArray(\"2D\", \"Graph\")", File.ReadAllText(Path.Combine(folder, "project.orblit")));
            Assert.True(File.Exists(Path.Combine(folder, "main.ograph")));
        });
    }

    [Fact]
    public void Git_starts_only_when_the_switch_is_on()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            var panel = launcher.NewPanel;

            Click(launcher.NewButton);
            Click(panel.MainButton);
            panel.Git.IsChecked = false;
            panel.FolderBox.Text = Path.Combine(_root, "plain");
            Click(panel.MainButton);

            Assert.Single(_opened);
            Assert.Empty(_gitStarted);
            Assert.False(File.Exists(Path.Combine(_root, "plain", ".gitignore")));
        });
    }

    [Fact]
    public void A_folder_that_holds_anything_is_said_in_the_panel_and_nothing_is_written()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            var panel = launcher.NewPanel;
            var folder = Path.Combine(_root, "taken");
            Directory.CreateDirectory(folder);
            File.WriteAllText(Path.Combine(folder, "keep.txt"), "mine");

            Click(launcher.NewButton);
            Click(panel.MainButton);
            panel.FolderBox.Text = folder;
            Assert.False(panel.MoreOptions.IsVisible);
            Click(panel.MainButton);

            Assert.True(panel.Dialog.IsVisible);
            Assert.True(panel.Fault.IsVisible);
            // The folder is the cause, so its options open.
            Assert.True(panel.MoreOptions.IsVisible);
            Assert.Equal($"{folder} is not empty. Choose a new folder.", panel.Fault.Text);
            Assert.Equal(["keep.txt"], Directory.GetFiles(folder).Select(Path.GetFileName));
            Assert.Empty(_opened);
            Assert.Empty(_gitStarted);
        });
    }

    [Fact]
    public void The_name_names_the_project_folder()
    {
        UiThread.Run(() =>
        {
            var panel = Open().NewPanel;

            panel.NameBox.Text = "Space Ranger 2!";

            Assert.Equal(Path.Combine("~/Games", "space-ranger-2"), panel.FolderBox.Text);
        });
    }

    [Fact]
    public void The_first_folder_sits_in_the_folder_Settings_names()
    {
        UiThread.Run(() =>
        {
            List.Settings().SetProjectsFolder("~/Work");
            var panel = Open().NewPanel;

            Assert.Equal(Path.Combine("~/Work", "my-game"), panel.FolderBox.Text);

            List.Settings().SetProjectsFolder("~/Later");
            panel.Start(ProjectTemplate.Spatial);

            Assert.Equal(Path.Combine("~/Later", "my-game"), panel.FolderBox.Text);
        });
    }

    [Fact]
    public void A_folder_typed_by_hand_is_kept_when_the_name_changes()
    {
        UiThread.Run(() =>
        {
            var panel = Open().NewPanel;

            panel.FolderBox.Text = "~/Work/kept";
            panel.NameBox.Text = "Space Ranger";

            Assert.Equal("~/Work/kept", panel.FolderBox.Text);
        });
    }

    [Fact]
    public void New_project_asks_what_you_are_making_and_then_names_it()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            var panel = launcher.NewPanel;

            Press(launcher, Key.N, launcher.CommandKey);

            Assert.Equal(NewProjectStep.Kind, panel.Step);
            Assert.Equal("What are you making?", panel.Dialog.Heading.Text);
            Assert.Equal("Pick a start. You can add anything else later.", panel.Dialog.Why.Text);
            Assert.Contains("STEP 1 OF 2", Texts(panel.Dialog.Card));
            Assert.Equal(
                [["3D game", "An empty 3D scene with a camera view."], ["2D game", "An empty 2D scene. Also good for menus."], ["Empty project", "No scene. Add your own later."]],
                panel.TemplateCards.Select(Texts));
            Assert.True(panel.TemplateCards[0].IsChecked);
            Assert.Equal(["Next"], Texts(panel.MainButton));
            Assert.Equal("Next", ((HoverCard)ToolTip.GetTip(panel.MainButton)!).Title);
            Assert.True(panel.Dialog.CancelButton.IsVisible);
            Assert.False(panel.BackButton.IsVisible);

            Click(panel.MainButton);

            Assert.Equal(NewProjectStep.Name, panel.Step);
            Assert.Equal("Name it", panel.Dialog.Heading.Text);
            Assert.Equal("Makes a folder with everything a game needs.", panel.Dialog.Why.Text);
            var texts = Texts(panel.Dialog.Card);
            Assert.Contains("STEP 2 OF 2", texts);
            Assert.Contains("Starting with", texts);
            Assert.Equal("Saved in ~/Games/my-game", panel.NameHelp.Text);
            Assert.True(panel.NameBox.IsFocused);
            Assert.Equal(["Create and open", "↵"], Texts(panel.MainButton));
            var create = (HoverCard)ToolTip.GetTip(panel.MainButton)!;
            Assert.Equal(("Create and open", "↵"), (create.Title, create.Key));
            Assert.Equal("Makes the folder and its files, then opens the project.", create.Line);
            Assert.True(panel.BackButton.IsVisible);
            Assert.False(panel.Dialog.CancelButton.IsVisible);

            Click(panel.BackButton);

            Assert.Equal(NewProjectStep.Kind, panel.Step);
            Assert.True(panel.TemplateCards[0].IsChecked);
        });
    }

    [Fact]
    public void More_options_holds_the_folder_the_first_script_and_Git_with_a_line_on_each()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            var panel = launcher.NewPanel;
            Click(launcher.NewButton);
            Click(panel.MainButton);
            Assert.False(panel.MoreOptions.IsVisible);
            Assert.Contains("Folder, first script and history", Texts(panel.MoreButton));

            Click(panel.MoreButton);

            Assert.True(panel.MoreOptions.IsVisible);
            var texts = Texts(panel.Dialog.Card);
            Assert.Equal(["Change…"], Texts(panel.ChangeButton));
            Assert.Contains("First script", texts);
            Assert.Contains("Graph joins steps with wires, no code needed. C# is written code. You can add the other later.", texts);
            Assert.Contains("Keep a history with Git", texts);
            Assert.Contains($"Lets you go back to any saved point. Needs Git on this {(OperatingSystem.IsMacOS() ? "Mac" : "computer")}.", texts);
            Assert.True(panel.Git.IsChecked);

            Click(panel.MoreButton);
            Assert.False(panel.MoreOptions.IsVisible);
        });
    }

    [Fact]
    public void The_chosen_start_shows_a_tick_and_Change_goes_back_to_the_choice()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            var panel = launcher.NewPanel;
            Click(launcher.NewButton);

            panel.TemplateCards[2].IsChecked = true;

            Assert.Equal([false, false, true], panel.TemplateCards.Select(card => ((Grid)card.Content!).Children[1].IsVisible));
            Click(panel.MainButton);
            Assert.Contains("Empty project", Texts(panel.Dialog.Card));
            Click(panel.ChangeKindButton);
            Assert.Equal(NewProjectStep.Kind, panel.Step);
            Assert.True(panel.TemplateCards[2].IsChecked);
        });
    }

    [Fact]
    public void An_empty_name_turns_Create_off_and_says_why()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            var panel = launcher.NewPanel;
            Click(launcher.NewButton);
            Click(panel.MainButton);
            var create = (HoverCard)ToolTip.GetTip(panel.MainButton)!;

            panel.NameBox.Text = " ";

            Assert.Equal("My game", panel.NameBox.PlaceholderText);
            Assert.False(panel.MainButton.IsEnabled);
            Assert.Contains(EditorTheme.Bad, panel.NameBox.Classes);
            Assert.True(panel.NameFault.IsVisible);
            Assert.Equal("Give the project a name.", panel.NameFault.Text);
            Assert.Equal("Give the project a name first.", create.Line);
            Press(panel.NameBox, Key.Enter);
            Assert.Empty(_opened);

            panel.NameBox.Text = "Crate";

            Assert.True(panel.MainButton.IsEnabled);
            Assert.DoesNotContain(EditorTheme.Bad, panel.NameBox.Classes);
            Assert.False(panel.NameFault.IsVisible);
            Assert.Equal("Makes the folder and its files, then opens the project.", create.Line);
        });
    }

    [Fact]
    public void Enter_creates_Escape_leaves_and_the_launcher_keys_wait_under_the_dialog()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            var panel = launcher.NewPanel;
            var folder = Path.Combine(_root, "entered");
            Click(launcher.NewButton);
            panel.FolderBox.Text = folder;

            Press(launcher, Key.F, launcher.CommandKey);
            Assert.False(launcher.SearchBox.IsFocused);
            Press(panel.NameBox, Key.Escape);
            Assert.False(panel.Dialog.IsVisible);
            Assert.Empty(_opened);

            Click(launcher.NewButton);
            // The first Enter takes the choice of start on to the name, and the second makes the project.
            Press(panel.NameBox, Key.Enter);
            Assert.Equal(NewProjectStep.Name, panel.Step);
            Assert.True(panel.Dialog.IsVisible);
            Press(panel.NameBox, Key.Enter);

            Assert.False(panel.Dialog.IsVisible);
            Assert.Equal([folder], _opened);
        });
    }

    [Fact]
    public void Each_card_menu_names_its_ways_to_use_the_project_in_tall_rows_and_marks_remove_as_a_fault()
    {
        UiThread.Run(() =>
        {
            Project("crate", "config/name=\"Crate\"\n", 5);
            var launcher = Open();
            var card = launcher.Cards.Single();
            var items = Menu(card);

            Assert.Equal(["Open", LauncherWindow.ShowInFolder, "Copy folder path", "Rename…", "Remove from list"], items.Select(AutomationProperties.GetName));
            Assert.All(items, item => Assert.IsType<string>(item.Header));
            Assert.Contains(EditorTheme.Tall, card.ContextMenu!.Classes);
            Assert.Equal(216, card.ContextMenu.Width);
            Assert.Equal(EditorBrushes.Fault, items[^1].Foreground);

            card.ContextMenu.Open(card);
            ((Window)TopLevel.GetTopLevel(card)!).UpdateLayout();
            Assert.All(items, item => Assert.Equal(40, item.Bounds.Height));
            Assert.Equal(42, items[1].TranslatePoint(default, items[0])!.Value.Y);
            Assert.Equal([new KeyGesture(Key.Enter), null, new KeyGesture(Key.C, launcher.CommandKey | KeyModifiers.Alt), null, null], items.Select(item => item.InputGesture));
            Assert.Single(card.ContextMenu!.Items.OfType<Separator>());
        });
    }

    [Fact]
    public void Remove_from_this_list_drops_the_card_and_its_line_and_leaves_the_files_on_disk()
    {
        UiThread.Run(() =>
        {
            var crate = Project("crate", "config/name=\"Crate\"\n", 5);
            var runner = Project("runner", "config/name=\"Runner\"\n", 1);
            var launcher = Open();

            Run(launcher.Cards.Single(card => card.Tag is ProjectEntry { Name: "Crate" }), "Remove from list");

            Assert.Equal(["Runner"], Names(launcher));
            Assert.Equal([runner], List.Folders());
            Assert.True(File.Exists(Path.Combine(crate, "project.orblit")));
            Assert.Empty(_opened);
        });
    }

    [Fact]
    public void Rename_changes_the_card_and_the_project_file_and_leaves_the_folder_and_its_time()
    {
        UiThread.Run(() =>
        {
            var crate = Project("crate", "[application]\n\nconfig/name=\"Crate\"\n", 5);
            var launcher = Open();
            var edited = launcher.Shown.Single().Edited;

            Run(launcher.Cards.Single(), "Rename…");
            var rename = launcher.Rename;
            Assert.True(rename.Dialog.IsVisible);
            Assert.Equal("Crate", rename.NameBox.Text);
            rename.NameBox.Text = "Crate Rush";
            Press(rename.NameBox, Key.Enter);

            Assert.False(rename.Dialog.IsVisible);
            Assert.Equal(["Crate Rush"], Names(launcher));
            Assert.Equal("Crate Rush", ProjectSettings.NameOf(crate));
            Assert.Equal([crate], List.Folders());
            Assert.Equal(edited, launcher.Shown.Single().Edited);
            Assert.Empty(_opened);
        });
    }

    [Fact]
    public void An_empty_name_turns_Rename_off_and_says_why()
    {
        UiThread.Run(() =>
        {
            var crate = Project("crate", "[application]\n\nconfig/name=\"Crate\"\n", 5);
            var launcher = Open();
            Run(launcher.Cards.Single(), "Rename…");
            var rename = launcher.Rename;

            rename.NameBox.Text = "  ";

            Assert.False(rename.Dialog.MainButton.IsEnabled);
            Assert.True(rename.NameFault.IsVisible);
            Assert.Equal("Give the project a name first.", ((HoverCard)ToolTip.GetTip(rename.Dialog.MainButton)!).Line);
            Press(rename.NameBox, Key.Escape);
            Assert.False(rename.Dialog.IsVisible);
            Assert.Equal("Crate", ProjectSettings.NameOf(crate));
        });
    }

    [Fact]
    public void The_card_menu_opens_the_project_shows_its_folder_and_copies_its_path()
    {
        UiThread.Run(async () =>
        {
            var crate = Project("crate", "config/name=\"Crate\"\n", 5);
            var launcher = Open();
            var card = launcher.Cards.Single();

            Run(card, "Open");
            Run(card, LauncherWindow.ShowInFolder);
            Run(card, "Copy folder path");
            Dispatcher.UIThread.RunJobs();

            Assert.Equal([crate], _opened);
            Assert.Equal([new Uri(crate)], _links);
            Assert.Equal(crate, await launcher.Clipboard!.TryGetTextAsync());
        });
    }

    [Fact]
    public void More_opens_the_card_menu_and_a_focused_card_takes_the_keys_its_menu_shows()
    {
        UiThread.Run(async () =>
        {
            var crate = Project("crate", "config/name=\"Crate\"\n", 5);
            var launcher = Open();
            var card = launcher.Cards.Single();
            var more = card.GetVisualDescendants().OfType<Button>().Single(button => ToolTip.GetTip(button) is HoverCard { Title: "More" });

            ClickOn(more);
            Assert.True(card.ContextMenu!.IsOpen);
            Assert.Empty(_opened);
            Assert.Equal("More", ((HoverCard)ToolTip.GetTip(more)!).Title);
            card.ContextMenu.Close();

            Assert.True(card.Focusable);
            Press(card, Key.C, launcher.CommandKey | KeyModifiers.Alt);
            Press(card, Key.Enter);
            Dispatcher.UIThread.RunJobs();

            Assert.Equal(crate, await launcher.Clipboard!.TryGetTextAsync());
            Assert.Equal([crate], _opened);
        });
    }

    [Fact]
    public void Learn_opens_the_guide_in_the_browser_and_the_version_card_copies_the_version()
    {
        UiThread.Run(async () =>
        {
            var launcher = Open();
            var learn = (HoverCard)ToolTip.GetTip(launcher.Nav.Learn)!;

            Click(launcher.Nav.Learn);
            Click(launcher.Nav.Version);
            Dispatcher.UIThread.RunJobs();

            Assert.Equal(("Learn", "Opens the guide on orblitengine.com in your browser."), (learn.Title, learn.Line));
            Assert.Equal([HelpMenu.Docs], _links);
            Assert.Equal([$"Orblit {BottomBar.Version}", "Click to copy the version for a bug report."], Texts(launcher.Nav.Version));
            Assert.Equal(BottomBar.Version, await launcher.Clipboard!.TryGetTextAsync());
            Assert.Equal([launcher.Nav.Version, launcher.Nav.Start, launcher.Nav.Projects, launcher.Nav.Learn, launcher.Nav.Settings], launcher.Nav.GetVisualDescendants().OfType<Button>());
        });
    }

    [Fact]
    public void Settings_in_the_nav_says_what_it_holds_and_opens_on_its_key()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            var key = KeyOf(launcher, Key.OemComma);
            var card = (HoverCard)ToolTip.GetTip(launcher.Nav.Settings)!;
            var settings = launcher.Settings;

            Assert.Equal(("Settings", "Where new projects go, the colors, and every key.", key), (card.Title, card.Line, card.Key));
            Assert.Equal(["Settings", key], Texts(launcher.Nav.Settings));
            Click(launcher.Nav.Settings);
            Assert.True(settings.Dialog.IsVisible);
            Assert.Equal(("Settings", "Where new projects go, the colors, and every key."), (settings.Dialog.Title, settings.Dialog.Why.Text));
            Assert.Contains("New projects go in", Texts(settings.Dialog.Card));
            Assert.Contains("New project puts each new folder here. Orblit makes the folder if it is not there yet.", Texts(settings.Dialog.Card));
            Assert.Equal("Done", settings.Dialog.MainText);

            Press(settings.FolderBox, Key.Escape);
            Assert.False(settings.Dialog.IsVisible);
            Press(launcher, Key.OemComma, launcher.CommandKey);
            Assert.True(settings.Dialog.IsVisible);
        });
    }

    [Fact]
    public void The_colours_row_changes_the_palette_at_once_and_keeps_the_choice_for_the_next_start()
    {
        UiThread.Run(() =>
        {
            try
            {
                var launcher = Open();
                var settings = launcher.Settings;
                Click(launcher.Nav.Settings);

                Assert.Equal(["Ember", "Graphite", "Orchid", "Tide"], settings.PaletteChoice.Choices.Select(choice => choice.Content as string));
                Assert.Equal(0, settings.PaletteChoice.SelectedIndex);
                settings.PaletteChoice.SelectedIndex = 3;

                Assert.Same(Palette.Tide, Palette.Current);
                Assert.Equal("Tide", List.Settings().PaletteName());
                Assert.Contains(settings.Rows(), row => row.Name == "Color palette" && row.Key == "Tide");

                settings.Dialog.Close();
                settings.Open();
                Assert.Equal(3, settings.PaletteChoice.SelectedIndex);
            }
            finally
            {
                Palette.Use(Palette.Ember);
            }
        });
    }

    [Fact]
    public void Settings_from_the_app_menu_waits_while_New_project_is_open()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();

            Click(launcher.NewButton);
            launcher.OpenSettings();
            Assert.False(launcher.Settings.Dialog.IsVisible);

            launcher.NewPanel.Dialog.Cancel();
            launcher.OpenSettings();
            Assert.True(launcher.Settings.Dialog.IsVisible);
        });
    }

    [Fact]
    public void Done_saves_the_folder_and_New_project_starts_there_while_Escape_drops_the_change()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            var settings = launcher.Settings;
            Click(launcher.Nav.Settings);

            Assert.Equal("~/Games", settings.FolderBox.Text);
            settings.FolderBox.Text = "~/Not/made/yet";
            Press(launcher, Key.N, launcher.CommandKey);
            Assert.False(launcher.NewPanel.Dialog.IsVisible);
            Click(settings.Dialog.MainButton);

            Assert.False(settings.Dialog.IsVisible);
            Assert.Equal("~/Not/made/yet", List.Settings().ProjectsFolder());
            Click(launcher.NewButton);
            Assert.Equal(Path.Combine("~/Not/made/yet", "my-game"), launcher.NewPanel.FolderBox.Text);
            Press(launcher.NewPanel.NameBox, Key.Escape);

            Click(launcher.Nav.Settings);
            settings.FolderBox.Text = "~/Dropped";
            Press(settings.FolderBox, Key.Escape);
            Assert.Equal("~/Not/made/yet", List.Settings().ProjectsFolder());
        });
    }

    [Fact]
    public void All_keys_saves_then_shows_the_launcher_keys_and_the_editor_menus()
    {
        UiThread.Run(() =>
        {
            var launcher = Open();
            var settings = launcher.Settings;
            var card = (HoverCard)ToolTip.GetTip(settings.AllKeysButton)!;
            Click(launcher.Nav.Settings);
            settings.FolderBox.Text = "~/Kept";

            Click(settings.AllKeysButton);

            Assert.Equal(("All keys", "Every shortcut on one sheet."), (card.Title, card.Line));
            Assert.False(settings.Dialog.IsVisible);
            Assert.Equal("~/Kept", List.Settings().ProjectsFolder());
            Assert.True(launcher.Keys.Dialog.IsVisible);
            var rows = launcher.Keys.Rows.ToList();
            Assert.Equal(
                [("Open a folder…", KeyOf(launcher, Key.O)), ("New project", KeyOf(launcher, Key.N)), ("Find a project", KeyOf(launcher, Key.F)), ("Settings", KeyOf(launcher, Key.OemComma))],
                rows.Where(row => row.Group == "In the launcher").Select(row => (row.Name, row.Key)));
            Assert.Contains(rows, row => row.Group == "File");
        });
    }
}
