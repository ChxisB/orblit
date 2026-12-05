using System.Diagnostics;
using System.Globalization;
using System.Numerics;
using System.Security.Cryptography;
using System.Text.RegularExpressions;
using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Input.Raw;
using Avalonia.VisualTree;
using Orblit.Editor.App;
using Orblit.Editor.App.Shell;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.Live;

/// <summary>
/// Drives the editor window with injected pointer and key events and reads every result back from the engine.
/// A step passes when the engine holds the value the gesture should have made. Each step saves what the window drew.
/// </summary>
internal sealed partial class EditorRun(EditorWindow window, EditorEngine engine, string project, string output)
{
    const int PollMilliseconds = 50;
    const int TimeoutMilliseconds = 15000;
    const int SettleMilliseconds = 400;
    const double ArrowShare = 0.5;
    const double MovePixels = 70;
    const double SnappedMovePixels = 150;
    const double TurnPixels = 50;
    const float Close = 1e-3f;

    readonly InjectedInput _input = new();
    int _number;
    bool _failed;
    nint _box;

    ViewportControl Viewport => (ViewportControl)window.Viewport.Content!;

    /// <summary>Runs every step and answers whether all passed.</summary>
    public async Task<bool> Run()
    {
        await Step("the window shows the engine's first frame", ShowsTheFrame);
        await Step("a click on an outline row selects the entity", SelectsOnAClick);
        await Step("the inspector shows the sections and properties of the entity's engine classes", ShowsTheClassProperties);
        await Step("View, then Focus Selection, puts the pivot in the middle of the frame", FocusesFromTheMenu);
        await Step("a drag along the Move arrow moves the entity along that axis only", MovesAlongAnArrow);
        await Step("a drag on the Scale center handle scales all three axes together", ScalesFromTheCentre);
        await Step("the E key lights Rotate, and a drag on a ring turns the entity about that axis only", TurnsOnARing);
        await Step("Local and Snap by click, then a drag moves the entity by whole steps", SnapsInLocalSpace);
        await Step("Command Z and Command Shift Z undo and redo a move, and History steps back and forward", UndoesAndRedoes);
        await Step("the Signals tab lists the engine's signals, Connect links one and Command Z takes the link out", ConnectsASignal);
        await Step("Command and S write the live transform to the scene file", SaveWritesTheTransform);
        await Step("Add a custom value makes a value on the entity and Command and S writes it to the scene file", KeepsMetadata);
        await Step("the plus opens Add an entity on the engine's classes, and a search lights Timer", ListsTheEngineClasses);
        await Step("the Output button opens the panel with the engine's log lines", OpensTheEngineLog);
        await Step("Clear empties the Output panel and a second click on its button shuts it", ClearsAndShutsTheLog);
        await Step("Play starts the game, opens the Output panel and shows the game's own log line", PlayShowsTheGameLog);
        await Step("the Game tab runs and stops the game, and shows a game the user closed as stopped", RunsFromTheGameTab);
        await Step("a run setting switched on reaches the game as its engine flag", RunsWithAFlag);
        await Step("the Script tab lists the project's C# files, and Save and Command S write an edit to the file", EditsAScript);
        await Step("the Graph tab makes a graph script with File and New, lists it, opens it and closes it again", MakesAGraphScript);
        await Step("the Import tab shows an image's options, and Reimport makes the engine import it again", SetsImportOptions);
        await Step("the 2D tab draws a 2D scene flat, and a click, a drag on the mark, a pan and the wheel work", WorksIn2D);
        await Step("the Both tab draws the 2D view and the 3D view side by side, and the line between them moves and is kept", ShowsBoth);
        await Step("the operating system shows the editor's windows", ShowsInTheDesktop);
        return !_failed;
    }

    async Task ShowsTheFrame()
    {
        await Wait(() => Viewport.Frame is { PixelSize.Width: > 0 }, "a frame in the viewport");
        Expect(Viewport.Frame!.PixelSize.Height > 0, "the frame has no height");
    }

    async Task SelectsOnAClick()
    {
        await Wait(() => RowNamed("Box") is not null, "the Box row in the outline");
        await _input.Click(RowNamed("Box")!);
        var selected = window.Outline.SelectedItem as OutlineNode;
        Expect(selected?.Name == "Box", $"the selection is {selected?.Name ?? "nothing"}");
        _box = selected!.Handle;
    }

    async Task FocusesFromTheMenu()
    {
        await _input.Click(window.Center.Overlay.ProjectionButton);
        await Wait(() => window.Center.Overlay.ProjectionButton.Flyout?.IsOpen == true && window.Center.Overlay.FocusItem.IsAttachedToVisualTree(), "the projection menu to open");
        await _input.Click(window.Center.Overlay.FocusItem);
        await Settle();
        var middle = new Vector2(Viewport.Frame!.PixelSize.Width, Viewport.Frame.PixelSize.Height) / 2;
        var origin = Handles().Origin;
        Expect(Vector2.Distance(origin, middle) < 4, $"the pivot is at {origin} and the middle is {middle}");
    }

    async Task MovesAlongAnArrow()
    {
        await ChooseMode(window.Toolbar.MoveButton, GizmoMode.Move);
        var before = engine.PositionOf(_box);
        await DragAlongAnArrow(GizmoAxis.X, GizmoPart.Move, MovePixels);
        var moved = engine.PositionOf(_box) - before;
        Expect(moved.X > 0.01f && MathF.Abs(moved.Y) < Close && MathF.Abs(moved.Z) < Close, $"the entity moved by {moved}");
    }

    async Task ScalesFromTheCentre()
    {
        await ChooseMode(window.Toolbar.ScaleButton, GizmoMode.Scale);
        var before = engine.ScaleOf(_box);
        var center = Local(Handles().Origin);
        Expect(HitAt(center)?.Part == GizmoPart.StretchAll, $"a press on the pivot takes {HitAt(center)}");
        await DragFrom(center, new Vector2(60, 0));
        var factor = engine.ScaleOf(_box) / before;
        Expect(MathF.Abs(factor.X - 1) > 0.05f, $"the scale did not change, factor {factor}");
        Expect(MathF.Abs(factor.X - factor.Y) < Close && MathF.Abs(factor.X - factor.Z) < Close, $"the axes scaled apart, factor {factor}");
    }

    async Task TurnsOnARing()
    {
        await _input.Tap(window, Key.E);
        Expect(window.Toolbar.Mode == GizmoMode.Rotate, $"the mode is {window.Toolbar.Mode}");
        await Settle();
        var ring = Viewport.RingsSource!()!.Value.Of(GizmoAxis.Y);
        var onRing = Enumerable.Range(0, ring.Length).First(i => HitAt(Local(ring[i])) == new GizmoHit(GizmoPart.Turn, GizmoAxis.Y));
        var from = Local(ring[onRing]);
        var along = Vector2.Normalize(Local(ring[(onRing + 1) % ring.Length]) - from);
        var before = engine.RotationOf(_box);
        await DragFrom(from, along * (float)TurnPixels);
        var turned = engine.RotationOf(_box) - before;
        Expect(MathF.Abs(turned.Y) > 2 && MathF.Abs(turned.X) < 0.5f && MathF.Abs(turned.Z) < 0.5f, $"the entity turned by {turned} degrees");
    }

    async Task SnapsInLocalSpace()
    {
        await _input.Tap(window, Key.W);
        await _input.Click(window.Toolbar.LocalButton);
        await _input.Click(window.Toolbar.SnapButton);
        Expect(window.Toolbar.Space == GizmoSpace.Local && window.Toolbar.Snaps, $"the space is {window.Toolbar.Space}, snap is {window.Toolbar.Snaps}");
        // The step box takes text, which this run does not type. Setting it is the only part that is not injected.
        window.Toolbar.SnapMoveBox.Text = "0.25";
        await Settle();
        var before = engine.PositionOf(_box);
        await DragAlongAnArrow(GizmoAxis.Y, GizmoPart.Move, SnappedMovePixels);
        var moved = engine.PositionOf(_box) - before;
        var steps = moved.Y / window.Toolbar.Steps.Move;
        Expect(MathF.Abs(steps) >= 1 && MathF.Abs(steps - MathF.Round(steps)) < Close, $"the move was {moved.Y}, which is {steps} steps");
        Expect(MathF.Abs(moved.X) < Close && MathF.Abs(moved.Z) < Close, $"the entity left its axis, moved by {moved}");
    }

    async Task SaveWritesTheTransform()
    {
        var file = Path.Combine(project, "main.oscn");
        var before = OriginIn(File.ReadAllText(file));
        Expect(Edited, $"the title shows no unsaved edits: {window.Title}");
        // The Save button is a command with no place in the window, so the shortcut is the way a person reaches it.
        await _input.Tap(window, Key.S, RawInputModifiers.Meta);
        await Settle();
        var saved = OriginIn(File.ReadAllText(file));
        var live = engine.PositionOf(_box);
        Expect(saved != before, $"the file kept the origin {before}");
        Expect(Vector3.Distance(saved, live) < 1e-2f, $"the file holds {saved} and the engine holds {live}");
        Expect(!Edited, $"the title still shows unsaved edits: {window.Title}");
    }

    async Task KeepsMetadata()
    {
        var tool = window.Inspector.MetadataTool;
        await _input.Click(window.Inspector.MetadataButton);
        await Wait(() => window.Inspector.MetadataFlyout.IsOpen && tool.AddButton.IsAttachedToVisualTree(), "the Add a custom value flyout to open");
        // The name box takes text, which this run does not type. Setting it is the only part that is not injected.
        tool.NameBox.Text = "tag";
        await _input.Click(tool.AddButton);
        await Settle();
        Expect(engine.MetadataOf(_box).Any(entry => entry.Name == "tag"), "the engine holds no metadata named tag");
        Expect(window.Inspector.MetadataRows.Rows.Any(row => row.Key == "tag"), "the inspector shows no row for tag");
        Expect(Edited, $"the title shows no unsaved edits: {window.Title}");
        await _input.Tap(window, Key.S, RawInputModifiers.Meta);
        await Settle();
        var block = File.ReadAllText(Path.Combine(project, "main.oscn")).Split("\n\n").Single(part => part.Contains("name=\"Box\""));
        Expect(block.Contains("metadata/tag = \"\""), "the file holds no metadata/tag line for Box");
        Expect(!Edited, $"the title still shows unsaved edits: {window.Title}");
    }

    // The dialog closes without adding, because the later steps save and play this scene.
    async Task ListsTheEngineClasses()
    {
        var tools = window.Tools;
        var opening = Stopwatch.StartNew();
        await _input.Click(tools.AddButton);
        await Wait(() => tools.AddDialog.IsVisible && tools.ClassList.Shown.Count > 0, "the Add a thing dialog to open");
        await Settle();
        Console.WriteLine($"  the Add dialog listed {tools.ClassList.Shown.Count} classes in {opening.ElapsedMilliseconds} ms");
        Expect(tools.ClassList.Shown.Count > 200, $"the dialog lists only {tools.ClassList.Shown.Count} classes");
        var bare = tools.ClassList.Shown.Select(choice => choice.Engine ?? choice.Name).Where(name => KindPreview.Told(name) is null).ToList();
        Expect(bare.Count == 0, $"the side panel has nothing to say of {string.Join(", ", bare)}");
        Shots.Save(window, Path.Combine(output, "add-dialog.png"));
        // The search box takes text, which this run does not type. Setting it is the only part that is not injected.
        tools.ClassList.SearchBox.Text = "timer";
        await Settle();
        Shots.Save(window, Path.Combine(output, "add-dialog-search.png"));
        Expect(tools.ClassList.Picked?.Name == "Timer", $"the search lights {tools.ClassList.Picked?.Name ?? "nothing"}");
        tools.ClassList.SearchBox.Text = "BoxContainer";
        await Settle();
        Shots.Save(window, Path.Combine(output, "add-dialog-note.png"));
        Expect(tools.Preview.About.Text != KindPreview.NoRow && tools.Preview.GoodFor.IsVisible, $"the side panel says {tools.Preview.About.Text} of BoxContainer");
        tools.AddDialog.Close();
        await Settle();
    }

    async Task ShowsInTheDesktop()
    {
        var shots = await Shots.OfProcess(output, "desktop");
        if (shots.Count == 0)
        {
            throw new SkipException("no window picture: the window id tool is not set, or Screen Recording is not granted");
        }
    }

    async Task DragAlongAnArrow(GizmoAxis axis, GizmoPart part, double pixels)
    {
        await Settle();
        var handles = Handles();
        var origin = Local(handles.Origin);
        var tip = Local(handles.Tip(axis));
        var press = origin + (tip - origin) * (float)ArrowShare;
        Expect(HitAt(press) == new GizmoHit(part, axis), $"a press on the {axis} arrow takes {HitAt(press)}");
        var direction = Vector2.Normalize(tip - origin);
        await DragFrom(press, direction * (float)pixels);
    }

    async Task DragFrom(Vector2 local, Vector2 by)
    {
        await _input.Drag(window, InWindow(local), InWindow(local + by));
        await Settle();
    }

    async Task ChooseMode(Control button, GizmoMode mode)
    {
        await _input.Click(button);
        Expect(window.Toolbar.Mode == mode, $"the mode is {window.Toolbar.Mode}");
        await Settle();
    }

    GizmoHit? HitAt(Vector2 local) => Viewport.HitAt(new Point(local.X, local.Y));

    bool Edited => window.Title?.StartsWith("(*)") == true;

    GizmoHandles Handles() => Viewport.HandlesSource!()!.Value;

    Vector2 Local(Vector2 framePoint) => Local(Viewport, framePoint);

    static Vector2 Local(ViewportControl view, Vector2 framePoint) => ViewportControl.ControlAt(framePoint, view.Frame!.Size, view.Bounds.Size);

    Point InWindow(Vector2 local) => InWindow(Viewport, local);

    Point InWindow(ViewportControl view, Vector2 local) => view.TranslatePoint(new Point(local.X, local.Y), window)!.Value;

    OutlineRow? RowNamed(string name) => window.Outline.GetVisualDescendants().OfType<OutlineRow>()
        .FirstOrDefault(row => row.GetVisualDescendants().OfType<TextBlock>().Any(text => text.Text == name));

    // The origin is the last three numbers of the node's transform line. A node at the identity has no line.
    static Vector3 OriginIn(string scene)
    {
        var block = scene.Split("\n\n").Single(part => part.Contains("name=\"Box\""));
        var line = TransformOf().Match(block);
        if (!line.Success)
        {
            return Vector3.Zero;
        }
        var numbers = line.Groups[1].Value.Split(',').Select(n => float.Parse(n, CultureInfo.InvariantCulture)).ToArray();
        return new Vector3(numbers[9], numbers[10], numbers[11]);
    }

    [GeneratedRegex(@"Transform3D\(([^)]*)\)")]
    private static partial Regex TransformOf();

    static async Task Wait(Func<bool> condition, string what, int timeout = TimeoutMilliseconds)
    {
        for (var waited = 0; waited < timeout; waited += PollMilliseconds)
        {
            if (condition())
            {
                return;
            }
            await Task.Delay(PollMilliseconds);
        }
        throw new TimeoutException($"timed out waiting for {what}");
    }

    static Task Settle() => Task.Delay(SettleMilliseconds);

    static void Expect(bool ok, string failure)
    {
        if (!ok)
        {
            throw new InvalidOperationException(failure);
        }
    }

    BottomBar Bar => window.Center.Bar;

    // The engine writes its start up lines and the save errors of the earlier steps to the log file the editor reads.
    async Task OpensTheEngineLog()
    {
        await _input.Click(Bar.OutputTab);
        Expect(window.Center.Output.IsVisible, "the Output button did not open the panel");
        await Wait(() => window.Center.Output.List.ItemCount > 0, "a line of the engine's log in the panel");
        await Settle();
    }

    async Task ClearsAndShutsTheLog()
    {
        var output = window.Center.Output;
        var before = output.List.ItemCount;

        await _input.Click(output.ClearButton);
        Expect(output.List.ItemCount < before, $"{output.List.ItemCount} lines after Clear, {before} before");

        await _input.Click(Bar.OutputTab);
        Expect(!output.IsVisible, "a second click did not shut the panel");
    }

    // The game prints its graphics line at start. The editor's own copy of it was cleared by the step before.
    async Task PlayShowsTheGameLog()
    {
        try
        {
            await _input.Click(window.PlayButton);
            Expect(window.Status.StartsWith("Playing in", StringComparison.Ordinal), $"the status is \"{window.Status}\"");
            Expect(window.Center.Output.IsVisible, "Play did not open the Output panel");
            await Wait(() => window.Center.Output.List.Items.OfType<LogEntry>().Any(entry => entry.Text.Contains("Metal")), "the game's graphics line in the panel");
            await _input.Click(window.StopButton);
            Expect(!engine.IsPlaying, "the Stop button did not end the game");
        }
        finally
        {
            engine.Stop();
        }
    }

    async Task RunsFromTheGameTab()
    {
        try
        {
            await Go("Game");
            Expect(window.Game.IsVisible && !window.Viewport.IsEffectivelyVisible, "the game view did not replace the viewport");
            Expect(window.Game.RunButton.IsEnabled && !window.Game.StopButton.IsEnabled, "the game view offered the wrong buttons");

            await _input.Click(window.Game.RunButton);
            await Wait(() => engine.IsPlaying && window.Game.Status.Text == "Playing", "the game to start");
            // The game sends its monitors once a second and its tree after each, so both come within a few seconds. The four of the scene come with the one an autoload adds.
            await Wait(() => window.Game.MonitorValues.First() != "—" && window.Game.LiveRows.Count() >= 4, "the game's monitors and its entities in the live scene");
            await Settle();
            Shots.Save(window, Path.Combine(output, "game-running.png"));
            // The game's picture is a layer the system draws over the window, so only the desktop's own shot shows it.
            await Wait(() => engine.Embedded.ContextId != 0 && window.Game.PopOutButton.IsVisible, "the game to make its layer and the view to offer Pop out");
            await Settle();
            await Shots.OfProcess(output, "game-in-view");
            await _input.Click(window.Game.PopOutButton);
            await Wait(() => engine.IsPlaying && window.Game.ShowWindowButton.IsVisible && !window.Game.PopOutButton.IsVisible, "the game to start again in a window of its own");
            await _input.Click(window.Game.StopButton);
            Expect(!engine.IsPlaying && window.Game.Status.Text == "Stopped", "Stop did not end the game");

            // The user closes the game's own window, which the editor learns only at its next poll.
            await _input.Click(window.PlayButton);
            await Wait(() => engine.IsPlaying, "a second game to start");
            CloseTheGame();
            await Wait(() => !window.StopButton.IsEnabled && window.Game.Status.Text == "Stopped", "the view to show the closed game as stopped");

            // Play after a game that ended on its own runs Stop on a process that has exited.
            await _input.Click(window.PlayButton);
            await Wait(() => engine.IsPlaying && window.StopButton.IsEnabled, "a third game to start");
            await _input.Click(window.StopButton);
            Expect(!engine.IsPlaying, "the title bar Stop did not end the third game");

            await Go("3D");
            await Wait(() => window.Viewport.IsEffectivelyVisible && Viewport.Bounds.Width > 0, "the viewport to show again");
            Expect(!window.Game.IsVisible, "the game view stayed over the viewport");
        }
        finally
        {
            engine.Stop();
        }
    }

    // A user closes the game by its window. Ending the process from outside is the closest this run can do.
    static void CloseTheGame()
    {
        using var kill = Process.Start("pkill", ["-f", "orblit.macos.editor.dev.arm64 --path"]);
        kill?.WaitForExit();
    }

    async Task EditsAScript()
    {
        const string Resource = "res://spin.cs";
        var file = Path.Combine(project, "spin.cs");
        File.WriteAllText(file, "class Spin\n{\n}\n");
        await Go("Script");
        await Wait(() => window.Script.IsVisible && window.Script.List.ContainerFromItem(Resource) is not null, "the script list to show spin.cs");
        Expect(!window.Viewport.IsEffectivelyVisible, "the script view did not replace the viewport");
        await _input.Click(window.Script.List.ContainerFromItem(Resource)!);
        await Wait(() => window.Script.Editor.Text == "class Spin\n{\n}\n", "the text of spin.cs in the box");

        // The box takes text, which this run does not type. Setting it is the only part that is not injected.
        const string Typed = "class Spin\n{\n    int turns;\n}\n";
        window.Script.Editor.Text = Typed;
        Expect(window.Script.IsDirty && window.Script.SaveButton.IsEnabled, "the edit did not turn the Save button on");
        await _input.Click(window.Script.SaveButton);
        await Wait(() => !window.Script.IsDirty, "the Save button to write the script");
        Expect(File.ReadAllText(file) == Typed, $"the file holds {File.ReadAllText(file)}");
        await Settle();
        Shots.Save(window, Path.Combine(output, "script-saved.png"));

        window.Script.Editor.Text += "// by key\n";
        await _input.Tap(window, Key.S, RawInputModifiers.Meta);
        await Wait(() => !window.Script.IsDirty, "Command and S to write the script");
        Expect(File.ReadAllText(file) == Typed + "// by key\n", $"the file holds {File.ReadAllText(file)}");

        await Go("3D");
        await Wait(() => window.Viewport.IsEffectivelyVisible && Viewport.Bounds.Width > 0, "the viewport to show again");
        Expect(!window.Script.IsVisible, "the script view stayed over the viewport");
    }

    async Task MakesAGraphScript()
    {
        const string Resource = "res://live.ograph";
        var graph = window.Graph;
        await Go("Graph");
        await Wait(() => graph.IsVisible && graph.FileButton.IsAttachedToVisualTree(), "the Graph view to show");
        Expect(!window.Viewport.IsEffectivelyVisible, "the graph view did not replace the viewport");
        Expect(graph.Hint.IsVisible, "the hint did not show with no graph open");

        await _input.Click(graph.FileButton);
        await Wait(() => graph.FileMenu.IsOpen && NewItem(graph).IsAttachedToVisualTree(), "the File menu to open");
        await _input.Click(NewItem(graph));
        // The dialog sits hidden in the window from the start, so its button has a place only after a layout.
        await Wait(() => graph.Form.CreateButton.IsEffectivelyVisible && graph.Form.CreateButton.Bounds.Width > 0, "the New graph dialog to open");
        // The boxes take text, which this run does not type. Setting it is the only part that is not injected.
        graph.Form.NameBox.Text = "live";
        await _input.Click(graph.Form.CreateButton);
        await Wait(() => graph.Current == Resource, $"the new graph to open, the dialog said {graph.Form.Fault}");
        Expect(File.Exists(Path.Combine(project, "live.ograph")), "the engine wrote no live.ograph");
        Expect(graph.List.Items.Cast<string>().Contains(Resource), "the list does not show the new graph");
        Expect(graph.Tabs.Select(tab => tab.Label.Text).SequenceEqual(["live.ograph"]), "the tab row does not show live.ograph");
        await Settle();
        Shots.Save(window, Path.Combine(output, "graph-created.png"));

        // The palette's preview draws the step from the ports the engine lists, so this shows those ports arrive.
        var canvas = graph.Canvas!;
        canvas.OpenPalette(new Point(60, 60), null);
        canvas.Palette.SearchBox.Text = "branch";
        await Wait(() => canvas.Palette.PreviewStep is { Kind: "branch", Outputs.Count: 2 }, "the palette to preview Branch with its two outputs");
        await Settle();
        Shots.Save(window, Path.Combine(output, "graph-palette.png"));
        canvas.Palette.Close();

        await _input.Click(graph.FileButton);
        await Wait(() => graph.FileMenu.IsOpen && CloseItem(graph).IsAttachedToVisualTree(), "the File menu to open again");
        await _input.Click(CloseItem(graph));
        await Wait(() => graph.Current is null, "File, Close to close the graph");
        Expect(graph.Hint.IsVisible, "the hint did not come back");

        await Go("3D");
        await Wait(() => window.Viewport.IsEffectivelyVisible && Viewport.Bounds.Width > 0, "the viewport to show again");
    }

    static MenuItem NewItem(GraphView graph) => graph.FileMenu.Items.OfType<MenuItem>().Single(item => AutomationProperties.GetName(item) == "New graph…");

    static MenuItem CloseItem(GraphView graph) => graph.FileMenu.Items.OfType<MenuItem>().Single(item => AutomationProperties.GetName(item) == "Close");

    // The places and their modes sit in the list of the header switcher, so the click opens the list first. The list
    // is out of the window until it shows, so the wait is for the target to be in it.
    async Task Go(string label)
    {
        await _input.Click(window.Bar.Switcher);
        Control target = TitleBar.GroupOf(label) == WorkspaceGroup.Game ? window.Bar.Groups[(int)WorkspaceGroup.Game] : window.Bar.Tabs.Single(tab => tab.Label == label);
        await Wait(() => TopLevel.GetTopLevel(target) is not null && target.Bounds.Width > 0, $"the {label} row to show");
        await _input.Click(target);
    }

    string FrameHash() => Convert.ToHexString(SHA256.HashData(FrameBytes(out _)));

    // ORBLIT_LIVE_ONLY lists name fragments split by a bar, so a change to one view runs its steps without the rest.
    static readonly string[]? Only = Environment.GetEnvironmentVariable("ORBLIT_LIVE_ONLY")?.Split('|');

    async Task Step(string name, Func<Task> body)
    {
        if (Only is not null && !Only.Any(name.Contains))
        {
            return;
        }

        string? failure = null;
        var skipped = false;
        try
        {
            await body();
        }
        catch (SkipException skip)
        {
            failure = skip.Message;
            skipped = true;
        }
        // A failed step is reported and the run goes on, so one report shows every step that broke.
        catch (Exception error)
        {
            failure = error.Message;
            _failed = true;
        }
        var shot = Path.Combine(output, $"{++_number:00}-{Slug(name)}.png");
        Shots.Save(window, shot);
        Console.WriteLine(failure is null ? $"PASS {name}" : skipped ? $"SKIP {name}: {failure}" : $"FAIL {name}: {failure} (shot {shot})");
    }

    sealed class SkipException(string reason) : Exception(reason);

    static string Slug(string name) => string.Concat(name.Take(40).Select(c => char.IsLetterOrDigit(c) ? char.ToLowerInvariant(c) : '-')).Trim('-');
}
