using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Tests.Graph;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class GraphToolsTests
{
    const string Path = "res://hero.ograph";

    readonly FakeScene _fake = new();
    readonly FakeGraphSource _graph = FakeGraphSource.Sample();
    readonly EditHistory _history = new(TimeProvider.System);
    readonly AiCatalogue _catalogue;

    public GraphToolsTests()
    {
        _fake.Graphs[Path] = _graph;
        _catalogue = new AiCatalogue(new UndoableScene(_fake, _history), _history);
    }

    AiResult Call(string tool, string arguments) => _catalogue.Call(tool, JsonNode.Parse(arguments)!.AsObject());

    JsonObject Ok(string tool, string arguments)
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

    JsonObject Step(string arguments) => Ok("graph_step", WithPath(arguments));

    JsonObject Wire(string arguments) => Ok("graph_wire", WithPath(arguments));

    JsonObject Read(string arguments = "{}") => Ok("graph_read", WithPath(arguments));

    static string WithPath(string arguments)
    {
        var json = JsonNode.Parse(arguments)!.AsObject();
        json["path"] = Path;
        return json.ToJsonString();
    }

    [Fact]
    public void The_list_names_every_graph_script_of_the_project()
    {
        var graphs = Ok("graph_list", "{}")["graphs"]!.AsArray().Select(graph => graph!.GetValue<string>());

        Assert.Equal([Path], graphs);
    }

    [Fact]
    public void A_host_that_keeps_scripts_open_is_asked_for_each_script_and_never_loses_it_to_the_catalogue()
    {
        var asked = new List<string>();
        var shared = new AiCatalogue(new UndoableScene(_fake, _history), _history, new AiHost
        {
            OpenGraph = path =>
            {
                asked.Add(path);
                return _graph;
            },
        });

        shared.Call("graph_read", JsonNode.Parse(WithPath("{}"))!.AsObject());
        shared.Call("graph_check", JsonNode.Parse(WithPath("{}"))!.AsObject());
        shared.Dispose();

        Assert.Equal([Path, Path], asked);
        Assert.False(_graph.Disposed);
    }

    [Fact]
    public void A_script_the_catalogue_opened_itself_is_dropped_with_the_catalogue()
    {
        Read();

        _catalogue.Dispose();

        Assert.True(_graph.Disposed);
    }

    [Fact]
    public void A_created_graph_script_shows_in_the_list()
    {
        Ok("graph_create", """{"path":"res://enemy.ograph","base_type":"Entity3D"}""");

        Assert.Contains("res://enemy.ograph", Ok("graph_list", "{}")["graphs"]!.AsArray().Select(graph => graph!.GetValue<string>()));
    }

    [Fact]
    public void Reading_a_script_lists_its_declarations_and_its_functions_with_their_step_counts()
    {
        _graph.AddVariable("health", 3);
        _graph.AddSignal("died");

        var document = Read();

        Assert.Equal("Float", document["variables"]![0]!["type"]!.GetValue<string>());
        Assert.Equal("died", document["signals"]![0]!["name"]!.GetValue<string>());
        Assert.Equal("main", document["functions"]![0]!["name"]!.GetValue<string>());
        Assert.Equal(3, document["functions"]![0]!["steps"]!.GetValue<int>());
    }

    [Fact]
    public void Reading_one_function_gives_its_steps_with_named_ports_and_its_wires()
    {
        var function = Read("""{"function":"main"}""")["function"]!;

        var branch = function["steps"]![1]!;
        Assert.Equal("branch", branch["kind"]!.GetValue<string>());
        Assert.Equal("condition", branch["inputs"]![1]!["name"]!.GetValue<string>());
        Assert.Equal("Bool", branch["inputs"]![1]!["type"]!.GetValue<string>());
        Assert.Equal("flow", branch["inputs"]![0]!["sort"]!.GetValue<string>());
        Assert.Equal("false", branch["parameters"]!["condition"]!.GetValue<string>());
        Assert.Equal(2, function["wires"]!.AsArray().Count);
        Assert.Equal(2, function["wires"]![0]!["to_step"]!.GetValue<int>());
    }

    [Fact]
    public void Reading_a_function_the_script_lacks_lists_the_ones_it_has()
    {
        var message = Failure("graph_read", $$"""{"path":"{{Path}}","function":"spin"}""", "not_found");

        Assert.Contains("main", message);
    }

    [Fact]
    public void Reading_a_script_that_cannot_be_opened_is_an_io_error()
    {
        Assert.Contains("res://nope.ograph", Failure("graph_read", """{"path":"res://nope.ograph"}""", "io"));
    }

    [Fact]
    public void Adding_a_step_gives_it_a_fresh_id_and_the_ports_to_wire()
    {
        var step = Step("""{"action":"add","kind":"print"}""")["step"]!;

        Assert.Equal(4, step["id"]!.GetValue<int>());
        Assert.Equal("print", step["kind"]!.GetValue<string>());
        Assert.Equal("then", step["outputs"]![0]!["name"]!.GetValue<string>());
        Assert.Equal(4, _graph.Function!.Steps.Count);
    }

    [Fact]
    public void A_step_with_no_place_given_goes_to_the_right_of_the_others()
    {
        var step = Step("""{"action":"add","kind":"print"}""")["step"]!;

        Assert.True(step["x"]!.GetValue<double>() > 520);
    }

    [Fact]
    public void A_step_can_be_added_with_its_parameters_in_one_call()
    {
        Step("""{"action":"add","kind":"branch","x":10,"y":20,"parameters":{"condition":"true"}}""");

        var added = _graph.Function!.Steps[^1];
        Assert.Equal("true", added.Parameters["condition"]);
        Assert.Equal((10, 20), (added.X, added.Y));
    }

    [Fact]
    public void A_step_that_fails_after_it_was_added_is_taken_back_and_leaves_no_history()
    {
        var message = Failure("graph_step", WithPath("""{"action":"add","kind":"print","parameters":{"text":{"a":1}}}"""), "bad_argument");

        Assert.Contains("text", message);
        Assert.Equal(3, _graph.Function!.Steps.Count);
        Assert.False(_graph.History.CanUndo);
    }

    [Fact]
    public void Plain_text_set_on_a_parameter_that_holds_text_is_quoted_for_the_engine()
    {
        Step("""{"action":"set","id":3,"parameter":"text","value":"hello \"you\""}""");

        Assert.Equal("\"hello \\\"you\\\"\"", _graph.Function!.Steps[2].Parameters["text"]);
    }

    [Fact]
    public void Plain_text_given_when_a_step_is_added_is_quoted_like_text_given_later()
    {
        var added = Step("""{"action":"add","kind":"print","parameters":{"text":"hello"}}""");

        var step = _graph.Function!.Steps.Single(step => step.Id == added["step"]!["id"]!.GetValue<int>());
        Assert.Equal("\"hello\"", step.Parameters["text"]);
    }

    [Fact]
    public void Text_that_is_already_quoted_is_not_quoted_again()
    {
        Step("""{"action":"set","id":3,"parameter":"text","value":"\"bye\""}""");

        Assert.Equal("\"bye\"", _graph.Function!.Steps[2].Parameters["text"]);
    }

    [Fact]
    public void A_number_or_a_flag_is_written_as_the_text_the_engine_reads()
    {
        Step("""{"action":"set","id":2,"parameter":"condition","value":true}""");

        Assert.Equal("true", _graph.Function!.Steps[1].Parameters["condition"]);
    }

    [Fact]
    public void A_step_can_be_moved_and_removed_with_its_wires()
    {
        Step("""{"action":"move","id":3,"x":5,"y":6}""");
        Assert.Equal((5, 6), (_graph.Function!.Steps[2].X, _graph.Function.Steps[2].Y));

        Step("""{"action":"remove","id":3}""");

        Assert.Equal(2, _graph.Function!.Steps.Count);
        Assert.Single(_graph.Function.Wires);
    }

    [Fact]
    public void A_step_that_is_not_there_is_not_found_and_the_message_lists_the_ids()
    {
        var message = Failure("graph_step", $$"""{"path":"{{Path}}","action":"remove","id":9}""", "not_found");

        Assert.Contains("1, 2, 3", message);
    }

    [Fact]
    public void A_growing_step_takes_more_pins()
    {
        Step("""{"action":"add","kind":"compose"}""");

        Step("""{"action":"pins","id":4,"count":3}""");

        Assert.Equal(3, _graph.Function!.Steps[^1].Growth.Count);
    }

    [Fact]
    public void A_wire_is_made_by_port_names()
    {
        Step("""{"action":"add","kind":"print"}""");

        Wire("""{"action":"connect","from_step":3,"from_port":"then","to_step":4,"to_port":"run"}""");

        Assert.Contains(new Orblit.Editor.Bridge.GraphWire(3, 0, 4, 0), _graph.Function!.Wires);
    }

    [Fact]
    public void A_wire_is_made_by_port_index_as_text_or_as_a_number()
    {
        Step("""{"action":"add","kind":"print"}""");

        Wire("""{"action":"connect","from_step":3,"from_port":"0","to_step":4,"to_port":0}""");

        Assert.Contains(new Orblit.Editor.Bridge.GraphWire(3, 0, 4, 0), _graph.Function!.Wires);
    }

    [Fact]
    public void A_wire_to_a_port_that_is_not_there_lists_the_ports_the_step_has()
    {
        var message = Failure("graph_wire", $$"""{"path":"{{Path}}","action":"connect","from_step":2,"from_port":"yes","to_step":3,"to_port":"run"}""", "bad_argument");

        Assert.Contains("true, false", message);
    }

    [Fact]
    public void A_wire_the_engine_refuses_comes_back_refused_with_its_code_and_changes_nothing()
    {
        var message = Failure("graph_wire", $$"""{"path":"{{Path}}","action":"connect","from_step":2,"from_port":"false","to_step":3,"to_port":"run"}""", "refused");

        Assert.Contains("already has a wire", message);
        Assert.Contains("22", message);
        Assert.Equal(2, _graph.Function!.Wires.Count);
        Assert.False(_graph.History.CanUndo);
    }

    [Fact]
    public void A_wire_can_be_taken_away()
    {
        Wire("""{"action":"disconnect","from_step":2,"from_port":"true","to_step":3,"to_port":"run"}""");

        Assert.Single(_graph.Function!.Wires);
    }

    [Fact]
    public void One_edit_is_one_graph_undo_step_and_not_a_scene_step()
    {
        Step("""{"action":"add","kind":"branch","parameters":{"condition":"true"}}""");

        Assert.False(_history.CanUndo);
        Assert.True(_graph.History.Undo().Ok);
        Assert.Equal(3, _graph.Function!.Steps.Count);
        Assert.False(_graph.History.CanUndo);
    }

    [Fact]
    public void A_function_is_added_renamed_and_removed()
    {
        Ok("graph_function", $$"""{"path":"{{Path}}","action":"add","name":"spin"}""");
        Ok("graph_function", $$"""{"path":"{{Path}}","action":"rename","name":"spin","new_name":"turn"}""");

        Assert.Equal(["main", "turn"], Read()["functions"]!.AsArray().Select(function => function!["name"]!.GetValue<string>()));

        Ok("graph_function", $$"""{"path":"{{Path}}","action":"remove","name":"turn"}""");

        Assert.Single(Read()["functions"]!.AsArray());
    }

    [Fact]
    public void A_function_name_that_is_taken_is_refused_with_the_engine_words()
    {
        var message = Failure("graph_function", $$"""{"path":"{{Path}}","action":"add","name":"main"}""", "refused");

        Assert.Contains("already something named main", message);
    }

    [Fact]
    public void An_edit_can_name_the_function_it_applies_to()
    {
        _graph.PutFunction("helper");

        Step("""{"function":"helper","action":"add","kind":"print"}""");

        Assert.Contains("OpenFunction helper", _graph.Calls);
    }

    [Fact]
    public void An_edit_to_a_function_the_script_lacks_is_not_found()
    {
        Assert.Contains("main", Failure("graph_step", $$"""{"path":"{{Path}}","function":"spin","action":"add","kind":"print"}""", "not_found"));
    }

    [Fact]
    public void A_variable_is_added_with_a_type_by_name_and_tuned()
    {
        Ok("graph_variable", $$"""{"path":"{{Path}}","action":"add","name":"health","type":"float"}""");
        Ok("graph_variable", $$"""{"path":"{{Path}}","action":"default","name":"health","value":"100.0"}""");
        Ok("graph_variable", $$"""{"path":"{{Path}}","action":"exported","name":"health","exported":true}""");
        Ok("graph_variable", $$"""{"path":"{{Path}}","action":"info","name":"health","category":"Stats","description":"Hit points."}""");

        var variable = Read()["variables"]![0]!;
        Assert.Equal("Float", variable["type"]!.GetValue<string>());
        Assert.Equal("100.0", variable["default"]!.GetValue<string>());
        Assert.True(variable["exported"]!.GetValue<bool>());
        Assert.Equal("Stats", variable["category"]!.GetValue<string>());
        Assert.Equal("Hit points.", variable["description"]!.GetValue<string>());
    }

    [Fact]
    public void A_variable_is_renamed_retyped_and_removed()
    {
        Ok("graph_variable", $$"""{"path":"{{Path}}","action":"add","name":"health","type":"Float"}""");
        Ok("graph_variable", $$"""{"path":"{{Path}}","action":"rename","name":"health","new_name":"hp"}""");
        Ok("graph_variable", $$"""{"path":"{{Path}}","action":"type","name":"hp","type":"Int"}""");

        Assert.Equal("Int", Read()["variables"]![0]!["type"]!.GetValue<string>());

        Ok("graph_variable", $$"""{"path":"{{Path}}","action":"remove","name":"hp"}""");

        Assert.Empty(Read()["variables"]!.AsArray());
    }

    [Fact]
    public void A_type_the_engine_has_no_name_for_lists_the_names()
    {
        var message = Failure("graph_variable", $$"""{"path":"{{Path}}","action":"add","name":"x","type":"Number"}""", "bad_argument");

        Assert.Contains("Float", message);
        Assert.Contains("Vector3", message);
    }

    [Fact]
    public void A_name_that_is_no_identifier_is_refused_by_the_engine()
    {
        Assert.Contains("name", Failure("graph_variable", $$"""{"path":"{{Path}}","action":"add","name":"2fast","type":"Int"}""", "refused"));
    }

    [Fact]
    public void A_signal_is_added_given_arguments_and_removed()
    {
        Ok("graph_signal", $$"""{"path":"{{Path}}","action":"add","name":"hit"}""");
        Ok("graph_signal", $$"""{"path":"{{Path}}","action":"arguments","name":"hit","arguments":[{"name":"damage","type":"Float"}]}""");

        var signal = Read()["signals"]![0]!;
        Assert.Equal("damage", signal["arguments"]![0]!["name"]!.GetValue<string>());
        Assert.Equal("Float", signal["arguments"]![0]!["type"]!.GetValue<string>());

        Ok("graph_signal", $$"""{"path":"{{Path}}","action":"remove","name":"hit"}""");

        Assert.Empty(Read()["signals"]!.AsArray());
    }

    [Fact]
    public void A_signal_is_renamed()
    {
        Ok("graph_signal", $$"""{"path":"{{Path}}","action":"add","name":"hit"}""");
        Ok("graph_signal", $$"""{"path":"{{Path}}","action":"rename","name":"hit","new_name":"struck"}""");

        Assert.Equal("struck", Read()["signals"]![0]!["name"]!.GetValue<string>());
    }

    [Fact]
    public void An_action_the_tool_lacks_lists_the_actions_it_has()
    {
        var message = Failure("graph_step", $$"""{"path":"{{Path}}","action":"spin"}""", "bad_argument");

        Assert.Contains("add", message);
        Assert.Contains("remove", message);
    }

    [Fact]
    public void The_step_search_gives_the_kind_label_and_ports_of_each_match()
    {
        var found = Ok("graph_steps_find", $$"""{"path":"{{Path}}","text":"print"}""")["steps"]!.AsArray();

        Assert.Single(found);
        Assert.Equal("print", found[0]!["kind"]!.GetValue<string>());
        Assert.Equal("Print", found[0]!["label"]!.GetValue<string>());
        Assert.Equal("text", found[0]!["inputs"]![1]!["name"]!.GetValue<string>());
    }

    [Fact]
    public void The_step_search_can_ask_for_what_fits_a_type_on_an_output()
    {
        var found = Ok("graph_steps_find", $$"""{"path":"{{Path}}","side":"output","type":"Bool","sort":"data"}""")["steps"]!.AsArray();

        Assert.Equal(["branch"], found.Select(step => step!["kind"]!.GetValue<string>()));
    }

    [Fact]
    public void A_clean_script_checks_out()
    {
        var check = Ok("graph_check", $$"""{"path":"{{Path}}"}""");

        Assert.True(check["ok"]!.GetValue<bool>());
        Assert.Empty(check["warnings"]!.AsArray());
    }

    [Fact]
    public void A_check_reports_the_warnings_the_engine_found()
    {
        _graph.Put(new Orblit.Editor.Bridge.GraphWarning("unused_variable", "main", 0, "health", "Nothing reads health."));

        var check = Ok("graph_check", $$"""{"path":"{{Path}}"}""");

        Assert.Equal("Nothing reads health.", check["warnings"]![0]!["text"]!.GetValue<string>());
    }

    [Fact]
    public void A_check_reports_a_step_with_a_problem_and_is_not_ok()
    {
        _graph.Forget(3);
        _graph.Put(new Orblit.Editor.Bridge.GraphStep(3, "mystery", false, "", 0, 0, new Dictionary<string, string>(), "No step of this kind.", [], [], new Orblit.Editor.Bridge.GraphGrowth(Orblit.Editor.Bridge.GraphGrowthSide.None, 0, 0, 64)));

        var check = Ok("graph_check", $$"""{"path":"{{Path}}"}""");

        Assert.False(check["ok"]!.GetValue<bool>());
        Assert.Equal("No step of this kind.", check["problems"]![0]!["problem"]!.GetValue<string>());
        Assert.Equal(3, check["problems"]![0]!["step"]!.GetValue<int>());
    }

    [Fact]
    public void Saving_writes_the_script()
    {
        Ok("graph_save", $$"""{"path":"{{Path}}"}""");

        Assert.Equal(1, _graph.Saves);
    }

    [Fact]
    public void An_edit_saves_only_when_asked_to()
    {
        Step("""{"action":"add","kind":"print"}""");
        Assert.Equal(0, _graph.Saves);

        Step("""{"action":"add","kind":"print","save":true}""");

        Assert.Equal(1, _graph.Saves);
    }

    [Fact]
    public void An_edit_whose_save_fails_is_taken_back()
    {
        _graph.SaveFails = true;

        var message = Failure("graph_step", $$"""{"path":"{{Path}}","action":"add","kind":"print","save":true}""", "io");

        Assert.Contains("disk is full", message);
        Assert.Equal(3, _graph.Function!.Steps.Count);
        Assert.False(_graph.History.CanUndo);
    }

    [Fact]
    public void A_script_stays_open_between_calls_and_is_let_go_with_the_catalogue()
    {
        Step("""{"action":"add","kind":"print"}""");
        Assert.Equal(4, Read()["functions"]![0]!["steps"]!.GetValue<int>());
        Assert.False(_graph.Disposed);

        _catalogue.Dispose();

        Assert.True(_graph.Disposed);
    }

    [Theory]
    [InlineData("graph_step")]
    [InlineData("graph_wire")]
    [InlineData("graph_variable")]
    [InlineData("graph_signal")]
    [InlineData("graph_function")]
    [InlineData("graph_create")]
    [InlineData("graph_save")]
    public void A_batch_refuses_a_graph_tool_because_a_script_has_its_own_history(string tool)
    {
        var message = Failure("batch", $$$"""{"calls":[{"tool":"{{{tool}}}","args":{}}]}""", "refused");

        Assert.Contains(tool, message);
    }

    [Fact]
    public void The_catalogue_offers_every_graph_tool()
    {
        string[] expected =
        [
            "graph_list", "graph_create", "graph_read", "graph_function", "graph_step", "graph_wire", "graph_variable",
            "graph_signal", "graph_steps_find", "graph_check", "graph_save",
        ];

        Assert.All(expected, name => Assert.Contains(name, _catalogue.Tools.Select(tool => tool.Name)));
    }
}
