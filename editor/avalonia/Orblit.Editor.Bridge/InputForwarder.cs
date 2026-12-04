using System.Numerics;
using Orblit.Ui;

namespace Orblit.Editor.Bridge;

/// <summary>Sends keyboard and mouse events from the host toolkit into the engine's input, or to a sink that takes them in its place.</summary>
public sealed class InputForwarder : ISceneInput
{
    readonly EngineHost _host;
    readonly Action<nint> _deliver;

    /// <summary>Sends into the engine's own input.</summary>
    public InputForwarder(EngineHost host)
    {
        _host = host;
        var input = host.Singleton("Input");
        _deliver = made => host.InputParseInputEvent(input, made);
    }

    /// <summary>Gives each event to the sink, for input that belongs to another engine, such as a game running in its own process.</summary>
    public InputForwarder(EngineHost host, Action<nint> deliver)
    {
        _host = host;
        _deliver = deliver;
    }

    public void Key(long keycode, bool pressed)
    {
        Send("InputEventKey", e =>
        {
            _host.InputEventKeySetKeycode(e, keycode);
            // A key bound by its place on the keyboard matches the physical code and not the label.
            _host.InputEventKeySetPhysicalKeycode(e, keycode);
            _host.InputEventKeySetPressed(e, pressed);
        });
    }

    public void MouseButton(long button, Vector2 position, bool pressed)
    {
        Send("InputEventMouseButton", e =>
        {
            _host.InputEventMouseButtonSetButtonIndex(e, button);
            _host.InputEventMouseButtonSetPressed(e, pressed);
            _host.InputEventMouseSetPosition(e, position);
        });
    }

    public void MouseMove(Vector2 position, Vector2 relative)
    {
        Send("InputEventMouseMotion", e =>
        {
            _host.InputEventMouseSetPosition(e, position);
            _host.InputEventMouseMotionSetRelative(e, relative);
        });
    }

    void Send(string className, Action<nint> fill)
    {
        var made = _host.Construct(className);
        try
        {
            fill(made);
            _deliver(made);
        }
        finally
        {
            _host.Release(made);
        }
    }
}
