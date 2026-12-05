using System.Runtime.InteropServices;
using Avalonia;
using Avalonia.Controls;

namespace Orblit.Editor.App;

/// <summary>
/// Shows a game that draws into a layer of its own. The game makes the layer and sends its id, and this puts the
/// system's host of that layer inside the editor window's view, over the rectangle the game is meant to fill.
/// Only macOS lets one process draw into another's window this way.
/// </summary>
internal sealed partial class GameLayer : IGameLayer
{
    const string Objc = "/usr/lib/libobjc.A.dylib";

    // The handle of a macOS window is its NSWindow, and any other kind is left alone.
    const string WindowHandle = "NSWindow";

    readonly Window _window;
    readonly nint _parent;
    nint _host;
    long _context;

    GameLayer(Window window, nint parent)
    {
        _window = window;
        _parent = parent;
    }

    /// <summary>The layer host of this window, or null where the system cannot host a game's layer.</summary>
    internal static GameLayer? For(Window window)
    {
        if (!OperatingSystem.IsMacOS() || window.TryGetPlatformHandle() is not { } handle || handle.HandleDescriptor != WindowHandle)
        {
            return null;
        }

        var parent = Send(Send(handle.Handle, sel_registerName("contentView")), sel_registerName("layer"));
        // CALayerHost is a private class, so a system that has dropped it cannot embed and the game gets a window.
        return parent == 0 || objc_getClass("CALayerHost") == 0 ? null : new GameLayer(window, parent);
    }

    /// <summary>Puts the game's picture over this area of the window, in the window's own units, from its top left.</summary>
    public void Place(long contextId, Rect area)
    {
        var transaction = objc_getClass("CATransaction");
        Send(transaction, sel_registerName("begin"));
        // A layer that glides to its place would trail behind the view it follows.
        SendInt(transaction, sel_registerName("setDisableActions:"), 1);
        try
        {
            if (_host == 0 || _context != contextId)
            {
                Make(contextId);
            }

            // The system's layers count up from the bottom of the view, and the window's units count down from the top.
            SendPoint(_host, sel_registerName("setPosition:"), area.X, _window.ClientSize.Height - area.Y);
        }
        finally
        {
            Send(transaction, sel_registerName("commit"));
        }
    }

    /// <summary>Takes the game's picture out of the window.</summary>
    public void Clear()
    {
        if (_host == 0)
        {
            return;
        }

        Send(_host, sel_registerName("removeFromSuperlayer"));
        Send(_host, sel_registerName("release"));
        _host = 0;
        _context = 0;
    }

    void Make(long contextId)
    {
        Clear();
        _host = Send(objc_getClass("CALayerHost"), sel_registerName("new"));
        SendInt(_host, sel_registerName("setContextId:"), (nint)(uint)contextId);
        SendDouble(_host, sel_registerName("setContentsScale:"), _window.RenderScaling);
        SendPointer(_host, sel_registerName("setContentsGravity:"), SendText(objc_getClass("NSString"), sel_registerName("stringWithUTF8String:"), "center"));
        SendPointer(_parent, sel_registerName("addSublayer:"), _host);
        _context = contextId;
    }

    [LibraryImport(Objc, StringMarshalling = StringMarshalling.Utf8)]
    private static partial nint objc_getClass(string name);

    [LibraryImport(Objc, StringMarshalling = StringMarshalling.Utf8)]
    private static partial nint sel_registerName(string name);

    [LibraryImport(Objc, EntryPoint = "objc_msgSend")]
    private static partial nint Send(nint receiver, nint selector);

    [LibraryImport(Objc, EntryPoint = "objc_msgSend")]
    private static partial nint SendInt(nint receiver, nint selector, nint value);

    [LibraryImport(Objc, EntryPoint = "objc_msgSend")]
    private static partial nint SendPointer(nint receiver, nint selector, nint value);

    [LibraryImport(Objc, EntryPoint = "objc_msgSend")]
    private static partial nint SendDouble(nint receiver, nint selector, double value);

    [LibraryImport(Objc, EntryPoint = "objc_msgSend")]
    private static partial nint SendPoint(nint receiver, nint selector, double x, double y);

    [LibraryImport(Objc, EntryPoint = "objc_msgSend", StringMarshalling = StringMarshalling.Utf8)]
    private static partial nint SendText(nint receiver, nint selector, string text);
}
