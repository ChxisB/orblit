using System.Numerics;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;

namespace Orblit.Editor.App;

/// <summary>
/// Passes the keys and the mouse over a control on to the embedded game that shows there. The picture is a layer
/// under the system's eyes and not a control, so the editor's own control takes the input and the game gets a copy.
/// </summary>
internal sealed class GameInput
{
    // The engine's mouse button numbers.
    const long Left = 1;
    const long Right = 2;
    const long Middle = 3;
    const long WheelUp = 4;
    const long WheelDown = 5;
    const long WheelLeft = 6;
    const long WheelRight = 7;

    readonly Control _stage;
    readonly Func<IEmbeddedGame?> _game;
    Vector2 _last;

    /// <param name="stage">The control the game's picture covers.</param>
    /// <param name="game">The game that is showing now, or null while none is.</param>
    internal GameInput(Control stage, Func<IEmbeddedGame?> game)
    {
        _stage = stage;
        _game = game;
        stage.Focusable = true;
        stage.PointerPressed += (_, e) => Press(e);
        stage.PointerReleased += (_, e) => Release(e);
        stage.PointerMoved += (_, e) => Move(e);
        stage.PointerWheelChanged += (_, e) => Wheel(e);
        stage.PointerEntered += (_, _) => _game()?.Pointer(true);
        stage.PointerExited += (_, _) => _game()?.Pointer(false);
        stage.GotFocus += (_, _) => _game()?.Focus(true);
        stage.LostFocus += (_, _) => _game()?.Focus(false);
        stage.KeyDown += (_, e) => Key(e, true);
        stage.KeyUp += (_, e) => Key(e, false);
    }

    void Press(PointerPressedEventArgs e)
    {
        if (_game() is not { } game)
        {
            return;
        }

        _stage.Focus();
        // The capture keeps the release coming here when it happens outside, so the game never holds a button down.
        e.Pointer.Capture(_stage);
        var position = Point(e);
        if (ButtonOf(e.GetCurrentPoint(_stage).Properties.PointerUpdateKind) is { } button)
        {
            game.Input.MouseButton(button, position, true);
        }
    }

    void Release(PointerReleasedEventArgs e)
    {
        if (_game() is { } game && ButtonOf(e.GetCurrentPoint(_stage).Properties.PointerUpdateKind) is { } button)
        {
            game.Input.MouseButton(button, Point(e), false);
        }

        e.Pointer.Capture(null);
    }

    void Move(PointerEventArgs e)
    {
        var position = Point(e);
        _game()?.Input.MouseMove(position, position - _last);
        _last = position;
    }

    // The engine reads a wheel step as a press and a release of a button, and one step is one pair.
    void Wheel(PointerWheelEventArgs e)
    {
        if (_game() is not { } game)
        {
            return;
        }

        var position = Point(e);
        foreach (var button in WheelButtons(e.Delta))
        {
            game.Input.MouseButton(button, position, true);
            game.Input.MouseButton(button, position, false);
        }

        e.Handled = true;
    }

    void Key(KeyEventArgs e, bool pressed)
    {
        // A key held with Command or Control is the editor's shortcut, such as the one that stops the game.
        if (_game() is not { } game || (e.KeyModifiers & (KeyModifiers.Control | KeyModifiers.Meta)) != 0 || EngineKeys.CodeOf(e.PhysicalKey) is not { } code)
        {
            return;
        }

        game.Input.Key(code, pressed);
        e.Handled = true;
    }

    Vector2 Point(PointerEventArgs e)
    {
        var at = e.GetPosition(_stage);
        return new Vector2((float)at.X, (float)at.Y);
    }

    static long? ButtonOf(PointerUpdateKind kind) => kind switch
    {
        PointerUpdateKind.LeftButtonPressed or PointerUpdateKind.LeftButtonReleased => Left,
        PointerUpdateKind.RightButtonPressed or PointerUpdateKind.RightButtonReleased => Right,
        PointerUpdateKind.MiddleButtonPressed or PointerUpdateKind.MiddleButtonReleased => Middle,
        _ => null,
    };

    static IEnumerable<long> WheelButtons(Avalonia.Vector delta)
    {
        if (delta.Y != 0)
        {
            yield return delta.Y > 0 ? WheelUp : WheelDown;
        }

        if (delta.X != 0)
        {
            yield return delta.X < 0 ? WheelLeft : WheelRight;
        }
    }
}
