using System.Text;
using Avalonia;
using Orblit.Editor.App;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Launcher;

StartupProfile.Start(ProjectList.DataFolder());

// Options: --project <folder>, --scene <res:// path>, which is the project's main scene when left out, and --headless, which runs the engine with no window and
// so shows no viewport. With --mcp and --project the editor serves its tools to an AI client on standard input and output, with no window at all.
// With --mcp --attach it passes the client's calls to the editor that has the project open instead.
// With no --project the launcher opens on the user's list of projects.
var project = Argument("--project");
var folder = project is null ? "" : Path.GetFullPath(project);
var options = new EditorOptions(
    folder,
    Argument("--scene") ?? ProjectSettings.MainSceneOf(folder),
    !args.Contains("--headless"));
if (args.Contains("--mcp"))
{
    if (project is null)
    {
        Console.Error.WriteLine("--mcp needs --project <folder>.");
        return 2;
    }

    if (!args.Contains("--attach"))
    {
        return McpHeadless.Run(options with { Viewport = false });
    }

    using var protocol = new StreamWriter(Console.OpenStandardOutput(), new UTF8Encoding(false)) { NewLine = "\n", AutoFlush = true };
    using var input = new StreamReader(Console.OpenStandardInput(), new UTF8Encoding(false));
    return McpAttach.Run(LinkRecord.PathFor(ProjectList.DataFolder(), folder), input, protocol);
}

return AppBuilder.Configure(() => new EditorApp(options, projects: project is null ? ProjectList.ForUser() : null, settings: ProjectList.ForUser().Settings()))
    .UsePlatformDetect()
    .StartWithClassicDesktopLifetime(args);

string? Argument(string name) => args.SkipWhile(a => a != name).Skip(1).FirstOrDefault();
