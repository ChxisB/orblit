using System.Text.RegularExpressions;

namespace Orblit.Editor.Bridge;

/// <summary>
/// ConfigFile drops every comment of a file it saves. This puts each one back above the line it stood over, which
/// is a section heading or a key.
/// </summary>
public static partial class ProjectFileComments
{
    // A heading has no key. A comment with nothing under it has no anchor and goes to the end of the file.
    sealed record Anchor(string Section, string? Key);

    sealed record Block(Anchor? Over, IReadOnlyList<string> Lines);

    /// <summary>The saved text with the comments of the text it was saved from. A comment over a key that is gone goes with it.</summary>
    public static string Restore(string before, string after)
    {
        var lines = after.Split('\n').ToList();
        var end = lines.Count > 0 && lines[^1].Length == 0 ? lines.Count - 1 : lines.Count;
        var places = Places(lines);
        var inserts = Blocks(before)
            .Select(block => (At: block.Over is null ? end : places.GetValueOrDefault(block.Over, -1), block.Lines))
            .Where(insert => insert.At >= 0)
            .OrderByDescending(insert => insert.At);
        foreach (var (at, comment) in inserts)
        {
            lines.InsertRange(at, comment);
        }

        return string.Join('\n', lines);
    }

    static Dictionary<Anchor, int> Places(List<string> lines)
    {
        var places = new Dictionary<Anchor, int>();
        var section = "";
        for (var at = 0; at < lines.Count; at++)
        {
            if (AnchorOf(lines[at], ref section) is { } anchor)
            {
                places.TryAdd(anchor, at);
            }
        }

        return places;
    }

    static List<Block> Blocks(string text)
    {
        var blocks = new List<Block>();
        var pending = new List<string>();
        var section = "";
        foreach (var line in text.Split('\n').Select(line => line.TrimEnd('\r')))
        {
            if (line.StartsWith(';') || (line.Length == 0 && pending.Count > 0))
            {
                pending.Add(line);
            }
            else if (line.Length > 0)
            {
                var anchor = AnchorOf(line, ref section);
                if (anchor is not null && pending.Count > 0)
                {
                    blocks.Add(new Block(anchor, pending));
                }

                pending = [];
            }
        }

        while (pending.Count > 0 && pending[^1].Length == 0)
        {
            pending.RemoveAt(pending.Count - 1);
        }

        if (pending.Count > 0)
        {
            blocks.Add(new Block(null, pending));
        }

        return blocks;
    }

    // A line that is neither a heading nor a key, such as the middle of a many-line value, anchors nothing.
    static Anchor? AnchorOf(string line, ref string section)
    {
        if (Heading().IsMatch(line))
        {
            section = line.Trim();
            return new Anchor(section, null);
        }

        var key = KeyLine().Match(line);
        return key.Success ? new Anchor(section, key.Groups[1].Value.Trim('"')) : null;
    }

    [GeneratedRegex("""^\[[^\]]+\]\s*$""")]
    private static partial Regex Heading();

    [GeneratedRegex("""^("(?:[^"\\]|\\.)*"|[^=;"\[\s}\]][^=]*?)\s*=""")]
    private static partial Regex KeyLine();
}
