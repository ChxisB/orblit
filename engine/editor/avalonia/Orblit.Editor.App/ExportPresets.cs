using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;

namespace Orblit.Editor.App;

/// <summary>A way to export the project, as a section of export_presets.cfg names it. The path is a full path, or empty.</summary>
internal sealed record ExportPreset(string Name, string Platform, string Path);

/// <summary>Reads the project's export presets from export_presets.cfg and adds one for a platform.</summary>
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
    /// Adds a preset for a platform from <see cref="ExportPlatform.All"/>, named after the platform. A platform for
    /// a phone or a Mac also needs textures imported for its GPUs, which the project's settings turn on.
    /// </summary>
    internal static void Add(string project, string platform)
    {
        var row = ExportPlatform.All.Single(each => each.Name == platform);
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

    [GeneratedRegex(@"^\[preset\.\d+\]$")]
    private static partial Regex PresetHeading();
}
