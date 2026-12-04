using System.ComponentModel;

namespace Orblit.Editor.App.Tests;

public sealed class ConsoleTargetTests : IDisposable
{
    readonly string _root = Directory.CreateTempSubdirectory("orblit-console").FullName;

    public void Dispose() => Directory.Delete(_root, true);

    string Build => Path.Combine(_root, "out", "Switch");

    // An SDK folder, a license file and the folder to package.
    ConsoleTarget Ready(string command = "pack {content}", string name = "Switch")
    {
        var sdk = Path.Combine(_root, "sdk dir");
        Directory.CreateDirectory(sdk);
        var license = Path.Combine(_root, "license.key");
        File.WriteAllText(license, "key");
        Directory.CreateDirectory(Build);
        return new ConsoleTarget(name, sdk, license, command);
    }

    [Fact]
    public void A_target_with_every_piece_has_no_problem()
    {
        Assert.Null(Ready().Problem(Build));
    }

    [Fact]
    public void Each_missing_piece_has_its_own_message_in_the_order_to_fix_them()
    {
        var ready = Ready("pack {content} {sdk} {license}");

        Assert.Equal("Enter the path to the Switch SDK.", (ready with { Sdk = "" }).Problem(Build));
        Assert.Equal($"The Switch SDK folder was not found at {_root}/nope.", (ready with { Sdk = $"{_root}/nope" }).Problem(Build));
        Assert.Equal("Enter the path to the Switch license file.", (ready with { License = "" }).Problem(Build));
        Assert.Equal($"The Switch license file was not found at {_root}/nope.key.", (ready with { License = $"{_root}/nope.key" }).Problem(Build));
        Assert.Equal("Enter the Switch packager command.", (ready with { Command = "  " }).Problem(Build));
        Assert.Equal(
            $"The Switch build folder was not found at {_root}/empty. Export a preset named Switch with Export all, or pick the folder in Build to package.",
            ready.Problem($"{_root}/empty"));
        Assert.Equal(
            "Pick the folder to package for Switch. Use Build to package, or pick a folder for every build under All builds.",
            ready.Problem(""));
    }

    [Fact]
    public void A_command_that_names_neither_the_sdk_nor_the_license_needs_neither()
    {
        var target = new ConsoleTarget("Switch", "", "", "pack {content}");
        Directory.CreateDirectory(Build);

        Assert.Null(target.Problem(Build));
    }

    [Fact]
    public void Only_the_pieces_the_command_names_are_checked()
    {
        var ready = Ready();
        Directory.CreateDirectory(Build);

        Assert.Equal("Enter the path to the Switch SDK.", (ready with { Sdk = "", Command = "pack {sdk}" }).Problem(Build));
        Assert.Null((ready with { License = "", Command = "pack {sdk}" }).Problem(Build));
        Assert.Equal("Enter the path to the Switch license file.", (ready with { License = "", Command = "pack {license}" }).Problem(Build));
        Assert.Null((ready with { Sdk = "", Command = "pack {license}" }).Problem(Build));
    }

    [Fact]
    public void An_empty_command_is_the_first_thing_to_fix()
    {
        Assert.Equal("Enter the Switch packager command.", new ConsoleTarget("Switch", "", "", "").Problem(Build));
    }

    [Fact]
    public void A_command_that_starts_with_an_empty_word_has_no_program_to_run()
    {
        Assert.Equal("Enter the Switch packager command.", Ready("\"\" {content}").Problem(Build));
    }

    [Fact]
    public void A_placeholder_that_is_not_known_is_named()
    {
        Assert.Equal(
            "The command uses {output}, which is not one of {content}, {sdk} and {license}.",
            Ready("pack {output}").Problem(Build));
    }

    [Fact]
    public async Task The_command_runs_as_a_program_with_the_placeholders_filled_and_a_space_in_a_path_kept()
    {
        var target = Ready("\"{sdk}/bin/packer\" --in {content} --key {license} --verbose");
        string? program = null;
        IReadOnlyList<string> arguments = [];

        var failure = await target.Package(Build, (run, args) =>
        {
            program = run;
            arguments = args;
            return Task.FromResult(new ToolResult(0, ""));
        });

        Assert.Null(failure);
        Assert.Equal(Path.Combine(_root, "sdk dir", "bin", "packer").Replace('\\', '/'), program!.Replace('\\', '/'));
        Assert.Equal(["--in", Build, "--key", Path.Combine(_root, "license.key"), "--verbose"], arguments);
    }

    [Fact]
    public async Task A_command_that_fails_says_its_code_and_the_end_of_its_output()
    {
        var failure = await Ready().Package(Build, (_, _) => Task.FromResult(new ToolResult(3, "starting\nbad license\n")));

        Assert.Equal("The Switch packager stopped with code 3. starting\nbad license", failure);
    }

    [Fact]
    public async Task A_command_that_cannot_start_says_why()
    {
        var failure = await Ready().Package(Build, (_, _) => throw new Win32Exception("No such file"));

        Assert.Equal("No such file", failure);
    }

    [Fact]
    public async Task A_command_that_was_stopped_or_ran_too_long_says_so()
    {
        var stopped = await Ready().Package(Build, (_, _) => throw new OperationCanceledException());
        var slow = await Ready().Package(Build, (_, _) => throw new TimeoutException("packer ran for more than 60 minutes and was stopped."));

        Assert.Equal("The Switch packager was stopped.", stopped);
        Assert.Equal("packer ran for more than 60 minutes and was stopped.", slow);
    }

    [Fact]
    public async Task A_value_with_a_semicolon_is_one_argument_and_not_a_second_command()
    {
        var target = Ready("pack {content}", "Xbox") with { Sdk = Directory.CreateDirectory(Path.Combine(_root, "a; rm -rf b")).FullName, Command = "pack {sdk}" };

        string[] seen = [];
        await target.Package(Build, (_, args) =>
        {
            seen = [.. args];
            return Task.FromResult(new ToolResult(0, ""));
        });

        Assert.Equal([Path.Combine(_root, "a; rm -rf b")], seen);
    }
}
