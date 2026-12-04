using System.Text.Json.Nodes;
using Orblit.Editor.App.Shell;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Ai;

/// <summary>The tools that describe the project and read or change its settings in project.orblit.</summary>
internal sealed class ProjectTools(IEditorScene scene)
{
    const string MainSceneName = "application/run/main_scene";
    const int ListLimit = 200;
    const int Bool = 1;
    const int Int = 2;
    const int Float = 3;

    // A key is kept in the per-user settings and never in project.orblit. A setting with the name of one is left out of
    // every answer, so a key that someone wrote into the project by hand cannot leave through a reply.
    const string SecretPrefix = "ai/key_";

    public IEnumerable<AiTool> All() =>
    [
        new("project_info", "Describes the project: its name, open scene, main scene, scene files, scripts, graph scripts, autoloads and the engine version. Start here with a project you have not seen.", AiSchema.Of(), AiKind.Read, Info),
        new("project_settings", "Reads or changes project settings. list shows the basic ones, or every one with all, or those whose name holds filter. get shows one with its type, value and default. set writes a value of the kind the setting has. reset takes it back to its default. A change reaches project.orblit at once and is not an undo step.",
            AiSchema.Of(
                new AiArg("action", "string", "What to do.") { Choices = ["list", "get", "set", "reset"] },
                new AiArg("name", "string", "The setting's name, such as application/config/name, for get, set and reset.") { Optional = true },
                new AiArg("value", "string", "The new value, for set. A number or true or false is given as itself or as text.") { Optional = true },
                new AiArg("filter", "string", "Part of a setting's name, for list.") { Optional = true },
                new AiArg("all", "boolean", "List every setting and not only the basic ones, for list.") { Optional = true }),
            AiKind.File, Settings),
    ];

    JsonNode Info(ToolArgs args)
    {
        var info = new JsonObject { ["name"] = scene.ProjectName };
        if (scene.SceneFile.Length > 0)
        {
            info["open_scene"] = scene.SceneFile;
        }
        if (scene.Settings().FirstOrDefault(setting => setting.Name == MainSceneName)?.Value is string main)
        {
            info["main_scene"] = main;
        }
        info["scenes"] = Paths(scene.Scenes().Where(path => !path.EndsWith('/')));
        info["scripts"] = Paths(scene.Scripts());
        info["graph_scripts"] = Paths(scene.GraphScripts());
        info["autoloads"] = new JsonArray([.. scene.Autoloads().Select(load => (JsonNode)new JsonObject { ["name"] = load.Name, ["path"] = load.Path })]);
        info["engine_version"] = BottomBar.Version;
        return info;
    }

    JsonNode Settings(ToolArgs args)
    {
        var action = args.Text("action");
        return action switch
        {
            "list" => ListSettings(args),
            "get" => Shape(Setting(args.Text("name"))),
            "set" => SetSetting(args),
            "reset" => ResetSetting(args),
            _ => throw new AiToolException("bad_argument", $"There is no action {action}. The actions are list, get, set and reset."),
        };
    }

    JsonNode ListSettings(ToolArgs args)
    {
        var filter = args.Optional("filter");
        var all = args.Flag("all", false);
        var found = Visible()
            .Where(setting => filter is null ? all || setting.Basic : setting.Name.Contains(filter, StringComparison.OrdinalIgnoreCase))
            .ToList();
        return new JsonObject
        {
            ["total"] = found.Count,
            ["settings"] = new JsonArray([.. found.Take(ListLimit).Select(Shape)]),
        };
    }

    JsonNode SetSetting(ToolArgs args)
    {
        var setting = Setting(args.Text("name"));
        if (!PropertyJson.CanSet(setting.Type))
        {
            throw new AiToolException("bad_argument", $"{setting.Name} is a {VariantTypes.NameOf(setting.Type)} and cannot be set with this tool.");
        }
        var property = new EntityProperty("", "", setting.Name, setting.Type, setting.Value);
        var value = PropertyJson.FromJson(property, Typed(setting.Type, args.Raw("value")));
        scene.SetSetting(setting.Name, value);
        return new JsonObject { ["name"] = setting.Name, ["value"] = PropertyJson.ToJson(value), ["needs_restart"] = setting.NeedsRestart };
    }

    JsonNode ResetSetting(ToolArgs args)
    {
        var setting = Setting(args.Text("name"));
        scene.ResetSetting(setting.Name);
        return new JsonObject { ["name"] = setting.Name, ["reset"] = true, ["needs_restart"] = setting.NeedsRestart };
    }

    ProjectSetting Setting(string name) =>
        Visible().FirstOrDefault(setting => setting.Name == name)
        ?? throw new AiToolException("not_found", $"There is no setting {name}. project_settings with the action list and a filter finds names.");

    IEnumerable<ProjectSetting> Visible() => scene.Settings().Where(setting => !setting.Name.StartsWith(SecretPrefix, StringComparison.Ordinal));

    // A model told a value is text sends 1280 as "1280". A number or a flag is read back out of the text.
    static JsonNode? Typed(int type, JsonNode? given)
    {
        if (type is Bool or Int or Float && given is JsonValue value && value.TryGetValue<string>(out var text))
        {
            try
            {
                return JsonNode.Parse(text) is JsonValue parsed ? parsed : given;
            }
            catch (System.Text.Json.JsonException)
            {
                return given;
            }
        }
        return given;
    }

    static JsonObject Shape(ProjectSetting setting)
    {
        var shape = new JsonObject
        {
            ["name"] = setting.Name,
            ["type"] = VariantTypes.NameOf(setting.Type),
            ["value"] = PropertyJson.ToJson(setting.Value),
        };
        if (setting.Default is not null)
        {
            shape["default"] = PropertyJson.ToJson(setting.Default);
        }
        shape["basic"] = setting.Basic;
        shape["needs_restart"] = setting.NeedsRestart;
        return shape;
    }

    static JsonArray Paths(IEnumerable<string> paths) => new([.. paths.Select(path => (JsonNode)path)]);
}
