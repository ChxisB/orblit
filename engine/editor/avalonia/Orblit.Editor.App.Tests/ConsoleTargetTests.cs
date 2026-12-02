using System.ComponentModel;

namespace Orblit.Editor.App.Tests;

public sealed class ConsoleTargetTests : IDisposable
{
    readonly string _root = Directory.CreateTempSubdirectory("orblit-console").FullName;

    public void Dispose() => Directory.Delete(_root, true);

    string Folder => Path.Combine(_root, "out");

    // An SDK folder, a licence file and the folder Export all makes for the console.
    ConsoleTarget Ready(string command = "pack {content}", string name = "Switch")
    {
        var sdk = Path.Combine(_root, "sdk dir");
        Directory.CreateDirectory(sdk);
        var license = Path.Combine(_root, "licence.key");
        File.WriteAllText(license, "key");
        Directory.CreateDirectory(Path.Combine(Folder, name.Replace('/', '_')));
        return new ConsoleTarget(name, sdk, license, command);
    }

    [Fact]
    public void A_target_with_every_piece_has_no_problem()
    {
        Assert.Null(Ready().Problem(Folder));
    }

    [Fact]
    public void Each_missing_piece_has_its_own_message_in_the_order_to_fix_them()
    {
        var ready = Ready();

        Assert.Equal("Enter the path to the Switch SDK.", (ready with { Sdk = "" }).Problem(Folder));
        Assert.Equal($"The Switch SDK folder was not found at {_root}/nope.", (ready with { Sdk = $"{_root}/nope" }).Problem(Folder));
        Assert.Equal("Enter the path to the Switch licence file.", (ready with { License = "" }).Problem(Folder));
        Assert.Equal($"The Switch licence file was not found at {_root}/nope.key.", (ready with { License = $"{_root}/nope.key" }).Problem(Folder));
        Assert.Equal("Enter the Switch packager command.", (ready with { Command = "  " }).Problem(Folder));
        Assert.Equal(
            $"There is no Switch folder in {_root}/empty yet. Export a preset named Switch with Export all, or put the build there yourself.",
            ready.Problem($"{_root}/empty"));
    }

    [Fact]
    public void A_command_that_starts_with_an_empty_word_has_no_program_to_run()
    {
        Assert.Equal("Enter the Switch packager command.", Ready("\"\" {content}").Problem(Folder));
    }

    [Fact]
    public void A_placeholder_that_is_not_known_is_named()
    {
        Assert.Equal(
            "The command uses {output}, which is not one of {content}, {sdk} and {license}.",
            Ready("pack {output}").Problem(Folder));
    }

    [Fact]
    public async Task The_command_runs_as_a_program_with_the_placeholders_filled_and_a_space_in_a_path_kept()
    {
        var target = Ready("\"{sdk}/bin/packer\" --in {content} --key {license} --verbose");
        string? program = null;
        IReadOnlyList<string> arguments = [];

        var failure = await target.Package(Folder, (run, args) =>
        {
            program = run;
            arguments = args;
            return Task.FromResult(new ToolResult(0, ""));
        });

        Assert.Null(failure);
        Assert.Equal(Path.Combine(_root, "sdk dir", "bin", "packer").Replace('\\', '/'), program!.Replace('\\', '/'));
        Assert.Equal(["--in", Path.Combine(Folder, "Switch"), "--key", Path.Combine(_root, "licence.key"), "--verbose"], arguments);
    }

    [Fact]
    public async Task The_console_name_is_cleaned_to_the_folder_export_all_made()
    {
        var target = Ready("pack {content}", "Play/Station");

        string[] seen = [];
        await target.Package(Folder, (_, args) =>
        {
            seen = [.. args];
            return Task.FromResult(new ToolResult(0, ""));
        });

        Assert.Equal([Path.Combine(Folder, "Play_Station")], seen);
        Assert.Null(target.Problem(Folder));
    }

    [Fact]
    public async Task A_command_that_fails_says_its_code_and_the_end_of_its_output()
    {
        var failure = await Ready().Package(Folder, (_, _) => Task.FromResult(new ToolResult(3, "starting\nbad licence\n")));

        Assert.Equal("The Switch packager stopped with code 3. starting\nbad licence", failure);
    }

    [Fact]
    public async Task A_command_that_cannot_start_says_why()
    {
        var failure = await Ready().Package(Folder, (_, _) => throw new Win32Exception("No such file"));

        Assert.Equal("No such file", failure);
    }

    [Fact]
    public async Task A_value_with_a_semicolon_is_one_argument_and_not_a_second_command()
    {
        var target = Ready("pack {content}", "Xbox") with { Sdk = Directory.CreateDirectory(Path.Combine(_root, "a; rm -rf b")).FullName, Command = "pack {sdk}" };

        string[] seen = [];
        await target.Package(Folder, (_, args) =>
        {
            seen = [.. args];
            return Task.FromResult(new ToolResult(0, ""));
        });

        Assert.Equal([Path.Combine(_root, "a; rm -rf b")], seen);
    }
}
