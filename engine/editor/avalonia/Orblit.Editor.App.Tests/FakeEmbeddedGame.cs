using System.Numerics;
using Avalonia;
using Orblit.Ui;

namespace Orblit.Editor.App.Tests;

/// <summary>A game that draws into the editor's window. A test sets <see cref="ContextId"/> as the game does when its layer is made.</summary>
internal sealed class FakeEmbeddedGame : IEmbeddedGame, ISceneInput
{
    public long ContextId { get; set; }

    public List<PixelSize> Sizes { get; } = [];

    public List<bool> Focused { get; } = [];

    public List<bool> Inside { get; } = [];

    /// <summary>Every key, button and move the game was given, as text.</summary>
    public List<string> Input { get; } = [];

    ISceneInput IEmbeddedGame.Input => this;

    public void Resize(int width, int height) => Sizes.Add(new PixelSize(width, height));

    public void Focus(bool focused) => Focused.Add(focused);

    public void Pointer(bool inside) => Inside.Add(inside);

    public void Key(long keycode, bool pressed) => Input.Add($"key {keycode} {pressed}");

    public void MouseButton(long button, Vector2 position, bool pressed) => Input.Add($"button {button} {pressed}");

    public void MouseMove(Vector2 position, Vector2 relative) => Input.Add($"move {position.X:0} {position.Y:0}");
}

/// <summary>Records where the picture of an embedded game was put and when it was taken out.</summary>
internal sealed class FakeGameLayer : IGameLayer
{
    public List<(long Context, Rect Area)> Placed { get; } = [];

    public int Cleared { get; private set; }

    public void Place(long contextId, Rect area) => Placed.Add((contextId, area));

    public void Clear() => Cleared++;
}
