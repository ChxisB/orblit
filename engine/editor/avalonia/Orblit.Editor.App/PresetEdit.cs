using System.Text.RegularExpressions;

namespace Orblit.Editor.App;

/// <summary>
/// The text of export_presets.cfg with one preset open for edits. A change touches only the line it names, so
/// every other line, a section the window does not know and the line endings stay as they were. A preset is
/// found by its name, and the first one with the name wins, as it does in the engine.
/// </summary>
internal sealed partial class PresetEdit
{
    readonly string _file;
    readonly string _preset;
    readonly List<string> _lines;

    PresetEdit(string file, string preset)
    {
        _file = file;
        _preset = preset;
        // A split on the line feed keeps a carriage return on the line it ends, so a write puts it back.
        _lines = [.. (File.Exists(file) ? File.ReadAllText(file) : "").Split('\n')];
    }

    /// <summary>Opens the preset. Throws <see cref="InvalidOperationException"/> when no preset has the name.</summary>
    public static PresetEdit Open(string file, string preset)
    {
        var edit = new PresetEdit(file, preset);
        _ = edit.Main();
        return edit;
    }

    /// <summary>Sets a key of the preset itself, from the text after the equals sign. A key it lacks goes under <paramref name="after"/>, or else last.</summary>
    public void Set(string key, string text, string? after = null) => Put(Main(), key, text, after);

    /// <summary>Sets a key of the preset's options. Throws <see cref="InvalidOperationException"/> when it has no options section.</summary>
    public void SetOption(string key, string text) =>
        Put(Options() ?? throw new InvalidOperationException($"{_preset} has no options section."), key, text, null);

    public void Drop(string key)
    {
        if (Find(Main(), key) is var at and >= 0)
        {
            _lines.RemoveAt(at);
        }
    }

    public void Save() => File.WriteAllText(_file, string.Join('\n', _lines));

    void Put(Block block, string key, string text, string? after)
    {
        var line = $"{key}={text}";
        if (Find(block, key) is var at and >= 0)
        {
            _lines[at] = line + Ending(at);
            return;
        }

        var anchor = after is null ? -1 : Find(block, after);
        anchor = anchor >= 0 ? anchor : LastKey(block);
        _lines.Insert(anchor + 1, line + Ending(anchor));
    }

    // The line a key is on, or -1.
    int Find(Block block, string key) =>
        Enumerable.Range(block.Start, block.End - block.Start).FirstOrDefault(at => Bare(at).StartsWith(key + "=", StringComparison.Ordinal), -1);

    // The last line with text, or the heading when the section is empty.
    int LastKey(Block block) =>
        Enumerable.Range(block.Start, block.End - block.Start).LastOrDefault(at => Bare(at).Trim().Length > 0, block.Start - 1);

    string Bare(int at) => _lines[at].TrimEnd('\r');

    string Ending(int at) => _lines[at].EndsWith('\r') ? "\r" : "";

    // The lines under each [heading], up to the next one.
    IEnumerable<Block> Sections()
    {
        var heads = Enumerable.Range(0, _lines.Count).Where(at => _lines[at].StartsWith('[')).ToList();
        for (var at = 0; at < heads.Count; at++)
        {
            yield return new Block(Bare(heads[at]), heads[at] + 1, at + 1 < heads.Count ? heads[at + 1] : _lines.Count);
        }
    }

    Block Main()
    {
        foreach (var section in Sections())
        {
            if (PresetHeading().IsMatch(section.Heading) && Find(section, "name") is var at and >= 0 && Bare(at) == $"name=\"{_preset}\"")
            {
                return section;
            }
        }

        throw new InvalidOperationException($"There is no setup called {_preset}.");
    }

    // The options sit under the preset's heading with .options on its number.
    Block? Options()
    {
        var wanted = Main().Heading[..^1] + ".options]";
        return Sections().Where(section => section.Heading == wanted).Select(section => (Block?)section).FirstOrDefault();
    }

    readonly record struct Block(string Heading, int Start, int End);

    [GeneratedRegex(@"^\[preset\.\d+\]$")]
    private static partial Regex PresetHeading();
}
