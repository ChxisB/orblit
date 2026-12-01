namespace Orblit.Editor.App;

/// <summary>Finds where a quoted string or a bracketed value ends in the engine's text for a value, such as a project file holds.</summary>
internal static class BracketText
{
    /// <summary>The index of the quote that closes the string opened at <paramref name="open"/>, or -1.</summary>
    public static int StringEnd(string text, int open)
    {
        for (var at = open + 1; at < text.Length; at++)
        {
            if (text[at] == '\\')
            {
                at++;
            }
            else if (text[at] == '"')
            {
                return at;
            }
        }

        return -1;
    }

    /// <summary>The index of the bracket that closes the one opened at <paramref name="open"/>, or -1. Strings are skipped.</summary>
    public static int Close(string text, int open)
    {
        var depth = 0;
        for (var at = open; at < text.Length; at++)
        {
            if (text[at] == '"')
            {
                at = StringEnd(text, at);
                if (at < 0)
                {
                    return -1;
                }
            }
            else if (text[at] is '(' or '[' or '{')
            {
                depth++;
            }
            else if (text[at] is ')' or ']' or '}' && --depth == 0)
            {
                return at;
            }
        }

        return -1;
    }
}
