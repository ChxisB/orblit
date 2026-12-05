using System.Collections.ObjectModel;
using System.Numerics;
using Orblit.Editor.App.Graph;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Tests.Graph;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Tests;

/// <summary>A scene held in memory, so the window runs with no engine.</summary>
internal sealed class FakeScene : IEditorScene
{
    public static readonly OutlineNode Lamp = new(1, "Lamp", "Entity3D", []);
    public static readonly OutlineNode Sound = new(2, "Sound", "Audio", []);
    public static readonly OutlineNode Field = new(3, "Field", "Entity3D", [Lamp, Sound]);

    readonly Dictionary<nint, Vector3> _positions = new() { [1] = new Vector3(1, 2, 3), [3] = Vector3.Zero };
    readonly Dictionary<nint, Vector3> _rotations = new() { [1] = new Vector3(10, 20, 30) };
    readonly Dictionary<nint, Vector3> _scales = new() { [1] = new Vector3(4, 5, 6) };

    readonly ObservableCollection<string> _output = [];
    OutlineNode _root = Field;
    nint _nextHandle = 10;
    bool _isOpen = true;

    public FakeScene()
    {
        Output = new ReadOnlyObservableCollection<string>(_output);
    }

    public int Saves { get; private set; }

    public bool SaveFails { get; set; }

    public bool OpenFails { get; init; }

    public bool StartsEmpty
    {
        init => _isOpen = !value;
    }

    public List<string> Opened { get; } = [];

    public string SceneFile { get; set; } = "";

    public string ProjectName { get; set; } = "";

    public string ProjectFolder { get; set; } = Path.Combine(Path.GetTempPath(), "fake_project");

    public OutlineNode? Outline() => _isOpen ? _root : null;

    /// <summary>The project's scene files and folders. A created scene joins them.</summary>
    public List<string> ScenePaths { get; } = ["res://field.oscn", "res://levels/second.oscn"];

    /// <summary>How many times the window read the project's scene list.</summary>
    public int ScenesAsked { get; private set; }

    /// <summary>When each scene file was last written. A file with no entry has the default time.</summary>
    public Dictionary<string, DateTime> Times { get; } = [];

    public IReadOnlyList<string> Scenes()
    {
        ScenesAsked++;
        return [.. ScenePaths];
    }

    public DateTime ModifiedOf(string resourcePath) => Times.GetValueOrDefault(resourcePath);

    /// <summary>"2D" or "3D" for each scene file that has one.</summary>
    public Dictionary<string, string> Kinds { get; } = [];

    public string SceneKindOf(string resourcePath) => Kinds.GetValueOrDefault(resourcePath, "");

    public bool CreateFails { get; init; }

    /// <summary>Every scene the window made, in order, with its root class.</summary>
    public List<(string Path, string ClassName)> Created { get; } = [];

    public void Create(string resourcePath, string className)
    {
        if (ScenePaths.Contains(resourcePath))
        {
            throw new InvalidOperationException($"{resourcePath} already exists.");
        }
        if (CreateFails)
        {
            throw new IOException($"The engine could not save {resourcePath}. Error code 7.");
        }
        Created.Add((resourcePath, className));
        ScenePaths.Add(resourcePath);
        Open(resourcePath);
    }

    public int Closed { get; private set; }

    public void Close()
    {
        Closed++;
        _isOpen = false;
        SceneFile = "";
    }

    public bool InstanceFails { get; init; }

    /// <summary>Every scene the window instanced, in order, with the entity it went under.</summary>
    public List<(nint Parent, string Path)> Instanced { get; } = [];

    public nint Instance(nint parent, string resourcePath)
    {
        if (InstanceFails)
        {
            throw new IOException($"{resourcePath} is not a scene.");
        }
        Instanced.Add((parent, resourcePath));
        return AddChild(parent, "Entity3D", Path.GetFileNameWithoutExtension(resourcePath));
    }

    /// <summary>The metadata of each entity, in the order it was set.</summary>
    public Dictionary<nint, List<MetaEntry>> Metadata { get; } = [];

    // The engine's class tree for the classes the tests add. Any other class comes straight from Entity.
    static readonly Dictionary<string, string> s_parents = new()
    {
        ["Camera3D"] = "Entity3D",
        ["MeshInstance3D"] = "GeometryInstance3D",
        ["River3D"] = "MeshInstance3D",
        ["GeometryInstance3D"] = "VisualInstance3D",
        ["DirectionalLight3D"] = "Light3D",
        ["Light3D"] = "VisualInstance3D",
        ["VisualInstance3D"] = "Entity3D",
        ["Marker3D"] = "Entity3D",
        ["Entity3D"] = "Entity",
        ["Entity2D"] = "CanvasItem",
        ["ColorRect"] = "Control",
        ["Control"] = "CanvasItem",
        ["CanvasItem"] = "Entity",
    };

    // A few of the engine's properties for each class, with its groups, hints and first values.
    static readonly Dictionary<string, EntityProperty[]> s_properties = new()
    {
        ["Entity"] =
        [
            new("Entity", "Run", "run_mode", 2, 0L) { Hint = 2, HintString = "Inherit,Pausable,When Paused,Always,Disabled" },
            new("Entity", "Run", "run_priority", 2, 0L),
            new("Entity", "Physics Interpolation", "physics_interpolation_mode", 2, 0L) { Hint = 2, HintString = "Inherit,On,Off" },
            new("Entity", "Auto Translate", "auto_translate_mode", 2, 0L) { Hint = 2, HintString = "Inherit,Always,Disabled" },
            new("Entity", "Editor Description", "editor_description", 4, "") { Hint = 18 },
        ],
        ["Entity3D"] =
        [
            new("Entity3D", "Transform", "position", 9, Vector3.Zero) { HintString = "suffix:m" },
            new("Entity3D", "Transform", "top_level", 1, false),
            new("Entity3D", "Visibility", "visible", 1, true),
        ],
        ["Light3D"] = [new("Light3D", "Light", "light_color", 20, Vector4.One) { Hint = 21 }],
        ["River3D"] =
        [
            new("River3D", "", "curve", 24, RiverCurve) { Hint = 17, HintString = "Curve3D" },
            new("River3D", "", "width", 3, 4.0) { Hint = 1, HintString = "0.1,100,0.1,or_greater,suffix:m" },
        ],
        ["Camera3D"] =
        [
            new("Camera3D", "", "cull_mask", 2, 1048575L) { Hint = 10 },
            new("Camera3D", "", "environment", 24, null) { Hint = 17, HintString = "Environment" },
            new("Camera3D", "", "projection", 2, 0L) { Hint = 2, HintString = "Perspective,Orthogonal,Frustum" },
            new("Camera3D", "", "current", 1, false),
            new("Camera3D", "", "fov", 3, 75.0) { Hint = 1, HintString = "1,179,0.1,degrees" },
            new("Camera3D", "", "frustum_offset", 5, Vector2.Zero) { HintString = "suffix:m" },
            new("Camera3D", "", "near", 3, 0.05) { Hint = 1, HintString = "0.001,10,0.001,or_greater,exp,suffix:m" },
            new("Camera3D", "", "far", 3, 4000.0) { Hint = 1, HintString = "0.01,4000,0.01,or_greater,exp,suffix:m" },
        ],
    };

    /// <summary>The handle of the curve a River3D holds until a test gives it another.</summary>
    public const nint RiverCurve = 9000;

    /// <summary>The points of each curve resource. A River3D's curve starts as a straight run of three points.</summary>
    public Dictionary<nint, IReadOnlyList<CurvePoint>> Curves { get; } = new()
    {
        [RiverCurve] = [.. Enumerable.Range(0, 3).Select(at => new CurvePoint(new Vector3(0, 0, -4 * at), Vector3.Zero, Vector3.Zero, 0))],
    };

    public IReadOnlyList<CurvePoint> CurvePointsOf(nint curve) => Curves.GetValueOrDefault(curve, []);

    public void SetCurvePoints(nint curve, IReadOnlyList<CurvePoint> points) => Curves[curve] = points;

    /// <summary>Every property value the window set, by entity and name.</summary>
    public Dictionary<(nint Entity, string Name), object> PropertyValues { get; } = [];

    public IReadOnlyList<string> ClassChainOf(nint entity)
    {
        List<string> chain = [_root.Find(entity)!.ClassName];
        while (chain[^1] != "Entity")
        {
            chain.Add(s_parents.GetValueOrDefault(chain[^1], "Entity"));
        }
        return chain;
    }

    public IReadOnlyList<EntityProperty> PropertiesOf(nint entity) =>
    [
        .. ClassChainOf(entity).Reverse()
            .SelectMany(className => s_properties.GetValueOrDefault(className, []))
            .Select(property => PropertyValues.TryGetValue((entity, property.Name), out var value) ? property with { Value = value } : property),
    ];

    public void SetProperty(nint entity, string name, object value) => PropertyValues[(entity, name)] = value;

    /// <summary>Each entity whose resources were made unique, in order.</summary>
    public List<nint> MadeUnique { get; } = [];

    public void MakeResourcesUnique(nint entity) => MadeUnique.Add(entity);

    // A few signals of each class, as the engine lists them. A script adds one of its own.
    static readonly Dictionary<string, (string Name, string[] Arguments)[]> s_signals = new()
    {
        ["Entity3D"] = [("visibility_changed", [])],
        ["Entity"] = [("child_entered_stage", ["entity"]), ("renamed", [])],
    };

    /// <summary>The saved connections, in the order they were made.</summary>
    public List<(nint Entity, string Signal, nint Target, string Method)> Links { get; } = [];

    public IReadOnlyList<EntitySignal> SignalsOf(nint entity) =>
    [
        .. ClassChainOf(entity)
            .SelectMany(className => s_signals.GetValueOrDefault(className, []).Select(signal => (Class: className, signal.Name, signal.Arguments)))
            .Concat(Scripted.ContainsKey(entity) ? [("", "hit", ["damage"])] : [])
            .OrderBy(signal => signal.Name, StringComparer.Ordinal)
            .Select(signal => new EntitySignal(signal.Class, signal.Name, signal.Arguments, [.. Links.Where(link => link.Entity == entity && link.Signal == signal.Name).Select(link => new SignalConnection(link.Target, link.Method))])),
    ];

    public void Connect(nint entity, string signal, nint target, string method)
    {
        if (Links.Contains((entity, signal, target, method)))
        {
            throw new InvalidOperationException($"The engine could not connect {signal} to {method}, error 22.");
        }
        Links.Add((entity, signal, target, method));
    }

    public void Disconnect(nint entity, string signal, nint target, string method) => Links.Remove((entity, signal, target, method));

    public bool MetadataFails { get; init; }

    public IReadOnlyList<MetaEntry> MetadataOf(nint entity) => Metadata.TryGetValue(entity, out var list) ? [.. list] : [];

    public void SetMetadata(nint entity, string name, object value)
    {
        if (MetadataFails)
        {
            throw new ArgumentException($"{name} is not a metadata name.");
        }
        var list = Metadata.TryGetValue(entity, out var found) ? found : Metadata[entity] = [];
        var at = list.FindIndex(entry => entry.Name == name);
        if (at >= 0)
        {
            list[at] = new MetaEntry(name, value);
        }
        else
        {
            list.Add(new MetaEntry(name, value));
        }
    }

    public void RemoveMetadata(nint entity, string name) => Metadata.GetValueOrDefault(entity)?.RemoveAll(entry => entry.Name == name);

    /// <summary>The project's C# files.</summary>
    public List<string> ScriptPaths { get; } = ["res://spin.cs", "res://enemies/slime.cs"];

    /// <summary>The script each entity holds.</summary>
    public Dictionary<nint, string> Scripted { get; } = [];

    public bool AttachFails { get; init; }

    public string? ScriptOf(nint entity) => Scripted.GetValueOrDefault(entity);

    public IReadOnlyList<string> Scripts() => [.. ScriptPaths];

    /// <summary>The graph script each path opens.</summary>
    public Dictionary<string, FakeGraphSource> Graphs { get; } = [];

    public IReadOnlyList<string> GraphScripts() => [.. Graphs.Keys];

    /// <summary>The common classes of the Add dialog and one more, by name, as the engine gives them.</summary>
    public IReadOnlyList<string> AddableClasses() => ["Camera3D", "ColorRect", "DirectionalLight3D", "Entity", "Entity2D", "Entity3D", "Marker3D", "MeshInstance3D", "OmniLight3D", "Skeleton3D", "SpotLight3D", "Timer"];

    /// <summary>What is built on each root the Add dialog groups by, among the classes above.</summary>
    public IReadOnlyList<string> ClassesFrom(string baseClass) => baseClass switch
    {
        "Entity3D" => ["Camera3D", "DirectionalLight3D", "Marker3D", "MeshInstance3D", "OmniLight3D", "Skeleton3D", "SpotLight3D"],
        "Control" => ["ColorRect"],
        _ => [],
    };

    public IGraphFile OpenGraph(string resourcePath) =>
        Graphs.TryGetValue(resourcePath, out var graph) ? graph : throw new IOException($"No {resourcePath}.");

    public void CreateGraph(string resourcePath, string baseType) => Graphs[resourcePath] = FakeGraphSource.Sample();

    /// <summary>The text of each script file.</summary>
    public Dictionary<string, string> ScriptText { get; } = [];

    public List<(string Path, string Text)> ScriptsWritten { get; } = [];

    public bool ScriptWriteFails { get; set; }

    /// <summary>The text of the breakpoint file, or null when the project has none.</summary>
    public string? BreakpointText { get; set; }

    public string? ReadBreakpoints() => BreakpointText;

    public void WriteBreakpoints(string text) => BreakpointText = text;

    /// <summary>The text of each imported file's .import file, by the imported file's path.</summary>
    public Dictionary<string, string> ImportText { get; } = [];

    public int Reimports { get; private set; }

    public IReadOnlyList<string> ImportedFiles() => [.. ImportText.Keys];

    public string ReadImport(string resourcePath) =>
        ImportText.TryGetValue(resourcePath, out var text) ? text : throw new IOException($"No {resourcePath}.import.");

    public void WriteImport(string resourcePath, string text) => ImportText[resourcePath] = text;

    public void Reimport() => Reimports++;

    /// <summary>The startup screens the project's settings list.</summary>
    public List<string> Screens { get; } = [];

    /// <summary>When set, saving the startup screens throws this.</summary>
    public Exception? ScreensFault { get; set; }

    public IReadOnlyList<string> StartupScreens() => [.. Screens];

    public void SetStartupScreens(IReadOnlyList<string> screens)
    {
        if (ScreensFault is not null)
        {
            throw ScreensFault;
        }

        Screens.Clear();
        Screens.AddRange(screens);
    }

    /// <summary>The presets the project's export_presets.cfg holds.</summary>
    public List<ExportPreset> ExportList { get; } = [];

    public int PresetsAdded { get; private set; }

    /// <summary>The exports run, as preset and path.</summary>
    public List<(string Preset, string Path)> Exports { get; } = [];

    /// <summary>The presets that were exported as debug builds, in order.</summary>
    public List<string> DebugExports { get; } = [];

    /// <summary>When set, an export fails with this.</summary>
    public Exception? ExportFault { get; set; }

    /// <summary>When set, an export waits for this before it ends, as a slow engine does.</summary>
    public Task? ExportGate { get; set; }

    /// <summary>When set, an export writes a file at its path, as the engine does.</summary>
    public bool WritesBuilds { get; set; }

    /// <summary>The presets whose export fails, with why. The others work.</summary>
    public Dictionary<string, Exception> PresetFaults { get; } = [];

    /// <summary>The .tpz files installed, in order.</summary>
    public List<string> Templates { get; } = [];

    /// <summary>When set, a template install throws this.</summary>
    public Exception? TemplateFault { get; set; }

    /// <summary>The settings project.orblit holds.</summary>
    public List<ProjectSetting> SettingList { get; } = [];

    /// <summary>The settings written and reset, in order. A reset has no value.</summary>
    public List<(string Name, object? Value)> SettingChanges { get; } = [];

    /// <summary>When set, reading and writing settings throw this.</summary>
    public Exception? SettingFault { get; set; }

    public IReadOnlyList<ProjectSetting> Settings() => SettingFault is null ? [.. SettingList] : throw SettingFault;

    public void SetSetting(string name, object value) => ChangeSetting(name, value);

    public void ResetSetting(string name) => ChangeSetting(name, null);

    void ChangeSetting(string name, object? value)
    {
        if (SettingFault is not null)
        {
            throw SettingFault;
        }

        SettingChanges.Add((name, value));
        if (name == "application/config/name")
        {
            ProjectName = value as string ?? "";
        }
    }

    /// <summary>What project.orblit loads with every game, in order.</summary>
    public List<Autoload> AutoloadList { get; } = [];

    /// <summary>The scripts and scenes that can be added to it.</summary>
    public List<string> AutoloadFileList { get; } = [];

    /// <summary>When set, writing that list throws this.</summary>
    public Exception? AutoloadFault { get; set; }

    public IReadOnlyList<Autoload> Autoloads() => [.. AutoloadList];

    public void SetAutoloads(IReadOnlyList<Autoload> autoloads)
    {
        if (AutoloadFault is not null)
        {
            throw AutoloadFault;
        }

        AutoloadList.Clear();
        AutoloadList.AddRange(autoloads);
    }

    public IReadOnlyList<string> AutoloadFiles() => [.. AutoloadFileList];

    public bool IsEngineClass(string name) => name == "Camera3D";

    /// <summary>What project.orblit holds under [input], in order.</summary>
    public List<InputAction> InputList { get; } = [];

    /// <summary>When set, writing that list throws this.</summary>
    public Exception? InputFault { get; set; }

    /// <summary>What the engine holds before the project adds its own, such as ui_accept.</summary>
    public List<InputAction> BuiltInList { get; } = [];

    public IReadOnlyList<InputAction> BuiltInActions() => [.. BuiltInList];

    public IReadOnlyList<InputAction> InputActions() => [.. InputList];

    public void SetInputActions(IReadOnlyList<InputAction> actions)
    {
        if (InputFault is not null)
        {
            throw InputFault;
        }

        InputList.Clear();
        InputList.AddRange(actions);
    }

    public IReadOnlyList<ExportPreset> Presets() => [.. ExportList];

    public void AddPreset(string platform)
    {
        PresetsAdded++;
        ExportList.Add(new ExportPreset(platform, platform, "/games/a/build/Game"));
    }

    /// <summary>The copies made, as the preset copied and the new name.</summary>
    public List<(string Source, string Name)> Copies { get; } = [];

    public void CopyPreset(string source, string name)
    {
        var original = ExportList.Single(preset => preset.Name == source);
        var problem = ExportPresets.Problem(ExportList.Select(preset => preset.Name), name);
        if (problem is not null)
        {
            throw new InvalidOperationException(problem);
        }

        Copies.Add((source, name));
        ExportList.Add(original with { Name = name, Path = $"/games/a/build/{name}/Game" });
    }

    /// <summary>The scene picks written, as the preset and the scenes, or null for every scene.</summary>
    public List<(string Preset, IReadOnlyList<string>? Scenes)> SceneEdits { get; } = [];

    /// <summary>The app ids written, as the preset and the id.</summary>
    public List<(string Preset, string Id)> IdEdits { get; } = [];

    /// <summary>When set, writing a scene pick or an app id fails with this.</summary>
    public Exception? EditFault { get; set; }

    public void SetScenes(string preset, IReadOnlyList<string>? scenes)
    {
        Edit(preset, found => found with { Scenes = scenes, CustomFilter = false });
        SceneEdits.Add((preset, scenes));
    }

    public void SetAppId(string preset, string id)
    {
        Edit(preset, found => found with { AppId = id });
        IdEdits.Add((preset, id));
    }

    void Edit(string preset, Func<ExportPreset, ExportPreset> change)
    {
        if (EditFault is not null)
        {
            throw EditFault;
        }

        var at = ExportList.FindIndex(found => found.Name == preset);
        ExportList[at] = change(ExportList[at]);
    }

    public SteamSetup SteamIds { get; set; } = new("", "", new Dictionary<string, string>());

    /// <summary>When set, writing the Steam ids fails with this.</summary>
    public Exception? SteamFault { get; set; }

    public SteamSetup Steam() => SteamIds;

    public void SetSteam(SteamSetup setup)
    {
        if (SteamFault is not null)
        {
            throw SteamFault;
        }

        SteamIds = setup;
    }

    public void InstallTemplates(string tpz)
    {
        if (TemplateFault is not null)
        {
            throw TemplateFault;
        }
        Templates.Add(tpz);
    }

    public int Downloads { get; private set; }

    /// <summary>When set, a template download fails with this.</summary>
    public Exception? DownloadFault { get; set; }

    public Task DownloadTemplates()
    {
        Downloads++;
        return DownloadFault is null ? Task.CompletedTask : Task.FromException(DownloadFault);
    }

    public async Task Export(ExportJob job)
    {
        var (preset, path) = (job.Preset, job.Path);
        Exports.Add((preset, path));
        if (job.Development)
        {
            DebugExports.Add(preset);
        }

        if (ExportGate is not null)
        {
            await ExportGate;
        }

        var fault = ExportFault ?? PresetFaults.GetValueOrDefault(preset);
        if (WritesBuilds && fault is null)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            File.WriteAllText(path, "build");
        }

        if (fault is not null)
        {
            throw fault;
        }
    }

    /// <summary>What a check of the scripts finds.</summary>
    public List<ScriptProblem> Problems { get; } = [];

    /// <summary>When set, a check of the scripts throws this.</summary>
    public Exception? CheckFault { get; set; }

    public Task<IReadOnlyList<ScriptProblem>> CheckScripts() =>
        CheckFault is null ? Task.FromResult<IReadOnlyList<ScriptProblem>>([.. Problems]) : throw CheckFault;

    public IReadOnlyList<string> ScriptReferences() => [];

    public string ReadScript(string resourcePath) =>
        ScriptText.TryGetValue(resourcePath, out var text) ? text : throw new IOException($"No {resourcePath}.");

    public void WriteScript(string resourcePath, string text)
    {
        if (ScriptWriteFails)
        {
            throw new IOException("The disk is full.");
        }

        ScriptsWritten.Add((resourcePath, text));
        ScriptText[resourcePath] = text;
    }

    public void CreateScript(string resourcePath, string baseType) => WriteScript(resourcePath, $"class {baseType}Script : {baseType} {{ }}");

    public void AttachScript(nint entity, string resourcePath)
    {
        if (AttachFails)
        {
            throw new IOException($"The engine could not load {resourcePath}.");
        }
        Scripted[entity] = resourcePath;
    }

    public void ClearScript(nint entity) => Scripted.Remove(entity);

    public ReadOnlyObservableCollection<string> Output { get; }

    /// <summary>Lines the engine wrote that a poll has not read yet.</summary>
    public Queue<string> Unread { get; } = new();

    public int Polls { get; private set; }

    public int OutputClears { get; private set; }

    public int Plays { get; private set; }

    public int Stops { get; private set; }

    /// <summary>True from a Play until a Stop. A test sets it false for a game that ended on its own.</summary>
    public bool IsPlaying { get; set; }

    public bool EndedWithError { get; set; }

    public int? GameId => IsPlaying ? 4242 : null;

    /// <summary>The running game as the view draws it. A test gives it a layer id when the game has made one.</summary>
    public FakeEmbeddedGame Game { get; } = new();

    public IEmbeddedGame Embedded => Game;

    /// <summary>The breakpoints the last Play was given.</summary>
    public List<(string Source, int Step)> PlayedWith { get; } = [];

    /// <summary>A failure the next Play throws, such as a debug port the engine could not open.</summary>
    public IOException? PlayError { get; set; }

    /// <summary>What the running game said. A test sets <see cref="FakeDebugChannel.Next"/>.</summary>
    public FakeDebugChannel Channel { get; } = new();

    public IDebugChannel Debug => Channel;

    /// <summary>What the running game's C# said.</summary>
    public FakeDebugChannel CsharpChannel { get; } = new();

    public IDebugChannel Csharp => CsharpChannel;

    /// <summary>The code breakpoints the last Play was given.</summary>
    public List<(string Source, int Line)> PlayedWithCode { get; } = [];

    /// <summary>The engine flags of the last play.</summary>
    public List<string> PlayedFlags { get; } = [];

    /// <summary>How many copies of the game the last play opened.</summary>
    public int PlayedCopies { get; private set; }

    public void Play(IEnumerable<(string Source, int Step)> breakpoints, IEnumerable<(string Source, int Line)> codeBreakpoints, IEnumerable<string> flags, int copies)
    {
        if (PlayError is not null)
        {
            throw PlayError;
        }

        Plays++;
        PlayedWith.Clear();
        PlayedWith.AddRange(breakpoints);
        PlayedWithCode.Clear();
        PlayedWithCode.AddRange(codeBreakpoints);
        PlayedFlags.Clear();
        PlayedFlags.AddRange(flags);
        PlayedCopies = copies;
        IsPlaying = true;
        EndedWithError = false;
    }

    public void Stop()
    {
        Stops++;
        IsPlaying = false;
        EndedWithError = false;
    }

    /// <summary>Ends the game as a crash does, with nothing asked of the editor.</summary>
    public void Crash()
    {
        IsPlaying = false;
        EndedWithError = true;
    }

    /// <summary>How many times the game window was asked to come to the front.</summary>
    public int WindowRaises { get; private set; }

    public void ShowGameWindow() => WindowRaises++;

    public void PollOutput()
    {
        Polls++;
        while (Unread.TryDequeue(out var line))
        {
            _output.Add(line);
        }
    }

    public void ClearOutput()
    {
        OutputClears++;
        _output.Clear();
    }

    public void Open(string resourcePath)
    {
        if (OpenFails)
        {
            throw new IOException($"The engine could not open {resourcePath}. Error code 7.");
        }
        Opened.Add(resourcePath);
        SceneFile = resourcePath;
        _isOpen = true;
        _root = new OutlineNode(_nextHandle++, Path.GetFileNameWithoutExtension(resourcePath), "Entity3D", []);
    }

    public bool IsEntity3D(nint entity) => _positions.ContainsKey(entity);

    public Vector3 PositionOf(nint entity) => _positions[entity];

    public void MoveTo(nint entity, Vector3 position) => _positions[entity] = position;

    /// <summary>The entity a click picks. Zero is a miss.</summary>
    public nint PickResult { get; set; }

    /// <summary>The frame point of the last pick, or null before any.</summary>
    public Vector2? PickedAt { get; private set; }

    public nint PickAt(Vector2 framePoint)
    {
        PickedAt = framePoint;
        return PickResult;
    }

    /// <summary>What a click picks with Select from a list, nearest first.</summary>
    public List<nint> PickAllResult { get; } = [];

    public IReadOnlyList<nint> PickAllAt(Vector2 framePoint) => PickAllResult;

    /// <summary>A frame point (x, y) lands on the ground at (x, 0, y), so a ruler measures frame pixels.</summary>
    public Vector3? WorldPointAt(Vector2 framePoint) => new Vector3(framePoint.X, 0, framePoint.Y);

    public Vector2? FramePointOf(Vector3 world) => new Vector2(world.X, world.Z);

    /// <summary>Each time the window switched the preview lights, in order.</summary>
    public List<(bool Sun, bool Sky)> Previews { get; } = [];

    public void ShowPreviews(bool sun, bool sky) => Previews.Add((sun, sky));

    /// <summary>Each time the window turned the 2D view on (true) or off (false), in order.</summary>
    public List<bool> Planar { get; } = [];

    public void ShowPlanar(bool on) => Planar.Add(on);

    /// <summary>The entity a click in the 2D view picks. Zero is a miss.</summary>
    public nint PlanarPickResult { get; set; }

    /// <summary>The frame point of the last 2D pick, or null before any.</summary>
    public Vector2? PlanarPickedAt { get; private set; }

    public nint PickPlanarAt(Vector2 framePoint)
    {
        PlanarPickedAt = framePoint;
        return PlanarPickResult;
    }

    /// <summary>Where the pivot of each Entity2D lands in the frame. An entity with no entry is no Entity2D.</summary>
    public Dictionary<nint, Vector2> Pivots { get; } = [];

    /// <summary>The entities the 2D view asked a pivot for, in order.</summary>
    public List<nint> PivotsAsked { get; } = [];

    public Vector2? PlanarPivotOf(nint entity)
    {
        PivotsAsked.Add(entity);
        return Pivots.TryGetValue(entity, out var pivot) ? pivot : null;
    }

    public PlanarView PlanarView { get; set; } = PlanarView.Start;

    /// <summary>An entity with a pivot is an Entity2D, so the 2D view draws it.</summary>
    public bool IsCanvasItem(nint entity) => Pivots.ContainsKey(entity);

    /// <summary>Every 2D move the window made, in order.</summary>
    public List<(nint Entity, Vector2 Pixels)> PlanarMoved { get; } = [];

    public void MovePlanar(nint entity, FrameMove move)
    {
        PlanarMoved.Add((entity, move.Delta));
        SnapsSeen.Add(Snap);
        Pivots[entity] += move.Delta;
    }

    /// <summary>Every 2D rotate and scale drag the window made, in order, as the verb and the entity.</summary>
    public List<(string Verb, nint Entity)> PlanarDrags { get; } = [];

    public void RotatePlanar(nint entity, FrameMove move) => PlanarDrags.Add(("Rotate", entity));

    public void ScalePlanar(nint entity, FrameMove move) => PlanarDrags.Add(("Scale", entity));

    /// <summary>The pivot stands in for the place, so a 2D move and its undo show in <see cref="Pivots"/>.</summary>
    public PlanarPlace PlanarPlaceOf(nint entity) => new(Pivots[entity], 0, Vector2.One);

    public void PlacePlanar(nint entity, PlanarPlace place) => Pivots[entity] = place.Position;

    /// <summary>The handles the viewport asks for. Null is a pivot behind the camera.</summary>
    public GizmoHandles? Handles { get; set; }

    /// <summary>The entities the gizmo asked handles for, in order.</summary>
    public List<nint> HandlesAsked { get; } = [];

    /// <summary>The spaces the gizmo asked handles in, in order.</summary>
    public List<GizmoSpace> HandleSpaces { get; } = [];

    public GizmoHandles? HandlesOf(nint entity, GizmoSpace space)
    {
        HandlesAsked.Add(entity);
        HandleSpaces.Add(space);
        return Handles;
    }

    /// <summary>Every drag the gizmo made, in order.</summary>
    public List<(nint Entity, GizmoDirection Direction, Vector2 Pixels)> Dragged { get; } = [];

    // One pixel along the drag's x is one unit along the axis. The fake has no rotation, so a local axis is the global one.
    public void Drag(nint entity, GizmoDirection direction, FrameMove move)
    {
        Dragged.Add((entity, direction, move.Delta));
        SnapsSeen.Add(Snap);
        _positions[entity] += GizmoMath.Axis(direction.Axis) * move.Delta.X;
    }

    /// <summary>Every scale drag the gizmo made, in order.</summary>
    public List<(nint Entity, GizmoAxis Axis, Vector2 Pixels)> ScaleDragged { get; } = [];

    // One pixel along the drag's x is one hundredth more of the axis' scale. The fake has no camera to say which way a handle points.
    public void ScaleDrag(nint entity, GizmoAxis axis, FrameMove move)
    {
        ScaleDragged.Add((entity, axis, move.Delta));
        SnapsSeen.Add(Snap);
        _scales[entity] = ScaleOf(entity) * (Vector3.One + move.Delta.X * 0.01f * GizmoMath.Axis(axis));
    }

    /// <summary>Every uniform scale drag the gizmo made, in order.</summary>
    public List<(nint Entity, Vector2 Pixels)> ScaleAllDragged { get; } = [];

    // One pixel along the drag's x is one hundredth more of all three scale values.
    public void ScaleAllDrag(nint entity, FrameMove move)
    {
        ScaleAllDragged.Add((entity, move.Delta));
        SnapsSeen.Add(Snap);
        _scales[entity] = ScaleOf(entity) * (1f + move.Delta.X * 0.01f);
    }

    /// <summary>Every spin drag the gizmo made, in order.</summary>
    public List<(nint Entity, Vector2 Pixels)> SpinDragged { get; } = [];

    // One pixel along the drag's x is one degree about the y axis, so the inspector has a value to read.
    public void SpinDrag(nint entity, FrameMove move)
    {
        SpinDragged.Add((entity, move.Delta));
        SnapsSeen.Add(Snap);
        RotateTo(entity, RotationOf(entity) + Vector3.UnitY * move.Delta.X);
    }

    /// <summary>Every trackball drag the gizmo made, in order.</summary>
    public List<(nint Entity, Vector2 Pixels)> TrackballDragged { get; } = [];

    public void TrackballDrag(nint entity, FrameMove move)
    {
        TrackballDragged.Add((entity, move.Delta));
        SnapsSeen.Add(Snap);
        RotateTo(entity, RotationOf(entity) + Vector3.UnitX * move.Delta.Y);
    }

    public GizmoSnap? Snap { get; set; }

    /// <summary>The snap each drag saw when it ran, in order, whatever its kind.</summary>
    public List<GizmoSnap?> SnapsSeen { get; } = [];

    /// <summary>How many times a drag ended.</summary>
    public int DragsEnded { get; private set; }

    public void EndDrag() => DragsEnded++;

    public bool KeepChildren { get; set; }

    public void SetLocked(nint entity, bool locked) => SetFlag(entity, OutlineFlags.Locked, locked);

    public void SetGrouped(nint entity, bool grouped) => SetFlag(entity, OutlineFlags.Grouped, grouped);

    public void SetHidden(nint entity, bool hidden) => SetFlag(entity, OutlineFlags.Hidden, hidden);

    /// <summary>Marks an entity as one a placed scene brought.</summary>
    public void Bring(nint entity) => SetFlag(entity, OutlineFlags.PlacedPart, true);

    void SetFlag(nint entity, OutlineFlags flag, bool on) =>
        _root = Rebuild(_root, entity, node => node with { Flags = on ? node.Flags | flag : node.Flags & ~flag });

    /// <summary>The rings the viewport asks for. Null is a pivot behind the camera.</summary>
    public GizmoRings? Rings { get; set; }

    /// <summary>The entities the gizmo asked rings for, in order.</summary>
    public List<nint> RingsAsked { get; } = [];

    /// <summary>The spaces the gizmo asked rings in, in order.</summary>
    public List<GizmoSpace> RingSpaces { get; } = [];

    public GizmoRings? RingsOf(nint entity, GizmoSpace space)
    {
        RingsAsked.Add(entity);
        RingSpaces.Add(space);
        return Rings;
    }

    /// <summary>Every rotate drag the gizmo made, in order.</summary>
    public List<(nint Entity, GizmoDirection Direction, float Radians)> RotateDragged { get; } = [];

    // The turn follows the fake's rings like the flat ring drag did, and adds to the Euler angle of its axis.
    // The fake has no basis to turn, so only the global axes are exact.
    public void RotateDrag(nint entity, GizmoDirection direction, FrameMove move)
    {
        var radians = Rings is { } rings ? GizmoMath.RingAngle(rings.Of(direction.Axis), move.To, move.Delta) : 0f;
        RotateDragged.Add((entity, direction, radians));
        SnapsSeen.Add(Snap);
        RotateTo(entity, RotationOf(entity) + GizmoMath.Axis(direction.Axis) * radians * (180f / MathF.PI));
    }

    /// <summary>The entities the viewport was pointed at, in order.</summary>
    public List<nint> Framed { get; } = [];

    public void FrameOn(nint entity) => Framed.Add(entity);

    /// <summary>What the selection box was told to surround, in order. Zero is none.</summary>
    public List<nint> Highlighted { get; } = [];

    public void Highlight(nint entity) => Highlighted.Add(entity);

    public Vector3 RotationOf(nint entity) => _rotations.GetValueOrDefault(entity);

    // Like the engine, the scene answers with angles within a half turn.
    public void RotateTo(nint entity, Vector3 degrees) => _rotations[entity] = new Vector3(Wrap(degrees.X), Wrap(degrees.Y), Wrap(degrees.Z));

    public Vector3 ScaleOf(nint entity) => _scales.GetValueOrDefault(entity, Vector3.One);

    public void ScaleTo(nint entity, Vector3 scale) => _scales[entity] = scale;

    static float Wrap(float degrees) => degrees - 360 * MathF.Round(degrees / 360);

    public nint AddChild(nint parent, string className, string name)
    {
        RequireName(name);
        var added = new OutlineNode(_nextHandle++, name, className, []);
        _root = Rebuild(_root, parent, node => node with { Children = [.. node.Children, added] });
        return added.Handle;
    }

    /// <summary>The collision shapes the window asked for, in order, with whether each was convex.</summary>
    public List<(nint Entity, bool Convex)> Collisions { get; } = [];

    public void AddCollision(nint entity, bool convex)
    {
        if (_root.Find(entity)!.ClassName != "MeshInstance3D")
        {
            throw new InvalidOperationException("Not a mesh instance.");
        }
        Collisions.Add((entity, convex));
    }

    /// <summary>The projections the window asked for, in order. True is orthogonal.</summary>
    public List<bool> Projections { get; } = [];

    public void SetOrthogonal(bool orthogonal) => Projections.Add(orthogonal);

    public nint Duplicate(nint entity)
    {
        RequireNotRoot(entity, "duplicated");
        var original = _root.Find(entity)!;
        var copy = Clone(original, original.Name + "2");
        _root = Rebuild(_root, ParentOf(_root, entity)!.Handle, node => node with { Children = InsertAfter(node.Children, entity, copy) });
        return copy.Handle;
    }

    public void MoveWithinParent(nint entity, int places)
    {
        RequireNotRoot(entity, "moved");
        var parent = ParentOf(_root, entity)!;
        var own = parent.OwnChildren();
        var at = own.FindIndex(child => child.Handle == entity);
        var made = parent.Children.ToList();
        var to = made.IndexOf(own[Math.Clamp(at + places, 0, own.Count - 1)]);
        var moved = own[at];
        made.Remove(moved);
        made.Insert(to, moved);
        _root = Rebuild(_root, parent.Handle, node => node with { Children = made });
    }

    /// <summary>What the last move under another parent asked for its transform.</summary>
    public bool? KeptGlobal { get; private set; }

    public void Reparent(nint entity, nint newParent, bool keepGlobalTransform)
    {
        RequireNotRoot(entity, "moved");
        var moved = _root.Find(entity)!;
        if (moved.Find(newParent) is not null)
        {
            throw new InvalidOperationException("An entity cannot move under itself or its own children.");
        }
        var target = _root.Find(newParent)!;
        if (target.Children.Any(child => child.Name == moved.Name))
        {
            throw new InvalidOperationException($"{target.Name} already has a child named {moved.Name}.");
        }
        KeptGlobal = keepGlobalTransform;
        var without = Without(_root, entity);
        _root = Rebuild(without, newParent, node => node with { Children = [.. node.Children, moved] });
    }

    public void Rename(nint entity, string name)
    {
        RequireName(name);
        _root = Rebuild(_root, entity, node => node with { Name = name.Trim() });
    }

    readonly Dictionary<nint, OutlineNode> _detached = [];

    /// <summary>The detached entities the window freed, in order.</summary>
    public List<nint> Destroyed { get; } = [];

    public DetachedEntity Detach(nint entity)
    {
        RequireNotRoot(entity, "removed");
        var parent = ParentOf(_root, entity)!;
        _detached[entity] = _root.Find(entity)!;
        _root = Without(_root, entity);
        return new DetachedEntity(entity, parent.Handle, parent.Children.ToList().FindIndex(child => child.Handle == entity), []);
    }

    public void Restore(DetachedEntity detached)
    {
        var made = _root.Find(detached.Parent)!.Children.ToList();
        made.Insert(detached.Index, _detached[detached.Entity]);
        _root = Rebuild(_root, detached.Parent, node => node with { Children = made });
    }

    public void Destroy(nint entity) => Destroyed.Add(entity);

    public void Save()
    {
        if (SaveFails)
        {
            throw new IOException("The engine could not save the scene. Error code 7.");
        }
        Saves++;
    }

    // Like the engine, a copy keeps the transform of the original and every entity under it.
    OutlineNode Clone(OutlineNode node, string name)
    {
        var handle = _nextHandle++;
        CopyValue(_positions, node.Handle, handle);
        CopyValue(_rotations, node.Handle, handle);
        CopyValue(_scales, node.Handle, handle);
        return node with { Handle = handle, Name = name, Children = [.. node.Children.Select(child => Clone(child, child.Name))] };
    }

    static void CopyValue(Dictionary<nint, Vector3> values, nint from, nint to)
    {
        if (values.TryGetValue(from, out var value))
        {
            values[to] = value;
        }
    }

    static List<OutlineNode> InsertAfter(IReadOnlyList<OutlineNode> children, nint after, OutlineNode added)
    {
        var made = children.ToList();
        made.Insert(made.FindIndex(child => child.Handle == after) + 1, added);
        return made;
    }

    static OutlineNode? ParentOf(OutlineNode node, nint handle) =>
        node.Children.Any(child => child.Handle == handle)
            ? node
            : node.Children.Select(child => ParentOf(child, handle)).FirstOrDefault(found => found is not null);

    void RequireNotRoot(nint entity, string verb)
    {
        if (entity == _root.Handle)
        {
            throw new InvalidOperationException($"The scene root cannot be {verb}.");
        }
    }

    static void RequireName(string name)
    {
        if (string.IsNullOrWhiteSpace(name))
        {
            throw new ArgumentException("An entity needs a name.");
        }
    }

    static OutlineNode Rebuild(OutlineNode node, nint handle, Func<OutlineNode, OutlineNode> change) =>
        node.Handle == handle ? change(node) : node with { Children = [.. node.Children.Select(child => Rebuild(child, handle, change))] };

    static OutlineNode Without(OutlineNode node, nint handle) =>
        node with { Children = [.. node.Children.Where(child => child.Handle != handle).Select(child => Without(child, handle))] };
}
