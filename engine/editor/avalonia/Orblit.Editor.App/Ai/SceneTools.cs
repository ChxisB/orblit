using System.Text.Json.Nodes;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// The tools that read and change the open scene, 2D or 3D. An entity is named by its path from the scene root and
/// never by a handle. The catalogue makes each edit one undo step.
/// </summary>
// The tools take the window's whole scene and not a narrow copy of it: the three front ends share one catalogue
// over one scene, and a copy would have to repeat every member the graph and script tools add.
internal sealed class SceneTools(IEditorScene scene)
{
    const string PathHelp = "The entity's path from the scene root, such as Field/Lamp. A dot is the root.";
    const string SceneHelp = "A scene file path under res://, ending in .oscn.";

    static readonly AiArg s_path = new("path", "string", PathHelp);
    static readonly AiArg s_parent = new("parent", "string", "The path of the parent. The scene root when left out.") { Optional = true };

    public IEnumerable<AiTool> All() =>
    [
        new("scene_outline", "Lists every entity of the open scene with its path, class and script. Start here to see what the scene holds.", AiSchema.Of(), AiKind.Read, Outline),
        new("scene_open", "Opens a scene file. The undo history of the scene that was open is dropped.", AiSchema.Of(new AiArg("scene", "string", SceneHelp)), AiKind.File, Open),
        new("scene_create", "Writes a new scene file with one root entity and opens it. Use an Entity3D root for a 3D scene and an Entity2D root for a 2D one.", AiSchema.Of(new AiArg("scene", "string", SceneHelp), new AiArg("class", "string", "The class of the root entity.")), AiKind.File, Create),
        new("scene_save", "Saves the open scene to its file. Call it when the changes should reach the disk.", AiSchema.Of(), AiKind.File, Save),
        new("entity_get", "Reads one entity: its class, script, children, properties with their types and values, and signals with their connections. A property that is not settable says so.", AiSchema.Of(s_path), AiKind.Read, Get),
        new("entity_add", "Adds a new entity of a class under a parent and answers its path. The classes tool lists what can be added.", AiSchema.Of(s_parent, new AiArg("class", "string", "The class to add, such as Camera3D or ColorRect."), new AiArg("name", "string", "The new entity's name.")), AiKind.Edit, Add),
        new("entity_set", "Sets properties of an entity. A vector is an array such as [1, 2, 3]. A colour is [r, g, b, a] with each part from 0 to 1. Nothing is set when one value is wrong. Answers the values as the engine holds them.", AiSchema.Of(s_path, new AiArg("values", "object", "Property names mapped to values, such as {\"position\": [0, 1, 0], \"visible\": true}.")), AiKind.Edit, Set),
        new("entity_move", "Moves an entity under another parent, to a place among its siblings, or both. It keeps the place it is drawn at unless keep_global is false.", AiSchema.Of(s_path, s_parent with { Description = "The path of the new parent. Leave it out to keep the parent." }, new AiArg("index", "integer", "The place among the siblings, counting from 0.") { Optional = true }, new AiArg("keep_global", "boolean", "Whether the entity stays where it is drawn. True when left out.") { Optional = true }), AiKind.Edit, Move),
        new("entity_rename", "Renames an entity and answers its new path.", AiSchema.Of(s_path, new AiArg("name", "string", "The new name.")), AiKind.Edit, Rename),
        new("entity_remove", "Takes an entity and everything under it out of the scene. Undo brings it back. The scene root cannot be removed.", AiSchema.Of(s_path), AiKind.Edit, Remove),
        new("entity_duplicate", "Copies an entity with everything under it, right after the original, and answers the path of the copy.", AiSchema.Of(s_path), AiKind.Edit, Duplicate),
        new("entity_instance", "Adds another scene file under a parent as a placed scene and not a copy, and answers its path.", AiSchema.Of(s_parent, new AiArg("scene", "string", SceneHelp)), AiKind.Edit, Instance),
        new("entity_script", "Attaches a C# script or a graph script to an entity. An empty script clears it.", AiSchema.Of(s_path, new AiArg("script", "string", "A script path under res://, or an empty string to clear.")), AiKind.Edit, Script),
        new("signal_connect", "Connects a signal of an entity to a method on another entity. The connection is saved with the scene.", AiSchema.Of(LinkArgs()), AiKind.Edit, Connect),
        new("signal_disconnect", "Removes a saved connection of a signal.", AiSchema.Of(LinkArgs()), AiKind.Edit, Disconnect),
        new("classes", "Lists the classes entity_add can create.", AiSchema.Of(), AiKind.Read, Classes),
    ];

    static AiArg[] LinkArgs() =>
    [
        new("path", "string", "The path of the entity that has the signal."),
        new("signal", "string", "The signal's name."),
        new("target", "string", "The path of the entity that receives it."),
        new("method", "string", "The method to call on the target."),
    ];

    JsonNode Outline(ToolArgs args)
    {
        var root = Root();
        var entities = new JsonArray();
        Walk(root, EntityPaths.Root, entities);
        return new JsonObject { ["scene"] = scene.SceneFile, ["entities"] = entities };
    }

    void Walk(OutlineNode node, string path, JsonArray into)
    {
        var entity = new JsonObject { ["path"] = path, ["class"] = node.ClassName };
        if (scene.ScriptOf(node.Handle) is { } script)
        {
            entity["script"] = script;
        }
        into.Add(entity);
        foreach (var child in node.Children)
        {
            Walk(child, EntityPaths.Child(path, child.Name), into);
        }
    }

    JsonNode Open(ToolArgs args)
    {
        var file = args.Text("scene");
        scene.Open(file);
        return new JsonObject { ["scene"] = file };
    }

    JsonNode Create(ToolArgs args)
    {
        var file = args.Text("scene");
        scene.Create(file, args.Text("class"));
        return new JsonObject { ["scene"] = file };
    }

    JsonNode Save(ToolArgs args)
    {
        Root();
        scene.Save();
        return new JsonObject { ["saved"] = scene.SceneFile };
    }

    JsonNode Get(ToolArgs args)
    {
        var root = Root();
        var path = args.Text("path");
        var node = EntityPaths.Find(root, path);
        return new JsonObject
        {
            ["path"] = path,
            ["class"] = node.ClassName,
            ["script"] = scene.ScriptOf(node.Handle),
            ["children"] = new JsonArray([.. node.Children.Select(child => (JsonNode)child.Name)]),
            ["properties"] = new JsonArray([.. scene.PropertiesOf(node.Handle).Select(Property)]),
            ["signals"] = new JsonArray([.. scene.SignalsOf(node.Handle).Select(signal => Signal(root, signal))]),
        };
    }

    static JsonNode Property(EntityProperty property)
    {
        var json = new JsonObject
        {
            ["name"] = property.Name,
            ["type"] = VariantTypes.NameOf(property.Type),
            ["value"] = PropertyJson.ToJson(property.Value),
        };
        if (property.HintString.Length > 0)
        {
            json["hint"] = property.HintString;
        }
        if (!PropertyJson.CanSet(property.Type))
        {
            json["settable"] = false;
        }
        return json;
    }

    static JsonNode Signal(OutlineNode root, EntitySignal signal)
    {
        var json = new JsonObject
        {
            ["name"] = signal.Name,
            ["arguments"] = new JsonArray([.. signal.Arguments.Select(argument => (JsonNode)argument)]),
        };
        if (signal.Links.Count > 0)
        {
            json["links"] = new JsonArray([.. signal.Links.Select(link => (JsonNode)new JsonObject
            {
                ["target"] = TargetPath(root, link.Target),
                ["method"] = link.Method,
            })]);
        }
        return json;
    }

    static string TargetPath(OutlineNode root, nint target) =>
        root.PathTo(target).Count == 0 ? "(outside the scene)" : EntityPaths.Of(root, target);

    JsonNode Add(ToolArgs args)
    {
        var parent = EntityPaths.Resolve(Root(), args.Optional("parent") ?? EntityPaths.Root);
        return PathOf(scene.AddChild(parent, args.Text("class"), args.Text("name")));
    }

    // Every value is checked before the first is set, so a wrong one leaves the entity as it was.
    JsonNode Set(ToolArgs args)
    {
        var path = args.Text("path");
        var entity = EntityPaths.Resolve(Root(), path);
        var changes = Parse(entity, path, args.Object("values"));
        foreach (var (property, value) in changes)
        {
            scene.SetProperty(entity, property.Name, value);
        }
        var names = changes.Select(change => change.Property.Name).ToHashSet();
        var now = new JsonObject();
        foreach (var property in scene.PropertiesOf(entity).Where(each => names.Contains(each.Name)))
        {
            now[property.Name] = PropertyJson.ToJson(property.Value);
        }
        return new JsonObject { ["path"] = path, ["values"] = now };
    }

    List<(EntityProperty Property, object Value)> Parse(nint entity, string path, JsonObject values)
    {
        var properties = scene.PropertiesOf(entity);
        return [.. values.Select(pair =>
        {
            var property = properties.FirstOrDefault(each => each.Name == pair.Key)
                ?? throw new AiToolException("bad_argument", $"{path} has no property {pair.Key}. entity_get lists its properties.");
            return (property, PropertyJson.FromJson(property, pair.Value));
        })];
    }

    JsonNode Move(ToolArgs args)
    {
        var entity = EntityPaths.Resolve(Root(), args.Text("path"));
        var parent = args.Optional("parent");
        var index = args.Whole("index");
        if (parent is null && index is null)
        {
            throw new AiToolException("bad_argument", "Give a parent, an index or both.");
        }
        if (parent is not null)
        {
            scene.Reparent(entity, EntityPaths.Resolve(Root(), parent), args.Flag("keep_global", true));
        }
        if (index is { } place)
        {
            Order(entity, place);
        }
        return PathOf(entity);
    }

    void Order(nint entity, int index)
    {
        var way = Root().PathTo(entity);
        if (way.Count < 2)
        {
            throw new AiToolException("refused", "The scene root cannot be moved.");
        }
        var own = way[^2].OwnChildren();
        var at = own.FindIndex(child => child.Handle == entity);
        if (at < 0)
        {
            throw new AiToolException("refused", "A part of a placed scene cannot be reordered. Reorder it in the scene that holds it.");
        }
        scene.MoveWithinParent(entity, Math.Clamp(index, 0, own.Count - 1) - at);
    }

    JsonNode Rename(ToolArgs args)
    {
        var entity = EntityPaths.Resolve(Root(), args.Text("path"));
        scene.Rename(entity, args.Text("name"));
        return PathOf(entity);
    }

    JsonNode Remove(ToolArgs args)
    {
        var path = args.Text("path");
        scene.Detach(EntityPaths.Resolve(Root(), path));
        return new JsonObject { ["removed"] = path };
    }

    JsonNode Duplicate(ToolArgs args) => PathOf(scene.Duplicate(EntityPaths.Resolve(Root(), args.Text("path"))));

    JsonNode Instance(ToolArgs args)
    {
        var parent = EntityPaths.Resolve(Root(), args.Optional("parent") ?? EntityPaths.Root);
        return PathOf(scene.Instance(parent, args.Text("scene")));
    }

    JsonNode Script(ToolArgs args)
    {
        var path = args.Text("path");
        var entity = EntityPaths.Resolve(Root(), path);
        var script = args.Text("script");
        if (script.Length == 0)
        {
            scene.ClearScript(entity);
        }
        else
        {
            scene.AttachScript(entity, script);
        }
        return new JsonObject { ["path"] = path, ["script"] = script };
    }

    JsonNode Connect(ToolArgs args) => Link(args, scene.Connect);

    JsonNode Disconnect(ToolArgs args) => Link(args, scene.Disconnect);

    JsonNode Link(ToolArgs args, Action<nint, string, nint, string> change)
    {
        var root = Root();
        var signal = args.Text("signal");
        var method = args.Text("method");
        change(EntityPaths.Resolve(root, args.Text("path")), signal, EntityPaths.Resolve(root, args.Text("target")), method);
        return new JsonObject { ["path"] = args.Text("path"), ["signal"] = signal, ["target"] = args.Text("target"), ["method"] = method };
    }

    JsonNode Classes(ToolArgs args) => new JsonObject { ["classes"] = new JsonArray([.. scene.AddableClasses().Select(name => (JsonNode)name)]) };

    JsonObject PathOf(nint entity) => new() { ["path"] = EntityPaths.Of(Root(), entity) };

    OutlineNode Root() => scene.Outline()
        ?? throw new AiToolException("no_scene", "No scene is open. Call scene_open or scene_create first.");
}
