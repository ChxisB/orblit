using System.Text.RegularExpressions;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App;

/// <summary>
/// The [globals] section of project.orblit, which names what loads with every game, in the order it loads. A write
/// changes the entry lines alone, so every other line of the file stays as it is.
/// </summary>
internal static partial class AutoloadFile
{
    const string Heading = "[globals]";

    public static IReadOnlyList<(string Name, string Value)> Read(string project)
    {
        var lines = Lines(ProjectFileText.Read(PathOf(project), out _));
        return [.. EntryLines(lines).Select(at => Entry().Match(lines[at])).Select(match => (match.Groups[1].Value, match.Groups[2].Value))];
    }

    public static void Write(string project, IEnumerable<(string Name, string Value)> entries)
    {
        var lines = Lines(ProjectFileText.Read(PathOf(project), out var windowsEnds));
        var old = EntryLines(lines);
        var added = entries.Select(entry => $"{entry.Name}=\"{entry.Value}\"").ToList();
        if (old.Count == 0 && !lines.Contains(Heading))
        {
            lines.AddRange(["", Heading, ""]);
        }

        // With no entry to take the place of, the first one goes under the heading and its blank line.
        var at = old.Count > 0 ? old[0] : Math.Min(lines.IndexOf(Heading) + 2, lines.Count);
        foreach (var line in old.AsEnumerable().Reverse())
        {
            lines.RemoveAt(line);
        }

        lines.InsertRange(at, added);
        if (added.Count == 0)
        {
            DropEmptySection(lines);
        }

        ProjectFileText.Write(PathOf(project), string.Join('\n', lines) + "\n", windowsEnds);
    }

    static List<string> Lines(string text)
    {
        var lines = text.Split('\n').ToList();
        if (lines[^1].Length == 0)
        {
            lines.RemoveAt(lines.Count - 1);
        }

        return lines;
    }

    static string PathOf(string project) => Path.Combine(project, "project.orblit");

    static List<int> EntryLines(IReadOnlyList<string> lines)
    {
        var found = new List<int>();
        var inside = false;
        for (var at = 0; at < lines.Count; at++)
        {
            if (lines[at].StartsWith('['))
            {
                inside = lines[at] == Heading;
            }
            else if (inside && Entry().IsMatch(lines[at]))
            {
                found.Add(at);
            }
        }

        return found;
    }

    static void DropEmptySection(List<string> lines)
    {
        var heading = lines.IndexOf(Heading);
        if (heading < 0)
        {
            return;
        }

        var end = lines.FindIndex(heading + 1, line => line.StartsWith('['));
        end = end < 0 ? lines.Count : end;
        // A comment keeps the section.
        if (lines[(heading + 1)..end].All(line => line.Length == 0))
        {
            var start = end == lines.Count && heading > 0 && lines[heading - 1].Length == 0 ? heading - 1 : heading;
            lines.RemoveRange(start, end - start);
        }
    }

    // Name="*res://path" or Name="*uid://id".
    [GeneratedRegex("^([^=;\"\\[\\s]+)=\"([^\"]*)\"$")]
    private static partial Regex Entry();
}
