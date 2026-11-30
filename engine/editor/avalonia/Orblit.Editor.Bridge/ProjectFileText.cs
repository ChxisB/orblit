namespace Orblit.Editor.Bridge;

/// <summary>
/// project.orblit as text with plain line ends, so a writer can work on one kind, and back to the kind the file had.
/// A file that mixes the two is written whole with Windows line ends.
/// </summary>
public static class ProjectFileText
{
    public static string Read(string file, out bool windowsEnds)
    {
        var text = File.ReadAllText(file);
        windowsEnds = text.Contains("\r\n");
        return text.Replace("\r\n", "\n");
    }

    public static void Write(string file, string text, bool windowsEnds) =>
        File.WriteAllText(file, windowsEnds ? text.Replace("\n", "\r\n") : text);
}
