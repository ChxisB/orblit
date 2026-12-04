using Avalonia.Input;

namespace Orblit.Editor.App.Tests;

public sealed class InputBindingTests
{
    // As the engine writes a key it was given by keycode.
    const string EngineSpace = """
        Object(InputEventKey,
        "resource_local_to_scene": false,
        "resource_name": "",
        "device": 16,
        "window_id": 0,
        "alt_pressed": false,
        "shift_pressed": false,
        "ctrl_pressed": true,
        "meta_pressed": false,
        "pressed": false,
        "keycode": 32,
        "physical_keycode": 0,
        "key_label": 0,
        "unicode": 0,
        "location": 0,
        "echo": false,
        "script": null
        )
        """;

    // The held keys are the Modifiers flags as a number: 1 Shift, 2 Ctrl, 4 Alt, 8 Meta.
    [Theory]
    [InlineData(87, 0, "W (physical)")]
    [InlineData(32, 1, "Shift+Space (physical)")]
    [InlineData(83, 15, "Ctrl+Alt+Shift+Meta+S (physical)")]
    [InlineData(4194332, 0, "F1 (physical)")]
    public void A_key_says_its_modifiers_and_its_name(long code, int held, string words)
    {
        Assert.Equal(words, InputBinding.Key(code, (Modifiers)held).Words);
    }

    // As the engine writes a built-in key that follows the computer: Command on a Mac, Ctrl elsewhere.
    [Fact]
    public void A_key_that_follows_the_computer_reads_as_Ctrl_or_Cmd()
    {
        var copy = new InputBinding("Object(InputEventKey,\n\"device\": 16,\n\"command_or_control_autoremap\": true,\n\"alt_pressed\": false,\n\"shift_pressed\": true,\n\"keycode\": 67,\n\"script\": null\n)");

        Assert.Equal("Ctrl or Cmd+Shift+C", copy.Words);
    }

    [Fact]
    public void A_key_the_engine_wrote_by_keycode_says_so_without_the_word_physical()
    {
        Assert.Equal("Ctrl+Space", new InputBinding(EngineSpace).Words);
    }

    [Fact]
    public void A_mouse_button_a_joypad_button_and_a_joypad_axis_say_what_they_are()
    {
        Assert.Equal("Ctrl+Left button (mouse)", InputBinding.Mouse(1, Modifiers.Ctrl).Words);
        Assert.Equal("Wheel up (mouse)", InputBinding.Mouse(4, Modifiers.None).Words);
        Assert.Equal("A (joypad)", InputBinding.JoypadButton(0).Words);
        Assert.Equal("Left stick left (joypad)", InputBinding.JoypadAxis(0, -1).Words);
        Assert.Equal("Right trigger (joypad)", InputBinding.JoypadAxis(5, 1).Words);
    }

    [Fact]
    public void A_kind_the_screen_cannot_show_keeps_its_class_name()
    {
        Assert.Equal("InputEventScreenTouch", new InputBinding("Object(InputEventScreenTouch,\"index\":0,\"script\":null)").Words);
    }

    [Fact]
    public void The_text_of_a_new_input_is_one_the_engine_reads()
    {
        Assert.Equal(
            "Object(InputEventKey,\"device\":-1,\"shift_pressed\":true,\"physical_keycode\":87,\"script\":null)",
            InputBinding.Key(87, Modifiers.Shift).Text);
    }

    [Fact]
    public void A_device_is_written_into_the_text_and_said_in_the_words()
    {
        var second = InputBinding.JoypadButton(0, 1);

        Assert.Contains("\"device\":1", second.Text);
        Assert.Equal("A (joypad), device 1", second.Words);
        Assert.Equal("W (physical), device 3", InputBinding.Key(87, Modifiers.None, 3).Words);
    }

    [Theory]
    [InlineData(InputBinding.AllDevices)]
    [InlineData(16)]
    public void All_devices_and_the_engines_own_number_for_the_keyboard_say_nothing_of_a_device(int device)
    {
        Assert.Equal("A (joypad)", InputBinding.JoypadButton(0, device).Words);
    }

    [Theory]
    [InlineData(PhysicalKey.W, "W")]
    [InlineData(PhysicalKey.Digit4, "4")]
    [InlineData(PhysicalKey.Space, "Space")]
    [InlineData(PhysicalKey.F5, "F5")]
    [InlineData(PhysicalKey.ArrowLeft, "Left")]
    [InlineData(PhysicalKey.ShiftRight, "Shift")]
    [InlineData(PhysicalKey.NumPad7, "Keypad 7")]
    [InlineData(PhysicalKey.NumPadEnter, "Keypad enter")]
    [InlineData(PhysicalKey.Backquote, "Backtick")]
    public void A_place_on_the_keyboard_has_the_name_the_list_gives_it(PhysicalKey place, string name)
    {
        Assert.Equal(name, EngineKeys.NameOf(place));
        Assert.Contains(EngineKeys.All, key => key.Name == name);
    }

    [Fact]
    public void A_place_the_list_lacks_has_no_name()
    {
        Assert.Null(EngineKeys.NameOf(PhysicalKey.None));
        Assert.Null(EngineKeys.NameOf(PhysicalKey.NumLock));
    }

    [Fact]
    public void The_keys_have_one_name_and_one_code_each()
    {
        Assert.Equal(EngineKeys.All.Count, EngineKeys.All.Select(key => key.Name).Distinct().Count());
        Assert.Equal(EngineKeys.All.Count, EngineKeys.All.Select(key => key.Code).Distinct().Count());
    }
}
