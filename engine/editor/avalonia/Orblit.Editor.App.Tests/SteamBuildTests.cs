using System.ComponentModel;

namespace Orblit.Editor.App.Tests;

public sealed class SteamBuildTests : IDisposable
{
    readonly string _root = Directory.CreateTempSubdirectory("orblit-steam").FullName;

    public void Dispose() => Directory.Delete(_root, true);

    static SteamSetup Setup(string app = "480", string branch = "beta", params (string Preset, string Id)[] depots) =>
        new(app, branch, depots.ToDictionary(depot => depot.Preset, depot => depot.Id));

    // A folder with a build for each preset, and a file that stands in for steamcmd.
    (string Folder, string Program) Built(params string[] presets)
    {
        var folder = Path.Combine(_root, "out");
        foreach (var preset in presets)
        {
            Directory.CreateDirectory(Path.Combine(folder, preset));
        }

        var program = Path.Combine(_root, "steamcmd");
        File.WriteAllText(program, "");
        return (folder, program);
    }

    static string Lines(params string[] lines) => string.Join("\n", lines) + "\n";

    [Fact]
    public void The_script_has_a_depot_for_each_platform_with_an_id_in_the_order_steam_lists_them()
    {
        var text = SteamBuild.AppFile(Setup(depots: [("Linux", "483"), ("macOS", "481"), ("Windows Desktop", "482")]), "/games/out").ReplaceLineEndings("\n");

        var depot = (string id, string folder) => new[]
        {
            $"\t\t\"{id}\"", "\t\t{", "\t\t\t\"FileMapping\"", "\t\t\t{",
            $"\t\t\t\t\"LocalPath\" \"{folder}/*\"", "\t\t\t\t\"DepotPath\" \".\"", "\t\t\t\t\"recursive\" \"1\"",
            "\t\t\t}", "\t\t}",
        };
        Assert.Equal(
            Lines(
                [
                    "\"AppBuild\"", "{",
                    "\t\"AppID\" \"480\"",
                    "\t\"Desc\" \"Uploaded from the Orblit editor\"",
                    "\t\"ContentRoot\" \"/games/out\"",
                    $"\t\"BuildOutput\" \"{Path.Combine("/games/out", "steam_upload", "output")}\"",
                    "\t\"SetLive\" \"beta\"",
                    "\t\"Depots\"", "\t{",
                    .. depot("481", "macOS"), .. depot("482", "Windows Desktop"), .. depot("483", "Linux"),
                    "\t}", "}",
                ]),
            text);
    }

    [Fact]
    public void A_platform_with_no_id_has_no_depot_and_no_branch_leaves_out_set_live()
    {
        var text = SteamBuild.AppFile(Setup(branch: "", depots: [("macOS", "481"), ("Linux", "")]), "/games/out");

        Assert.DoesNotContain("SetLive", text);
        Assert.Contains("\"481\"", text);
        Assert.DoesNotContain("Linux", text);
    }

    [Fact]
    public void A_quote_or_a_backslash_in_a_value_is_escaped()
    {
        var text = SteamBuild.AppFile(Setup(branch: "a\"b", depots: [("macOS", "481")]), "C:\\Games\\out");

        Assert.Contains("\"ContentRoot\" \"C:\\\\Games\\\\out\"", text);
        Assert.Contains("\"SetLive\" \"a\\\"b\"", text);
    }

    [Fact]
    public void A_complete_setup_has_no_problem()
    {
        var (folder, program) = Built("macOS", "Linux");

        Assert.Null(SteamBuild.Problem(Setup(depots: [("macOS", "481"), ("Linux", "483")]), folder, program, "builder"));
    }

    [Theory]
    [InlineData("", "481", "Enter the Steam app id. It is a number.")]
    [InlineData("48x", "481", "Enter the Steam app id. It is a number.")]
    [InlineData("480", "", "Enter a depot id for at least one platform.")]
    [InlineData("480", "4 81", "The depot id for macOS must be a number.")]
    public void Each_wrong_id_is_named_before_anything_runs(string app, string depot, string message)
    {
        var (folder, program) = Built("macOS");

        Assert.Equal(message, SteamBuild.Problem(Setup(app, depots: [("macOS", depot)]), folder, program, "builder"));
    }

    [Fact]
    public void A_depot_whose_build_folder_is_missing_is_named()
    {
        var (folder, program) = Built("macOS");

        var problem = SteamBuild.Problem(Setup(depots: [("macOS", "481"), ("Linux", "483")]), folder, program, "builder");

        Assert.Equal($"Export all has not made a Linux folder in {folder} yet.", problem);
    }

    [Fact]
    public void A_missing_program_or_account_is_named()
    {
        var (folder, program) = Built("macOS");
        var setup = Setup(depots: [("macOS", "481")]);

        Assert.Equal("Enter the path to steamcmd.", SteamBuild.Problem(setup, folder, "", "builder"));
        Assert.Equal($"steamcmd was not found at {program}x.", SteamBuild.Problem(setup, folder, program + "x", "builder"));
        Assert.Equal("Enter the Steam account that uploads.", SteamBuild.Problem(setup, folder, program, ""));
    }

    [Fact]
    public async Task An_upload_writes_the_script_and_runs_steamcmd_on_it_and_a_zero_exit_is_success()
    {
        var (folder, program) = Built("macOS");
        var setup = Setup(depots: [("macOS", "481")]);
        string? ran = null;
        string[] given = [];

        var failure = await SteamBuild.Upload(setup, folder, (program, "builder"), (tool, arguments) =>
        {
            ran = tool;
            given = [.. arguments];
            return Task.FromResult(new ToolResult(0, "Success"));
        });

        var script = Path.Combine(folder, "steam_upload", "app_build_480.vdf");
        Assert.Null(failure);
        Assert.Equal(program, ran);
        Assert.Equal(["+login", "builder", "+run_app_build", script, "+quit"], given);
        Assert.Equal(SteamBuild.AppFile(setup, folder), File.ReadAllText(script));
        Assert.True(Directory.Exists(Path.Combine(folder, "steam_upload", "output")));
    }

    [Fact]
    public async Task A_nonzero_exit_fails_with_the_last_lines_of_what_steamcmd_printed()
    {
        var (folder, program) = Built("macOS");

        var failure = await SteamBuild.Upload(Setup(depots: [("macOS", "481")]), folder, (program, "builder"),
            (_, _) => Task.FromResult(new ToolResult(5, "Logging in\n\nERROR! Login failure: Account Logon Denied\n")));

        Assert.Equal("steamcmd stopped with code 5. Logging in\nERROR! Login failure: Account Logon Denied", failure);
    }

    [Fact]
    public async Task A_program_that_cannot_start_fails_with_the_reason()
    {
        var (folder, program) = Built("macOS");

        var failure = await SteamBuild.Upload(Setup(depots: [("macOS", "481")]), folder, (program, "builder"), (_, _) => throw new Win32Exception("Permission denied"));

        Assert.Equal("Permission denied", failure);
    }

    [Fact]
    public async Task An_upload_that_was_stopped_or_ran_too_long_says_so()
    {
        var (folder, program) = Built("macOS");
        var setup = Setup(depots: [("macOS", "481")]);

        var stopped = await SteamBuild.Upload(setup, folder, (program, "builder"), (_, _) => throw new OperationCanceledException());
        var slow = await SteamBuild.Upload(setup, folder, (program, "builder"), (_, _) => throw new TimeoutException("steamcmd ran for more than 60 minutes and was stopped."));

        Assert.Equal("The steamcmd upload was stopped.", stopped);
        Assert.Equal("steamcmd ran for more than 60 minutes and was stopped.", slow);
    }
}
