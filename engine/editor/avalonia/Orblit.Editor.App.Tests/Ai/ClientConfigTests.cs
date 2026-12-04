using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class ClientConfigTests : IDisposable
{
    // The path quoted the way this system's terminal reads it.
    static readonly string HeroQuest = OperatingSystem.IsWindows() ? "\"/games/Hero Quest\"" : "'/games/Hero Quest'";

    readonly string _root = Directory.CreateTempSubdirectory("client-config").FullName;
    readonly string _home;
    readonly string _settings;
    readonly ClientConfig _config;

    static AiClient Named(string name) => ClientConfig.Clients.Single(each => each.Name == name);

    public ClientConfigTests()
    {
        _home = Path.Combine(_root, "home");
        _settings = Path.Combine(_root, "settings");
        _config = new ClientConfig(_home, _settings, new EditorLaunch("/apps/orblit", []), "/games/Hero Quest");
    }

    public void Dispose() => Directory.Delete(_root, true);

    string FileOfClient(string name) => _config.FileOf(Named(name))!;

    JsonObject Read(string name) => (JsonObject)JsonNode.Parse(File.ReadAllText(FileOfClient(name)))!;

    void Put(string name, string text)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(FileOfClient(name))!);
        File.WriteAllText(FileOfClient(name), text);
    }

    [Fact]
    public void Connecting_makes_the_file_and_folder_when_there_are_none()
    {
        _config.Connect(Named("Cursor"));

        var entry = Read("Cursor")["mcpServers"]![ClientConfig.EntryName]!;
        Assert.Equal("/apps/orblit", (string)entry["command"]!);
        Assert.Equal(["--mcp", "--attach", "--project", "/games/Hero Quest"], entry["args"]!.AsArray().Select(each => (string)each!));
        Assert.True(_config.IsConnected(Named("Cursor")));
    }

    [Fact]
    public void Each_client_keeps_its_files_under_the_folder_that_suits_it()
    {
        Assert.Equal(Path.Combine(_home, ".cursor/mcp.json"), FileOfClient("Cursor"));
        Assert.Equal(Path.Combine(_settings, "Claude/claude_desktop_config.json"), FileOfClient("Claude Desktop"));
        Assert.Equal(Path.Combine(_settings, "Code/User/mcp.json"), FileOfClient("VS Code"));
    }

    [Fact]
    public void VS_Code_keeps_its_servers_under_its_own_root_key()
    {
        _config.Connect(Named("VS Code"));

        Assert.NotNull(Read("VS Code")["servers"]![ClientConfig.EntryName]);
        Assert.Null(Read("VS Code")["mcpServers"]);
    }

    [Fact]
    public void Connecting_keeps_every_other_entry_and_setting()
    {
        Put("Claude Desktop", """{"theme":"dark","mcpServers":{"other":{"command":"x","env":{"KEY":"secret"}}}}""");

        _config.Connect(Named("Claude Desktop"));

        var root = Read("Claude Desktop");
        Assert.Equal("dark", (string)root["theme"]!);
        Assert.Equal("secret", (string)root["mcpServers"]!["other"]!["env"]!["KEY"]!);
        Assert.NotNull(root["mcpServers"]![ClientConfig.EntryName]);
    }

    [Fact]
    public void An_empty_file_is_treated_as_an_empty_object()
    {
        Put("Cursor", "  \n");

        _config.Connect(Named("Cursor"));

        Assert.True(_config.IsConnected(Named("Cursor")));
    }

    [Fact]
    public void Removing_takes_out_only_this_entry()
    {
        Put("Cursor", """{"mcpServers":{"other":{"command":"x"}}}""");
        _config.Connect(Named("Cursor"));

        _config.Disconnect(Named("Cursor"));

        var servers = Read("Cursor")["mcpServers"]!.AsObject();
        Assert.False(_config.IsConnected(Named("Cursor")));
        Assert.Equal(["other"], servers.Select(each => each.Key));
    }

    [Fact]
    public void Removing_from_a_missing_file_does_nothing()
    {
        _config.Disconnect(Named("Cursor"));

        Assert.False(File.Exists(FileOfClient("Cursor")));
    }

    [Fact]
    public void An_entry_for_another_project_is_not_a_connection()
    {
        _config.Connect(Named("Cursor"));
        var elsewhere = new ClientConfig(_home, _settings, new EditorLaunch("/apps/orblit", []), "/games/Other");

        Assert.False(elsewhere.IsConnected(Named("Cursor")));
        elsewhere.Connect(Named("Cursor"));
        Assert.True(elsewhere.IsConnected(Named("Cursor")));
        Assert.False(_config.IsConnected(Named("Cursor")));
    }

    [Fact]
    public void Removing_leaves_an_entry_that_belongs_to_another_project()
    {
        var elsewhere = new ClientConfig(_home, _settings, new EditorLaunch("/apps/orblit", []), "/games/Other");
        elsewhere.Connect(Named("Cursor"));

        _config.Disconnect(Named("Cursor"));

        Assert.True(elsewhere.IsConnected(Named("Cursor")));
    }

    [Theory]
    [InlineData("{ // a comment\n  \"mcpServers\": {} }")]
    [InlineData("[1, 2]")]
    [InlineData("""{"mcpServers": []}""")]
    [InlineData("{ not json")]
    public void A_file_that_is_not_plain_JSON_is_left_untouched(string text)
    {
        Put("Cursor", text);

        var error = Assert.Throws<InvalidOperationException>(() => _config.Connect(Named("Cursor")));

        Assert.Contains("Add the command by hand", error.Message);
        Assert.Equal(text, File.ReadAllText(FileOfClient("Cursor")));
        Assert.Empty(Directory.GetFiles(Path.GetDirectoryName(FileOfClient("Cursor"))!, "*.tmp"));
    }

    [Theory]
    [InlineData("")]
    [InlineData("relative/folder")]
    public void A_folder_that_is_not_absolute_is_refused(string folder)
    {
        var config = new ClientConfig(folder, folder, new EditorLaunch("/apps/orblit", []), "/games/Hero");

        Assert.Throws<InvalidOperationException>(() => config.Connect(Named("Cursor")));
        Assert.Throws<InvalidOperationException>(() => config.FileOf(Named("VS Code")));
        Assert.False(config.IsConnected(Named("Cursor")));
    }

    [Fact]
    public void A_client_with_no_file_cannot_be_written_and_gets_a_command_to_paste()
    {
        Assert.Null(_config.FileOf(Named("Codex")));
        Assert.Throws<InvalidOperationException>(() => _config.Connect(Named("Codex")));
        Assert.Equal(
            $"claude mcp add orblit -- /apps/orblit --mcp --attach --project {HeroQuest}",
            _config.PasteText(Named("Claude Code")));
        Assert.StartsWith("codex mcp add orblit -- ", _config.PasteText(Named("Codex")));
    }

    [Fact]
    public void The_plain_command_line_quotes_a_path_with_a_space_and_holds_no_token()
    {
        Assert.Equal($"/apps/orblit --mcp --attach --project {HeroQuest}", _config.CommandLine());
    }

    [Theory]
    [InlineData("/games/Hero", "/games/Hero")]
    [InlineData("/games/Hero Quest", "'/games/Hero Quest'")]
    [InlineData("/games/$HOME", "'/games/$HOME'")]
    [InlineData("/games/`id`", "'/games/`id`'")]
    [InlineData("/games/a;b", "'/games/a;b'")]
    [InlineData("/games/it's", "'/games/it'\\''s'")]
    [InlineData("", "''")]
    public void A_posix_shell_gets_single_quotes_for_anything_that_is_not_plain(string text, string expected)
    {
        Assert.Equal(expected, ClientConfig.PosixQuoted(text));
    }

    [Theory]
    [InlineData("C:\\games\\Hero", "C:\\games\\Hero")]
    [InlineData("C:\\games\\Hero Quest", "\"C:\\games\\Hero Quest\"")]
    [InlineData("a\"b", "\"a\\\"b\"")]
    public void A_windows_terminal_gets_double_quotes_for_a_space_or_a_quote(string text, string expected)
    {
        Assert.Equal(expected, ClientConfig.WindowsQuoted(text));
    }

    [Fact]
    public void A_development_run_names_the_file_the_dotnet_host_runs()
    {
        var config = new ClientConfig(_home, _settings, new EditorLaunch("/usr/bin/dotnet", ["/build/Editor.dll"]), "/games/Hero");

        config.Connect(Named("Cursor"));

        var args = Read("Cursor")["mcpServers"]![ClientConfig.EntryName]!["args"]!.AsArray().Select(each => (string)each!);
        Assert.Equal(["/build/Editor.dll", "--mcp", "--attach", "--project", "/games/Hero"], args);
    }

    [Fact]
    public void A_file_that_other_people_cannot_read_stays_that_way()
    {
        // File modes are a Unix idea, so there is nothing to keep on Windows.
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        Put("Cursor", """{"mcpServers":{"other":{"env":{"KEY":"secret"}}}}""");
        File.SetUnixFileMode(FileOfClient("Cursor"), UnixFileMode.UserRead | UnixFileMode.UserWrite);

        _config.Connect(Named("Cursor"));

        Assert.Equal(UnixFileMode.UserRead | UnixFileMode.UserWrite, File.GetUnixFileMode(FileOfClient("Cursor")));
    }
}
