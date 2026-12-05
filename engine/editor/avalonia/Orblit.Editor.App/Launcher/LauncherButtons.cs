using Avalonia.Controls;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Launcher;

/// <summary>
/// The two big buttons the launcher shows twice, on the Start page and over the projects. Each place makes its own,
/// because a control has one parent. The words and the hover cards are the same in both.
/// </summary>
internal static class LauncherButtons
{
    // The design puts 10 between the icon, the word and the key.
    const double IconGap = 10;

    public static Button Open(string key, double height, double fontSize) => new HoverCard("Open a folder…", "Adds a project folder from disk to this list, then opens it.", key).On(new Button
    {
        Content = Parts.Roomy("FolderLine", "Open a folder…", Parts.KeyLabel(key), IconGap),
        Height = height,
        FontSize = fontSize,
        Classes = { EditorTheme.TextButton, EditorTheme.Large },
    });

    public static Button New(string key, double height, double fontSize) => new HoverCard("New project", "Makes a new project folder and opens it.", key).On(new Button
    {
        Content = Parts.Roomy("Add", "New project", Parts.Chip(key), IconGap),
        Height = height,
        FontSize = fontSize,
        Classes = { EditorTheme.TextButton, EditorTheme.Large, EditorTheme.Primary },
    });
}
