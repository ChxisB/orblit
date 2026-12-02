using System.ComponentModel;
using System.Text;

namespace Orblit.Editor.App;

/// <summary>
/// The ids Steam asks for. The project keeps them, so a team shares them. A depot is the build of one platform,
/// named here by the preset that made it. A platform with no depot id is not uploaded.
/// </summary>
internal sealed record SteamSetup(string AppId, string Branch, IReadOnlyDictionary<string, string> Depots);

/// <summary>Uploads builds that Export all made to Steam with steamcmd, from one build script it writes.</summary>
internal static class SteamBuild
{
    /// <summary>The platforms Steam takes, as the preset that makes each and the project key of its depot id.</summary>
    public static readonly (string Preset, string Key)[] Platforms = [("macOS", "depot_macos"), ("Windows Desktop", "depot_windows"), ("Linux", "depot_linux")];

    /// <summary>The folder inside the builds folder that holds the script and steamcmd's logs. No depot packs it.</summary>
    public const string WorkFolder = "steam_upload";

    /// <summary>What is wrong before an upload can start, or null. It names the first thing to fix.</summary>
    public static string? Problem(SteamSetup setup, string folder, string steamcmd, string account)
    {
        var depots = Chosen(setup);
        if (!IsNumber(setup.AppId))
        {
            return "Enter the Steam app id. It is a number.";
        }

        if (depots.Count == 0)
        {
            return "Enter a depot id for at least one platform.";
        }

        if (depots.Find(depot => !IsNumber(depot.Value)) is { Key: { } named })
        {
            return $"The depot id for {named} must be a number.";
        }

        if (depots.Find(depot => !Directory.Exists(Path.Combine(folder, ExportBatch.FolderName(depot.Key)))) is { Key: { } missing })
        {
            return $"Export all has not made a {missing} folder in {folder} yet.";
        }

        if (steamcmd.Length == 0 || !File.Exists(steamcmd))
        {
            return steamcmd.Length == 0 ? "Enter the path to steamcmd." : $"steamcmd was not found at {steamcmd}.";
        }

        return account.Length == 0 ? "Enter the Steam account that uploads." : null;
    }

    /// <summary>
    /// The text of the build script: one app, with one depot for each platform that has an id, mapping all the
    /// files of that platform's folder into the depot. A branch, when given, is set live by the upload.
    /// </summary>
    public static string AppFile(SteamSetup setup, string folder)
    {
        var text = new StringBuilder();
        text.AppendLine("\"AppBuild\"").AppendLine("{");
        text.AppendLine(Pair(1, "AppID", setup.AppId));
        text.AppendLine(Pair(1, "Desc", "Uploaded from the Orblit editor"));
        text.AppendLine(Pair(1, "ContentRoot", folder));
        text.AppendLine(Pair(1, "BuildOutput", Path.Combine(folder, WorkFolder, "output")));
        if (setup.Branch.Length > 0)
        {
            text.AppendLine(Pair(1, "SetLive", setup.Branch));
        }

        text.AppendLine("\t\"Depots\"").AppendLine("\t{");
        foreach (var (preset, id) in Chosen(setup))
        {
            text.AppendLine($"\t\t{Quote(id)}").AppendLine("\t\t{").AppendLine("\t\t\t\"FileMapping\"").AppendLine("\t\t\t{");
            text.AppendLine(Pair(4, "LocalPath", $"{ExportBatch.FolderName(preset)}/*"));
            text.AppendLine(Pair(4, "DepotPath", "."));
            text.AppendLine(Pair(4, "recursive", "1"));
            text.AppendLine("\t\t\t}").AppendLine("\t\t}");
        }

        return text.AppendLine("\t}").AppendLine("}").ToString();
    }

    /// <summary>
    /// Writes the build script and runs steamcmd on it, and returns why it failed, or null when it worked.
    /// steamcmd uses the login it kept from a run in a terminal. It gets no password here, so a missing login fails.
    /// </summary>
    public static async Task<string?> Upload(SteamSetup setup, string folder, (string Program, string Account) login, ToolCall run)
    {
        var work = Path.Combine(folder, WorkFolder);
        var script = Path.Combine(work, $"app_build_{setup.AppId}.vdf");
        try
        {
            Directory.CreateDirectory(Path.Combine(work, "output"));
            await File.WriteAllTextAsync(script, AppFile(setup, folder));
            var result = await run(login.Program, ["+login", login.Account, "+run_app_build", script, "+quit"]);
            return result.ExitCode == 0 ? null : $"steamcmd stopped with code {result.ExitCode}. {result.Tail()}";
        }
        catch (OperationCanceledException)
        {
            return "The steamcmd upload was stopped.";
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or Win32Exception or TimeoutException)
        {
            return error.Message;
        }
    }

    /// <summary>The platforms that have a depot id, in the order Steam lists them.</summary>
    static List<KeyValuePair<string, string>> Chosen(SteamSetup setup) =>
        [.. Platforms.Where(platform => setup.Depots.GetValueOrDefault(platform.Preset, "").Length > 0).Select(platform => KeyValuePair.Create(platform.Preset, setup.Depots[platform.Preset]))];

    static bool IsNumber(string text) => text.Length > 0 && text.All(char.IsAsciiDigit);

    static string Pair(int depth, string key, string value) => $"{new string('\t', depth)}{Quote(key)} {Quote(value)}";

    // A quoted string in the script takes a backslash and a quote as an escape.
    static string Quote(string text) => $"\"{text.Replace("\\", "\\\\").Replace("\"", "\\\"")}\"";
}
