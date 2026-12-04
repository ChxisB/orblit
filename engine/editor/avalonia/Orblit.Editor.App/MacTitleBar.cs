using System.Runtime.InteropServices;
using Avalonia.Controls;

namespace Orblit.Editor.App;

/// <summary>
/// Puts the close, minimize and zoom buttons on the row of the header. The system draws them, so this gives the
/// window an empty unified toolbar, which makes the title bar tall and centers the buttons in it. Does nothing
/// off macOS.
/// </summary>
internal static partial class MacTitleBar
{
    const string Objc = "/usr/lib/libobjc.A.dylib";

    // NSWindowToolbarStyleUnified: the buttons and the toolbar share one tall row.
    const nint Unified = 3;

    // NSTitlebarSeparatorStyleNone: no line under the tall bar, as the header draws its own.
    const nint NoSeparator = 1;

    // The handle of a macOS window is its NSWindow, and any other kind is left alone.
    const string WindowHandle = "NSWindow";

    internal static void Unify(Window window)
    {
        if (!OperatingSystem.IsMacOS() || window.TryGetPlatformHandle() is not { } handle || handle.HandleDescriptor != WindowHandle)
        {
            return;
        }

        var native = handle.Handle;
        var setStyle = sel_registerName("setToolbarStyle:");
        // The style needs macOS 11. An older system keeps its own title bar.
        if (!RespondsTo(native, sel_registerName("respondsToSelector:"), setStyle))
        {
            return;
        }

        if (Send(native, sel_registerName("toolbar")) == 0)
        {
            SendPointer(native, sel_registerName("setToolbar:"), Send(objc_getClass("NSToolbar"), sel_registerName("new")));
        }

        SendInt(native, setStyle, Unified);
        SendInt(native, sel_registerName("setTitlebarSeparatorStyle:"), NoSeparator);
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
    [return: MarshalAs(UnmanagedType.I1)]
    private static partial bool RespondsTo(nint receiver, nint selector, nint value);
}
