using System.Text.RegularExpressions;

namespace Orblit.Editor.App;

/// <summary>One marked comment: its marker word, the words after the marker and where it stands. The line counts from one.</summary>
internal sealed record TodoItem(string Marker, string Text, string Path, int Line);

/// <summary>Finds the comments in a project's C# files that start with a marker word: TODO, FIXME or HACK.</summary>
internal static class TodoScanner
{
    /// <summary>The marker words, in the order the panel lists them. A marker counts in capitals only, and only at the start of a comment, so prose that mentions one is left alone.</summary>
    public static readonly string[] Markers = ["TODO", "FIXME", "HACK"];

    // Strings are not parsed, so a // or a /* inside a string starts a comment here. A string with a URL and then a marker is
    // listed, and a /* in a string reads on as a comment until a */ closes it.
    static readonly Regex s_marker = new($@"^[\s/*]*(?<marker>{string.Join('|', Markers)})\b[\s:\-]*(?<text>.*)");

    /// <summary>
    /// The marked comments of every file, by marker, then path, then line. A file that cannot be read is left out, since
    /// it may have been moved since the list was made.
    /// </summary>
    public static IReadOnlyList<TodoItem> Scan(IReadOnlyList<string> paths, Func<string, string> read)
    {
        var items = new List<TodoItem>();
        foreach (var path in paths)
        {
            try
            {
                items.AddRange(ScanText(path, read(path)));
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                // The file is gone or locked, so it has nothing to list. The next scan reads it again.
            }
        }

        return [.. items.OrderBy(item => Array.IndexOf(Markers, item.Marker)).ThenBy(item => item.Path, StringComparer.Ordinal).ThenBy(item => item.Line)];
    }

    /// <summary>The marked comments of one file's text, in line order. Each comment gives its first marker.</summary>
    public static IReadOnlyList<TodoItem> ScanText(string path, string text)
    {
        var items = new List<TodoItem>();
        var inBlock = false;
        var number = 0;
        foreach (var line in text.ReplaceLineEndings("\n").Split('\n'))
        {
            number++;
            foreach (var comment in CommentsOf(line, ref inBlock))
            {
                var found = s_marker.Match(comment);
                if (found.Success)
                {
                    items.Add(new TodoItem(found.Groups["marker"].Value, found.Groups["text"].Value.Trim(), path, number));
                }
            }
        }

        return items;
    }

    // The comment text each line holds: what follows //, and what lies inside /* */, which may start on an earlier line.
    static List<string> CommentsOf(string line, ref bool inBlock)
    {
        var found = new List<string>();
        var at = 0;
        while (at < line.Length)
        {
            if (inBlock)
            {
                var end = line.IndexOf("*/", at, StringComparison.Ordinal);
                found.Add(line[at..(end < 0 ? line.Length : end)]);
                inBlock = end < 0;
                at = end < 0 ? line.Length : end + 2;
                continue;
            }

            var lineStart = line.IndexOf("//", at, StringComparison.Ordinal);
            var blockStart = line.IndexOf("/*", at, StringComparison.Ordinal);
            if (lineStart >= 0 && (blockStart < 0 || lineStart < blockStart))
            {
                found.Add(line[(lineStart + 2)..]);
                break;
            }

            if (blockStart < 0)
            {
                break;
            }

            inBlock = true;
            at = blockStart + 2;
        }

        return found;
    }
}
