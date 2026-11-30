using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;

namespace Orblit.Editor.App.Tests;

public sealed class InputBindingFormTests
{
    static void Press(InputBindingForm form, Key key, PhysicalKey place, KeyModifiers held = KeyModifiers.None) =>
        form.ListenButton.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = key, PhysicalKey = place, KeyModifiers = held });

    static void Release(InputBindingForm form, Key key, PhysicalKey place) =>
        form.ListenButton.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyUpEvent, Key = key, PhysicalKey = place, Source = form.ListenButton });

    static void Listen(InputBindingForm form) => form.ListenButton.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

    [Fact]
    public void A_device_picked_goes_with_the_binding()
    {
        UiThread.Run(() =>
        {
            var form = new InputBindingForm();
            form.KindBox.SelectedItem = "Joypad button";
            form.ValueBox.SelectedItem = "A";
            Assert.Contains("\"device\":-1", form.Binding()!.Text);

            form.DeviceBox.SelectedIndex = 2;

            Assert.Contains("\"device\":1", form.Binding()!.Text);
        });
    }

    [Fact]
    public void A_key_or_a_mouse_button_has_no_device_to_pick_and_goes_with_any()
    {
        UiThread.Run(() =>
        {
            var form = new InputBindingForm();
            form.KindBox.SelectedItem = "Joypad button";
            form.DeviceBox.SelectedIndex = 2;
            Assert.True(form.DeviceBox.IsVisible);

            form.KindBox.SelectedItem = "Key";

            Assert.False(form.DeviceBox.IsVisible);
            Assert.Equal(0, form.DeviceBox.SelectedIndex);
            form.ValueBox.SelectedItem = "W";
            Assert.Contains("\"device\":-1", form.Binding()!.Text);
        });
    }

    [Fact]
    public void The_space_key_picked_by_pressing_it_is_not_taken_again_when_it_is_let_go()
    {
        UiThread.Run(() =>
        {
            var form = new InputBindingForm();
            // A button clicks on a released Space only once it is on screen and holds focus.
            var window = new Window { Content = form.ListenButton };
            window.Show();
            form.ListenButton.Focus();

            Listen(form);
            Press(form, Key.Space, PhysicalKey.Space);
            Release(form, Key.Space, PhysicalKey.Space);

            Assert.Equal("Space", form.ValueBox.SelectedItem);
            Assert.Equal("Press a key", form.ListenButton.Content);
        });
    }

    [Fact]
    public void A_key_pressed_while_listening_is_picked_with_the_keys_held()
    {
        UiThread.Run(() =>
        {
            var form = new InputBindingForm();
            form.KindBox.SelectedItem = "Mouse button";

            Listen(form);
            Assert.Equal("Press a key now", form.ListenButton.Content);
            Press(form, Key.W, PhysicalKey.W, KeyModifiers.Shift);

            Assert.Equal("Key", form.KindBox.SelectedItem);
            Assert.Equal("W", form.ValueBox.SelectedItem);
            Assert.True(form.Ticks[Modifiers.Shift].IsChecked);
            Assert.False(form.Ticks[Modifiers.Ctrl].IsChecked);
            Assert.Equal("Press a key", form.ListenButton.Content);
        });
    }

    [Fact]
    public void A_modifier_pressed_alone_is_the_key_and_ticks_nothing()
    {
        UiThread.Run(() =>
        {
            var form = new InputBindingForm();

            Listen(form);
            Press(form, Key.LeftShift, PhysicalKey.ShiftLeft, KeyModifiers.Shift);

            Assert.Equal("Shift", form.ValueBox.SelectedItem);
            Assert.All(form.Ticks.Values, tick => Assert.False(tick.IsChecked));
        });
    }

    [Fact]
    public void A_key_the_list_lacks_leaves_the_button_listening()
    {
        UiThread.Run(() =>
        {
            var form = new InputBindingForm();

            Listen(form);
            Press(form, Key.NumLock, PhysicalKey.NumLock);

            Assert.Null(form.ValueBox.SelectedItem);
            Assert.Equal("Press a key now", form.ListenButton.Content);
        });
    }

    [Fact]
    public void A_key_pressed_when_not_listening_is_left_for_the_button()
    {
        UiThread.Run(() =>
        {
            var form = new InputBindingForm();
            var args = new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.W, PhysicalKey = PhysicalKey.W };

            form.ListenButton.RaiseEvent(args);

            Assert.False(args.Handled);
            Assert.Null(form.ValueBox.SelectedItem);
        });
    }

    [Fact]
    public void Leaving_the_button_stops_the_listening()
    {
        UiThread.Run(() =>
        {
            var form = new InputBindingForm();
            Listen(form);

            form.ListenButton.RaiseEvent(new FocusChangedEventArgs(InputElement.LostFocusEvent));

            Assert.Equal("Press a key", form.ListenButton.Content);
        });
    }
}
