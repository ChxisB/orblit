using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;

namespace Orblit.Editor.App;

/// <summary>A way to export the project, as a section of export_presets.cfg names it. The path is a full path, or empty.</summary>
internal sealed record ExportPreset(string Name, string Platform, string Path);

/// <summary>Reads the project's export presets from export_presets.cfg, adds one for a platform and copies one under a new name.</summary>
internal static partial class ExportPresets
{
    const string FileName = "export_presets.cfg";

    /// <summary>
    /// The presets in the order the file numbers them, or none when the file is missing.
    /// shortcut: a value with an escaped quote keeps its backslash, as in <see cref="ProjectSettings"/>.
    /// </summary>
    public static IReadOnlyList<ExportPreset> Read(string project)
    {
        var file = System.IO.Path.Combine(project, FileName);
        if (!File.Exists(file))
        {
            return [];
        }

        List<Dictionary<string, string>> sections = [];
        Dictionary<string, string>? keys = null;
        foreach (var line in File.ReadLines(file))
        {
            var equals = line.IndexOf('=');
            if (line.StartsWith('['))
            {
                // A preset's options sit in a section of their own, which this skips.
                keys = PresetHeading().IsMatch(line) ? [] : null;
                if (keys is not null)
                {
                    sections.Add(keys);
                }
            }
            else if (keys is not null && equals > 0)
            {
                keys[line[..equals]] = line[(equals + 1)..].Trim('"');
            }
        }

        return [.. sections.Select(keys => new ExportPreset(keys.GetValueOrDefault("name", ""), keys.GetValueOrDefault("platform", ""), FullPath(keys.GetValueOrDefault("export_path", ""), project)))];
    }

    // The engine reads a relative export path from the project's folder.
    static string FullPath(string path, string project) => path.Length == 0 ? "" : System.IO.Path.GetFullPath(path, project);

    /// <summary>
    /// The reason a name cannot name a new preset, or null when it can. The engine finds a preset by its name and
    /// Export all makes a folder from it, so two names that make one folder count as taken. A quote or a backslash
    /// would break the line that holds the name.
    /// </summary>
    internal static string? Problem(IEnumerable<string> taken, string name)
    {
        if (string.IsNullOrWhiteSpace(name))
        {
            return "Name the setup.";
        }

        if (name.Any(c => c is '"' or '\\' || char.IsControl(c)))
        {
            return "A name cannot hold a quote, a backslash or a line break.";
        }

        var same = taken.FirstOrDefault(each => string.Equals(ExportBatch.FolderName(each), ExportBatch.FolderName(name), StringComparison.OrdinalIgnoreCase));
        return same is null ? null : $"A setup called {same} already exists.";
    }

    /// <summary>
    /// Adds a preset for a platform from <see cref="ExportPlatform.All"/>, named after the platform. A platform for
    /// a phone or a Mac also needs textures imported for its GPUs, which the project's settings turn on. Throws
    /// <see cref="InvalidOperationException"/> when another preset already has the platform's name.
    /// </summary>
    internal static void Add(string project, string platform)
    {
        var row = ExportPlatform.All.Single(each => each.Name == platform);
        Require(Problem(Read(project).Select(preset => preset.Name), row.Name));
        var name = ProjectSettings.NameOf(project);
        var game = string.Concat(name.Where(c => char.IsAsciiLetterOrDigit(c) || c is ' ' or '-' or '_')).Trim();
        game = game.Length > 0 ? game : "Game";
        // A bundle id part starts with a letter.
        var word = string.Concat(game.Where(char.IsAsciiLetterOrDigit)).ToLowerInvariant();
        word = word.Length > 0 && char.IsAsciiLetter(word[0]) ? word : "game" + word;
        var index = Read(project).Count;
        var text = new StringBuilder(index == 0 ? "" : "\n");
        text.Append(CultureInfo.InvariantCulture, $"[preset.{index}]\n\nname=\"{row.Name}\"\nplatform=\"{row.Name}\"\nrunnable=true\n");
        text.Append(CultureInfo.InvariantCulture, $"export_filter=\"all_resources\"\ninclude_filter=\"\"\nexclude_filter=\"\"\nexport_path=\"{row.Path.Replace("{game}", game)}\"\n\n");
        text.Append(CultureInfo.InvariantCulture, $"[preset.{index}.options]\n\n");
        foreach (var option in row.Options)
        {
            text.Append(option.Replace("{word}", word)).Append('\n');
        }

        if (row.MobileTextures)
        {
            ProjectSettings.SetValue(project, "rendering", "textures/vram_compression/import_etc2_astc=true");
        }

        File.AppendAllText(System.IO.Path.Combine(project, FileName), text.ToString());
    }

    /// <summary>
    /// Adds a preset with the platform, the filters and every option of another, under a new name. Its app goes to
    /// a folder of its own, so the two do not overwrite each other. Throws <see cref="InvalidOperationException"/>
    /// when the name is no good or the source is not there.
    /// </summary>
    internal static void Copy(string project, string source, string name)
    {
        var presets = Read(project);
        var at = presets.ToList().FindIndex(preset => preset.Name == source);
        if (at < 0)
        {
            throw new InvalidOperationException($"There is no setup called {source}.");
        }

        Require(Problem(presets.Select(preset => preset.Name), name));
        var file = System.IO.Path.Combine(project, FileName);
        var kept = presets[at].Path;
        var path = kept.Length == 0 ? "" : $"build/{ExportBatch.FolderName(name)}/{System.IO.Path.GetFileName(kept)}";
        var lines = Retarget(Section(File.ReadAllLines(file), at), presets.Count, (name, path));
        File.AppendAllText(file, "\n" + string.Join('\n', lines).TrimEnd() + "\n");
    }

    static void Require(string? problem)
    {
        if (problem is not null)
        {
            throw new InvalidOperationException(problem);
        }
    }

    // The lines of the nth preset, its options section too.
    static IEnumerable<string> Section(IEnumerable<string> lines, int at)
    {
        var seen = -1;
        foreach (var line in lines)
        {
            seen += PresetHeading().IsMatch(line) ? 1 : 0;
            if (seen == at)
            {
                yield return line;
            }
        }
    }

    // Numbers the headings anew and sets the name and the path. The options section keeps its keys as they are.
    static IEnumerable<string> Retarget(IEnumerable<string> lines, int index, (string Name, string Path) copy)
    {
        var options = false;
        foreach (var line in lines)
        {
            if (line.StartsWith('['))
            {
                options = line.EndsWith(".options]", StringComparison.Ordinal);
                yield return HeadingNumber().Replace(line, $"[preset.{index}", 1);
            }
            else if (!options && line.StartsWith("name=", StringComparison.Ordinal))
            {
                yield return $"name=\"{copy.Name}\"";
            }
            else if (!options && line.StartsWith("export_path=", StringComparison.Ordinal))
            {
                yield return $"export_path=\"{copy.Path}\"";
            }
            else
            {
                yield return line;
            }
        }
    }

    [GeneratedRegex(@"^\[preset\.\d+\]$")]
    private static partial Regex PresetHeading();

    [GeneratedRegex(@"^\[preset\.\d+")]
    private static partial Regex HeadingNumber();
}
