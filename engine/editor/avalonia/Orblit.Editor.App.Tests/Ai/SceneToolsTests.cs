using System.Numerics;
using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class SceneToolsTests
{
    readonly FakeScene _fake = new();
    readonly EditHistory _history = new(TimeProvider.System);
    readonly AiCatalogue _catalogue;

    public SceneToolsTests()
    {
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

    OutlineNode Named(string name) => _fake.Outline()!.Find(Handle(name))!;

    nint Handle(string name) => Flatten(_fake.Outline()!).First(node => node.Name == name).Handle;

    static IEnumerable<OutlineNode> Flatten(OutlineNode node) => node.Children.SelectMany(Flatten).Prepend(node);

    [Fact]
    public void The_outline_lists_every_entity_by_path_with_its_class()
    {
        var outline = Ok("scene_outline");

        var paths = outline["entities"]!.AsArray().Select(entity => entity!["path"]!.GetValue<string>());
        Assert.Equal([".", "Lamp", "Sound"], paths);
        Assert.Equal("Entity3D", outline["entities"]![1]!["class"]!.GetValue<string>());
    }

    [Fact]
    public void The_outline_names_the_script_of_an_entity_that_has_one()
    {
        _fake.Scripted[1] = "res://lamp.cs";

        var lamp = Ok("scene_outline")["entities"]![1]!;

        Assert.Equal("res://lamp.cs", lamp["script"]!.GetValue<string>());
    }

    [Fact]
    public void With_no_scene_open_a_tool_says_so()
    {
        var closed = new FakeScene { StartsEmpty = true };
        var history = new EditHistory(TimeProvider.System);
        var catalogue = new AiCatalogue(new UndoableScene(closed, history), history);

        var result = catalogue.Call("scene_outline", []);

        Assert.True(result.IsError);
        Assert.Equal("no_scene", result.Content["error"]!.GetValue<string>());
    }

    [Fact]
    public void An_unknown_tool_is_named_in_the_error()
    {
        Assert.Contains("entity_fly", Failure("entity_fly", "{}", "unknown_tool"));
    }

    [Fact]
    public void Adding_an_entity_answers_its_path_and_goes_in_under_the_parent()
    {
        var added = Ok("entity_add", """{"parent":"Lamp","class":"Camera3D","name":"Eye"}""");

        Assert.Equal("Lamp/Eye", added["path"]!.GetValue<string>());
        Assert.Equal("Camera3D", Named("Eye").ClassName);
        Assert.Equal(["Eye"], Named("Lamp").Children.Select(child => child.Name));
    }

    [Fact]
    public void Adding_with_no_parent_goes_under_the_scene_root()
    {
        Ok("entity_add", """{"class":"Marker3D","name":"Spot"}""");

        Assert.Contains(_fake.Outline()!.Children, child => child.Name == "Spot");
    }

    [Fact]
    public void A_bad_name_is_a_bad_argument()
    {
        Failure("entity_add", """{"class":"Marker3D","name":" "}""", "bad_argument");
    }

    [Fact]
    public void A_missing_argument_is_named()
    {
        Assert.Contains("class", Failure("entity_add", """{"name":"Spot"}""", "bad_argument"));
    }

    [Fact]
    public void An_argument_of_the_wrong_json_kind_is_named()
    {
        Assert.Contains("name", Failure("entity_add", """{"class":"Marker3D","name":7}""", "bad_argument"));
    }

    [Fact]
    public void Setting_a_vector_turns_an_array_into_a_vector_and_reads_it_back()
    {
        var set = Ok("entity_set", """{"path":"Lamp","values":{"position":[1,2.5,-3]}}""");

        Assert.Equal(new Vector3(1, 2.5f, -3), _fake.PropertyValues[(1, "position")]);
        Assert.Equal(2.5f, set["values"]!["position"]![1]!.GetValue<float>());
    }

    [Fact]
    public void Setting_a_colour_takes_four_numbers()
    {
        Ok("entity_add", """{"class":"DirectionalLight3D","name":"Sun"}""");

        Ok("entity_set", """{"path":"Sun","values":{"light_color":[1,0.5,0,1]}}""");

        Assert.Equal(new Vector4(1, 0.5f, 0, 1), _fake.PropertyValues[(Handle("Sun"), "light_color")]);
    }

    [Fact]
    public void Setting_turns_a_json_number_into_the_kind_the_property_has()
    {
        Ok("entity_add", """{"class":"Camera3D","name":"Eye"}""");

        Ok("entity_set", """{"path":"Eye","values":{"fov":90,"current":true,"projection":1}}""");

        var eye = Handle("Eye");
        Assert.Equal(90.0, _fake.PropertyValues[(eye, "fov")]);
        Assert.Equal(true, _fake.PropertyValues[(eye, "current")]);
        Assert.Equal(1L, _fake.PropertyValues[(eye, "projection")]);
    }

    [Theory]
    [InlineData("""{"position":"up"}""", "position")]
    [InlineData("""{"position":[1,2]}""", "Vector3")]
    [InlineData("""{"position":[1,"b",3]}""", "[x, y, z]")]
    [InlineData("""{"visible":1}""", "visible")]
    [InlineData("""{"run_mode":1.5}""", "whole number")]
    public void A_value_of_the_wrong_kind_names_the_property_and_what_it_takes(string values, string expected)
    {
        var message = Failure("entity_set", $$"""{"path":"Lamp","values":{{values}}}""", "bad_argument");

        Assert.Contains(expected, message);
    }

    [Fact]
    public void A_property_the_entity_lacks_is_a_bad_argument()
    {
        Assert.Contains("fov", Failure("entity_set", """{"path":"Lamp","values":{"fov":90}}""", "bad_argument"));
    }

    [Fact]
    public void A_property_of_a_kind_that_cannot_be_set_says_so()
    {
        Ok("entity_add", """{"class":"Camera3D","name":"Eye"}""");

        var message = Failure("entity_set", """{"path":"Eye","values":{"environment":"x"}}""", "bad_argument");

        Assert.Contains("environment", message);
        Assert.Contains("Object", message);
    }

    [Fact]
    public void Nothing_is_set_when_one_value_is_wrong()
    {
        Failure("entity_set", """{"path":"Lamp","values":{"position":[1,2,3],"visible":"no"}}""", "bad_argument");

        Assert.Empty(_fake.PropertyValues);
    }

    [Fact]
    public void Getting_an_entity_lists_its_class_script_properties_and_signals()
    {
        _fake.Scripted[1] = "res://lamp.cs";

        var lamp = Ok("entity_get", """{"path":"Lamp"}""");

        Assert.Equal("Entity3D", lamp["class"]!.GetValue<string>());
        Assert.Equal("res://lamp.cs", lamp["script"]!.GetValue<string>());
        var position = lamp["properties"]!.AsArray().Single(property => property!["name"]!.GetValue<string>() == "position")!;
        Assert.Equal("Vector3", position["type"]!.GetValue<string>());
        Assert.Equal(3, position["value"]!.AsArray().Count);
        Assert.Contains(lamp["signals"]!.AsArray(), signal => signal!["name"]!.GetValue<string>() == "visibility_changed");
    }

    [Fact]
    public void Getting_an_enum_property_gives_its_choices()
    {
        var lamp = Ok("entity_get", """{"path":"Lamp"}""");

        var runMode = lamp["properties"]!.AsArray().Single(property => property!["name"]!.GetValue<string>() == "run_mode")!;
        Assert.Contains("Pausable", runMode["hint"]!.GetValue<string>());
    }

    [Fact]
    public void A_missing_path_lists_the_siblings_that_exist()
    {
        var message = Failure("entity_get", """{"path":"Missing"}""", "not_found");

        Assert.Contains("Lamp, Sound", message);
    }

    [Fact]
    public void Moving_under_another_parent_answers_the_new_path_and_keeps_the_transform_by_default()
    {
        var moved = Ok("entity_move", """{"path":"Sound","parent":"Lamp"}""");

        Assert.Equal("Lamp/Sound", moved["path"]!.GetValue<string>());
        Assert.Equal(["Sound"], Named("Lamp").Children.Select(child => child.Name));
        Assert.True(_fake.KeptGlobal);
    }

    [Fact]
    public void Moving_can_leave_the_transform_local()
    {
        Ok("entity_move", """{"path":"Sound","parent":"Lamp","keep_global":false}""");

        Assert.False(_fake.KeptGlobal);
    }

    [Fact]
    public void Moving_to_an_index_orders_the_entity_among_its_siblings()
    {
        Ok("entity_move", """{"path":"Sound","index":0}""");

        Assert.Equal(["Sound", "Lamp"], _fake.Outline()!.Children.Select(child => child.Name));
    }

    [Fact]
    public void Moving_with_no_parent_and_no_index_is_a_bad_argument()
    {
        Failure("entity_move", """{"path":"Sound"}""", "bad_argument");
    }

    [Fact]
    public void Moving_an_entity_under_itself_is_refused_with_the_engines_words()
    {
        Ok("entity_add", """{"parent":"Lamp","class":"Marker3D","name":"Tip"}""");

        var message = Failure("entity_move", """{"path":"Lamp","parent":"Lamp/Tip"}""", "refused");

        Assert.Contains("under itself", message);
    }

    [Fact]
    public void Renaming_answers_the_new_path()
    {
        var renamed = Ok("entity_rename", """{"path":"Lamp","name":"Torch"}""");

        Assert.Equal("Torch", renamed["path"]!.GetValue<string>());
    }

    [Fact]
    public void Removing_takes_the_entity_out_and_the_root_cannot_go()
    {
        Ok("entity_remove", """{"path":"Sound"}""");

        Assert.DoesNotContain(_fake.Outline()!.Children, child => child.Name == "Sound");
        Failure("entity_remove", """{"path":"."}""", "refused");
    }

    [Fact]
    public void Duplicating_answers_the_path_of_the_copy()
    {
        var copy = Ok("entity_duplicate", """{"path":"Lamp"}""");

        Assert.Equal("Lamp2", copy["path"]!.GetValue<string>());
    }

    [Fact]
    public void Instancing_a_scene_adds_it_under_the_parent()
    {
        var placed = Ok("entity_instance", """{"parent":".","scene":"res://levels/second.oscn"}""");

        Assert.Equal("second", placed["path"]!.GetValue<string>());
        Assert.Equal(("res://levels/second.oscn"), _fake.Instanced.Single().Path);
    }

    [Fact]
    public void A_script_is_attached_and_an_empty_one_clears_it()
    {
        Ok("entity_script", """{"path":"Lamp","script":"res://lamp.cs"}""");
        Assert.Equal("res://lamp.cs", _fake.Scripted[1]);

        Ok("entity_script", """{"path":"Lamp","script":""}""");
        Assert.False(_fake.Scripted.ContainsKey(1));
    }

    [Fact]
    public void A_script_the_engine_cannot_load_is_an_io_error()
    {
        var failing = new FakeScene { AttachFails = true };
        var history = new EditHistory(TimeProvider.System);
        var catalogue = new AiCatalogue(new UndoableScene(failing, history), history);

        var result = catalogue.Call("entity_script", JsonNode.Parse("""{"path":"Lamp","script":"res://x.cs"}""")!.AsObject());

        Assert.Equal("io", result.Content["error"]!.GetValue<string>());
        Assert.Empty(history.Steps);
    }

    [Fact]
    public void A_signal_is_connected_by_paths_and_taken_apart_again()
    {
        Ok("signal_connect", """{"path":"Lamp","signal":"visibility_changed","target":"Sound","method":"OnShown"}""");
        Assert.Equal([(1L, "visibility_changed", 2L, "OnShown")], _fake.Links.Select(link => ((long)link.Entity, link.Signal, (long)link.Target, link.Method)));

        Ok("signal_disconnect", """{"path":"Lamp","signal":"visibility_changed","target":"Sound","method":"OnShown"}""");
        Assert.Empty(_fake.Links);
    }

    [Fact]
    public void Classes_lists_what_can_be_added()
    {
        var classes = Ok("classes")["classes"]!.AsArray().Select(name => name!.GetValue<string>());

        Assert.Contains("Camera3D", classes);
        Assert.Contains("Entity2D", classes);
    }

    [Fact]
    public void Opening_a_scene_replaces_the_open_one_and_drops_its_history()
    {
        Ok("entity_rename", """{"path":"Lamp","name":"Torch"}""");

        Ok("scene_open", """{"scene":"res://levels/second.oscn"}""");

        Assert.Equal(["res://levels/second.oscn"], _fake.Opened);
        Assert.Empty(_history.Steps);
    }

    [Fact]
    public void Creating_a_scene_makes_a_file_with_one_root()
    {
        Ok("scene_create", """{"scene":"res://hud.oscn","class":"Entity2D"}""");

        Assert.Equal(("res://hud.oscn", "Entity2D"), _fake.Created.Single());
    }

    [Fact]
    public void Creating_a_scene_that_exists_is_refused()
    {
        Failure("scene_create", """{"scene":"res://field.oscn","class":"Entity3D"}""", "refused");
    }

    [Fact]
    public void Saving_writes_the_scene_and_a_failed_save_is_an_io_error()
    {
        Ok("scene_save");
        Assert.Equal(1, _fake.Saves);

        _fake.SaveFails = true;
        Assert.Contains("could not save", Failure("scene_save", "{}", "io"));
    }

    [Fact]
    public void Each_call_that_changes_the_scene_is_one_undo_step_labelled_with_the_tool()
    {
        Ok("entity_add", """{"class":"Marker3D","name":"A"}""");
        Ok("entity_set", """{"path":"Lamp","values":{"position":[1,2,3],"visible":false}}""");

        Assert.Equal(["AI: entity_add", "AI: entity_set"], _history.Steps.Select(step => step.Label));
        _history.GoTo(1);
        Assert.DoesNotContain(_fake.PropertyValues, value => value.Key.Item2 == "position" && value.Value is Vector3 v && v == new Vector3(1, 2, 3));
        _history.GoTo(0);
        Assert.DoesNotContain(_fake.Outline()!.Children, child => child.Name == "A");
    }

    [Fact]
    public void A_call_that_only_reads_adds_no_step()
    {
        Ok("scene_outline");
        Ok("entity_get", """{"path":"Lamp"}""");

        Assert.Empty(_history.Steps);
    }

    [Fact]
    public void A_call_that_fails_leaves_no_step_and_no_trace()
    {
        Failure("entity_add", """{"parent":"Nowhere","class":"Marker3D","name":"A"}""", "not_found");

        Assert.Empty(_history.Steps);
        Assert.False(_history.CanRedo);
    }

    [Fact]
    public void A_part_of_a_placed_scene_cannot_be_given_a_place_among_siblings()
    {
        _fake.Bring(Handle("Lamp"));

        var message = Failure("entity_move", """{"path":"Lamp","index":0}""", "refused");

        Assert.Contains("placed scene", message);
    }

    [Fact]
    public void A_batch_refuses_a_tool_that_runs_apart_from_the_editor()
    {
        var message = Failure("batch", """{"calls":[{"tool":"script_check","args":{}}]}""", "refused");

        Assert.Contains("script_check", message);
    }

    [Fact]
    public void A_closed_catalogue_refuses_every_call()
    {
        _catalogue.Dispose();

        var message = Failure("entity_add", """{"class":"Marker3D","name":"Late"}""", "refused");

        Assert.Contains("closing", message);
        Assert.DoesNotContain(Flatten(_fake.Outline()!), node => node.Name == "Late");
    }

    [Fact]
    public void A_batch_is_one_undo_step()
    {
        var batch = Ok("batch", """
            {"calls":[
              {"tool":"entity_add","args":{"class":"Marker3D","name":"A"}},
              {"tool":"entity_add","args":{"parent":"A","class":"Marker3D","name":"B"}},
              {"tool":"entity_set","args":{"path":"A/B","values":{"position":[0,1,0]}}}
            ]}
            """);

        Assert.Equal(3, batch["results"]!.AsArray().Count);
        Assert.Equal("A/B", batch["results"]![1]!["result"]!["path"]!.GetValue<string>());
        Assert.Equal(["AI: batch"], _history.Steps.Select(step => step.Label));
        _history.GoTo(0);
        Assert.DoesNotContain(_fake.Outline()!.Children, child => child.Name == "A");
    }

    [Fact]
    public void A_batch_that_fails_halfway_takes_every_call_back_and_names_the_one_that_failed()
    {
        var message = Failure("batch", """
            {"calls":[
              {"tool":"entity_add","args":{"class":"Marker3D","name":"A"}},
              {"tool":"entity_rename","args":{"path":"Lamp","name":"Torch"}},
              {"tool":"entity_set","args":{"path":"Nowhere","values":{"position":[0,0,0]}}}
            ]}
            """, "not_found");

        Assert.Contains("Call 3", message);
        Assert.Contains("entity_set", message);
        Assert.Equal(["Lamp", "Sound"], _fake.Outline()!.Children.Select(child => child.Name));
        Assert.Empty(_history.Steps);
        Assert.Single(_fake.Destroyed);
    }

    [Theory]
    [InlineData("scene_save")]
    [InlineData("scene_open")]
    [InlineData("scene_create")]
    [InlineData("batch")]
    public void A_batch_refuses_a_call_it_cannot_take_back(string tool)
    {
        var message = Failure("batch", $$$"""{"calls":[{"tool":"{{{tool}}}","args":{}}]}""", "refused");

        Assert.Contains(tool, message);
        Assert.Equal(0, _fake.Saves);
    }

    [Fact]
    public void A_batch_with_an_unknown_tool_names_it()
    {
        Assert.Contains("entity_fly", Failure("batch", """{"calls":[{"tool":"entity_fly"}]}""", "unknown_tool"));
    }

    [Fact]
    public void Every_tool_has_a_description_and_an_object_schema_that_names_no_handle()
    {
        foreach (var tool in _catalogue.Tools)
        {
            Assert.False(string.IsNullOrWhiteSpace(tool.Description), tool.Name);
            Assert.Equal("object", tool.Schema["type"]!.GetValue<string>());
            foreach (var property in tool.Schema["properties"]!.AsObject())
            {
                Assert.DoesNotContain("handle", property.Key, StringComparison.OrdinalIgnoreCase);
                Assert.False(string.IsNullOrWhiteSpace(property.Value!["description"]!.GetValue<string>()), $"{tool.Name}.{property.Key}");
            }
        }
    }

    [Fact]
    public void The_catalogue_offers_every_scene_tool_once()
    {
        string[] expected =
        [
            "scene_outline", "scene_open", "scene_create", "scene_save", "entity_get", "entity_add", "entity_set",
            "entity_move", "entity_rename", "entity_remove", "entity_duplicate", "entity_instance", "entity_script",
            "signal_connect", "signal_disconnect", "classes", "batch",
        ];

        var offered = _catalogue.Tools.Select(tool => tool.Name).ToList();

        Assert.All(expected, name => Assert.Equal(1, offered.Count(offer => offer == name)));
        Assert.Equal(offered.Count, offered.Distinct().Count());
    }
}
