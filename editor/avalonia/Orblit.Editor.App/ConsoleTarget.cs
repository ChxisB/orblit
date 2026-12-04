using System.ComponentModel;
using System.Text;
using System.Text.RegularExpressions;

namespace Orblit.Editor.App;

/// <summary>
/// A console the game ships to. The maker's SDK, a license file and a packager come from the user, under their
/// own agreement. The target checks the SDK and the license only when the command names them, and runs the
/// command on the folder to package. It claims nothing about what the command does.
/// </summary>
internal sealed partial record ConsoleTarget(string Name, string Sdk, string License, string Command)
{
    /// <summary>The consoles the dialog offers. Each is also the name of the preset whose build Export all packages.</summary>
    public static readonly string[] Names = ["Switch", "PlayStation", "Xbox"];

    static readonly string[] Placeholders = ["content", "sdk", "license"];

    /// <summary>What is wrong before the command can run on the folder to package, or null. It names the first thing to fix.</summary>
    public string? Problem(string build) => PieceProblem() ?? BuildProblem(build);

    string? PieceProblem()
    {
        // An empty first word, from "" at the start, is no program, and the runner would throw on it.
        if (Words() is not [{ Length: > 0 }, ..])
        {
            return $"Enter the {Name} packager command.";
        }

        var named = Placeholder().Matches(Command).Select(match => match.Groups[1].Value).ToList();
        if (named.FirstOrDefault(word => !Placeholders.Contains(word)) is { } unknown)
        {
            return $"The command uses {{{unknown}}}, which is not one of {{content}}, {{sdk}} and {{license}}.";
        }

        // A command that does not name the SDK or the license has no use for them, so they are not asked for.
        return (named.Contains("sdk") ? SdkProblem() : null) ?? (named.Contains("license") ? LicenseProblem() : null);
    }

    string? SdkProblem() =>
        Sdk.Length == 0 ? $"Enter the path to the {Name} SDK." : Directory.Exists(Sdk) ? null : $"The {Name} SDK folder was not found at {Sdk}.";

    string? LicenseProblem() =>
        License.Length == 0 ? $"Enter the path to the {Name} license file." : File.Exists(License) ? null : $"The {Name} license file was not found at {License}.";

    string? BuildProblem(string build) => build.Length switch
    {
        0 => $"Pick the folder to package for {Name}. Use Build to package, or pick a folder for every build under All builds.",
        _ when !Directory.Exists(build) => $"The {Name} build folder was not found at {build}. Export a preset named {Name} with Export all, or pick the folder in Build to package.",
        _ => null,
    };

    /// <summary>Runs the command on the folder and returns why it failed, or null when it worked. Call it after <see cref="Problem"/> gives null.</summary>
    public async Task<string?> Package(string build, ToolCall run)
    {
        var words = Words().Select(word => Fill(word, build)).ToList();
        try
        {
            var result = await run(words[0], words[1..]);
            return result.ExitCode == 0 ? null : $"The {Name} packager stopped with code {result.ExitCode}. {result.Tail()}";
        }
        catch (OperationCanceledException)
        {
            return $"The {Name} packager was stopped.";
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or Win32Exception or TimeoutException)
        {
            return error.Message;
        }
    }

    string Fill(string word, string build) => Placeholder().Replace(word, match => match.Groups[1].Value switch
    {
        "content" => build,
        "sdk" => Sdk,
        _ => License,
    });

    // The command is split into words and run directly, not through a shell, so a path with a space stays one
    // argument and a value from the fields cannot add a second command.
    List<string> Words()
    {
        List<string> words = [];
        var word = new StringBuilder();
        var quoted = false;
        var started = false;
        foreach (var each in Command)
        {
            if (each == '"')
            {
                quoted = !quoted;
                started = true;
            }
            else if (char.IsWhiteSpace(each) && !quoted)
            {
                if (started)
                {
                    words.Add(word.ToString());
                    word.Clear();
                    started = false;
                }
            }
            else
            {
                word.Append(each);
                started = true;
            }
        }

        if (started)
        {
            words.Add(word.ToString());
        }

        return words;
    }

    [GeneratedRegex(@"\{(\w*)\}")]
    private static partial Regex Placeholder();
}
