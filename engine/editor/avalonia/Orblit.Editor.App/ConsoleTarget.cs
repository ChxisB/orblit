using System.ComponentModel;
using System.Text;
using System.Text.RegularExpressions;

namespace Orblit.Editor.App;

/// <summary>
/// A console the game ships to. The maker's SDK, a licence file and a packager come from the user, under their
/// own agreement. The target checks that each exists and runs the user's command on the build Export all made.
/// It claims nothing about what the command does.
/// </summary>
internal sealed partial record ConsoleTarget(string Name, string Sdk, string License, string Command)
{
    /// <summary>The consoles the dialog offers. Each is also the name of the preset that builds for it.</summary>
    public static readonly string[] Names = ["Switch", "PlayStation", "Xbox"];

    static readonly string[] Placeholders = ["content", "sdk", "license"];

    /// <summary>What is wrong before the command can run, or null. It names the first thing to fix.</summary>
    public string? Problem(string folder)
    {
        if (Sdk.Length == 0 || !Directory.Exists(Sdk))
        {
            return Sdk.Length == 0 ? $"Enter the path to the {Name} SDK." : $"The {Name} SDK folder was not found at {Sdk}.";
        }

        if (License.Length == 0 || !File.Exists(License))
        {
            return License.Length == 0 ? $"Enter the path to the {Name} licence file." : $"The {Name} licence file was not found at {License}.";
        }

        // An empty first word, from "" at the start, is no program, and the runner would throw on it.
        if (Words() is not [{ Length: > 0 }, ..])
        {
            return $"Enter the {Name} packager command.";
        }

        if (Placeholder().Matches(Command).Select(match => match.Groups[1].Value).FirstOrDefault(word => !Placeholders.Contains(word)) is { } unknown)
        {
            return $"The command uses {{{unknown}}}, which is not one of {{content}}, {{sdk}} and {{license}}.";
        }

        return Directory.Exists(Content(folder)) ? null : $"There is no {Name} folder in {folder} yet. Export a preset named {Name} with Export all, or put the build there yourself.";
    }

    /// <summary>Runs the command on the build and returns why it failed, or null when it worked. Call it after <see cref="Problem"/> gives null.</summary>
    public async Task<string?> Package(string folder, ToolRunner run)
    {
        var words = Words().Select(word => Fill(word, folder)).ToList();
        try
        {
            var result = await run(words[0], words[1..]);
            return result.ExitCode == 0 ? null : $"The {Name} packager stopped with code {result.ExitCode}. {result.Tail()}";
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or Win32Exception)
        {
            return error.Message;
        }
    }

    // The folder Export all made for the preset of this name.
    string Content(string folder) => Path.Combine(folder, ExportBatch.FolderName(Name));

    string Fill(string word, string folder) => Placeholder().Replace(word, match => match.Groups[1].Value switch
    {
        "content" => Content(folder),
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
