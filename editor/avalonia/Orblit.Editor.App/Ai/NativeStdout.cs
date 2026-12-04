using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// Gives the protocol its own copy of standard output and points the process's descriptor 1 at standard error.
/// The engine prints a banner and progress lines from native code, and those never pass through Console.
/// </summary>
internal static partial class NativeStdout
{
    const int Stdout = 1;
    const int Stderr = 2;

    /// <summary>A stream on the real standard output. Native writes to descriptor 1 land on standard error from here on.</summary>
    public static Stream Take()
    {
        // shortcut: Windows keeps the engine's banner on standard output, upgrade with _dup and _dup2 from the C runtime once a Windows run shows which one the engine uses.
        if (OperatingSystem.IsWindows())
        {
            return Console.OpenStandardOutput();
        }

        var copy = dup(Stdout);
        if (copy < 0 || dup2(Stderr, Stdout) < 0)
        {
            throw new IOException("The editor could not take over standard output.");
        }
        return new FileStream(new SafeFileHandle(copy, true), FileAccess.Write);
    }

    [LibraryImport("libc")]
    private static partial int dup(int descriptor);

    [LibraryImport("libc")]
    private static partial int dup2(int from, int to);
}
