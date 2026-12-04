using System.Globalization;
using System.Text.RegularExpressions;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App;

/// <summary>
/// The [input] section of project.orblit, which holds the actions a game asks for. A write changes the action
/// entries alone, and an action that did not change is written back as the file had it.
/// </summary>
internal static partial class InputMapFile
{
    const string Heading = "[input]";
    const string EventStart = "Object(";

    sealed record Entry(int Start, int End, InputAction Action);

    sealed record Section(int Start, int Body, int End, IReadOnlyList<Entry> Entries);

    public static IReadOnlyList<InputAction> Read(string project) =>
        Find(ProjectFileText.Read(PathOf(project), out _))?.Entries.Select(entry => entry.Action).ToList() ?? [];

    /// <summary>The actions in text that holds entries as the [input] section does but has no heading, such as the engine's built-in ones.</summary>
    public static IReadOnlyList<InputAction> Parse(string text) => [.. Entries(text, 0, out _).Select(entry => entry.Action)];

    public static void Write(string project, IEnumerable<InputAction> actions)
    {
        var text = ProjectFileText.Read(PathOf(project), out var windowsEnds);
        text = text.Length == 0 || text.EndsWith('\n') ? text : text + "\n";
        ProjectFileText.Write(PathOf(project), Replace(text, [.. actions]), windowsEnds);
    }

    static string PathOf(string project) => System.IO.Path.Combine(project, "project.orblit");

    // An entry is rewritten where it stands, so a comment between two actions stays between them.
    // An action with no entry in the file goes after the last one.
    static string Replace(string text, IReadOnlyList<InputAction> actions)
    {
        var section = Find(text);
        if (section is null)
        {
            var all = string.Concat(actions.Select(Render));
            return all.Length == 0 ? text : $"{text}\n{Heading}\n\n{all}";
        }

        var entries = section.Entries;
        var (owners, left) = Pair(entries, actions);
        var added = string.Concat(left.Select(Render));
        var at = entries.Count > 0 ? entries[^1].End : AfterBlank(text, section.Body);
        var gap = added.Length > 0 && at < text.Length && text[at] == '[' ? "\n" : "";
        text = text.Insert(at, added + gap);
        for (var each = entries.Count - 1; each >= 0; each--)
        {
            text = text.Remove(entries[each].Start, entries[each].End - entries[each].Start).Insert(entries[each].Start, owners[each] is { } now ? Render(now) : "");
        }

        return actions.Count == 0 ? DropIfEmpty(text) : text;
    }

    // Each entry goes with one action. The same written text comes first, so a rename keeps its place. The same name
    // comes next, since an action kept from an earlier write holds text the file no longer has.
    static (InputAction?[] Owners, List<InputAction> Left) Pair(IReadOnlyList<Entry> entries, IReadOnlyList<InputAction> actions)
    {
        var owners = new InputAction?[entries.Count];
        var left = actions.ToList();
        Func<Entry, InputAction, bool>[] rules = [(entry, action) => entry.Action.Written == action.Written, (entry, action) => entry.Action.Name == action.Name];
        foreach (var same in rules)
        {
            for (var each = 0; each < entries.Count; each++)
            {
                if (owners[each] is null && left.FirstOrDefault(action => same(entries[each], action)) is { } found)
                {
                    owners[each] = found;
                    left.Remove(found);
                }
            }
        }

        return (owners, left);
    }

    static int AfterBlank(string text, int at) => at < text.Length && text[at] == '\n' ? at + 1 : at;

    static string DropIfEmpty(string text)
    {
        var section = Find(text);
        if (section is null || section.Entries.Count > 0 || !string.IsNullOrWhiteSpace(text[section.Body..section.End]))
        {
            return text;
        }

        // The blank line that set the section apart goes with it when the section ends the file.
        var start = section.End == text.Length && section.Start >= 2 && text[(section.Start - 2)..section.Start] == "\n\n" ? section.Start - 1 : section.Start;
        return text.Remove(start, section.End - start);
    }

    static Section? Find(string text)
    {
        var heading = HeadingLine().Match(text);
        if (!heading.Success)
        {
            return null;
        }

        var body = heading.Index + heading.Length;
        var entries = Entries(text, body, out var end);
        return new Section(heading.Index, body, end, entries);
    }

    // The entries from a place in the text up to the next section heading, and where that stopped.
    static List<Entry> Entries(string text, int from, out int end)
    {
        var entries = new List<Entry>();
        var at = from;
        while (at < text.Length && text[at] != '[')
        {
            var entry = EntryAt(text, at);
            at = entry?.End ?? LineEnd(text, at);
            if (entry is not null)
            {
                entries.Add(entry);
            }
        }

        end = at;
        return entries;
    }

    static int LineEnd(string text, int at)
    {
        var end = text.IndexOf('\n', at);
        return end < 0 ? text.Length : end + 1;
    }

    static Entry? EntryAt(string text, int at)
    {
        var open = Opening().Match(text, at);
        var close = open.Success ? BracketText.Close(text, open.Index + open.Length - 1) : -1;
        if (close < 0)
        {
            return null;
        }

        var value = text[(open.Index + open.Length - 1)..(close + 1)];
        var action = new InputAction(NameOf(open.Groups[1].Value), DeadzoneOf(value), BindingsOf(value)) { Written = text[at..(close + 1)] };
        return new Entry(at, LineEnd(text, close), action);
    }

    static string NameOf(string written) => written.StartsWith('"') ? Regex.Unescape(written[1..^1]) : written;

    static double DeadzoneOf(string value) =>
        double.TryParse(Deadzone().Match(value).Groups[1].Value, CultureInfo.InvariantCulture, out var deadzone) ? deadzone : InputAction.DefaultDeadzone;

    static List<InputBinding> BindingsOf(string value)
    {
        var found = new List<InputBinding>();
        var events = value.IndexOf("\"events\"", StringComparison.Ordinal);
        var open = events < 0 ? -1 : value.IndexOf('[', events);
        var close = open < 0 ? -1 : BracketText.Close(value, open);
        var at = close < 0 ? -1 : value.IndexOf(EventStart, open, StringComparison.Ordinal);
        while (at >= 0 && at < close)
        {
            var end = BracketText.Close(value, at + EventStart.Length - 1);
            if (end < 0)
            {
                break;
            }

            found.Add(new InputBinding(value[at..(end + 1)]));
            at = value.IndexOf(EventStart, end, StringComparison.Ordinal);
        }

        return found;
    }

    static string Render(InputAction action) =>
        Holds(action)
            ? $"{action.Written}\n"
            : $"{NameText(action.Name)}={{\n\"deadzone\": {action.Deadzone.ToString("0.0##", CultureInfo.InvariantCulture)},\n\"events\": [{string.Join(", ", action.Bindings.Select(binding => binding.Text))}]\n}}\n";

    static bool Holds(InputAction action) =>
        action.Written.Length > 0
        && EntryAt(action.Written, 0)?.Action is { } kept
        && kept.Name == action.Name
        && kept.Deadzone == action.Deadzone
        && kept.Bindings.SequenceEqual(action.Bindings);

    static string NameText(string name) => BareName().IsMatch(name) ? name : $"\"{name}\"";

    [GeneratedRegex("""^\[input\][ \t]*\r?\n?""", RegexOptions.Multiline)]
    private static partial Regex HeadingLine();

    // A name, bare or in quotes, then the opening brace of its value. \G pins the match to where the scan stands.
    [GeneratedRegex("""\G("(?:[^"\\\n]|\\.)*"|[^=;"\[\s]+)[ \t]*=[ \t]*\{""")]
    private static partial Regex Opening();

    [GeneratedRegex("""^\w+$""")]
    private static partial Regex BareName();

    [GeneratedRegex("""\"deadzone\"\s*:\s*(-?\d+(?:\.\d+)?)""")]
    private static partial Regex Deadzone();
}
