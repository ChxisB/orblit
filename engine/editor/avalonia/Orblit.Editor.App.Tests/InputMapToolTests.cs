using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;

namespace Orblit.Editor.App.Tests;

public sealed class InputMapToolTests
{
    static void Press(Button button) => button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

    // A box commits when the person leaves it.
    static void Leave(TextBox box) => box.RaiseEvent(new FocusChangedEventArgs(InputElement.LostFocusEvent));

    static FakeScene Scene()
    {
        var scene = new FakeScene();
        scene.InputList.AddRange(
        [
            new InputAction("jump", 0.5, [InputBinding.Key(32, Modifiers.None), InputBinding.JoypadButton(0)]),
            new InputAction("fire", 0.2, [InputBinding.Mouse(1, Modifiers.None)]),
        ]);
        return scene;
    }

    static InputMapTool Opened(FakeScene scene)
    {
        var tool = new InputMapTool();
        tool.Show(scene);
        tool.Open();
        return tool;
    }

    static string[] Names(FakeScene scene) => [.. scene.InputList.Select(action => action.Name)];

    static void PickKey(InputMapTool tool, string action, string key)
    {
        tool.ActionBox.SelectedItem = action;
        tool.Form.KindBox.SelectedItem = "Key";
        tool.Form.ValueBox.SelectedItem = key;
    }

    [Fact]
    public void Open_lists_the_actions_in_file_order_with_what_each_answers_to()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(Scene());

            Assert.True(tool.Dialog.IsVisible);
            Assert.Equal("Keys and buttons", tool.Dialog.Title);
            Assert.Equal("Input Map", tool.Dialog.EngineName);
            Assert.Equal(["jump", "fire"], tool.Rows.Keys);
            Assert.Equal("0.5", tool.Rows["jump"].Deadzone.Text);
            Assert.Equal(["Space (physical)", "A (joypad)"], tool.Rows["jump"].Inputs);
            Assert.Equal(["Left button (mouse)"], tool.Rows["fire"].Inputs);
            Assert.False(tool.Empty.IsVisible);
        });
    }

    [Fact]
    public void An_empty_list_says_what_goes_there()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(new FakeScene());

            Assert.Empty(tool.Rows);
            Assert.True(tool.Empty.IsVisible);
        });
    }

    [Fact]
    public void A_new_action_is_added_last_with_the_usual_dead_zone_and_no_inputs()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);
            Assert.False(tool.AddActionButton.IsEnabled);

            tool.NewName.Text = "crouch";
            Assert.True(tool.AddActionButton.IsEnabled);
            Press(tool.AddActionButton);

            Assert.Equal(["jump", "fire", "crouch"], Names(scene));
            Assert.Equal(0.2, scene.InputList[^1].Deadzone);
            Assert.Empty(scene.InputList[^1].Bindings);
            Assert.Equal(["jump", "fire", "crouch"], tool.Rows.Keys);
            Assert.Equal("", tool.NewName.Text);
        });
    }

    [Theory]
    [InlineData("a/b")]
    [InlineData("a:b")]
    [InlineData("a=b")]
    [InlineData("a\"b")]
    [InlineData("a\\b")]
    [InlineData("a\tb")]
    public void A_name_with_a_character_the_file_cannot_hold_says_so_and_Add_is_off(string name)
    {
        UiThread.Run(() =>
        {
            var tool = Opened(Scene());

            tool.NewName.Text = name;

            Assert.False(tool.AddActionButton.IsEnabled);
            Assert.Equal("A name cannot hold / : = \\ or \" or a control character.", tool.Status.Text);
        });
    }

    [Fact]
    public void A_name_that_was_on_the_list_can_be_added_once_it_is_taken_off()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(Scene());
            tool.NewName.Text = "jump";
            Assert.False(tool.AddActionButton.IsEnabled);

            Press(tool.Rows["jump"].Remove);

            Assert.True(tool.AddActionButton.IsEnabled);
            Assert.Equal("", tool.Status.Text);
        });
    }

    [Fact]
    public void A_name_on_the_list_already_says_so_and_Add_is_off()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(Scene());

            tool.NewName.Text = "jump";

            Assert.False(tool.AddActionButton.IsEnabled);
            Assert.Equal("jump is on the list already.", tool.Status.Text);
        });
    }

    [Fact]
    public void Remove_takes_an_action_off_the_list()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);

            Press(tool.Rows["jump"].Remove);

            Assert.Equal(["fire"], Names(scene));
            Assert.Equal(["fire"], tool.Rows.Keys);
        });
    }

    [Fact]
    public void A_rename_keeps_the_place_and_the_inputs()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);

            tool.Rows["jump"].Name.Text = "leap";
            Leave(tool.Rows["jump"].Name);

            Assert.Equal(["leap", "fire"], Names(scene));
            Assert.Equal(2, scene.InputList[0].Bindings.Count);
            Assert.Equal(["leap", "fire"], tool.Rows.Keys);
        });
    }

    [Theory]
    [InlineData("fire", "fire is on the list already.")]
    [InlineData("a=b", "A name cannot hold / : = \\ or \" or a control character.")]
    [InlineData("", "An action needs a name.")]
    public void A_rename_that_will_not_do_says_why_and_puts_the_name_back(string name, string why)
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);

            tool.Rows["jump"].Name.Text = name;
            Leave(tool.Rows["jump"].Name);

            Assert.Equal(["jump", "fire"], Names(scene));
            Assert.Equal(why, tool.Status.Text);
            Assert.Equal("jump", tool.Rows["jump"].Name.Text);
        });
    }

    [Fact]
    public void A_dead_zone_is_written_when_it_is_a_number_from_0_to_1()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);

            tool.Rows["fire"].Deadzone.Text = "0.75";
            Leave(tool.Rows["fire"].Deadzone);

            Assert.Equal(0.75, scene.InputList[1].Deadzone);
        });
    }

    [Theory]
    [InlineData("2")]
    [InlineData("-0.1")]
    [InlineData("a lot")]
    public void A_dead_zone_that_will_not_do_says_why_and_puts_the_number_back(string text)
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);

            tool.Rows["fire"].Deadzone.Text = text;
            Leave(tool.Rows["fire"].Deadzone);

            Assert.Equal(0.2, scene.InputList[1].Deadzone);
            Assert.Equal("The dead zone is a number from 0 to 1.", tool.Status.Text);
            Assert.Equal("0.2", tool.Rows["fire"].Deadzone.Text);
        });
    }

    [Fact]
    public void An_input_is_picked_with_its_modifiers_and_added_to_the_action()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);
            Assert.False(tool.AddInputButton.IsEnabled);

            PickKey(tool, "fire", "W");
            tool.Form.Ticks[Modifiers.Shift].IsChecked = true;
            Assert.True(tool.AddInputButton.IsEnabled);
            Press(tool.AddInputButton);

            Assert.Equal(InputBinding.Key(87, Modifiers.Shift), scene.InputList[1].Bindings[^1]);
            Assert.Equal(["Left button (mouse)", "Shift+W (physical)"], tool.Rows["fire"].Inputs);
        });
    }

    [Theory]
    [InlineData("Mouse button", "Right button", "Right button (mouse)")]
    [InlineData("Joypad button", "Start", "Start (joypad)")]
    [InlineData("Joypad axis", "Left stick up", "Left stick up (joypad)")]
    public void A_mouse_button_a_joypad_button_and_a_joypad_axis_can_be_picked_too(string kind, string value, string words)
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);

            tool.ActionBox.SelectedItem = "fire";
            tool.Form.KindBox.SelectedItem = kind;
            tool.Form.ValueBox.SelectedItem = value;
            Press(tool.AddInputButton);

            Assert.Equal(words, tool.Rows["fire"].Inputs[^1]);
        });
    }

    [Fact]
    public void Modifiers_show_only_for_a_key_and_a_mouse_button()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(Scene());

            tool.Form.KindBox.SelectedItem = "Key";
            Assert.True(tool.Form.Ticks[Modifiers.Ctrl].IsVisible);

            tool.Form.KindBox.SelectedItem = "Joypad button";
            Assert.False(tool.Form.Ticks[Modifiers.Ctrl].IsVisible);
        });
    }

    [Fact]
    public void An_input_the_action_has_already_says_so_and_is_not_added_twice()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);

            PickKey(tool, "jump", "Space");
            Press(tool.AddInputButton);

            Assert.Equal(2, scene.InputList[0].Bindings.Count);
            Assert.Equal("Space (physical) is on jump already.", tool.Status.Text);
        });
    }

    [Fact]
    public void Remove_takes_one_input_off_an_action()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);

            Press(tool.Rows["jump"].RemoveInput[0]);

            Assert.Equal(["A (joypad)"], scene.InputList[0].Bindings.Select(binding => binding.Words));
            Assert.Equal(["A (joypad)"], tool.Rows["jump"].Inputs);
        });
    }

    [Fact]
    public void A_write_that_fails_says_why_and_keeps_the_list()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);
            scene.InputFault = new IOException("The disk is full.");

            Press(tool.Rows["fire"].Remove);

            Assert.Equal("The list did not change. The disk is full.", tool.Status.Text);
            Assert.Equal(["jump", "fire"], tool.Rows.Keys);
        });
    }

    [Fact]
    public void A_name_typed_before_the_project_loads_says_so_and_adds_nothing()
    {
        UiThread.Run(() =>
        {
            var tool = new InputMapTool();
            tool.Open();

            tool.NewName.Text = "jump";

            Assert.Contains("still loading", tool.Status.Text);
            Assert.False(tool.AddActionButton.IsEnabled);
        });
    }

    [Fact]
    public void Undo_takes_back_a_removal_and_Redo_puts_it_again()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);
            Assert.False(tool.UndoButton.IsEnabled);
            Assert.False(tool.RedoButton.IsEnabled);

            Press(tool.Rows["fire"].Remove);
            Assert.Equal(["jump"], Names(scene));
            Assert.True(tool.UndoButton.IsEnabled);

            Press(tool.UndoButton);
            Assert.Equal(["jump", "fire"], Names(scene));
            Assert.Equal(["Left button (mouse)"], tool.Rows["fire"].Inputs);
            Assert.False(tool.UndoButton.IsEnabled);
            Assert.True(tool.RedoButton.IsEnabled);

            Press(tool.RedoButton);
            Assert.Equal(["jump"], Names(scene));
            Assert.True(tool.UndoButton.IsEnabled);
            Assert.False(tool.RedoButton.IsEnabled);
        });
    }

    [Fact]
    public void Undo_steps_back_through_several_changes_in_turn()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);
            tool.NewName.Text = "crouch";
            Press(tool.AddActionButton);
            Press(tool.Rows["jump"].RemoveInput[0]);

            Press(tool.UndoButton);
            Assert.Equal(["Space (physical)", "A (joypad)"], tool.Rows["jump"].Inputs);
            Assert.Equal(["jump", "fire", "crouch"], Names(scene));

            Press(tool.UndoButton);
            Assert.Equal(["jump", "fire"], Names(scene));
            Assert.False(tool.UndoButton.IsEnabled);
        });
    }

    [Fact]
    public void A_new_change_after_an_undo_ends_the_redo()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(Scene());
            Press(tool.Rows["fire"].Remove);
            Press(tool.UndoButton);
            Assert.True(tool.RedoButton.IsEnabled);

            Press(tool.Rows["jump"].Remove);

            Assert.False(tool.RedoButton.IsEnabled);
        });
    }

    [Fact]
    public void Opening_the_dialog_again_starts_with_nothing_to_undo()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(Scene());
            Press(tool.Rows["fire"].Remove);

            tool.Open();

            Assert.False(tool.UndoButton.IsEnabled);
            Assert.False(tool.RedoButton.IsEnabled);
        });
    }

    [Fact]
    public void An_undo_that_cannot_be_written_says_why_and_keeps_the_step()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);
            Press(tool.Rows["fire"].Remove);
            scene.InputFault = new IOException("The disk is full.");

            Press(tool.UndoButton);

            Assert.Equal("The list did not change. The disk is full.", tool.Status.Text);
            Assert.Equal(["jump"], tool.Rows.Keys);
            Assert.True(tool.UndoButton.IsEnabled);
            Assert.False(tool.RedoButton.IsEnabled);
        });
    }

    [Fact]
    public void A_failed_write_leaves_nothing_to_undo()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);
            scene.InputFault = new IOException("The disk is full.");

            Press(tool.Rows["fire"].Remove);

            Assert.False(tool.UndoButton.IsEnabled);
        });
    }

    // The project answers ui_cancel with its own keys, so the built-in ones are not shown for it.
    static FakeScene WithBuiltIns()
    {
        var scene = Scene();
        scene.BuiltInList.AddRange(
        [
            new InputAction("ui_accept", 0.5, [InputBinding.Key(4194309, Modifiers.None)]),
            new InputAction("ui_cancel", 0.5, [InputBinding.Key(4194305, Modifiers.None)]),
        ]);
        scene.InputList.Add(new InputAction("ui_cancel", 0.5, [InputBinding.Key(81, Modifiers.None)]));
        return scene;
    }

    [Fact]
    public void Built_in_actions_stay_hidden_until_asked_for()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(WithBuiltIns());

            Assert.False(tool.ShowBuiltIns.IsChecked);
            Assert.Empty(tool.BuiltInRows);
        });
    }

    [Fact]
    public void Built_in_actions_the_project_does_not_name_show_with_their_keys()
    {
        UiThread.Run(() =>
        {
            var scene = WithBuiltIns();
            var tool = Opened(scene);

            tool.ShowBuiltIns.IsChecked = true;

            Assert.Equal(["ui_accept"], tool.BuiltInRows.Keys);
            Assert.Equal([scene.BuiltInList[0].Bindings[0].Words], tool.BuiltInRows["ui_accept"].Inputs);
            Assert.Equal(["jump", "fire", "ui_cancel"], tool.Rows.Keys);

            tool.ShowBuiltIns.IsChecked = false;

            Assert.Empty(tool.BuiltInRows);
        });
    }

    [Fact]
    public void Edit_copies_a_built_in_into_the_project_and_Undo_takes_it_back()
    {
        UiThread.Run(() =>
        {
            var scene = WithBuiltIns();
            var tool = Opened(scene);
            tool.ShowBuiltIns.IsChecked = true;

            Press(tool.BuiltInRows["ui_accept"].Edit);

            Assert.Equal(["jump", "fire", "ui_cancel", "ui_accept"], Names(scene));
            Assert.Equal(scene.BuiltInList[0].Bindings, scene.InputList[3].Bindings);
            Assert.Equal(["ui_accept"], tool.Rows.Keys.Skip(3));
            Assert.Empty(tool.BuiltInRows);

            Press(tool.UndoButton);

            Assert.Equal(["jump", "fire", "ui_cancel"], Names(scene));
            Assert.Equal(["ui_accept"], tool.BuiltInRows.Keys);
        });
    }

    [Fact]
    public void A_project_action_that_stands_in_for_a_built_in_offers_Reset_not_Remove()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(WithBuiltIns());

            Assert.Equal("Reset", tool.Rows["ui_cancel"].Remove.Content);
            Assert.Equal("Remove", tool.Rows["jump"].Remove.Content);
        });
    }

    [Fact]
    public void A_new_action_cannot_take_the_name_of_a_built_in_one()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(WithBuiltIns());

            tool.NewName.Text = "ui_accept";

            Assert.False(tool.AddActionButton.IsEnabled);
            Assert.Equal("ui_accept is a built-in action. Tick Show built-in actions and press Edit to change its keys.", tool.Status.Text);
        });
    }
}
