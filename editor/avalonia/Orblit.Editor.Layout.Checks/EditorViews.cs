using System.Numerics;
using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.LogicalTree;
using Orblit.Editor.App;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Tests;
using Orblit.Editor.App.Tests.Graph;
using Orblit.Editor.Bridge;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.Layout.Checks;

/// <summary>Every workspace, panel and dialog of the editor window, filled, at the smallest window and a large one.</summary>
internal static class EditorViews
{
    // The smallest window the editor allows, and a common large screen.
    static readonly (int Width, int Height)[] s_sizes = [(1280, 720), (1920, 1080)];

    static readonly (string Name, Action<EditorWindow, FakeScene> Show)[] s_views =
    [
        ("3D", (window, _) => Select(window)),
        ("3D, sides narrow", (window, _) => Then(window, Select, w => Sides(w, wide: false))),
        ("3D, sides wide", (window, _) => Then(window, Select, w => Sides(w, wide: true))),
        ("3D, panels hidden", (window, _) => Then(window, Select, w => Click(w.SceneTabs.PanelsButton))),
        ("3D, panel menu", (window, _) => Then(window, Select, w => w.SceneDock.MenuButton.Flyout!.ShowAt(w.SceneDock.MenuButton))),
        ("3D, workspace list", (window, _) => Then(window, Select, w => w.Bar.Switcher.Flyout!.ShowAt(w.Bar.Switcher))),
        ("Script, workspace list", (window, _) => Then(window, w => Tab(w, "Script"), w => w.Bar.Switcher.Flyout!.ShowAt(w.Bar.Switcher))),
        ("3D, a panel moved under the Inspector", (window, _) => Then(window, Select, w => Click(w.SceneDock.Map.Boxes[(int)DockSlot.LowerRight]))),
        ("2D", (window, _) => Tab(window, "2D")),
        ("Both", (window, _) => Then(window, Select, w => Tab(w, "Both"))),
        ("Script", (window, _) => Tab(window, "Script")),
        ("Script open", (window, _) => OpenScript(window)),
        ("Graph", (window, _) => Tab(window, "Graph")),
        ("Graph open", (window, _) => OpenGraph(window)),
        ("Game", (window, _) => Tab(window, "Game")),
        ("Game running", RunGame),
        ("Output", (window, _) => BarOf(window).Open(0)),
        ("Debugger", (window, _) => BarOf(window).Open(1)),
        ("AI chat, empty", (window, _) => AiViews.OpenChat(window, ChatShot.Empty)),
        ("AI chat, with lines", (window, _) => AiViews.OpenChat(window, ChatShot.Talked)),
        ("AI chat, asking", (window, _) => AiViews.OpenChat(window, ChatShot.Asking)),
        ("AI link, off", (window, _) => AiViews.Open(window, on: false)),
        ("AI link, on, with calls", (window, _) => AiViews.Open(window, on: true)),
        ("AI popover, chat", (window, _) => AiViews.OpenPopover(window, connect: false)),
        ("AI popover, connect", (window, _) => AiViews.OpenPopover(window, connect: true)),
        ("2D, middle narrow", Narrow((window, _) => Tab(window, "2D"))),
        ("Both, middle narrow", Narrow((window, _) => Tab(window, "Both"))),
        ("Script open, middle narrow", Narrow((window, _) => OpenScript(window))),
        ("Graph open, middle narrow", Narrow((window, _) => OpenGraph(window))),
        ("Game running, middle narrow", Narrow(RunGame)),
        ("Output, middle narrow", Narrow((window, _) => BarOf(window).Open(0))),
        ("Debugger, middle narrow", Narrow((window, _) => BarOf(window).Open(1))),
        ("Long status, middle narrow", Narrow((window, _) => window.Fail("Could not save res://levels/a/very/long/path/to/something/deep/inside/the/project/folder.oscn because the disk is full."))),
        ("Script find, middle narrow", Narrow((window, _) => Then(window, OpenScript, w => w.Script.Finder.Open()))),
        ("Graph step picked, middle narrow", Narrow((window, _) => Then(window, OpenGraph, w => w.Graph.Canvas!.Select([2])))),
        ("Graph find, middle narrow", Narrow((window, _) => Then(window, OpenGraph, w => w.Graph.Canvas!.FindBar.Open()))),
        ("Toasts", (window, _) => ShowToasts(window)),
        ("Add a thing", (window, _) => Then(window, Select, w => Click(w.Tools.AddButton))),
        ("Move under", (window, _) => Then(window, Select, w => Click(w.Move.MoveUnderButton))),
        ("Instance a scene", (window, _) => Then(window, Select, w => Click(w.InstanceScene.OpenButton))),
        ("Connect a signal", (window, _) => Then(window, Select, w => Click(ConnectButton(w)))),
        ("Add a script", (window, _) => Then(window, Select, w => Click(w.Inspector.AttachButton))),
        ("Add a custom value", (window, _) => Then(window, Select, w => Click(w.Inspector.MetadataButton))),
        ("New C# script", (window, _) => Then(window, w => Tab(w, "Script"), w => Click(w.Script.NewButton))),
        ("New graph", (window, _) => Then(window, w => Tab(w, "Graph"), w => w.Graph.ShowCreate())),
        ("New scene", (window, _) => Menu(window, "New scene…")),
        ("Find a scene", (window, _) => Menu(window, "Find a scene…")),
        ("Search", (window, _) => Menu(window, "Search")),
        ("Export, not set up", (window, _) => Menu(window, "Export game…")),
        ("Export, set up", (window, scene) => ExportOn(window, scene, "macOS")),
        ("Export, new setup", (window, scene) => NewSetupOn(window, scene)),
        ("Export, scenes and app id", (window, scene) => ScenesOn(window, scene)),
        ("Export, all builds", (window, scene) => ExportOn(window, scene, ExportRows.AllBuilds)),
        ("Export, Steam", (window, scene) => ExportOn(window, scene, ShipPanel.Steam)),
        ("Export, Switch", (window, scene) => ExportOn(window, scene, "Switch")),
        ("Export, build parts", (window, scene) => ExportOn(window, scene, ExportRows.BuildParts)),
        ("Project settings", (window, _) => Menu(window, "Project settings…")),
        ("Project settings, AI", (window, _) => ProjectAi(window)),
        ("Always loaded", (window, _) => Menu(window, "Always loaded…")),
        ("Keys and buttons", (window, _) => Menu(window, "Keys and buttons…")),
        ("All keys", (window, _) => Menu(window, "All keys")),
        ("Settings", (window, _) => window.OpenSettings()),
        ("Save changes", (window, _) => Then(window, MakeAnEdit, w => w.Close())),
    ];

    // The same views on a project with no scene open.
    static readonly (string Name, Action<EditorWindow, FakeScene> Show)[] s_emptyViews =
    [
        ("No scene", (_, _) => { }),
        ("No scene, Game", (window, _) => Tab(window, "Game")),
    ];

    // Views of a project with many files open and long names.
    static readonly (string Name, Action<EditorWindow, FakeScene> Show)[] s_crowdedViews =
    [
        ("Long names, 3D", (window, _) => Select(window)),
        ("Many scripts open", Narrow((window, scene) => OpenAll(window, "Script", scene.ScriptText.Keys, path => window.Script.List.SelectedItem = path))),
        ("Many graphs open", Narrow((window, scene) => OpenAll(window, "Graph", scene.Graphs.Keys, path => window.Graph.List.SelectedItem = path))),
    ];

    // Panels with far more rows than fit, so every panel body has to scroll.
    static readonly (string Name, Action<EditorWindow, FakeScene> Show)[] s_fullViews =
    [
        ("Full, Scene and Inspector", (window, _) => Select(window)),
        ("Full, Signals and History", (window, _) => Then(window, Select, SecondTabs)),
        ("Full, Import", (window, _) => Pick(window, "res://rock.glb")),
        ("Full, Graph", (window, _) => OpenGraph(window)),
        ("Full, Game running", RunGame),
        ("Full, Export", (window, _) => Menu(window, "Export game…")),
        ("Full, Export, all builds", (window, scene) => ExportOn(window, scene, ExportRows.AllBuilds)),
        ("Full, Export, Steam", (window, scene) => ExportOn(window, scene, ShipPanel.Steam)),
        ("Full, Settings", (window, _) => window.OpenSettings()),
    ];

    public static IEnumerable<(string Name, IReadOnlyList<string> Faults)> All(Look look) =>
        from size in s_sizes
        from view in s_views.Select(view => (view, Scene: (Func<FakeScene>)(() => Filled(false))))
            .Concat(s_emptyViews.Select(view => (view, Scene: (Func<FakeScene>)(() => Filled(true)))))
            .Concat(s_crowdedViews.Select(view => (view, Scene: (Func<FakeScene>)Crowded)))
            .Concat(s_fullViews.Select(view => (view, Scene: (Func<FakeScene>)Full)))
        select Run(look, size, view.view, view.Scene());

    static (string, IReadOnlyList<string>) Run(Look look, (int Width, int Height) size, (string Name, Action<EditorWindow, FakeScene> Show) view, FakeScene scene)
    {
        // The audit has no render tick, so a slide would stop half way and be measured there.
        var window = new EditorWindow { Width = size.Width, Height = size.Height };
        window.Center.SlideDrawer(false);
        window.Show();
        window.Load(scene);
        window.Poll();
        var label = $"{size.Width}x{size.Height} {view.Name}";
        var faults = look.Try(window, label, () => view.Show(window, scene));
        Shut(window);
        return (label, faults);
    }

    // A script, a graph and more output than fits, so every list and every line is long.
    static FakeScene Filled(bool empty) => Fill(new FakeScene { StartsEmpty = empty });

    // A long project name and scene name, and more scripts and graphs than their tab rows hold.
    static FakeScene Crowded()
    {
        var scene = Fill(new FakeScene
        {
            ProjectName = "A project with a very long name that keeps going on and on",
            SceneFile = "res://levels/a_scene_with_a_very_long_name_that_keeps_going_on_and_on.oscn",
        });
        foreach (var word in new[] { "player", "enemy", "pickup", "door", "camera", "menu" })
        {
            var script = $"res://{word}_behaviour_with_a_very_long_name_that_keeps_going.cs";
            scene.ScriptPaths.Add(script);
            scene.ScriptText[script] = "class Part\n{\n    public void A_method_with_a_very_long_name_that_keeps_going_and_going() { }\n}";
            scene.Graphs[$"res://{word}_behaviour_with_a_very_long_name_that_keeps_going.ograph"] = FakeGraphSource.Sample();
        }

        return scene;
    }

    static FakeScene Full()
    {
        var scene = Fill(new FakeScene());
        scene.ImportText["res://rock.glb"] = "[remap]\nimporter=\"scene\"\ntype=\"PackedScene\"\n\n[params]\n" +
            string.Concat(Enumerable.Range(0, 40).Select(at => $"meshes/option_{at}_with_a_long_name_that_keeps_going=true\n"));
        var graph = FakeGraphSource.Sample();
        scene.Graphs["res://logic.ograph"] = graph;
        for (var at = 0; at < 30; at++)
        {
            scene.AddChild(FakeScene.Field.Handle, "Entity3D", $"Crate {at}");
            scene.SetMetadata(FakeScene.Lamp.Handle, $"value_{at}", at);
            scene.ExportList.Add(new ExportPreset($"Preset {at}", "macOS", $"build/preset_{at}.zip"));
            graph.AddVariable($"count_{at}", 2);
            graph.AddSignal($"message_{at}");
            graph.AddFunction($"action_{at}");
        }

        return scene;
    }

    static FakeScene Fill(FakeScene scene)
    {
        scene.ScriptText["res://spin.cs"] = "class Spin\n{\n    public override void _Process(double delta) { Rotation += new Vector3(0, (float)delta, 0); }\n}";
        scene.Graphs["res://logic.ograph"] = FakeGraphSource.Sample();
        for (var line = 0; line < 40; line++)
        {
            scene.Unread.Enqueue($"Line {line}: res://levels/a/very/long/path/to/something/deep/inside/the/project/folder/that/does/not/fit.oscn was loaded and checked");
        }

        FillSettings(scene);
        FillAutoloads(scene);
        FillInputs(scene);
        return scene;
    }

    // Enough lines to scroll past none, one with a name and a path that have to be cut.
    static void FillAutoloads(FakeScene scene)
    {
        scene.AutoloadList.AddRange(
        [
            new Autoload("Sound", "res://sound.cs"),
            new Autoload("AVeryLongNameThatKeepsGoingAndGoing", "res://levels/a/very/long/path/to/something/deep/inside/save_game.cs"),
            new Autoload("Hud", "res://hud.oscn"),
        ]);
        scene.AutoloadFileList.Add("res://sound.cs");
    }

    // An action with several inputs, one with none, and a name that is long.
    static void FillInputs(FakeScene scene) =>
        scene.InputList.AddRange(
        [
            new InputAction("jump", 0.5, [InputBinding.Key(32, Modifiers.None), InputBinding.JoypadButton(0), InputBinding.Mouse(1, Modifiers.Ctrl)]),
            new InputAction("move left", 0.2, [InputBinding.Key(65, Modifiers.Shift), InputBinding.JoypadAxis(0, -1)]),
            new InputAction("anActionWithAVeryLongNameThatKeepsGoingAndGoing", 0.2, []),
        ]);

    // A section with a setting of each kind, one changed so it offers Reset, and a name that has to be cut.
    static void FillSettings(FakeScene scene)
    {
        static ProjectSetting Of(string name, int type, object? value) => new("display/window/" + name, type, value) { Default = value, Basic = true };
        scene.SettingList.AddRange(
        [
            Of("size/viewport_width", 2, 1152L),
            Of("size/viewport_height", 2, 1080L) with { Default = 648L },
            Of("size/resizable", 1, true),
            Of("size/initial_position", 6, null),
            Of("size/a_setting_with_a_very_long_name_that_keeps_going_and_going", 4, "res://levels/a/very/long/path/to/something/deep.oscn"),
            Of("stretch/mode", 4, "disabled") with { Default = "viewport", Hint = 2, HintString = "disabled,canvas_items,viewport" },
            Of("stretch/offset", 5, new Vector2(12, 8)),
            Of("stretch/bar_color", 20, new Vector4(1, 0.5f, 0, 1)),
            new("application/config/name", 4, "A project") { Default = "", Basic = true },
        ]);
    }

    static void Then(EditorWindow window, Action<EditorWindow> first, Action<EditorWindow> second)
    {
        first(window);
        second(window);
    }

    static void Select(EditorWindow window) => window.Outline.SelectedItem = window.Outline.ItemsSource!.Cast<OutlineNode>().Single().Children[0];

    // The second tab of every dock, with thirty edits behind it for the History tab.
    static void SecondTabs(EditorWindow window)
    {
        for (var edit = 0; edit < 30; edit++)
        {
            Click(window.Tools.DuplicateButton);
        }

        foreach (var dock in new[] { window.FileDock, window.InspectorDock })
        {
            dock.Select(1);
        }
    }

    static void Pick(EditorWindow window, string path) => window.Scenes.Tree.SelectedItem = FileNodes(window).Single(node => node.Path == path);

    static void Tab(EditorWindow window, string workspace) => ClickOn(TabOf(window, workspace), window);

    static BottomBar BarOf(EditorWindow window) => window.Center.Bar;

    static void OpenScript(EditorWindow window)
    {
        Tab(window, "Script");
        window.Script.List.SelectedItem = "res://spin.cs";
    }

    static void ShowToasts(EditorWindow window)
    {
        var why = "res://levels/a/very/long/path/to/something/deep/inside/the/project/folder.oscn is read only.";
        window.Toasts.Show(ToastKind.Failed, "Couldn't save the script", why, new ToastAction("Try again", () => { }));
        window.Toasts.Show(ToastKind.Done, "Saved a scene with a very long name that keeps going on and on", why);
    }

    static void OpenGraph(EditorWindow window)
    {
        Tab(window, "Graph");
        window.Graph.List.SelectedItem = "res://logic.ograph";
    }

    static void OpenAll(EditorWindow window, string workspace, IEnumerable<string> paths, Action<string> open)
    {
        Tab(window, workspace);
        foreach (var path in paths.ToList())
        {
            open(path);
        }
    }

    static void RunGame(EditorWindow window, FakeScene scene)
    {
        Tab(window, "Game");
        Click(window.Game.RunButton);
        scene.Channel.Next = FakeDebugChannel.Running() with
        {
            Monitors = new DebugMonitors(Fps: 60, Process: 0.004, Physics: 0.001, DrawCalls: 12, Objects: 340, VideoMemory: 50 * 1024 * 1024),
            Scene = [new("Level", "Entity3D", 0), new("Props", "Entity3D", 1), new("Crate", "MeshInstance3D", 2), new("Sun", "DirectionalLight3D", 1)],
        };
        window.Poll();
    }

    // The view with both sides as wide as they go.
    static Action<EditorWindow, FakeScene> Narrow(Action<EditorWindow, FakeScene> show) => (window, scene) =>
    {
        show(window, scene);
        Sides(window, wide: true);
    };

    // Both sides at the least width a splitter allows, or both as wide as they go with the middle at its least.
    static void Sides(EditorWindow window, bool wide)
    {
        if (window.Docks.PanelsHidden)
        {
            Click(window.SceneTabs.PanelsButton);
        }

        window.UpdateLayout();
        var body = (Grid)window.LeftSide.Parent!;
        var (left, middle, right) = (body.ColumnDefinitions[0], body.ColumnDefinitions[2], body.ColumnDefinitions[4]);
        var spare = body.Bounds.Width - body.ColumnDefinitions[1].ActualWidth - body.ColumnDefinitions[3].ActualWidth - middle.MinWidth;
        left.Width = new GridLength(wide ? Math.Min(left.MaxWidth, spare / 2) : left.MinWidth);
        right.Width = new GridLength(wide ? Math.Min(right.MaxWidth, spare / 2) : right.MinWidth);
    }

    static Button ConnectButton(EditorWindow window) =>
        window.Signals.List.GetLogicalDescendants().OfType<Button>().First(button => button.Content is "Connect…");

    // The Export window with macOS and Web set up and a row picked, which shows that row's pane.
    static void ExportOn(EditorWindow window, FakeScene scene, string row)
    {
        scene.ExportList.AddRange([new ExportPreset("macOS", "macOS", "build/Game.app"), new ExportPreset("Web", "Web", "build/web/index.html")]);
        Menu(window, "Export game…");
        window.Export.Rows.Pick(row);
    }

    // The Export window on a platform with two setups, with the name box open and a name typed for a third.
    static void NewSetupOn(EditorWindow window, FakeScene scene)
    {
        scene.ExportList.AddRange([new ExportPreset("macOS", "macOS", "build/Game.app"), new ExportPreset("macOS test", "macOS", "build/macOS test/Game.app")]);
        Menu(window, "Export game…");
        window.Export.Rows.Pick("macOS");
        window.Export.Platform.NewButton.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
        window.Export.Platform.NameBox.Text = "macOS test";
    }

    // The Export window on an iOS setup with an app id and one scene of three left out.
    static void ScenesOn(EditorWindow window, FakeScene scene)
    {
        scene.ScenePaths.Add("res://levels/third.oscn");
        scene.ExportList.Add(new ExportPreset("iOS", "iOS", "build/Game.ipa") { AppId = "com.studio.game", Scenes = ["res://field.oscn", "res://levels/third.oscn"] });
        Menu(window, "Export game…");
        window.Export.Rows.Pick("iOS");
    }

    static void ProjectAi(EditorWindow window)
    {
        AiViews.Attach(window);
        Menu(window, "Project settings…");
        var sections = window.ProjectSettingsDialog.Sections;
        sections.SelectedIndex = sections.Items.Count - 1;
    }

    static void Menu(EditorWindow window, string header)
    {
        var item = Items(NativeMenu.GetMenu(window)!).Single(item => item.Header == header);
        item.Command!.Execute(item.CommandParameter);
    }

    static IEnumerable<NativeMenuItem> Items(NativeMenu menu) =>
        menu.Items.OfType<NativeMenuItem>().SelectMany(item => item.Menu is { } inner ? Items(inner).Prepend(item) : [item]);

    // Closes what a view opened. A window with edits asks first, so the view's edits are dropped.
    static void Shut(EditorWindow window)
    {
        foreach (var dialog in ((Panel)window.Content!).Children.OfType<Dialog>())
        {
            dialog.Close();
        }

        window.Close();
        if (window.SaveChanges.IsVisible)
        {
            Click(window.SaveChanges.LeadButton!);
        }
    }
}
