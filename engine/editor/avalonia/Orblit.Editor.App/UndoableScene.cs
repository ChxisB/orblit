using System.Collections.ObjectModel;
using System.Numerics;
using Orblit.Editor.App.Graph;
using Orblit.Editor.App.Shell;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App;

/// <summary>
/// The open scene with each edit noted in a history, as how to take it back and make it again. Queries, the view and
/// the files pass straight through. A removed entity, and a new one that was undone, is kept out of the scene rather
/// than freed, so the handle later steps hold stays good. The history frees it when it drops the step.
/// </summary>
internal sealed class UndoableScene(IEditorScene scene, EditHistory history) : IEditorScene
{
    Place? _dragFrom;
    (nint Entity, PlanarPlace Place)? _planarFrom;

    public OutlineNode? Outline() => scene.Outline();

    public bool IsEntity3D(nint entity) => scene.IsEntity3D(entity);

    public Vector3 PositionOf(nint entity) => scene.PositionOf(entity);

    public Vector3 RotationOf(nint entity) => scene.RotationOf(entity);

    public Vector3 ScaleOf(nint entity) => scene.ScaleOf(entity);

    public nint PickAt(Vector2 framePoint) => scene.PickAt(framePoint);

    public IReadOnlyList<nint> PickAllAt(Vector2 framePoint) => scene.PickAllAt(framePoint);

    public Vector3? WorldPointAt(Vector2 framePoint) => scene.WorldPointAt(framePoint);

    public Vector2? FramePointOf(Vector3 world) => scene.FramePointOf(world);

    public void ShowPreviews(bool sun, bool sky) => scene.ShowPreviews(sun, sky);

    public void ShowPlanar(bool on) => scene.ShowPlanar(on);

    public nint PickPlanarAt(Vector2 framePoint) => scene.PickPlanarAt(framePoint);

    public Vector2? PlanarPivotOf(nint entity) => scene.PlanarPivotOf(entity);

    public void MovePlanar(nint entity, FrameMove move) => PlanarDragging(entity, () => scene.MovePlanar(entity, move));

    public void RotatePlanar(nint entity, FrameMove move) => PlanarDragging(entity, () => scene.RotatePlanar(entity, move));

    public void ScalePlanar(nint entity, FrameMove move) => PlanarDragging(entity, () => scene.ScalePlanar(entity, move));

    public PlanarPlace PlanarPlaceOf(nint entity) => scene.PlanarPlaceOf(entity);

    public void PlacePlanar(nint entity, PlanarPlace place) => scene.PlacePlanar(entity, place);

    public PlanarView PlanarView { get => scene.PlanarView; set => scene.PlanarView = value; }

    public bool IsCanvasItem(nint entity) => scene.IsCanvasItem(entity);

    public void FrameOn(nint entity) => scene.FrameOn(entity);

    public void Highlight(nint entity) => scene.Highlight(entity);

    public GizmoHandles? HandlesOf(nint entity, GizmoSpace space) => scene.HandlesOf(entity, space);

    public GizmoRings? RingsOf(nint entity, GizmoSpace space) => scene.RingsOf(entity, space);

    public GizmoSnap? Snap { get => scene.Snap; set => scene.Snap = value; }

    public bool KeepChildren { get => scene.KeepChildren; set => scene.KeepChildren = value; }

    public void SetOrthogonal(bool orthogonal) => scene.SetOrthogonal(orthogonal);

    public void Save() => scene.Save();

    public string SceneFile => scene.SceneFile;

    public string ProjectName => scene.ProjectName;

    public string ProjectFolder => scene.ProjectFolder;

    public IReadOnlyList<string> Scenes() => scene.Scenes();

    public DateTime ModifiedOf(string resourcePath) => scene.ModifiedOf(resourcePath);

    public string SceneKindOf(string resourcePath) => scene.SceneKindOf(resourcePath);

    public IReadOnlyList<string> ClassChainOf(nint entity) => scene.ClassChainOf(entity);

    public IReadOnlyList<EntityProperty> PropertiesOf(nint entity) => scene.PropertiesOf(entity);

    // shortcut: making resources unique is not undone, because the shared copies it let go of may be freed. Record it if it is missed.
    public IReadOnlyList<CurvePoint> CurvePointsOf(nint curve) => scene.CurvePointsOf(curve);

    public void SetCurvePoints(nint curve, IReadOnlyList<CurvePoint> points) => Keep(curve, scene.CurvePointsOf, scene.SetCurvePoints, points);

    public void MakeResourcesUnique(nint entity) => scene.MakeResourcesUnique(entity);

    public IReadOnlyList<EntitySignal> SignalsOf(nint entity) => scene.SignalsOf(entity);

    public IReadOnlyList<MetaEntry> MetadataOf(nint entity) => scene.MetadataOf(entity);

    public string? ScriptOf(nint entity) => scene.ScriptOf(entity);

    public ReadOnlyObservableCollection<string> Output => scene.Output;

    public void PollOutput() => scene.PollOutput();

    public void ClearOutput() => scene.ClearOutput();

    public bool IsPlaying => scene.IsPlaying;

    public bool EndedWithError => scene.EndedWithError;

    public int? GameId => scene.GameId;

    public IEmbeddedGame Embedded => scene.Embedded;

    public IDebugChannel Csharp => scene.Csharp;

    public void Play(IEnumerable<(string Source, int Step)> breakpoints, IEnumerable<(string Source, int Line)> codeBreakpoints, IEnumerable<string> flags, int copies) =>
        scene.Play(breakpoints, codeBreakpoints, flags, copies);

    public void Stop() => scene.Stop();

    public void ShowGameWindow() => scene.ShowGameWindow();

    public void Restore(DetachedEntity detached) => scene.Restore(detached);

    public void Destroy(nint entity) => scene.Destroy(entity);

    public IReadOnlyList<string> Scripts() => scene.Scripts();

    public string ReadScript(string resourcePath) => scene.ReadScript(resourcePath);

    public void WriteScript(string resourcePath, string text) => scene.WriteScript(resourcePath, text);

    public void CreateScript(string resourcePath, string baseType) => scene.CreateScript(resourcePath, baseType);

    public Task<IReadOnlyList<ScriptProblem>> CheckScripts() => scene.CheckScripts();

    public IReadOnlyList<string> ScriptReferences() => scene.ScriptReferences();

    public IReadOnlyList<string> GraphScripts() => scene.GraphScripts();

    public IReadOnlyList<string> ImportedFiles() => scene.ImportedFiles();

    public string ReadImport(string resourcePath) => scene.ReadImport(resourcePath);

    public void WriteImport(string resourcePath, string text) => scene.WriteImport(resourcePath, text);

    public void Reimport() => scene.Reimport();

    public IReadOnlyList<ProjectSetting> Settings() => scene.Settings();

    public void SetSetting(string name, object value) => scene.SetSetting(name, value);

    public void ResetSetting(string name) => scene.ResetSetting(name);

    public IReadOnlyList<Autoload> Autoloads() => scene.Autoloads();

    public void SetAutoloads(IReadOnlyList<Autoload> autoloads) => scene.SetAutoloads(autoloads);

    public IReadOnlyList<string> AutoloadFiles() => scene.AutoloadFiles();

    public bool IsEngineClass(string name) => scene.IsEngineClass(name);

    public IReadOnlyList<InputAction> InputActions() => scene.InputActions();

    public void SetInputActions(IReadOnlyList<InputAction> actions) => scene.SetInputActions(actions);

    public IReadOnlyList<InputAction> BuiltInActions() => scene.BuiltInActions();

    public IReadOnlyList<string> StartupScreens() => scene.StartupScreens();

    public void SetStartupScreens(IReadOnlyList<string> screens) => scene.SetStartupScreens(screens);

    public IReadOnlyList<ExportPreset> Presets() => scene.Presets();

    public void AddPreset(string platform) => scene.AddPreset(platform);

    public void CopyPreset(string source, string name) => scene.CopyPreset(source, name);

    public void SetScenes(string preset, IReadOnlyList<string>? scenes) => scene.SetScenes(preset, scenes);

    public void SetAppId(string preset, string id) => scene.SetAppId(preset, id);

    public SteamSetup Steam() => scene.Steam();

    public void SetSteam(SteamSetup setup) => scene.SetSteam(setup);

    public void InstallTemplates(string tpz) => scene.InstallTemplates(tpz);

    public Task DownloadTemplates() => scene.DownloadTemplates();

    public Task Export(ExportJob job) => scene.Export(job);

    public IReadOnlyList<string> AddableClasses() => scene.AddableClasses();

    public IReadOnlyList<string> ClassesFrom(string baseClass) => scene.ClassesFrom(baseClass);

    public IGraphFile OpenGraph(string resourcePath) => scene.OpenGraph(resourcePath);

    public void CreateGraph(string resourcePath, string baseType) => scene.CreateGraph(resourcePath, baseType);

    public IDebugChannel Debug => scene.Debug;

    public string? ReadBreakpoints() => scene.ReadBreakpoints();

    public void WriteBreakpoints(string text) => scene.WriteBreakpoints(text);

    public void Open(string resourcePath)
    {
        scene.Open(resourcePath);
        history.Clear();
    }

    public void Create(string resourcePath, string className)
    {
        scene.Create(resourcePath, className);
        history.Clear();
    }

    public void Close()
    {
        scene.Close();
        history.Clear();
    }

    public void MoveTo(nint entity, Vector3 position) => Keep(entity, scene.PositionOf, scene.MoveTo, position);

    public void RotateTo(nint entity, Vector3 degrees) => Keep(entity, scene.RotationOf, scene.RotateTo, degrees);

    public void ScaleTo(nint entity, Vector3 scale) => Keep(entity, scene.ScaleOf, scene.ScaleTo, scale);

    public void Rename(nint entity, string name) => Keep(entity, each => NodeOf(each).Name, scene.Rename, name);

    public void SetLocked(nint entity, bool locked) => Keep(entity, each => NodeOf(each).Locked, scene.SetLocked, locked);

    public void SetGrouped(nint entity, bool grouped) => Keep(entity, each => NodeOf(each).Grouped, scene.SetGrouped, grouped);

    public void SetHidden(nint entity, bool hidden) => Keep(entity, each => NodeOf(each).Hidden, scene.SetHidden, hidden);

    // shortcut: a property the bridge reads as nothing, such as a resource, has nothing to go back to, so its undo does nothing. Fine while the inspector sets plain values only.
    public void SetProperty(nint entity, string name, object value) =>
        Keep<object?>(entity, each => scene.PropertiesOf(each).FirstOrDefault(property => property.Name == name)?.Value, (each, set) =>
        {
            if (set is not null)
            {
                scene.SetProperty(each, name, set);
            }
        }, value);

    public void SetMetadata(nint entity, string name, object value) => KeepMetadata(entity, name, value);

    public void RemoveMetadata(nint entity, string name) => KeepMetadata(entity, name, null);

    public void AttachScript(nint entity, string resourcePath) => Keep(entity, scene.ScriptOf, PutScript, resourcePath);

    public void ClearScript(nint entity) => Keep(entity, scene.ScriptOf, PutScript, null);

    public void Connect(nint entity, string signal, nint target, string method)
    {
        scene.Connect(entity, signal, target, method);
        history.Add(new Edit(() => scene.Disconnect(entity, signal, target, method), () => scene.Connect(entity, signal, target, method)));
    }

    public void Disconnect(nint entity, string signal, nint target, string method)
    {
        scene.Disconnect(entity, signal, target, method);
        history.Add(new Edit(() => scene.Connect(entity, signal, target, method), () => scene.Disconnect(entity, signal, target, method)));
    }

    public nint AddChild(nint parent, string className, string name) => Made(scene.AddChild(parent, className, name));

    public nint Duplicate(nint entity) => Made(scene.Duplicate(entity));

    public nint Instance(nint parent, string resourcePath) => Made(scene.Instance(parent, resourcePath));

    public void AddCollision(nint entity, bool convex)
    {
        var before = ChildrenOf(entity);
        scene.AddCollision(entity, convex);
        foreach (var made in ChildrenOf(entity).Except(before))
        {
            Made(made);
        }
    }

    public DetachedEntity Detach(nint entity)
    {
        var kept = scene.Detach(entity);
        history.Add(new Edit(() => scene.Restore(kept), () => scene.Detach(entity), done =>
        {
            if (done)
            {
                scene.Destroy(entity);
            }
        }));
        return kept;
    }

    public void MoveWithinParent(nint entity, int places)
    {
        var from = SpotOf(entity).Index;
        scene.MoveWithinParent(entity, places);
        var moved = SpotOf(entity).Index - from;
        history.Add(new Edit(() => scene.MoveWithinParent(entity, -moved), () => scene.MoveWithinParent(entity, moved)));
    }

    // A move under another parent puts the entity last, so its undo moves it back up to its old place.
    public void Reparent(nint entity, nint newParent, bool keepGlobalTransform)
    {
        var (parent, index) = SpotOf(entity);
        scene.Reparent(entity, newParent, keepGlobalTransform);
        history.Add(new Edit(
            () =>
            {
                scene.Reparent(entity, parent, keepGlobalTransform);
                scene.MoveWithinParent(entity, index - SpotOf(entity).Index);
            },
            () => scene.Reparent(entity, newParent, keepGlobalTransform)));
    }

    public void Drag(nint entity, GizmoDirection direction, FrameMove move) => Dragging(entity, () => scene.Drag(entity, direction, move));

    public void RotateDrag(nint entity, GizmoDirection direction, FrameMove move) => Dragging(entity, () => scene.RotateDrag(entity, direction, move));

    public void ScaleDrag(nint entity, GizmoAxis axis, FrameMove move) => Dragging(entity, () => scene.ScaleDrag(entity, axis, move));

    public void ScaleAllDrag(nint entity, FrameMove move) => Dragging(entity, () => scene.ScaleAllDrag(entity, move));

    public void SpinDrag(nint entity, FrameMove move) => Dragging(entity, () => scene.SpinDrag(entity, move));

    public void TrackballDrag(nint entity, FrameMove move) => Dragging(entity, () => scene.TrackballDrag(entity, move));

    // A drag is many small moves, so its first move notes where the entity was and its end notes one edit.
    public void EndDrag()
    {
        scene.EndDrag();
        if (_dragFrom is { } from && PlaceOf(from.Entity) is var to && to != from)
        {
            history.Add(new Edit(() => Put(from), () => Put(to)));
        }

        if (_planarFrom is { } planar && scene.PlanarPlaceOf(planar.Entity) is var now && now != planar.Place)
        {
            history.Add(new Edit(() => scene.PlacePlanar(planar.Entity, planar.Place), () => scene.PlacePlanar(planar.Entity, now)));
        }

        _dragFrom = null;
        _planarFrom = null;
    }

    void Dragging(nint entity, Action drag)
    {
        _dragFrom ??= PlaceOf(entity);
        drag();
    }

    void PlanarDragging(nint entity, Action drag)
    {
        _planarFrom ??= (entity, scene.PlanarPlaceOf(entity));
        drag();
    }

    Place PlaceOf(nint entity) => new(entity, scene.PositionOf(entity), scene.RotationOf(entity), scene.ScaleOf(entity));

    void Put(Place place)
    {
        scene.MoveTo(place.Entity, place.Position);
        scene.RotateTo(place.Entity, place.Rotation);
        scene.ScaleTo(place.Entity, place.Scale);
    }

    // The value is read back after the write, because the engine can change what it was given, such as a name made unique.
    void Keep<T>(nint entity, Func<nint, T> read, Action<nint, T> write, T value)
    {
        var before = read(entity);
        write(entity, value);
        var after = read(entity);
        history.Add(new Edit(() => write(entity, before), () => write(entity, after)));
    }

    void KeepMetadata(nint entity, string name, object? value) => Keep(entity, each => scene.MetadataOf(each).Where(entry => entry.Name == name).Select(entry => (object?)entry.Value).FirstOrDefault(), (each, set) =>
    {
        if (set is null)
        {
            scene.RemoveMetadata(each, name);
        }
        else
        {
            scene.SetMetadata(each, name, set);
        }
    }, value);

    void PutScript(nint entity, string? resourcePath)
    {
        if (resourcePath is null)
        {
            scene.ClearScript(entity);
        }
        else
        {
            scene.AttachScript(entity, resourcePath);
        }
    }

    // Undo takes the new entity out and keeps it, so redo puts back the same handle that later steps hold.
    nint Made(nint made)
    {
        DetachedEntity? kept = null;
        history.Add(new Edit(() => kept = scene.Detach(made), () => scene.Restore(kept!), done =>
        {
            if (!done)
            {
                scene.Destroy(made);
            }
        }));
        return made;
    }

    OutlineNode NodeOf(nint entity) => scene.Outline()!.Find(entity)!;

    List<nint> ChildrenOf(nint entity) => [.. NodeOf(entity).Children.Select(child => child.Handle)];

    // The place counts the scene's own siblings, as MoveWithinParent does.
    (nint Parent, int Index) SpotOf(nint entity)
    {
        var path = scene.Outline()!.PathTo(entity);
        var parent = path[^2];
        return (parent.Handle, parent.OwnChildren().FindIndex(child => child.Handle == entity));
    }

    readonly record struct Place(nint Entity, Vector3 Position, Vector3 Rotation, Vector3 Scale);
}
