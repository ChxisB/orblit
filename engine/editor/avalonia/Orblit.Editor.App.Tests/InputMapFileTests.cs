namespace Orblit.Editor.App.Tests;

public sealed class InputMapFileTests : IDisposable
{
    const string Others = "; Engine settings\nconfig_version=5\n\n[application]\n\nconfig/name=\"Cube\"\n";

    // As the engine writes an action: a multi-line value, a quoted name when it holds a space.
    const string Jump = "jump={\n\"deadzone\": 0.5,\n\"events\": [Object(InputEventKey,\n\"device\": 16,\n\"ctrl_pressed\": false,\n\"keycode\": 32,\n\"script\": null\n)]\n}\n";
    const string Fire = "\"fire it\"={\n\"deadzone\": 0.2,\n\"events\": [Object(InputEventMouseButton,\n\"position\": Vector2(0, 0),\n\"button_index\": 1,\n\"script\": null\n), Object(InputEventJoypadButton,\n\"button_index\": 0,\n\"script\": null\n)]\n}\n";

    // Two entries of what the engine gives for its built-in actions, with none of the events and then one.
    const string BuiltIns = "ui_accessibility_drag_and_drop={\n\"deadzone\": 0.5,\n\"events\": []\n}\nui_cancel={\n\"deadzone\": 0.5,\n\"events\": [Object(InputEventKey,\n\"resource_local_to_scene\": false,\n\"resource_name\": \"\",\n\"device\": 16,\n\"window_id\": 0,\n\"alt_pressed\": false,\n\"shift_pressed\": false,\n\"ctrl_pressed\": false,\n\"meta_pressed\": false,\n\"pressed\": false,\n\"keycode\": 4194305,\n\"physical_keycode\": 0,\n\"key_label\": 0,\n\"unicode\": 0,\n\"location\": 0,\n\"echo\": false,\n\"script\": null\n)]\n}\n";

    readonly string _folder = Path.Combine(Path.GetTempPath(), $"orblit_input_{Guid.NewGuid():N}");

    public InputMapFileTests() => Directory.CreateDirectory(_folder);

    public void Dispose() => Directory.Delete(_folder, true);

    void Write(string text) => File.WriteAllText(Path.Combine(_folder, "project.orblit"), text);

    string Text() => File.ReadAllText(Path.Combine(_folder, "project.orblit"));

    [Fact]
    public void The_actions_of_input_are_read_in_file_order_with_what_they_answer_to()
    {
        Write(Others + "\n[input]\n\n" + Jump + Fire + "\n[rendering]\n\nx=\"y\"\n");

        var actions = InputMapFile.Read(_folder);

        Assert.Equal(["jump", "fire it"], actions.Select(action => action.Name));
        Assert.Equal([0.5, 0.2], actions.Select(action => action.Deadzone));
        Assert.Equal(["Space"], actions[0].Bindings.Select(binding => binding.Words));
        Assert.Equal(["Left button (mouse)", "A (joypad)"], actions[1].Bindings.Select(binding => binding.Words));
    }

    [Fact]
    public void Text_with_no_heading_reads_as_the_actions_it_holds()
    {
        var actions = InputMapFile.Parse(Jump + Fire);

        Assert.Equal(["jump", "fire it"], actions.Select(action => action.Name));
        Assert.Equal(["Space"], actions[0].Bindings.Select(binding => binding.Words));
        Assert.Equal(Jump.TrimEnd('\n'), actions[0].Written);
        Assert.Empty(InputMapFile.Parse(""));
    }

    [Fact]
    public void The_built_in_actions_as_the_engine_writes_them_read_with_their_keys()
    {
        var actions = InputMapFile.Parse(BuiltIns);

        Assert.Equal(["ui_accessibility_drag_and_drop", "ui_cancel"], actions.Select(action => action.Name));
        Assert.Empty(actions[0].Bindings);
        Assert.Equal(["Escape"], actions[1].Bindings.Select(binding => binding.Words));
    }

    [Fact]
    public void A_project_with_no_input_section_has_no_actions()
    {
        Write(Others);

        Assert.Empty(InputMapFile.Read(_folder));
    }

    [Fact]
    public void A_write_of_what_was_read_changes_nothing()
    {
        Write(Others + "\n[input]\n\n; the ones players use\n" + Jump + Fire + "\n[rendering]\n\nx=\"y\"\n");

        InputMapFile.Write(_folder, InputMapFile.Read(_folder));

        Assert.Equal(Others + "\n[input]\n\n; the ones players use\n" + Jump + Fire + "\n[rendering]\n\nx=\"y\"\n", Text());
    }

    [Fact]
    public void A_change_to_one_action_rewrites_that_action_and_nothing_else()
    {
        Write(Others + "\n[input]\n\n" + Jump + Fire + "\n[rendering]\n\nx=\"y\"\n");
        var actions = InputMapFile.Read(_folder);

        InputMapFile.Write(_folder, [actions[0] with { Deadzone = 0.25 }, actions[1]]);

        Assert.Equal(
            Others + "\n[input]\n\njump={\n\"deadzone\": 0.25,\n\"events\": [Object(InputEventKey,\n\"device\": 16,\n\"ctrl_pressed\": false,\n\"keycode\": 32,\n\"script\": null\n)]\n}\n" + Fire + "\n[rendering]\n\nx=\"y\"\n",
            Text());
    }

    [Fact]
    public void A_new_action_is_written_in_a_shape_that_reads_back_the_same()
    {
        Write(Others);
        var action = new InputAction("move left", 0.2, [InputBinding.Key(65, Modifiers.None), InputBinding.JoypadAxis(0, -1)]);

        InputMapFile.Write(_folder, [new InputAction("jump", 0.5, []), action]);

        var back = InputMapFile.Read(_folder);
        Assert.Equal(["jump", "move left"], back.Select(entry => entry.Name));
        Assert.Equal(action.Bindings.Select(binding => binding.Text), back[1].Bindings.Select(binding => binding.Text));
        Assert.Contains("\"move left\"={", Text());
        Assert.Contains("jump={", Text());
    }

    // The bridge checks hold this text in the [input] of Fixtures/view_demo/project.orblit and ask a running game
    // for these actions, so a change to what the screen writes must change both.
    [Fact]
    public void The_text_written_is_the_text_the_bridge_checks_ask_a_running_game_about()
    {
        Write(Others);

        InputMapFile.Write(_folder, [
            new InputAction("jump", 0.5, [InputBinding.Key(32, Modifiers.None)]),
            new InputAction("move left", 0.25, [InputBinding.Key(65, Modifiers.Shift), InputBinding.JoypadAxis(0, -1)]),
        ]);

        Assert.Equal(
            Others + "\n[input]\n\njump={\n\"deadzone\": 0.5,\n\"events\": [Object(InputEventKey,\"device\":-1,\"physical_keycode\":32,\"script\":null)]\n}\n"
            + "\"move left\"={\n\"deadzone\": 0.25,\n\"events\": [Object(InputEventKey,\"device\":-1,\"shift_pressed\":true,\"physical_keycode\":65,\"script\":null), Object(InputEventJoypadMotion,\"device\":-1,\"axis\":0,\"axis_value\":-1.0,\"script\":null)]\n}\n",
            Text());
    }

    [Fact]
    public void A_section_with_only_a_comment_keeps_the_comment_and_takes_the_first_action_above_it()
    {
        Write(Others + "\n[input]\n\n; none yet\n\n[rendering]\n\nx=\"y\"\n");

        InputMapFile.Write(_folder, [new InputAction("jump", 0.5, [])]);

        Assert.Equal(Others + "\n[input]\n\njump={\n\"deadzone\": 0.5,\n\"events\": []\n}\n; none yet\n\n[rendering]\n\nx=\"y\"\n", Text());
        Assert.Equal(["jump"], InputMapFile.Read(_folder).Select(action => action.Name));
    }

    [Fact]
    public void The_first_action_adds_the_section_and_the_last_one_out_takes_it_away()
    {
        Write(Others);

        InputMapFile.Write(_folder, [new InputAction("jump", 0.2, [])]);

        Assert.StartsWith(Others + "\n[input]\n\njump={", Text());

        InputMapFile.Write(_folder, []);

        Assert.Equal(Others, Text());
    }

    [Fact]
    public void A_comment_between_two_actions_stays_between_them_when_the_list_is_written()
    {
        Write(Others + "\n[input]\n\n" + Jump + "; the fire button\n" + Fire + "\n[rendering]\n\nx=\"y\"\n");
        var actions = InputMapFile.Read(_folder);

        InputMapFile.Write(_folder, [actions[0], actions[1] with { Deadzone = 0.3 }, new InputAction("crouch", 0.2, [])]);

        Assert.Equal(
            Others + "\n[input]\n\n" + Jump + "; the fire button\n" + Fire.Replace("0.2,", "0.3,") + "crouch={\n\"deadzone\": 0.2,\n\"events\": []\n}\n\n[rendering]\n\nx=\"y\"\n",
            Text());
    }

    [Fact]
    public void A_removed_action_leaves_the_comment_that_was_below_it_in_place()
    {
        Write(Others + "\n[input]\n\n" + Jump + "; the fire button\n" + Fire);
        var actions = InputMapFile.Read(_folder);

        InputMapFile.Write(_folder, [actions[1]]);

        Assert.Equal(Others + "\n[input]\n\n; the fire button\n" + Fire, Text());
    }

    [Fact]
    public void An_action_changed_twice_from_one_read_stays_where_it_was()
    {
        Write(Others + "\n[input]\n\n" + Jump + "; the fire button\n" + Fire);
        var actions = InputMapFile.Read(_folder);
        InputMapFile.Write(_folder, [actions[0] with { Deadzone = 0.25 }, actions[1]]);

        // The second write still holds the text of the first read, as a list kept across writes does.
        InputMapFile.Write(_folder, [actions[0] with { Deadzone = 0.3 }, actions[1]]);

        var text = Text();
        Assert.Contains("\"deadzone\": 0.3,", text);
        Assert.True(text.IndexOf("jump={", StringComparison.Ordinal) < text.IndexOf("; the fire button", StringComparison.Ordinal));
        Assert.Equal(["jump", "fire it"], InputMapFile.Read(_folder).Select(action => action.Name));
    }

    [Fact]
    public void A_renamed_action_keeps_its_place_and_its_comment_neighbour()
    {
        Write(Others + "\n[input]\n\n" + Jump + "; the fire button\n" + Fire);
        var actions = InputMapFile.Read(_folder);

        InputMapFile.Write(_folder, [actions[0] with { Name = "leap" }, actions[1]]);

        var text = Text();
        Assert.DoesNotContain("jump={", text);
        Assert.True(text.IndexOf("leap={", StringComparison.Ordinal) < text.IndexOf("; the fire button", StringComparison.Ordinal));
        Assert.Equal(["leap", "fire it"], InputMapFile.Read(_folder).Select(action => action.Name));
    }

    [Fact]
    public void A_file_with_Windows_line_ends_is_read_and_keeps_them_when_it_is_written()
    {
        Write((Others + "\n[input]\n\n" + Jump + "\n[rendering]\n\nx=\"y\"\n").Replace("\n", "\r\n"));
        var actions = InputMapFile.Read(_folder);
        Assert.Equal(["Space"], actions[0].Bindings.Select(binding => binding.Words));

        InputMapFile.Write(_folder, [actions[0] with { Deadzone = 0.25 }, new InputAction("fire", 0.2, [])]);

        Assert.DoesNotContain("\n", Text().Replace("\r\n", ""));
        Assert.Contains("\"deadzone\": 0.25,", Text());
        Assert.Equal(["jump", "fire"], InputMapFile.Read(_folder).Select(action => action.Name));
    }
}
