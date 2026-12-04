using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Tests.Graph;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class ProjectToolsTests
{
    const string Name = "application/config/name";

    readonly FakeScene _fake = new();
    readonly EditHistory _history = new(TimeProvider.System);
    readonly AiCatalogue _catalogue;

    public ProjectToolsTests()
    {
        _fake.ProjectName = "Space Ranger";
        _fake.SettingList.Add(new ProjectSetting(Name, 4, "Space Ranger") { Basic = true });
        _fake.SettingList.Add(new ProjectSetting("application/run/main_scene", 4, "res://field.oscn") { Basic = true });
        _fake.SettingList.Add(new ProjectSetting("display/window/size/width", 2, 1152L) { Basic = true, NeedsRestart = true });
        _fake.SettingList.Add(new ProjectSetting("physics/common/ticks", 2, 60L));
        _fake.SettingList.Add(new ProjectSetting("rendering/shadows/bias", 3, 0.5) { Default = 0.25 });
        _fake.SettingList.Add(new ProjectSetting("display/window/stretch", 21, "keep") { Basic = true });
        _fake.SettingList.Add(new ProjectSetting("display/window/fullscreen", 1, false));
        _fake.SettingList.Add(new ProjectSetting("rendering/environment/blob", 29, null));
        _catalogue = new AiCatalogue(new UndoableScene(_fake, _history), _history);
    }

    AiResult Call(string tool, string arguments = "{}") => _catalogue.Call(tool, JsonNode.Parse(arguments)!.AsObject());

    JsonObject Ok(string tool, string arguments = "{}")
    {
        var result = Call(tool, arguments);
        Assert.False(result.IsError, result.Content.ToJsonString());
        return result.Content.AsObject();
    }

    string Failure(string tool, string arguments, string code)
    {
        var result = Call(tool, arguments);
        Assert.True(result.IsError, "The call should have failed.");
        Assert.Equal(code, result.Content["error"]!.GetValue<string>());
        return result.Content["message"]!.GetValue<string>();
    }

    static IEnumerable<string> Names(JsonNode? list) => list!.AsArray().Select(item => item!["name"]!.GetValue<string>());

    [Fact]
    public void The_info_names_the_project_and_what_it_holds()
    {
        _fake.SceneFile = "res://field.oscn";
        _fake.Graphs["res://hero.ograph"] = FakeGraphSource.Sample();
        _fake.AutoloadList.Add(new Autoload("Game", "res://game.cs"));

        var info = Ok("project_info");

        Assert.Equal("Space Ranger", info["name"]!.GetValue<string>());
        Assert.Equal("res://field.oscn", info["open_scene"]!.GetValue<string>());
        Assert.Equal("res://field.oscn", info["main_scene"]!.GetValue<string>());
        Assert.Equal(["res://spin.cs", "res://enemies/slime.cs"], info["scripts"]!.AsArray().Select(path => path!.GetValue<string>()));
        Assert.Equal(["res://hero.ograph"], info["graph_scripts"]!.AsArray().Select(path => path!.GetValue<string>()));
        Assert.Equal("Game", info["autoloads"]![0]!["name"]!.GetValue<string>());
        Assert.Equal("res://game.cs", info["autoloads"]![0]!["path"]!.GetValue<string>());
        Assert.NotEmpty(info["engine_version"]!.GetValue<string>());
    }

    [Fact]
    public void The_info_lists_scene_files_and_leaves_the_folders_out()
    {
        _fake.ScenePaths.Add("res://levels/");

        var scenes = Ok("project_info")["scenes"]!.AsArray().Select(path => path!.GetValue<string>());

        Assert.Equal(["res://field.oscn", "res://levels/second.oscn"], scenes);
    }

    [Fact]
    public void The_info_has_no_open_scene_when_none_is_open()
    {
        Assert.Null(Ok("project_info")["open_scene"]);
    }

    [Fact]
    public void A_settings_list_shows_the_basic_ones_unless_asked_for_all()
    {
        var basic = Names(Ok("project_settings", """{"action":"list"}""")["settings"]).ToList();
        var all = Names(Ok("project_settings", """{"action":"list","all":true}""")["settings"]).ToList();

        Assert.Contains(Name, basic);
        Assert.DoesNotContain("physics/common/ticks", basic);
        Assert.Contains("physics/common/ticks", all);
    }

    [Fact]
    public void A_settings_list_narrows_by_a_part_of_the_name()
    {
        var found = Names(Ok("project_settings", """{"action":"list","all":true,"filter":"window"}""")["settings"]);

        Assert.Equal(["display/window/size/width", "display/window/stretch", "display/window/fullscreen"], found);
    }

    [Fact]
    public void A_settings_list_shows_type_value_default_and_restart()
    {
        var width = Ok("project_settings", """{"action":"get","name":"display/window/size/width"}""");
        var bias = Ok("project_settings", """{"action":"get","name":"rendering/shadows/bias"}""");

        Assert.Equal("Int", width["type"]!.GetValue<string>());
        Assert.Equal(1152L, width["value"]!.GetValue<long>());
        Assert.True(width["needs_restart"]!.GetValue<bool>());
        Assert.Equal(0.25, bias["default"]!.GetValue<double>());
    }

    [Fact]
    public void A_get_of_an_unknown_setting_is_not_found()
    {
        var message = Failure("project_settings", """{"action":"get","name":"nothing/here"}""", "not_found");

        Assert.Contains("filter", message);
    }

    [Theory]
    [InlineData(Name, "\"Star Ranger\"", "Star Ranger")]
    [InlineData("display/window/size/width", "1280", 1280L)]
    [InlineData("rendering/shadows/bias", "0.75", 0.75)]
    [InlineData("display/window/fullscreen", "true", true)]
    [InlineData("display/window/stretch", "\"fit\"", "fit")]
    [InlineData("physics/common/ticks", "\"90\"", 90L)]
    [InlineData("display/window/fullscreen", "\"true\"", true)]
    public void A_set_writes_the_value_in_the_kind_the_setting_has(string name, string value, object expected)
    {
        var set = Ok("project_settings", $$"""{"action":"set","name":"{{name}}","value":{{value}}}""");

        Assert.Equal((name, expected), _fake.SettingChanges.Single());
        Assert.Equal(name, set["name"]!.GetValue<string>());
    }

    [Fact]
    public void A_set_of_the_wrong_kind_names_the_setting_and_writes_nothing()
    {
        var message = Failure("project_settings", """{"action":"set","name":"physics/common/ticks","value":"fast"}""", "bad_argument");

        Assert.Contains("physics/common/ticks", message);
        Assert.Empty(_fake.SettingChanges);
    }

    [Fact]
    public void A_set_of_a_kind_the_tool_cannot_hold_is_refused()
    {
        var message = Failure("project_settings", """{"action":"set","name":"rendering/environment/blob","value":1}""", "bad_argument");

        Assert.Contains("cannot be set", message);
    }

    [Fact]
    public void A_set_needs_a_value()
    {
        Failure("project_settings", """{"action":"set","name":"physics/common/ticks"}""", "bad_argument");
    }

    [Fact]
    public void A_set_of_an_unknown_setting_is_not_found()
    {
        Failure("project_settings", """{"action":"set","name":"nothing/here","value":1}""", "not_found");
        Assert.Empty(_fake.SettingChanges);
    }

    [Fact]
    public void A_reset_takes_the_setting_back_to_its_default()
    {
        Ok("project_settings", """{"action":"reset","name":"rendering/shadows/bias"}""");

        Assert.Equal(("rendering/shadows/bias", null), _fake.SettingChanges.Single());
    }

    [Fact]
    public void A_setting_named_like_an_API_key_is_never_listed_read_set_or_reset()
    {
        _fake.SettingList.Add(new ProjectSetting("ai/key_claude", 4, "sk-ant-secret") { Basic = true, Default = "" });

        var listed = Ok("project_settings", """{"action":"list","all":true}""")["settings"]!.ToJsonString();
        var filtered = Ok("project_settings", """{"action":"list","filter":"key"}""")["settings"]!.ToJsonString();

        Assert.DoesNotContain("ai/key_claude", listed);
        Assert.DoesNotContain("sk-ant-secret", listed + filtered);
        foreach (var action in new[] { "get", "reset" })
        {
            Assert.DoesNotContain("sk-ant-secret", Failure("project_settings", $$"""{"action":"{{action}}","name":"ai/key_claude"}""", "not_found"));
        }

        Failure("project_settings", """{"action":"set","name":"ai/key_claude","value":"x"}""", "not_found");
        Assert.Empty(_fake.SettingChanges);
    }

    [Fact]
    public void A_game_setting_under_ai_that_is_not_a_key_name_still_works()
    {
        _fake.SettingList.Add(new ProjectSetting("ai/difficulty", 2, 3L));

        Assert.Equal(3L, Ok("project_settings", """{"action":"get","name":"ai/difficulty"}""")["value"]!.GetValue<long>());
    }

    [Fact]
    public void An_unknown_action_lists_the_actions()
    {
        var message = Failure("project_settings", """{"action":"wipe"}""", "bad_argument");

        Assert.Contains("list", message);
        Assert.Contains("reset", message);
    }

    [Fact]
    public void A_settings_file_that_cannot_be_read_is_an_io_error()
    {
        _fake.SettingFault = new IOException("project.orblit cannot be read.");

        Failure("project_settings", """{"action":"list"}""", "io");
    }

    [Fact]
    public void A_batch_refuses_a_change_to_the_settings()
    {
        var calls = """{"calls":[{"tool":"project_settings","args":{"action":"reset","name":"rendering/shadows/bias"}}]}""";

        Assert.Contains("project_settings", Failure("batch", calls, "refused"));
        Assert.Empty(_fake.SettingChanges);
    }
}
