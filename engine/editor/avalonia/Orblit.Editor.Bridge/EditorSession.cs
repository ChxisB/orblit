using System.Globalization;
using System.Numerics;

namespace Orblit.Editor.Bridge;

/// <summary>
/// The editor's scene services over a started engine. An Avalonia editor reads the scene here and changes
/// it. Where the scene lives, and how it opens and saves, is the <see cref="ISceneSource"/>'s business.
/// Scene calls need frames to take effect, so the ones that change the tree pump the engine.
/// </summary>
public sealed class EditorSession
{
    // Entity.DUPLICATE_DEFAULT with DUPLICATE_FROM_EDITOR. Without the second, a save copies a placed scene's
    // original values into the level for the copy.
    const long DuplicateAsEditor = 47;

    // Prefab.GEN_EDIT_STATE_INSTANCE: the instance keeps its scene file, so a save writes a reference to it.
    const long InstanceEditState = 1;

    // ResourceLoader.CACHE_MODE_REUSE: a scene that is already loaded is not read again.
    const long CacheReuse = 1;
    const string GraphSuffix = ".ograph";

    // Persistent groups, so a save keeps them.
    const string LockGroup = "_edit_lock_";
    const string GroupGroup = "_edit_group_";

    // PropertyUsageFlags: the editor shows the property, and these entries head a group, a class or a subgroup.
    const long UsageEditor = 4;
    const long UsageGroup = 64;
    const long UsageCategory = 128;
    const long UsageSubgroup = 256;
    const int HintResourceType = 17;
    // The kinds of class the registry tells apart. A game holds only the core and extension kinds.
    const long ApiCore = 0;
    const long ApiExtension = 2;
    // ConnectFlags: a persistent connection is saved with the scene.
    const long ConnectPersist = 2;

    // Object.CONNECT_INHERITED: a placed scene made the link, and a save cannot forget it for the level.
    const long ConnectInherited = 32;

    static readonly string[] s_propertyKeys = ["name", "type", "hint", "hint_string", "usage"];

    readonly EngineHost _host;
    readonly ISceneSource _source;

    // A drag adds up its pointer moves in _raw. The entity holds the total to the snap step, and _applied is what
    // it already took, so a snapped drag lands the same for one big move or many small ones.
    float _raw;
    float _applied;

    // A snapped 2D move adds up where the pivot would be with no snap, so small moves still reach the next step.
    Vector2? _planarFree;

    public EditorSession(EngineHost host, ISceneSource source)
    {
        _host = host;
        _source = source;
    }

    /// <summary>The steps a gizmo drag snaps to, or null for none. A drag in progress takes a change at its next move.</summary>
    public GizmoSnap? Snap { get; set; }

    /// <summary>
    /// Whether a change to an Entity3D leaves its children where they are drawn. Their own places change to
    /// cancel the move, so a child of a moved parent stays put.
    /// </summary>
    public bool KeepChildren { get; set; }

    public void OpenScene(string resourcePath) => _source.Open(resourcePath);

    /// <summary>Closes the open scene and drops its edits.</summary>
    public void CloseScene() => _source.Close();

    /// <summary>
    /// Writes a scene file holding one entity of the named class, without opening it. The path is a res://
    /// scene file. Throws <see cref="InvalidOperationException"/> when the file exists.
    /// </summary>
    public void CreateScene(string resourcePath, string className, string name)
    {
        RequireSceneFile(resourcePath);
        RequireName(name);
        if (_host.ResourceLoaderExists(_host.Singleton("ResourceLoader"), resourcePath, ""))
        {
            throw new InvalidOperationException($"{resourcePath} already exists.");
        }
        var root = _host.Construct(className);
        try
        {
            if (!_host.ObjectIsClass(root, "Entity"))
            {
                throw new ArgumentException($"{className} is not an entity class.", nameof(className));
            }
            _host.EntitySetName(root, name.Trim());
            PackedFile.Write(_host, root, resourcePath);
        }
        finally
        {
            _host.Destroy(root);
        }
    }

    /// <summary>
    /// Puts an instance of a scene file under the parent and returns its handle. The scene root owns the
    /// instance, and the entities under it belong to the instance, so a save writes a reference to the file
    /// and not a copy of its entities. The engine may change the name to keep it unique among its siblings.
    /// </summary>
    public nint Instance(nint parent, string resourcePath)
    {
        RequireSceneFile(resourcePath);
        var prefab = _host.ResourceLoaderLoad(_host.Singleton("ResourceLoader"), resourcePath, "", CacheReuse);
        if (prefab == 0)
        {
            throw new IOException($"The engine could not load {resourcePath}.");
        }
        try
        {
            var made = _host.ObjectIsClass(prefab, "Prefab") ? _host.PrefabInstantiate(prefab, InstanceEditState) : 0;
            if (made == 0)
            {
                throw new IOException($"{resourcePath} is not a scene.");
            }
            _host.EntityAddChild(parent, made, true, 0);
            _host.EntitySetOwner(made, _source.Root());
            return made;
        }
        finally
        {
            _host.Release(prefab);
        }
    }

    /// <summary>
    /// The entity's metadata, in the engine's order. Names that start with an underscore belong to the engine and are
    /// left out, and so are values that are not a string, a bool or a number.
    /// shortcut: a vector or an object value is kept but not listed, add a kind when the editor edits one.
    /// </summary>
    public IReadOnlyList<MetaEntry> MetadataOf(nint entity) => _host.ObjectGetMetaList(entity)
        .Where(name => !name.StartsWith('_'))
        .Select(name => (Name: name, Value: _host.ObjectGetMeta(entity, name, null)))
        .Where(entry => entry.Value is string or bool or double or long)
        .Select(entry => new MetaEntry(entry.Name, entry.Value!))
        .ToList();

    /// <summary>
    /// Sets one metadata value, which is a string, a bool, a double or a long, and keeps its type. The name is
    /// an identifier that does not start with an underscore.
    /// </summary>
    public void SetMetadata(nint entity, string name, object value)
    {
        RequireMetaName(name);
        if (value is not (string or bool or double or long))
        {
            throw new ArgumentException($"A {value.GetType().Name} cannot be metadata.", nameof(value));
        }
        _host.ObjectSetMeta(entity, name, value);
    }

    public void RemoveMetadata(nint entity, string name)
    {
        RequireMetaName(name);
        _host.ObjectRemoveMeta(entity, name);
    }

    /// <summary>
    /// Every class a game can make an entity of, by name. A class that cannot be made, such as an abstract one, and a
    /// class of the editor itself are left out.
    /// </summary>
    public IReadOnlyList<string> AddableClasses()
    {
        var registry = _host.Singleton("ClassRegistry");
        return [.. _host.ClassRegistryGetInheritersFromClass(registry, "Entity").Prepend("Entity")
            .Where(name => _host.ClassRegistryCanInstantiate(registry, name) && _host.ClassRegistryClassGetApiType(registry, name) is ApiCore or ApiExtension)
            .Order(StringComparer.Ordinal)];
    }

    /// <summary>Every class built on this one, by name. The class itself is not in the list.</summary>
    public IReadOnlyList<string> ClassesFrom(string baseClass) =>
        [.. _host.ClassRegistryGetInheritersFromClass(_host.Singleton("ClassRegistry"), baseClass)];

    /// <summary>
    /// The entity's signals by name, each with the class that declares it and the connections a save keeps. A signal of
    /// the entity's script has an empty class. The signals of Object, which every class has, are left out.
    /// </summary>
    public IReadOnlyList<EntitySignal> SignalsOf(nint entity)
    {
        var registry = _host.Singleton("ClassRegistry");
        var owners = ClassChainOf(entity)
            .SelectMany(name => _host.ClassRegistryClassGetSignalList(registry, name, noInheritance: true).Select(signal => (signal.Name, Class: name)))
            .DistinctBy(owned => owned.Name)
            .ToDictionary(owned => owned.Name, owned => owned.Class);
        var shared = _host.ClassRegistryClassGetSignalList(registry, "Object", noInheritance: true).Select(signal => signal.Name).ToHashSet();
        return [.. _host.ObjectGetSignalList(entity)
            .Where(signal => !shared.Contains(signal.Name))
            .OrderBy(signal => signal.Name, StringComparer.Ordinal)
            .Select(signal => new EntitySignal(owners.GetValueOrDefault(signal.Name, ""), signal.Name, signal.Arguments, LinksOf(entity, signal.Name)))];
    }

    IReadOnlyList<SignalConnection> LinksOf(nint entity, string signal) =>
        [.. _host.ObjectGetSignalConnectionList(entity, signal).Where(link => (link.Flags & (ConnectPersist | ConnectInherited)) == ConnectPersist).Select(link => new SignalConnection(link.Target, link.Method))];

    /// <summary>
    /// Joins the entity's signal to a method of the target, so a save keeps it. Throws
    /// <see cref="InvalidOperationException"/> when the engine refuses, as it does for a connection it has already.
    /// </summary>
    public void Connect(nint entity, string signal, nint target, string method)
    {
        var error = _host.ObjectConnect(entity, signal, target, method, ConnectPersist);
        if (error != 0)
        {
            throw new InvalidOperationException($"The engine could not connect {signal} to {method}, error {error}.");
        }
    }

    public void Disconnect(nint entity, string signal, nint target, string method) => _host.ObjectDisconnect(entity, signal, target, method);

    /// <summary>The entity's class and each class it comes from, its own first, down to Entity.</summary>
    public IReadOnlyList<string> ClassChainOf(nint entity)
    {
        var registry = _host.Singleton("ClassRegistry");
        var chain = new List<string>();
        for (var name = _host.ObjectGetClass(entity); name.Length > 0; name = name == "Entity" ? "" : _host.ClassRegistryGetParentClass(registry, name))
        {
            chain.Add(name);
        }
        return chain;
    }

    /// <summary>
    /// The properties the editor shows for the entity, with their values now, in the engine's order, which is base
    /// class first. Classes above Entity, the script and metadata are left out, because the inspector has its own
    /// rows for them. A property that does not start with its group's prefix leaves the group, as in the engine.
    /// </summary>
    public IReadOnlyList<EntityProperty> PropertiesOf(nint entity)
    {
        var chain = ClassChainOf(entity);
        var found = new List<EntityProperty>();
        string? owner = null;
        var (group, prefix) = ("", "");
        foreach (var row in _host.ObjectGetPropertyList(entity, s_propertyKeys))
        {
            var (name, usage, hintString) = ((string?)row[0] ?? "", (long?)row[4] ?? 0, (string?)row[3] ?? "");
            if ((usage & UsageCategory) != 0)
            {
                owner = chain.Contains(name) ? name : null;
                (group, prefix) = ("", "");
            }
            else if ((usage & UsageGroup) != 0)
            {
                (group, prefix) = (name, hintString);
            }
            else if (owner is not null && (usage & (UsageEditor | UsageSubgroup)) == UsageEditor && name != "script" && !name.StartsWith("metadata/", StringComparison.Ordinal))
            {
                (group, prefix) = name.StartsWith(prefix, StringComparison.Ordinal) ? (group, prefix) : ("", "");
                found.Add(new EntityProperty(owner, group, name, (int)((long?)row[1] ?? 0), _host.ObjectGet(entity, name))
                {
                    Hint = (int)((long?)row[2] ?? 0),
                    HintString = hintString,
                });
            }
        }
        return found;
    }

    /// <summary>Sets one property. The value is a bool, a long, a double, a string, a vector or a Vector4 colour.</summary>
    public void SetProperty(nint entity, string name, object value) => _host.ObjectSet(entity, name, value);

    /// <summary>The points of a curve resource, such as the one a river holds, in path order.</summary>
    public IReadOnlyList<CurvePoint> CurvePointsOf(nint curve)
    {
        var count = Convert.ToInt32(_host.ObjectGet(curve, "point_count"), CultureInfo.InvariantCulture);
        return [.. Enumerable.Range(0, count).Select(at => new CurvePoint(
            CurveVector(curve, at, "position"),
            CurveVector(curve, at, "in"),
            CurveVector(curve, at, "out"),
            Convert.ToDouble(_host.ObjectGet(curve, $"point_{at}/tilt"), CultureInfo.InvariantCulture)))];
    }

    /// <summary>Gives the curve exactly these points. The curve tells its owner once for each value it takes.</summary>
    public void SetCurvePoints(nint curve, IReadOnlyList<CurvePoint> points)
    {
        _host.ObjectSet(curve, "point_count", (long)points.Count);
        for (var at = 0; at < points.Count; at++)
        {
            _host.ObjectSet(curve, $"point_{at}/position", points[at].Position);
            _host.ObjectSet(curve, $"point_{at}/in", points[at].In);
            _host.ObjectSet(curve, $"point_{at}/out", points[at].Out);
            _host.ObjectSet(curve, $"point_{at}/tilt", points[at].Tilt);
        }
    }

    Vector3 CurveVector(nint curve, int at, string part) =>
        _host.ObjectGet(curve, $"point_{at}/{part}") is Vector3 vector ? vector : Vector3.Zero;

    /// <summary>
    /// Gives the entity its own copy of each resource its properties hold, so an edit to one changes no other
    /// entity. A copy is shallow, so a resource inside it stays shared. Throws <see cref="IOException"/> when the
    /// engine cannot copy one.
    /// </summary>
    public void MakeResourcesUnique(nint entity)
    {
        foreach (var property in PropertiesOf(entity).Where(property => property.Hint == HintResourceType && property.Value is nint))
        {
            var copy = _host.ResourceDuplicate((nint)property.Value!, false);
            // A null copy would clear the property.
            if (copy == 0)
            {
                throw new IOException($"The engine could not copy the resource in {property.Name}.");
            }
            try
            {
                _host.ObjectSet(entity, property.Name, copy);
            }
            finally
            {
                _host.Release(copy);
            }
        }
    }

    /// <summary>The res:// path of the entity's script, an empty string for a script with no file, or null for none.</summary>
    public string? ScriptOf(nint entity) =>
        _host.ObjectGetScript(entity) is nint script ? _host.ResourceGetPath(script) : null;

    /// <summary>
    /// Attaches the script file to the entity in place of any other. Throws <see cref="IOException"/> when the
    /// engine cannot load the file as a script, which is the case for a C# file when the engine has no C# module.
    /// </summary>
    public void AttachScript(nint entity, string resourcePath)
    {
        RequireScriptFile(resourcePath);
        var script = _host.ResourceLoaderLoad(_host.Singleton("ResourceLoader"), resourcePath, "", CacheReuse);
        if (script == 0)
        {
            throw new IOException($"The engine could not load {resourcePath}.");
        }
        try
        {
            _host.ObjectSetScript(entity, script);
        }
        finally
        {
            _host.Release(script);
        }
    }

    public void ClearScript(nint entity) => _host.ObjectSetScript(entity, null);

    /// <summary>Ends a gizmo drag. The next one starts with nothing carried over.</summary>
    public void EndDrag()
    {
        _raw = 0f;
        _applied = 0f;
        _planarFree = null;
    }

    /// <summary>
    /// The root of the open scene, or null when none is open. The tree holds what a save keeps, so a placed
    /// scene's own entities are listed only when it has editable children.
    /// </summary>
    public OutlineNode? Outline() => Whole() is { } whole ? Listed(whole, whole.Handle) : null;

    public bool IsEntity3D(nint entity) => _host.ObjectIsClass(entity, "Entity3D");

    public bool IsEntity2D(nint entity) => _host.ObjectIsClass(entity, "Entity2D");

    /// <summary>Whether the 2D view draws the entity, as it does every 2D and UI entity.</summary>
    public bool IsCanvasItem(nint entity) => _host.ObjectIsClass(entity, "CanvasItem");

    public Vector3 PositionOf(nint entity) => _host.Entity3DGetPosition(entity);

    public void MoveTo(nint entity, Vector3 position) => Place(entity, () => _host.Entity3DSetPosition(entity, position));

    /// <summary>
    /// The Entity3D of the open scene whose pivot lands nearest a point in the frame, or 0 for a miss. A locked
    /// entity is never picked. An entity under a grouped one gives the topmost grouped entity above it, and 0 when
    /// that one is locked. A part of a placed scene counts as the placed scene, which may not be an Entity3D.
    /// </summary>
    public nint Pick(EditorCamera camera, Vector2 framePoint) => Choose(camera.Pick, IsEntity3D, framePoint);

    /// <summary>
    /// The Entity2D of the open scene whose pivot lands nearest a point in the frame, or 0 for a miss. Locks and
    /// groups act as they do for <see cref="Pick"/>.
    /// </summary>
    public nint PickPlanar(PlanarCamera camera, Vector2 framePoint) => Choose(camera.Pick, IsEntity2D, framePoint);

    /// <summary>
    /// Every Entity3D a click at the frame point could pick, nearest first, each once. Locks and groups act as they
    /// do for <see cref="Pick"/>.
    /// </summary>
    public IReadOnlyList<nint> PickAll(EditorCamera camera, Vector2 framePoint) =>
        Selected(entities => camera.PickAll(entities, framePoint), IsEntity3D);

    /// <summary>The point a click measures from: the pivot under it, even a placed scene's part, else where it meets the ground, else null.</summary>
    public Vector3? PointAt(EditorCamera camera, Vector2 framePoint) =>
        Whole() is { } whole && StandIn(whole, camera.Pick(Flatten(whole).Where(node => !node.Locked).Select(node => node.Handle).Where(IsEntity3D), framePoint)) is not 0 and var picked
            ? _host.Entity3DGetGlobalPosition(picked)
            : camera.GroundAt(framePoint);

    /// <summary>Whether any entity of the open scene is of the class or a class that extends it.</summary>
    public bool Holds(string className) => Whole() is { } root && Flatten(root).Any(node => _host.ObjectIsClass(node.Handle, className));

    // Every entity of the open scene, with the ones a placed scene brings.
    OutlineNode? Whole() => _source.Root() is not 0 and var root ? Describe(root) : null;

    OutlineNode Listed(OutlineNode node, nint root) => node with
    {
        Flags = node.Handle == root || _host.EntityGetOwner(node.Handle) == root ? node.Flags : node.Flags | OutlineFlags.PlacedPart,
        Children = [.. node.Children.Where(child => IsSaved(child.Handle, root)).Select(child => Listed(child, root))],
    };

    // The rule the engine saves by. An entity it leaves out takes everything under it.
    bool IsSaved(nint entity, nint root)
    {
        var owner = _host.EntityGetOwner(entity);
        return owner == root || (owner != 0 && _host.EntityIsEditableInstance(root, owner));
    }

    nint Choose(Func<IEnumerable<nint>, Vector2, nint> pick, Func<nint, bool> isPlaced, Vector2 framePoint) =>
        Selected(entities => [pick(entities, framePoint)], isPlaced).FirstOrDefault();

    // What a click selects for each entity the hit test returns.
    IReadOnlyList<nint> Selected(Func<IEnumerable<nint>, IEnumerable<nint>> hit, Func<nint, bool> isPlaced)
    {
        if (Whole() is not { } whole)
        {
            return [];
        }
        var listed = Listed(whole, whole.Handle);
        var targets = Counted(whole, Flatten(listed).ToDictionary(node => node.Handle), listed)
            .Where(target => !target.Entity.Locked && !target.Row.Locked && isPlaced(target.Entity.Handle))
            .ToList();
        var rows = targets.ToDictionary(target => target.Entity.Handle, target => target.Row.Handle);
        var hits = hit(targets.Select(target => target.Entity.Handle));
        return [.. hits.Select(entity => StandIn(listed, rows.GetValueOrDefault(entity))).Where(picked => picked != 0).Distinct()];
    }

    // Each entity with the row a click on it counts as. A part of a placed scene counts as the listed entity above it.
    static IEnumerable<(OutlineNode Entity, OutlineNode Row)> Counted(OutlineNode entity, IReadOnlyDictionary<nint, OutlineNode> rows, OutlineNode above)
    {
        var row = rows.GetValueOrDefault(entity.Handle) ?? above;
        return entity.Children.SelectMany(child => Counted(child, rows, row)).Prepend((entity, row));
    }

    // A group's topmost entity stands for what is under it, and a locked group for nothing.
    static nint StandIn(OutlineNode root, nint picked)
    {
        var group = root.PathTo(picked).FirstOrDefault(node => node.Grouped);
        return group is { Locked: true } ? 0 : group?.Handle ?? picked;
    }

    /// <summary>Locks an entity against picking in the viewport, or frees it. A save keeps the lock.</summary>
    public void SetLocked(nint entity, bool locked)
    {
        RequirePlace(entity, "lock");
        SetMember(entity, LockGroup, locked);
    }

    /// <summary>Groups an entity with everything under it, so a pick of a child gives it. A save keeps the group.</summary>
    public void SetGrouped(nint entity, bool grouped)
    {
        RequirePlace(entity, "group");
        SetMember(entity, GroupGroup, grouped);
    }

    /// <summary>Hides an entity in the viewport, or shows it. A save keeps it. Only a planar or spatial entity can hide.</summary>
    public void SetHidden(nint entity, bool hidden)
    {
        RequirePlace(entity, "hide");
        if (IsEntity3D(entity))
        {
            _host.Entity3DSetVisible(entity, !hidden);
        }
        else
        {
            _host.CanvasItemSetVisible(entity, !hidden);
        }
    }

    /// <summary>The move gizmo's handles for an Entity3D, or null when its pivot is behind the camera or the open scene does not hold it.</summary>
    public GizmoHandles? HandlesOf(EditorCamera camera, nint entity, GizmoSpace space) =>
        InOpenScene(entity) ? camera.HandlesAt(_host.Entity3DGetGlobalTransform(entity), space) : null;

    // The viewport asks each frame, and the engine can switch scenes inside a frame before the selection follows.
    bool InOpenScene(nint entity)
    {
        var root = _source.Root();
        var at = entity;
        while (at != 0 && at != root)
        {
            at = _host.EntityGetParent(at);
        }
        return at != 0;
    }

    /// <summary>Moves an Entity3D along an axis by a pointer move in the frame. Its rotation and scale stay.</summary>
    public void Drag(EditorCamera camera, nint entity, GizmoDirection direction, FrameMove move)
    {
        var place = _host.Entity3DGetGlobalTransform(entity);
        var axis = GizmoMath.Axis(direction, place);
        var by = Carry(Vector3.Dot(camera.Drag(place, direction, move), axis), Snap?.Move ?? 0f);
        SetGlobal(entity, place with { Origin = place.Origin + axis * by });
    }

    /// <summary>
    /// Moves an Entity2D by a pointer move in the frame, so its pivot ends under the pointer. With a snap, the pivot
    /// lands on the nearest multiple of the move step instead. Its rotation and scale stay.
    /// </summary>
    // shortcut: no Keep child transforms in 2D, so children move with the parent. Add it when a 2D user asks.
    public void MovePlanar(PlanarCamera camera, nint entity, FrameMove move)
    {
        var step = Snap?.Move ?? 0f;
        if (step <= 0f)
        {
            _planarFree = null;
            _host.Entity2DSetGlobalPosition(entity, _host.Entity2DGetGlobalPosition(entity) + camera.Offset(move));
            return;
        }

        var free = (_planarFree ?? _host.Entity2DGetGlobalPosition(entity)) + camera.Offset(move);
        _planarFree = free;
        _host.Entity2DSetGlobalPosition(entity, new Vector2(GizmoMath.Stepped(free.X, step), GizmoMath.Stepped(free.Y, step)));
    }

    /// <summary>Turns an Entity2D about its pivot by a pointer move round the pivot, held to the turn step. Its place and scale stay.</summary>
    public void RotatePlanar(PlanarCamera camera, nint entity, FrameMove move)
    {
        var pivot = camera.PivotOf(entity);
        var (from, to) = (move.From - pivot, move.To - pivot);
        // The frame and the world both point y down, so the angle on screen is the angle in the world.
        var turn = MathF.Atan2((from.X * to.Y) - (from.Y * to.X), Vector2.Dot(from, to));
        _host.Entity2DSetGlobalRotation(entity, _host.Entity2DGetGlobalRotation(entity) + Carry(turn, Snap?.TurnRadians ?? 0f));
    }

    /// <summary>
    /// Scales an Entity2D evenly by how much nearer or farther the pointer is from its pivot, held to the scale step.
    /// Its place and rotation stay. A pointer within a pixel of the pivot scales nothing, so the scale never collapses.
    /// </summary>
    public void ScalePlanar(PlanarCamera camera, nint entity, FrameMove move)
    {
        var pivot = camera.PivotOf(entity);
        var (from, to) = (Vector2.Distance(move.From, pivot), Vector2.Distance(move.To, pivot));
        if (from < 1f || to < 1f)
        {
            return;
        }

        _host.Entity2DSetGlobalScale(entity, _host.Entity2DGetGlobalScale(entity) * CarryFactor(to / from));
    }

    public PlanarPlace PlanarPlaceOf(nint entity) =>
        new(_host.Entity2DGetGlobalPosition(entity), _host.Entity2DGetGlobalRotation(entity), _host.Entity2DGetGlobalScale(entity));

    public void PlacePlanar(nint entity, PlanarPlace place)
    {
        _host.Entity2DSetGlobalPosition(entity, place.Position);
        _host.Entity2DSetGlobalRotation(entity, place.Rotation);
        _host.Entity2DSetGlobalScale(entity, place.Scale);
    }

    /// <summary>The rotate gizmo's rings for an Entity3D, or null when its pivot is behind the camera or the open scene does not hold it.</summary>
    public GizmoRings? RingsOf(EditorCamera camera, nint entity, GizmoSpace space) =>
        InOpenScene(entity) ? camera.RingsAt(_host.Entity3DGetGlobalTransform(entity), space) : null;

    /// <summary>Turns an Entity3D about an axis through its pivot by a pointer move in the frame. Its place and scale stay.</summary>
    public void RotateDrag(EditorCamera camera, nint entity, GizmoDirection direction, FrameMove move) =>
        RotateBy(entity, direction, Carry(camera.Turn(_host.Entity3DGetGlobalTransform(entity), direction, move), Snap?.TurnRadians ?? 0f));

    /// <summary>Turns an Entity3D about an axis through its pivot by an angle in radians. Its place and scale stay.</summary>
    public void RotateBy(nint entity, GizmoDirection direction, float radians)
    {
        var place = _host.Entity3DGetGlobalTransform(entity);
        TurnAbout(entity, place, GizmoMath.Axis(direction, place), radians);
    }

    /// <summary>Turns an Entity3D about the direction the camera looks along, by a pointer move round its pivot. Its place and scale stay.</summary>
    public void SpinDrag(EditorCamera camera, nint entity, FrameMove move)
    {
        var place = _host.Entity3DGetGlobalTransform(entity);
        TurnAbout(entity, place, camera.ViewAxis, Carry(camera.Spin(place, move), Snap?.TurnRadians ?? 0f));
    }

    /// <summary>Turns an Entity3D as if it were a ball under the pointer. Snap does not apply, because the axis changes with each move.</summary>
    public void TrackballDrag(EditorCamera camera, nint entity, FrameMove move) =>
        SetGlobal(entity, GizmoMath.Turned(_host.Entity3DGetGlobalTransform(entity), camera.Roll(move)));

    /// <summary>
    /// Stretches an Entity3D along one of its own axes by a pointer move in the frame, and leaves its place and its
    /// other two scale values alone. A pivot behind the camera changes nothing. An axis scaled to nothing grows by a
    /// step, so it can be stretched again.
    /// </summary>
    public void ScaleDrag(EditorCamera camera, nint entity, GizmoAxis axis, FrameMove move) =>
        ScaleTo(entity, GizmoMath.Scaled(ScaleOf(entity), axis, CarryFactor(camera.ScaleFactor(_host.Entity3DGetGlobalTransform(entity), axis, move))));

    /// <summary>Stretches an Entity3D along all three of its own axes by a pointer move in the frame. A pivot behind the camera changes nothing.</summary>
    public void ScaleAllDrag(EditorCamera camera, nint entity, FrameMove move) =>
        ScaleTo(entity, GizmoMath.ScaledAll(ScaleOf(entity), CarryFactor(camera.UniformFactor(_host.Entity3DGetGlobalTransform(entity), move))));

    /// <summary>The rotation in degrees, as Euler angles.</summary>
    public Vector3 RotationOf(nint entity) => _host.Entity3DGetRotationDegrees(entity);

    public void RotateTo(nint entity, Vector3 degrees) => Place(entity, () => _host.Entity3DSetRotationDegrees(entity, degrees));

    public Vector3 ScaleOf(nint entity) => _host.Entity3DGetScale(entity);

    public void ScaleTo(nint entity, Vector3 scale) => Place(entity, () => _host.Entity3DSetScale(entity, scale));

    /// <summary>
    /// Makes an entity of the named class under the parent and returns its handle. The scene root owns it,
    /// so a save keeps it. The engine may change the name to keep it unique among its siblings.
    /// </summary>
    public nint AddChild(nint parent, string className, string name)
    {
        RequireName(name);
        var made = _host.Construct(className);
        if (!_host.ObjectIsClass(made, "Entity"))
        {
            _host.Destroy(made);
            throw new ArgumentException($"{className} is not an entity class.", nameof(className));
        }
        _host.EntitySetName(made, name.Trim());
        _host.EntityAddChild(parent, made, true, 0);
        _host.EntitySetOwner(made, _source.Root());
        return made;
    }

    /// <summary>
    /// Copies an entity and everything under it, and puts the copy right after the original under the same
    /// parent. The engine copies no owner, and a save drops an entity that has none, so the copy takes the scene
    /// root as owner where the original has one. The entities of a placed scene stay owned by it. The engine gives
    /// the copy a name that is unique among its siblings.
    /// </summary>
    public nint Duplicate(nint entity)
    {
        RequireNotRoot(entity, "duplicated");
        var parent = _host.EntityGetParent(entity);
        var copy = _host.EntityDuplicate(entity, DuplicateAsEditor);
        _host.EntityAddChild(parent, copy, true, 0);
        _host.EntityMoveChild(parent, copy, _host.EntityGetIndex(entity, false) + 1);
        _host.EntitySetOwner(copy, _source.Root());
        OwnAsBefore(Describe(entity), Describe(copy), _host.EntityGetOwner(entity));
        return copy;
    }

    // Owning an entity that a placed scene brought would save it a second time, beside the reference to the scene.
    // The copy's top has a new name, and everything under it keeps its name, so names pair the two trees.
    void OwnAsBefore(OutlineNode original, OutlineNode copy, nint owner)
    {
        var root = _source.Root();
        foreach (var (before, after) in original.Children.Join(copy.Children, o => o.Name, c => c.Name, (o, c) => (o, c)))
        {
            if (_host.EntityGetOwner(before.Handle) is var held && (held == root || held == owner))
            {
                _host.EntitySetOwner(after.Handle, root);
            }
            OwnAsBefore(before, after, owner);
        }
    }

    /// <summary>
    /// Makes a static body with a collision shape from a mesh instance's mesh, as the last child of the instance. The
    /// scene root owns the new entities, so a save keeps them. The engine makes nothing for an instance with no mesh,
    /// and that is an error here.
    /// </summary>
    public void AddCollision(nint entity, bool convex)
    {
        if (!_host.ObjectIsClass(entity, "MeshInstance3D"))
        {
            throw new InvalidOperationException($"{_host.EntityGetName(entity)} is not a mesh instance.");
        }
        var before = (int)_host.EntityGetChildCount(entity, false);
        if (convex)
        {
            _host.MeshInstance3DCreateConvexCollision(entity, true, false);
        }
        else
        {
            _host.MeshInstance3DCreateTrimeshCollision(entity);
        }
        if (_host.EntityGetChildCount(entity, false) == before)
        {
            throw new InvalidOperationException($"{_host.EntityGetName(entity)} has no mesh to make a shape from.");
        }
        var root = _source.Root();
        foreach (var node in Flatten(Describe(_host.EntityGetChild(entity, before, false))))
        {
            _host.EntitySetOwner(node.Handle, root);
        }
    }

    /// <summary>
    /// Moves an entity up (negative) or down (positive) among its siblings. The index stops at the first and
    /// the last place, so a move past either end leaves it there.
    /// </summary>
    public void MoveWithinParent(nint entity, int places)
    {
        RequireNotRoot(entity, "moved");
        RequireOwn(entity, "moved");
        var parent = _host.EntityGetParent(entity);
        var root = _source.Root();
        // Steps over the level's own siblings. A save does not keep a place among a placed scene's entities.
        var siblings = ChildrenOf(parent).Where(child => _host.EntityGetOwner(child) == root).ToList();
        var to = siblings[Math.Clamp(siblings.IndexOf(entity) + places, 0, siblings.Count - 1)];
        _host.EntityMoveChild(parent, entity, _host.EntityGetIndex(to, false));
    }

    /// <summary>
    /// Moves an entity and everything under it to the end of another parent. With
    /// <paramref name="keepGlobalTransform"/> it stays where it is drawn, otherwise it keeps its local transform
    /// under the new parent. The engine keeps the owner, so a save still holds it. A parent that already has a child of that name is
    /// refused, because the engine would give the mover an unreadable name.
    /// </summary>
    public void Reparent(nint entity, nint newParent, bool keepGlobalTransform)
    {
        RequireNotRoot(entity, "moved");
        RequireOwn(entity, "moved");
        var moving = Describe(entity);
        if (Flatten(moving).Any(node => node.Handle == newParent))
        {
            throw new InvalidOperationException("An entity cannot move under itself or its own children.");
        }
        if (_host.EntityGetParent(entity) == newParent)
        {
            throw new InvalidOperationException($"{moving.Name} is already under {_host.EntityGetName(newParent)}.");
        }
        if (Describe(newParent).Children.Any(child => child.Name == moving.Name))
        {
            throw new InvalidOperationException($"{_host.EntityGetName(newParent)} already has a child named {moving.Name}.");
        }
        _host.EntityReparent(entity, newParent, keepGlobalTransform);
    }

    public void Rename(nint entity, string name)
    {
        RequireName(name);
        RequireOwn(entity, "renamed");
        _host.EntitySetName(entity, name.Trim());
    }

    /// <summary>
    /// Takes the entity and everything under it out of the open scene and keeps it, so <see cref="Restore"/> can put it
    /// back. <see cref="Destroy"/> frees it. The scene root stays.
    /// </summary>
    public DetachedEntity Detach(nint entity)
    {
        RequireNotRoot(entity, "removed");
        RequireOwn(entity, "removed");
        var root = _source.Root();
        var parent = _host.EntityGetParent(entity);
        // The engine clears each owner outside the branch it takes out, so the ones the root held are noted first.
        var owned = Flatten(Describe(entity)).Select(node => node.Handle).Where(handle => _host.EntityGetOwner(handle) == root).ToList();
        var detached = new DetachedEntity(entity, parent, (int)_host.EntityGetIndex(entity, false), owned);
        _host.EntityRemoveChild(parent, entity);
        return detached;
    }

    /// <summary>Puts a detached entity back under its parent at its old place, and gives the scene root back the entities it owned.</summary>
    public void Restore(DetachedEntity detached)
    {
        _host.EntityAddChild(detached.Parent, detached.Entity, true, 0);
        _host.EntityMoveChild(detached.Parent, detached.Entity, detached.Index);
        var root = _source.Root();
        foreach (var handle in detached.Owned)
        {
            _host.EntitySetOwner(handle, root);
        }
    }

    /// <summary>Frees a detached entity and everything under it.</summary>
    public void Destroy(nint entity) => _host.Destroy(entity);

    /// <summary>Saves the open scene. Throws with the engine's error code when it fails.</summary>
    public void Save() => _source.Save();

    void TurnAbout(nint entity, Transform3D place, Vector3 axis, float radians) =>
        SetGlobal(entity, GizmoMath.Turned(place, Quaternion.CreateFromAxisAngle(axis, radians)));

    void SetGlobal(nint entity, Transform3D place) => Place(entity, () => _host.Entity3DSetGlobalTransform(entity, place));

    // Runs a change to an entity's place. With KeepChildren on, each Entity3D child gets back the place it was
    // drawn at before the change.
    void Place(nint entity, Action change)
    {
        if (!KeepChildren)
        {
            change();
            return;
        }
        var kept = ChildrenOf(entity).Where(IsEntity3D).Select(child => (child, place: _host.Entity3DGetGlobalTransform(child))).ToList();
        change();
        foreach (var (child, place) in kept)
        {
            _host.Entity3DSetGlobalTransform(child, place);
        }
    }

    // The outline reads flags for placed entities only, so a flag on any other would be written and never shown.
    void RequirePlace(nint entity, string action)
    {
        if (!OutlineNode.IsPlaced(_host.ObjectGetClass(entity)))
        {
            throw new InvalidOperationException($"{_host.EntityGetName(entity)} has no place to {action}.");
        }
    }

    void SetMember(nint entity, string group, bool member)
    {
        if (member)
        {
            _host.EntityAddToGroup(entity, group, true);
        }
        else
        {
            _host.EntityRemoveFromGroup(entity, group);
        }
    }

    IEnumerable<nint> ChildrenOf(nint entity) =>
        Enumerable.Range(0, (int)_host.EntityGetChildCount(entity, false)).Select(i => _host.EntityGetChild(entity, i, false));

    // Only a placed entity reads its flags, so the other entities of a scene cost no extra calls.
    OutlineFlags FlagsOf(nint entity, string className)
    {
        if (!OutlineNode.IsPlaced(className))
        {
            return OutlineFlags.None;
        }
        var flags = OutlineFlags.None;
        if (IsHidden(entity))
        {
            flags |= OutlineFlags.Hidden;
        }
        if (_host.EntityIsInGroup(entity, LockGroup))
        {
            flags |= OutlineFlags.Locked;
        }
        if (_host.EntityIsInGroup(entity, GroupGroup))
        {
            flags |= OutlineFlags.Grouped;
        }
        return flags;
    }

    bool IsHidden(nint entity) =>
        IsEntity3D(entity) ? !_host.Entity3DIsVisible(entity)
        : _host.ObjectIsClass(entity, "CanvasItem") && !_host.CanvasItemIsVisible(entity);

    // F5: the add and the read are one step, so a caller cannot take a move twice.
    float Carry(float amount, float step)
    {
        _raw += amount;
        var target = GizmoMath.Stepped(_raw, step);
        var now = target - _applied;
        _applied = target;
        return now;
    }

    // F5, as Carry. A factor carries as its change from 1, and the entity takes the ratio of the held change to
    // the one it already has. A held change of -1 collapses the axis, and the next ratio has nothing to divide by,
    // so it is 1.
    float CarryFactor(float factor)
    {
        _raw = (1f + _raw) * factor - 1f;
        var held = GizmoMath.Stepped(_raw, Snap?.Scale ?? 0f);
        var ratio = 1f + _applied == 0f ? 1f : (1f + held) / (1f + _applied);
        _applied = held;
        return ratio;
    }

    void RequireNotRoot(nint entity, string verb)
    {
        if (entity == _source.Root())
        {
            throw new InvalidOperationException($"The scene root cannot be {verb}.");
        }
    }

    // A placed scene loads its own entities from its file, so a save forgets a rename, a move or a removal of one.
    void RequireOwn(nint entity, string verb)
    {
        var root = _source.Root();
        if (entity != root && _host.EntityGetOwner(entity) != root)
        {
            throw new InvalidOperationException($"{_host.EntityGetName(entity)} is part of a placed scene and cannot be {verb}. Change the original scene.");
        }
    }

    // A scene path is a res:// file of the scene format. The engine would save to any path it can write.
    static void RequireSceneFile(string resourcePath) => ResourcePath.RequireFile(resourcePath, ".oscn", "a scene file");

    // The scene file writes the name as it is. A name with a space or an equals sign would not read back.
    static void RequireMetaName(string name)
    {
        var identifier = name.Length > 0 && !char.IsAsciiDigit(name[0]) && name.All(c => char.IsAsciiLetterOrDigit(c) || c == '_');
        if (!identifier || name[0] == '_')
        {
            throw new ArgumentException($"{name} is not a metadata name. Use letters, digits and underscores, and start with a letter.", nameof(name));
        }
    }

    // A script file is a graph script or a C# file under res://. Any other suffix falls to the C# test and is refused.
    static void RequireScriptFile(string resourcePath) =>
        ResourcePath.RequireFile(resourcePath, resourcePath.EndsWith(GraphSuffix, StringComparison.Ordinal) ? GraphSuffix : ".cs", "a graph script or C# file");

    static void RequireName(string name)
    {
        if (string.IsNullOrWhiteSpace(name))
        {
            throw new ArgumentException("An entity needs a name.", nameof(name));
        }
    }

    static IEnumerable<OutlineNode> Flatten(OutlineNode node) => node.Children.SelectMany(Flatten).Prepend(node);

    OutlineNode Describe(nint entity)
    {
        var count = _host.EntityGetChildCount(entity, false);
        var children = new List<OutlineNode>((int)count);
        for (var i = 0; i < count; i++)
        {
            children.Add(Describe(_host.EntityGetChild(entity, i, false)));
        }
        var className = _host.ObjectGetClass(entity);
        return new OutlineNode(entity, _host.EntityGetName(entity), className, children, FlagsOf(entity, className));
    }
}
