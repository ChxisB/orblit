using System.Text.Encodings.Web;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai;

/// <summary>Where a client keeps its config file: under the home folder, or under the folder for app settings.</summary>
internal enum ClientBase
{
    Home,
    Settings,
}

/// <summary>A config file a client reads: where it sits, and the key that holds its servers.</summary>
internal sealed record ClientFile(ClientBase Base, string Path, string RootKey);

/// <summary>
/// An assistant program that can start an MCP server. A client with a file has its entry written there. A client
/// with no file we can write has a command the person pastes into a terminal.
/// </summary>
internal sealed record AiClient(string Name, ClientFile? File, string? PasteCommand = null);

/// <summary>The program and its first arguments that start the editor. A development run goes through dotnet.</summary>
internal sealed record EditorLaunch(string Program, IReadOnlyList<string> Prefix)
{
    public static EditorLaunch Current() =>
        Path.GetFileNameWithoutExtension(Environment.ProcessPath) == "dotnet"
            ? new EditorLaunch(Environment.ProcessPath!, [Environment.GetCommandLineArgs()[0]]) // the host runs this file
            : new EditorLaunch(Environment.ProcessPath ?? Environment.GetCommandLineArgs()[0], []);
}

/// <summary>
/// Writes and removes the entry that lets an assistant client start the editor's MCP server for one project. The
/// entry holds the command only. The link token stays in the per-user record, so a client file never has a secret.
/// </summary>
internal sealed class ClientConfig(string home, string settings, EditorLaunch launch, string project)
{
    public const string EntryName = "orblit";

    static readonly JsonSerializerOptions s_write = new() { WriteIndented = true, Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping };

    // Each client is data. The settings folder is Application Support on macOS, the roaming folder on Windows and
    // the config folder on Linux, and every client below keeps its file at the same place under it.
    public static IReadOnlyList<AiClient> Clients { get; } =
    [
        new("Claude Desktop", new(ClientBase.Settings, "Claude/claude_desktop_config.json", "mcpServers")),
        new("Cursor", new(ClientBase.Home, ".cursor/mcp.json", "mcpServers")),
        new("VS Code", new(ClientBase.Settings, "Code/User/mcp.json", "servers")),
        new("Claude Code", null, "claude mcp add " + EntryName + " -- {0}"),
        new("Codex", null, "codex mcp add " + EntryName + " -- {0}"),
    ];

    /// <summary>The config folders of the signed-in person on this system.</summary>
    public static ClientConfig ForUser(string project) => new(
        Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
        Environment.GetFolderPath(OperatingSystem.IsMacOS() ? Environment.SpecialFolder.LocalApplicationData : Environment.SpecialFolder.ApplicationData),
        EditorLaunch.Current(),
        Path.GetFullPath(project)); // a client starts the editor from its own folder, so a relative project would not be found

    /// <summary>The full command line that starts the server, quoted for a terminal.</summary>
    public string CommandLine() => string.Join(' ', Arguments().Prepend(launch.Program).Select(Quoted));

    /// <summary>What the person pastes into a terminal for a client with no file, or the plain command line.</summary>
    public string PasteText(AiClient client) =>
        client.PasteCommand is null ? CommandLine() : string.Format(client.PasteCommand, CommandLine());

    /// <summary>The client's config file, or null when it has none. A folder that is not absolute is refused.</summary>
    public string? FileOf(AiClient client)
    {
        if (client.File is null)
        {
            return null;
        }

        var folder = client.File.Base == ClientBase.Home ? home : settings;
        if (!Path.IsPathFullyQualified(folder))
        {
            throw new InvalidOperationException($"The folder for {client.Name} could not be found on this machine.");
        }

        return Path.Combine(folder, client.File.Path);
    }

    /// <summary>Whether the client's file already holds this entry. A file that cannot be read says no.</summary>
    public bool IsConnected(AiClient client)
    {
        try
        {
            return FileOf(client) is { } file && File.Exists(file)
                && Existing(Load(file, client), client) is { } servers
                && JsonNode.DeepEquals(servers[EntryName], Entry());
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidOperationException)
        {
            return false;
        }
    }

    /// <summary>Puts the entry in the client's file and keeps every other entry. It makes the file when there is none.</summary>
    public void Connect(AiClient client)
    {
        var file = FileOf(client) ?? throw new InvalidOperationException($"{client.Name} has no file to write. Paste the command instead.");
        var root = Load(file, client);
        (Existing(root, client) ?? Added(root, client))[EntryName] = Entry();
        Save(file, root);
    }

    /// <summary>Takes this entry out of the client's file. A missing file or entry is already done, and an entry for another project stays.</summary>
    public void Disconnect(AiClient client)
    {
        var file = FileOf(client);
        if (file is null || !File.Exists(file))
        {
            return;
        }

        var root = Load(file, client);
        if (Existing(root, client) is { } servers && JsonNode.DeepEquals(servers[EntryName], Entry()))
        {
            servers.Remove(EntryName);
            Save(file, root);
        }
    }

    IEnumerable<string> Arguments() => [.. launch.Prefix, "--mcp", "--attach", "--project", project];

    JsonObject Entry() => new()
    {
        ["command"] = launch.Program,
        ["args"] = new JsonArray([.. Arguments().Select(each => (JsonNode)each)]),
    };

    // Plain JSON only. A file with comments would lose them when it is written back, so it is left for the person.
    static JsonObject Load(string file, AiClient client)
    {
        var text = File.Exists(file) ? File.ReadAllText(file) : "";
        if (string.IsNullOrWhiteSpace(text))
        {
            return [];
        }

        try
        {
            return JsonNode.Parse(text) as JsonObject ?? throw Refused(client, $"{file} is not a JSON object");
        }
        catch (JsonException error)
        {
            throw Refused(client, $"{file} is not plain JSON", error);
        }
    }

    // The object that holds the client's servers, or null when the file has none yet.
    static JsonObject? Existing(JsonObject root, AiClient client) => root[client.File!.RootKey] switch
    {
        null => null,
        JsonObject servers => servers,
        _ => throw Refused(client, $"\"{client.File.RootKey}\" in its file is not an object"),
    };

    static JsonObject Added(JsonObject root, AiClient client)
    {
        var servers = new JsonObject();
        root[client.File!.RootKey] = servers;
        return servers;
    }

    static InvalidOperationException Refused(AiClient client, string why, Exception? inner = null) =>
        new($"{client.Name} was left alone because {why}. Add the command by hand.", inner);

    // The temp file sits beside the target, so the move is atomic. A linked file stays a link. Other entries may hold
    // keys in their environment, so the new file is made with the old file's mode and is never wider for a moment.
    static void Save(string file, JsonObject root)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(file)!); // a full path always has a parent folder
        var info = new FileInfo(file);
        var target = info.LinkTarget is null ? file : info.ResolveLinkTarget(true)!.FullName;
        var temp = $"{target}.{Environment.ProcessId}.tmp";
        var options = new FileStreamOptions { Mode = FileMode.Create, Access = FileAccess.Write };
        if (!OperatingSystem.IsWindows())
        {
            options.UnixCreateMode = File.Exists(target) ? File.GetUnixFileMode(target) : UnixFileMode.UserRead | UnixFileMode.UserWrite;
        }

        using (var writer = new StreamWriter(temp, options))
        {
            writer.Write(root.ToJsonString(s_write) + "\n");
        }

        File.Move(temp, target, true);
    }

    // A path with a space or a shell character would split or expand in a terminal, so it is wrapped. A POSIX shell
    // reads single quotes as they are, and a Windows terminal reads double quotes.
    static string Quoted(string text) => OperatingSystem.IsWindows() ? WindowsQuoted(text) : PosixQuoted(text);

    internal static string PosixQuoted(string text) =>
        text.Length > 0 && text.All(IsPlain) ? text : $"'{text.Replace("'", "'\\''")}'";

    static bool IsPlain(char each) => char.IsAsciiLetterOrDigit(each) || "/._-:=+,@%".Contains(each);

    internal static string WindowsQuoted(string text) =>
        text.Length > 0 && text.All(each => !char.IsWhiteSpace(each) && each != '"') ? text : $"\"{text.Replace("\"", "\\\"")}\"";
}
