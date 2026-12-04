using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;

namespace Orblit.Editor.App;

/// <summary>A way to export the project, as a section of export_presets.cfg names it. The path is a full path, or empty.</summary>
internal sealed record ExportPreset(string Name, string Platform, string Path)
{
    /// <summary>The res:// paths of the scenes it exports, or null when it exports every resource.</summary>
    public IReadOnlyList<string>? Scenes { get; init; }

    /// <summary>The id its platform keeps, such as a bundle id, or an empty string.</summary>
    public string AppId { get; init; } = "";

    /// <summary>Whether it filters resources in a way the window does not edit, so the window leaves the filter as it is.</summary>
    public bool CustomFilter { get; init; }
}

/// <summary>Reads the project's export presets from export_presets.cfg, adds one for a platform, copies one under a new name and edits one in place.</summary>
internal static partial class ExportPresets
{
    const string FileName = "export_presets.cfg";
    const string AllResources = "all_resources";
    const string ScenesOnly = "scenes";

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

        List<(Dictionary<string, string> Keys, Dictionary<string, string> Options)> sections = [];
        Dictionary<string, string>? keys = null;
        foreach (var line in File.ReadLines(file))
        {
            var equals = line.IndexOf('=');
            if (line.StartsWith('['))
            {
                keys = Target(line, sections);
            }
            else if (keys is not null && equals > 0)
            {
                keys[line[..equals]] = line[(equals + 1)..].Trim('"');
            }
        }

        return [.. sections.Select(section => Preset(section.Keys, section.Options, project))];
    }

    // The keys a heading holds: a preset's own, or its options, or none for a section of anything else.
    static Dictionary<string, string>? Target(string heading, List<(Dictionary<string, string> Keys, Dictionary<string, string> Options)> sections)
    {
        if (PresetHeading().IsMatch(heading))
        {
            sections.Add(([], []));
            return sections[^1].Keys;
        }

        return OptionsHeading().IsMatch(heading) && sections.Count > 0 ? sections[^1].Options : null;
    }

    static ExportPreset Preset(Dictionary<string, string> keys, Dictionary<string, string> options, string project)
    {
        var platform = keys.GetValueOrDefault("platform", "");
        var filter = keys.GetValueOrDefault("export_filter", AllResources);
        var idKey = ExportPlatform.All.FirstOrDefault(each => each.Name == platform)?.IdKey;
        return new ExportPreset(keys.GetValueOrDefault("name", ""), platform, FullPath(keys.GetValueOrDefault("export_path", ""), project))
        {
            AppId = idKey is null ? "" : options.GetValueOrDefault(idKey, ""),
            CustomFilter = filter is not (AllResources or ScenesOnly),
            Scenes = filter == ScenesOnly ? [.. QuotedText().Matches(keys.GetValueOrDefault("export_files", "")).Select(each => each.Groups[1].Value)] : null,
        };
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

        if (Breaks(name))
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

    /// <summary>
    /// Sets a text option of a preset, such as an app id, and leaves every other line of the file as it was.
    /// Throws <see cref="InvalidOperationException"/> with the reason when there is no such preset or the value
    /// would break its line.
    /// </summary>
    internal static void SetOption(string project, string preset, string key, string value) =>
        Edit(project, preset, edit => edit.SetOption(key, Quoted(value)));

    /// <summary>
    /// Makes a preset export only these scenes, or every resource for null. Throws
    /// <see cref="InvalidOperationException"/> with the reason when there is no such preset or a path would break its line.
    /// </summary>
    internal static void SetScenes(string project, string preset, IReadOnlyList<string>? scenes) =>
        Edit(project, preset, edit =>
        {
            if (scenes is null)
            {
                edit.Set("export_filter", Quoted(AllResources));
                edit.Drop("export_files");
                return;
            }

            // The engine keeps the list under the filter, and reads it only for a filter that picks files.
            edit.Set("export_filter", Quoted(ScenesOnly));
            edit.Set("export_files", $"PackedStringArray({string.Join(", ", scenes.Select(Quoted))})", after: "export_filter");
        });

    /// <summary>The reason an app id will not do, or null when it will.</summary>
    internal static string? IdProblem(string id) => IdPattern().IsMatch(id) ? null : "An app id is words joined by dots, such as com.studio.game.";

    /// <summary>
    /// Sets the app id of a preset, in the option its platform keeps it in. Throws
    /// <see cref="InvalidOperationException"/> with the reason when there is no such preset, its platform has no
    /// app id or the id is no good.
    /// </summary>
    internal static void SetAppId(string project, string preset, string id)
    {
        var found = Read(project).FirstOrDefault(each => each.Name == preset) ?? throw new InvalidOperationException($"There is no setup called {preset}.");
        var key = ExportPlatform.All.FirstOrDefault(each => each.Name == found.Platform)?.IdKey ?? throw new InvalidOperationException($"{preset} has no app id.");
        Require(IdProblem(id));
        SetOption(project, preset, key, id);
    }

    // The change is made in memory, so a refused value leaves the file as it was.
    static void Edit(string project, string preset, Action<PresetEdit> change)
    {
        var edit = PresetEdit.Open(System.IO.Path.Combine(project, FileName), preset);
        change(edit);
        edit.Save();
    }

    // A quote or a backslash would end the value early, and a line break would end its line.
    static bool Breaks(string text) => text.Any(c => c is '"' or '\\' || char.IsControl(c));

    static string Quoted(string value)
    {
        Require(Breaks(value) ? "A value cannot hold a quote, a backslash or a line break." : null);
        return $"\"{value}\"";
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

    [GeneratedRegex(@"^\[preset\.\d+\.options\]$")]
    private static partial Regex OptionsHeading();

    [GeneratedRegex(@"^[A-Za-z0-9_-]+(\.[A-Za-z0-9_-]+)+\z")]
    private static partial Regex IdPattern();

    [GeneratedRegex("\"([^\"]*)\"")]
    private static partial Regex QuotedText();
}
