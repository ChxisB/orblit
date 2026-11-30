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
    public void The_keys_have_one_name_and_one_code_each()
    {
        Assert.Equal(EngineKeys.All.Count, EngineKeys.All.Select(key => key.Name).Distinct().Count());
        Assert.Equal(EngineKeys.All.Count, EngineKeys.All.Select(key => key.Code).Distinct().Count());
    }
}
