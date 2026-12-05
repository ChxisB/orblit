using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Diagnostics;
using System.Numerics;
using Orblit.Editor.App.Graph;
using Orblit.Editor.App.Shell;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App;

/// <summary>
/// The engine for one project, and the game process that Play starts. <see cref="Start"/> runs a headless
/// editor engine, which draws nothing. <see cref="StartViewport"/> runs the project as a game with a
/// window, so there are frames to show, and edits the scene while it runs.
/// </summary>
internal sealed class EditorEngine : IEditorScene, IDisposable
{
    // The engine window's first size. The control then asks for its own.
    const string ViewportResolution = "960x540";

    // How long netcoredbg gets to end its game when told to go.
    const int EndTime = 3000;

    readonly EngineHost _host;
    readonly EditorSession _session;
    readonly ViewportParts? _viewport;
    readonly string _project;
    readonly DiskProject _disk;
    readonly EngineDebugChannel _debug;
    readonly CsharpDebugChannel _csharp;
    readonly EngineProjectSettings _settings;
    readonly EngineAutoloads _autoloads;
    readonly EngineInputMap _inputMap;
    Process? _game;
    PlanarSide? _side;
    readonly List<Process> _copies = [];
    bool _sunPreview = true;
    bool _skyPreview = true;

    EditorEngine(EngineHost host, EditorSession session, ViewportParts? viewport, EditorOptions options)
    {
        _host = host;
        _debug = new EngineDebugChannel(host);
        _session = session;
        _viewport = viewport;
        _project = options.Project;
        _disk = new DiskProject(options);
        _csharp = new CsharpDebugChannel(options.Project);
        _settings = new EngineProjectSettings(host, options.Project);
        _autoloads = new EngineAutoloads(host);
        _inputMap = new EngineInputMap(host);
        SceneFile = _disk.SceneFile;
    }

    /// <summary>Follows the log files of this engine and of every game Play starts.</summary>
    internal required OutputLog Log { get; init; }

    // What a windowed engine adds: the frame reader and the camera that moves the view.
    sealed record ViewportParts(ViewportReadback Readback, EditorCamera Camera, SelectionBox Box, PlanarCamera Planar, EditorPreviews Previews);

    public static EditorEngine Start(EditorOptions options)
    {
        var log = new OutputLog();
        EngineHost? host = null;
        try
        {
            host = EngineHost.Create(EngineLibrary.Find(), ["--headless", "--editor", "--path", options.Project, "--log-file", log.NewFile()]);
            host.Start();
            var scene = new EditorInterfaceScene(host);
            scene.PumpUntilScanned();
            var session = new EditorSession(host, scene);
            OpenFirstScene(session, options);
            return new EditorEngine(host, session, null, options) { Log = log };
        }
        catch
        {
            host?.Dispose();
            log.Dispose();
            throw;
        }
    }

    public static EditorEngine StartViewport(EditorOptions options)
    {
        var log = new OutputLog();
        EngineHost? host = null;
        ViewportReadback? readback = null;
        try
        {
            // The viewport is read from the rendering device, which only the render thread may do.
            host = EngineHost.Create(EngineLibrary.Find(), ["--path", options.Project, "--resolution", ViewportResolution, "--render-thread", "safe", "--log-file", log.NewFile()]);
            host.Start();
            var session = new EditorSession(host, new RunningScene(host));
            OpenFirstScene(session, options);
            readback = new ViewportReadback(host);
            var previews = EditorWorld.Build(host);
            var camera = new EditorCamera(host);
            var engine = new EditorEngine(host, session, new ViewportParts(readback, camera, new SelectionBox(host), new PlanarCamera(host), previews), options) { Log = log };
            engine.PutPreviews();
            return engine;
        }
        catch
        {
            readback?.Dispose();
            host?.Dispose();
            log.Dispose();
            throw;
        }
    }

    /// <summary>A control that shows this engine's frames and moves its camera, or null for a headless engine.</summary>
    public ViewportControl? CreateViewport()
    {
        if (_viewport is null)
        {
            return null;
        }

        var parts = _viewport;
        var control = new ViewportControl(_host.Iteration, parts.Readback.TryRead);
        control.Orbited += parts.Camera.Orbit;
        control.PlanarPanned += parts.Planar.Pan;
        control.Zoomed += steps =>
        {
            if (parts.Planar.IsOn)
            {
                parts.Planar.Zoom(steps);
            }
            else
            {
                parts.Camera.Zoom(steps);
            }
        };
        control.SizeWanted += _viewport.Readback.Resize;
        return control;
    }

    /// <summary>
    /// Opens a second, 2D view of the same scene and routes the 2D calls to it. Null for a headless engine. The control
    /// does not run the engine, so the control from <see cref="CreateViewport"/> must be shown too, and ticks first.
    /// </summary>
    public ViewportControl? OpenSide()
    {
        if (_viewport is null || _side is not null)
        {
            return null;
        }

        var side = _side = new PlanarSide(_host);
        var control = new ViewportControl(() => false, side.Readback.TryRead);
        control.PlanarPanned += side.Camera.Pan;
        control.Zoomed += side.Camera.Zoom;
        control.SizeWanted += side.Readback.Resize;
        return control;
    }

    /// <summary>Closes the view <see cref="OpenSide"/> opened. Its control must be out of the window first.</summary>
    public void CloseSide()
    {
        _side?.Dispose();
        _side = null;
    }

    // The camera the 2D calls use: the side view's while it is open, else the one on the stage root.
    PlanarCamera ActivePlanar => _side?.Camera ?? _viewport!.Planar;

    public OutlineNode? Outline() => _session.Outline();

    public bool IsEntity3D(nint entity) => _session.IsEntity3D(entity);

    public Vector3 PositionOf(nint entity) => _session.PositionOf(entity);

    public void MoveTo(nint entity, Vector3 position) => _session.MoveTo(entity, position);

    public nint PickAt(Vector2 framePoint) => _viewport is null ? 0 : _session.Pick(_viewport.Camera, framePoint);

    public IReadOnlyList<nint> PickAllAt(Vector2 framePoint) => _viewport is null ? [] : _session.PickAll(_viewport.Camera, framePoint);

    public Vector3? WorldPointAt(Vector2 framePoint) => _viewport is null ? null : _session.PointAt(_viewport.Camera, framePoint);

    public Vector2? FramePointOf(Vector3 world) =>
        _viewport is null || _viewport.Camera.IsBehind(world) ? null : _viewport.Camera.Project(world);

    public void ShowPreviews(bool sun, bool sky)
    {
        (_sunPreview, _skyPreview) = (sun, sky);
        PutPreviews();
    }

    // shortcut: the scene is asked for a sun when it opens or a switch flips, so a sun added later shines beside the preview one until then. Ask on each outline change if that shows.
    void PutPreviews()
    {
        if (_viewport is not null)
        {
            EditorWorld.Show(_host, _viewport.Previews, _sunPreview && !_session.Holds("DirectionalLight3D"), _skyPreview);
        }
    }

    public void ShowPlanar(bool on) => _viewport?.Planar.SetOn(on);

    public nint PickPlanarAt(Vector2 framePoint) => _viewport is null ? 0 : _session.PickPlanar(ActivePlanar, framePoint);

    public Vector2? PlanarPivotOf(nint entity) =>
        _viewport is null || !_session.IsEntity2D(entity) ? null : ActivePlanar.PivotOf(entity);

    public PlanarView PlanarView
    {
        get => _viewport is null ? PlanarView.Start : ActivePlanar.View;
        set
        {
            if (_viewport is not null)
            {
                ActivePlanar.View = value;
            }
        }
    }

    public bool IsCanvasItem(nint entity) => _session.IsCanvasItem(entity);

    public void MovePlanar(nint entity, FrameMove move)
    {
        if (_viewport is not null)
        {
            _session.MovePlanar(ActivePlanar, entity, move);
        }
    }

    public void RotatePlanar(nint entity, FrameMove move)
    {
        if (_viewport is not null)
        {
            _session.RotatePlanar(ActivePlanar, entity, move);
        }
    }

    public void ScalePlanar(nint entity, FrameMove move)
    {
        if (_viewport is not null)
        {
            _session.ScalePlanar(ActivePlanar, entity, move);
        }
    }

    public PlanarPlace PlanarPlaceOf(nint entity) => _session.PlanarPlaceOf(entity);

    public void PlacePlanar(nint entity, PlanarPlace place) => _session.PlacePlanar(entity, place);

    public GizmoHandles? HandlesOf(nint entity, GizmoSpace space) => _viewport is null ? null : _session.HandlesOf(_viewport.Camera, entity, space);

    public void Drag(nint entity, GizmoDirection direction, FrameMove move)
    {
        if (_viewport is not null)
        {
            _session.Drag(_viewport.Camera, entity, direction, move);
        }
    }

    public GizmoRings? RingsOf(nint entity, GizmoSpace space) => _viewport is null ? null : _session.RingsOf(_viewport.Camera, entity, space);

    public void RotateDrag(nint entity, GizmoDirection direction, FrameMove move)
    {
        if (_viewport is not null)
        {
            _session.RotateDrag(_viewport.Camera, entity, direction, move);
        }
    }

    public void ScaleDrag(nint entity, GizmoAxis axis, FrameMove move)
    {
        if (_viewport is not null)
        {
            _session.ScaleDrag(_viewport.Camera, entity, axis, move);
        }
    }

    public void ScaleAllDrag(nint entity, FrameMove move)
    {
        if (_viewport is not null)
        {
            _session.ScaleAllDrag(_viewport.Camera, entity, move);
        }
    }

    public void SpinDrag(nint entity, FrameMove move)
    {
        if (_viewport is not null)
        {
            _session.SpinDrag(_viewport.Camera, entity, move);
        }
    }

    public void TrackballDrag(nint entity, FrameMove move)
    {
        if (_viewport is not null)
        {
            _session.TrackballDrag(_viewport.Camera, entity, move);
        }
    }

    public GizmoSnap? Snap
    {
        get => _session.Snap;
        set => _session.Snap = value;
    }

    public bool KeepChildren
    {
        get => _session.KeepChildren;
        set => _session.KeepChildren = value;
    }

    public void SetLocked(nint entity, bool locked) => _session.SetLocked(entity, locked);

    public void SetGrouped(nint entity, bool grouped) => _session.SetGrouped(entity, grouped);

    public void SetHidden(nint entity, bool hidden) => _session.SetHidden(entity, hidden);

    public void EndDrag() => _session.EndDrag();

    public void FrameOn(nint entity) => _viewport?.Camera.Frame(entity);

    public void Highlight(nint entity) => _viewport?.Box.Show(entity);

    public Vector3 RotationOf(nint entity) => _session.RotationOf(entity);

    public void RotateTo(nint entity, Vector3 degrees) => _session.RotateTo(entity, degrees);

    public Vector3 ScaleOf(nint entity) => _session.ScaleOf(entity);

    public void ScaleTo(nint entity, Vector3 scale) => _session.ScaleTo(entity, scale);

    public nint AddChild(nint parent, string className, string name) => _session.AddChild(parent, className, name);

    public nint Duplicate(nint entity) => _session.Duplicate(entity);

    public void AddCollision(nint entity, bool convex) => _session.AddCollision(entity, convex);

    public void SetOrthogonal(bool orthogonal) => _viewport?.Camera.SetOrthogonal(orthogonal);

    public void Rename(nint entity, string name) => _session.Rename(entity, name);

    public void MoveWithinParent(nint entity, int places) => _session.MoveWithinParent(entity, places);

    public void Reparent(nint entity, nint newParent, bool keepGlobalTransform) => _session.Reparent(entity, newParent, keepGlobalTransform);

    public DetachedEntity Detach(nint entity) => _session.Detach(entity);

    public void Restore(DetachedEntity detached) => _session.Restore(detached);

    public void Destroy(nint entity) => _session.Destroy(entity);

    public void Save() => _session.Save();

    public IReadOnlyList<string> Scenes() => _disk.Scenes();

    public string SceneFile { get; private set; }

    public string ProjectName => _disk.ProjectName;

    public string ProjectFolder => _disk.ProjectFolder;

    public void Open(string resourcePath)
    {
        _session.OpenScene(resourcePath);
        PutPreviews();
        SceneFile = resourcePath;
    }

    public void Create(string resourcePath, string className)
    {
        _session.CreateScene(resourcePath, className, Path.GetFileNameWithoutExtension(resourcePath));
        Open(resourcePath);
    }

    public void Close()
    {
        _session.CloseScene();
        SceneFile = "";
    }

    public nint Instance(nint parent, string resourcePath) => _session.Instance(parent, resourcePath);

    public IReadOnlyList<string> ClassChainOf(nint entity) => _session.ClassChainOf(entity);

    public IReadOnlyList<string> AddableClasses() => _session.AddableClasses();

    public IReadOnlyList<string> ClassesFrom(string baseClass) => _session.ClassesFrom(baseClass);

    public IReadOnlyList<EntityProperty> PropertiesOf(nint entity) => _session.PropertiesOf(entity);

    public void SetProperty(nint entity, string name, object value) => _session.SetProperty(entity, name, value);

    public void MakeResourcesUnique(nint entity) => _session.MakeResourcesUnique(entity);

    public IReadOnlyList<EntitySignal> SignalsOf(nint entity) => _session.SignalsOf(entity);

    public void Connect(nint entity, string signal, nint target, string method) => _session.Connect(entity, signal, target, method);

    public void Disconnect(nint entity, string signal, nint target, string method) => _session.Disconnect(entity, signal, target, method);

    public IReadOnlyList<MetaEntry> MetadataOf(nint entity) => _session.MetadataOf(entity);

    public void SetMetadata(nint entity, string name, object value) => _session.SetMetadata(entity, name, value);

    public void RemoveMetadata(nint entity, string name) => _session.RemoveMetadata(entity, name);

    public string? ScriptOf(nint entity) => _session.ScriptOf(entity);

    public IReadOnlyList<string> Scripts() => _disk.Scripts();

    public IReadOnlyList<string> GraphScripts() => _disk.GraphScripts();

    public IGraphFile OpenGraph(string resourcePath) => new SessionGraphFile(GraphScriptSession.Open(_host, resourcePath));

    public void CreateGraph(string resourcePath, string baseType)
    {
        var file = ProjectScripts.FileOf(_project, resourcePath, ".ograph");
        if (File.Exists(file))
        {
            throw new IOException($"{resourcePath} exists already.");
        }

        Directory.CreateDirectory(Path.GetDirectoryName(file) ?? _project);
        GraphScriptSession.Create(_host, resourcePath, baseType);
    }

    public string ReadScript(string resourcePath) => File.ReadAllText(ProjectScripts.FileOf(_project, resourcePath));

    public void WriteScript(string resourcePath, string text) => File.WriteAllText(ProjectScripts.FileOf(_project, resourcePath), text);

    public void CreateScript(string resourcePath, string baseType) => ProjectScripts.Create(_project, resourcePath, baseType);

    public Task<IReadOnlyList<ScriptProblem>> CheckScripts() => ScriptChecker.Check(_project);

    // The engine build writes its C# API beside the library, once for each configuration. Any one has every member.
    public IReadOnlyList<string> ScriptReferences()
    {
        var api = Path.Combine(Path.GetDirectoryName(EngineLibrary.Find())!, "OrblitSharp", "Api");
        return Directory.Exists(api) ? [.. Directory.GetFiles(api, "OrblitSharp.dll", SearchOption.AllDirectories).Take(1)] : [];
    }

    public IReadOnlyList<string> ImportedFiles() => _disk.ImportedFiles();

    public string ReadImport(string resourcePath) => File.ReadAllText(ImportFileOf(resourcePath));

    public void WriteImport(string resourcePath, string text) => File.WriteAllText(ImportFileOf(resourcePath), text);

    // The editor's engine runs the game, which imports nothing, so an engine with --import does it in its own process and quits.
    public void Reimport()
    {
        var import = new ProcessStartInfo(PlayerPath(EngineLibrary.Find()));
        foreach (var argument in new[] { "--headless", "--path", _project, "--import", "--log-file", Log.NewFile() })
        {
            import.ArgumentList.Add(argument);
        }

        using var started = Process.Start(import);
    }

    public IReadOnlyList<ProjectSetting> Settings() => _settings.List();

    public void SetSetting(string name, object value)
    {
        _settings.Set(name, value);
        _disk.ReadName();
    }

    public void ResetSetting(string name)
    {
        _settings.Reset(name);
        _disk.ReadName();
    }

    public IReadOnlyList<Autoload> Autoloads() =>
        [.. AutoloadFile.Read(_project).Select(entry => new Autoload(entry.Name, _autoloads.PathOf(entry.Value.TrimStart('*'))) { Written = entry.Value })];

    // A new entry is a star, which makes its name a global one, and the path. Not the file's ID: a game finds a file
    // by its ID only through a cache that an import writes, so a new file would not load.
    public void SetAutoloads(IReadOnlyList<Autoload> autoloads) =>
        AutoloadFile.Write(_project, autoloads.Select(autoload => (autoload.Name, autoload.Written.Length > 0 ? autoload.Written : "*" + autoload.Path)));

    public IReadOnlyList<string> AutoloadFiles() => _disk.AutoloadFiles();

    public bool IsEngineClass(string name) => _autoloads.IsClass(name);

    public IReadOnlyList<InputAction> InputActions() => InputMapFile.Read(_project);

    public void SetInputActions(IReadOnlyList<InputAction> actions) => InputMapFile.Write(_project, actions);

    public IReadOnlyList<InputAction> BuiltInActions() => InputMapFile.Parse(_inputMap.BuiltInActionsText());

    public IReadOnlyList<string> StartupScreens() => StartupScreenList.Read(_project);

    public void SetStartupScreens(IReadOnlyList<string> screens) => StartupScreenList.Write(_project, screens);

    public IReadOnlyList<ExportPreset> Presets() => ExportPresets.Read(_project);

    public void AddPreset(string platform) => ExportPresets.Add(_project, platform);

    public void CopyPreset(string source, string name) => ExportPresets.Copy(_project, source, name);

    public void SetScenes(string preset, IReadOnlyList<string>? scenes) => ExportPresets.SetScenes(_project, preset, scenes);

    public void SetAppId(string preset, string id) => ExportPresets.SetAppId(_project, preset, id);

    public SteamSetup Steam() => SteamFile.Read(_project);

    public void SetSteam(SteamSetup setup) => SteamFile.Write(_project, setup);

    public void InstallTemplates(string tpz) => ExportTemplates.Install(tpz, ExportTemplates.DataFolder);

    // The engine that exports names the templates it needs, so its own version picks the mirror list.
    public async Task DownloadTemplates()
    {
        var start = new ProcessStartInfo(PlayerPath(EngineLibrary.Find()), "--version") { RedirectStandardOutput = true };
        string printed;
        using (var player = Process.Start(start)!)
        {
            printed = await player.StandardOutput.ReadToEndAsync();
            await player.WaitForExitAsync();
        }

        var tpz = await new TemplateMirror().DownloadAsync(TemplateMirror.FullVersion(printed), CancellationToken.None);
        try
        {
            InstallTemplates(tpz);
        }
        finally
        {
            File.Delete(tpz);
        }
    }

    /// <summary>
    /// Exports the game through an engine of its own, which imports and builds the project first. Throws
    /// <see cref="InvalidOperationException"/> with the engine's reason when the export fails.
    /// </summary>
    public async Task Export(ExportJob job)
    {
        var folder = Path.GetDirectoryName(Path.GetFullPath(job.Path))!;
        Directory.CreateDirectory(folder);
        // A build folder in the project would go into the next export, so it holds the file that makes the engine skip it.
        if (folder.StartsWith(Path.GetFullPath(_project) + Path.DirectorySeparatorChar, StringComparison.Ordinal))
        {
            File.AppendAllText(Path.Combine(folder, ".oignore"), "");
        }

        var log = Log.NewFile();
        var export = new ProcessStartInfo(PlayerPath(EngineLibrary.Find()));
        foreach (var argument in ExportArguments(_project, job, log))
        {
            export.ArgumentList.Add(argument);
        }

        using var process = Process.Start(export)!;
        await process.WaitForExitAsync();
        if (process.ExitCode != 0)
        {
            var reason = File.Exists(log) ? ExportReason(File.ReadLines(log)) : null;
            throw new InvalidOperationException(reason ?? $"The engine stopped with code {process.ExitCode}. The Output panel has its log.");
        }
    }

    internal static IReadOnlyList<string> ExportArguments(string project, ExportJob job, string logFile) =>
        ["--headless", "--path", project, job.Development ? "--export-debug" : "--export-release", job.Preset, job.Path, "--log-file", logFile];

    /// <summary>
    /// Why an export failed: the error the engine printed just before it said the export failed, or its first error
    /// when it never got that far, or null. An error runs on to the blank or "at:" line that ends it.
    /// </summary>
    internal static string? ExportReason(IEnumerable<string> log)
    {
        const string Error = "ERROR: ";
        List<string> errors = [];
        var open = false;
        foreach (var line in log)
        {
            if (line.StartsWith(Error, StringComparison.Ordinal))
            {
                errors.Add(line[Error.Length..]);
                open = true;
            }
            else if (open && line.Length > 0 && !line.TrimStart().StartsWith("at: ", StringComparison.Ordinal))
            {
                errors[^1] += " " + line;
            }
            else
            {
                open = false;
            }
        }

        // The engine can print errors of its own as it starts and stops, around the one that stopped the export.
        var failed = errors.FindIndex(error => error.StartsWith("Project export for preset", StringComparison.Ordinal));
        return failed > 0 ? errors[failed - 1] : errors.FirstOrDefault();
    }

    string ImportFileOf(string resourcePath) => ProjectScripts.FileOf(_project, resourcePath + ImportFile.Suffix, ImportFile.Suffix);

    public string? ReadBreakpoints() => BreakpointFile.Read(_project);

    public void WriteBreakpoints(string text) => BreakpointFile.Write(_project, text);

    public void AttachScript(nint entity, string resourcePath) => _session.AttachScript(entity, resourcePath);

    public void ClearScript(nint entity) => _session.ClearScript(entity);

    public ReadOnlyObservableCollection<string> Output => Log.Lines;

    public void PollOutput() => Log.Poll();

    public void ClearOutput() => Log.Clear();

    public DateTime ModifiedOf(string resourcePath) => _disk.ModifiedOf(resourcePath);

    public string SceneKindOf(string resourcePath) => _disk.SceneKindOf(resourcePath);

    // A copy keeps Stop on after the first game closes, so no copy runs on out of reach.
    public bool IsPlaying => _game is { HasExited: false } || _copies.Exists(copy => !copy.HasExited);

    // Stop drops the game, so a code read here is one the game chose or a crash gave it. Under netcoredbg the process
    // is the debugger, so the game's own code comes from the debug channel. A debugger that dies first gives its own.
    public bool EndedWithError => _game is { HasExited: true } game && (_csharp.ExitCode ?? game.ExitCode) != 0;

    // Under netcoredbg the process Play started is netcoredbg, and the game is its child.
    public int? GameId => _game is { HasExited: false } game ? _csharp.ProcessId ?? game.Id : null;

    public IDebugChannel Debug => _debug;

    public IEmbeddedGame Embedded => _debug;

    public IDebugChannel Csharp => _csharp;

    /// <summary>
    /// Runs the project in its own process, because one process holds one engine. A project with C# runs under the
    /// person's netcoredbg when there is one, so its breakpoints hold.
    /// </summary>
    public void Play(IEnumerable<(string Source, int Step)> breakpoints, IEnumerable<(string Source, int Line)> codeBreakpoints, IEnumerable<string> flags, int copies)
    {
        Stop();
        var port = _debug.Listen();
        var logFile = Log.NewFile();
        var player = new ProcessStartInfo(PlayerPath(EngineLibrary.Find()));
        foreach (var argument in GameArguments(_project, logFile, port, breakpoints).Concat(flags))
        {
            player.ArgumentList.Add(argument);
        }

        var debugger = Directory.EnumerateFiles(_project, "*.csproj").Any() ? Netcoredbg.Find() : null;
        _game = debugger is null ? Launch(player) : StartDebugged(debugger, player, logFile, codeBreakpoints);
        for (var copy = 1; copy < copies; copy++)
        {
            StartCopy(player.FileName, flags);
        }
    }

    // A copy has no link, so the debugger, the log and the live scene follow the first game only.
    void StartCopy(string playerPath, IEnumerable<string> flags)
    {
        var copy = new ProcessStartInfo(playerPath) { ArgumentList = { "--path", _project } };
        foreach (var flag in flags)
        {
            copy.ArgumentList.Add(flag);
        }

        if (Launch(copy) is { } started)
        {
            _copies.Add(started);
        }
    }

    // A game program that is missing or cannot run is a failed start the window reports, not a crash of the editor.
    internal static Process? Launch(ProcessStartInfo program)
    {
        try
        {
            return Process.Start(program);
        }
        catch (Win32Exception error)
        {
            throw new IOException($"The game program {program.FileName} did not start. {error.Message}", error);
        }
    }

    // netcoredbg starts the game itself once the breakpoints are set, so one in OnStart holds.
    Process StartDebugged(string debugger, ProcessStartInfo player, string logFile, IEnumerable<(string Source, int Line)> breakpoints)
    {
        var adapter = new ProcessStartInfo(debugger, "--interpreter=vscode") { RedirectStandardInput = true, RedirectStandardOutput = true };
        Process? process;
        try
        {
            process = Process.Start(adapter);
        }
        catch (Win32Exception error)
        {
            throw new IOException($"netcoredbg at {debugger} did not start. {error.Message}", error);
        }

        if (process is null)
        {
            throw new IOException($"netcoredbg at {debugger} did not start.");
        }

        _csharp.Start(new DapLink(process.StandardInput.BaseStream, process.StandardOutput.BaseStream), player, logFile, breakpoints);
        return process;
    }

    /// <summary>The arguments of a game that links to the editor on this port and stops on these steps, each a source and a step id.</summary>
    internal static IReadOnlyList<string> GameArguments(string project, string logFile, int port, IEnumerable<(string Source, int Step)> breakpoints)
    {
        List<string> arguments = ["--path", project, "--log-file", logFile, "--remote-debug", $"tcp://127.0.0.1:{port}"];
        var list = string.Join(',', breakpoints.Select(point => $"{point.Source}:{point.Step}"));
        if (list.Length > 0)
        {
            arguments.AddRange(["--breakpoints", list]);
        }

        return arguments;
    }

    public void Stop()
    {
        foreach (var copy in _copies)
        {
            Kill(copy);
            copy.Dispose();
        }

        _copies.Clear();
        if (_game is null)
        {
            return;
        }

        var child = _csharp.ProcessId;
        // netcoredbg ends its game when told to go. One that does not go in time is killed with its game.
        if (!_csharp.End() || !_game.WaitForExit(EndTime))
        {
            Kill(_game);
            if (child is { } id)
            {
                KillById(id);
            }
        }

        _game.Dispose();
        _game = null;
    }

    public void ShowGameWindow()
    {
        if (GameId is { } id)
        {
            GameWindow.Raise(id);
        }
    }

    static void Kill(Process process)
    {
        try
        {
            process.Kill();
            process.WaitForExit();
        }
        catch (InvalidOperationException)
        {
            // The game ended on its own, and a process that has ended cannot be killed.
        }
    }

    static void KillById(int id)
    {
        try
        {
            using var process = Process.GetProcessById(id);
            Kill(process);
        }
        catch (ArgumentException)
        {
            // No process has that id any more, so the game has ended.
        }
    }

    public event Action? Destroyed
    {
        add => _host.Destroyed += value;
        remove => _host.Destroyed -= value;
    }

    // Games end with the editor, since nothing would be left to stop them and a paused one would stay frozen. The
    // readbacks hold textures the engine owns, so they go before the host.
    public void Dispose()
    {
        Stop();
        _debug.Dispose();
        CloseSide();
        _viewport?.Readback.Dispose();
        _host.Dispose();
        Log.Dispose();
    }

    static void OpenFirstScene(EditorSession session, EditorOptions options)
    {
        if (options.HasScene)
        {
            session.OpenScene(options.Scene);
        }
    }

    // The library liborblit.<tags>.dylib or .so, or orblit.<tags>.dll on Windows, sits beside the program orblit.<tags>.
    // A build with the C# module tags the program .csharp and leaves the library's name as it is.
    internal static string PlayerPath(string library)
    {
        var name = Path.GetFileNameWithoutExtension(library);
        var program = Path.Combine(Path.GetDirectoryName(library)!, name.StartsWith("lib", StringComparison.Ordinal) ? name["lib".Length..] : name);
        var extension = Path.GetExtension(library) == ".dll" ? ".exe" : "";
        var plain = program + extension;
        var csharp = program + ".csharp" + extension;
        // A dev bin can hold both from earlier builds, so the one built last wins. A missing file reads as the year 1601.
        return File.Exists(csharp) && File.GetLastWriteTimeUtc(csharp) >= File.GetLastWriteTimeUtc(plain) ? csharp : plain;
    }
}
