namespace Orblit.Editor.App;

/// <summary>The videos and images an exported game shows before its main scene, as the project's settings list them.</summary>
internal static class StartupScreenList
{
    const string Key = "boot_splash/startup_screens=";
    const string Folder = "startup";

    public static IReadOnlyList<string> Read(string project) => ProjectSettings.ListOf(project, Key);

    /// <summary>
    /// Saves the list, in order. Each entry is a res:// or uid:// address, or a file on disk. A file from outside the project is
    /// copied into its startup folder, so the export has it.
    /// </summary>
    public static void Write(string project, IEnumerable<string> screens)
    {
        var listed = string.Join(", ", screens.Select(screen => ProjectSettings.Quote(ResourcePathOf(project, screen))));
        ProjectSettings.SetValue(project, "application", $"{Key}PackedStringArray({listed})");
    }

    static string ResourcePathOf(string project, string screen)
    {
        if (screen.Contains("://", StringComparison.Ordinal))
        {
            return screen;
        }

        var local = Path.GetRelativePath(project, screen);
        if (local.StartsWith("..", StringComparison.Ordinal) || Path.IsPathRooted(local))
        {
            local = Path.GetRelativePath(project, CopyIntoProject(project, screen));
        }

        return FileTree.Root + local.Replace('\\', '/');
    }

    // A file of the same name already there may be another entry's, so it is never written over.
    static string CopyIntoProject(string project, string file)
    {
        var folder = Directory.CreateDirectory(Path.Combine(project, Folder)).FullName;
        var (name, extension) = (Path.GetFileNameWithoutExtension(file), Path.GetExtension(file));
        var copy = Path.Combine(folder, name + extension);
        for (var next = 2; File.Exists(copy); next++)
        {
            copy = Path.Combine(folder, $"{name} {next}{extension}");
        }

        File.Copy(file, copy);
        return copy;
    }
}
