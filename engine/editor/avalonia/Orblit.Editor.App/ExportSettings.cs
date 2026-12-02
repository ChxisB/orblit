using Orblit.Editor.App.Launcher;

namespace Orblit.Editor.App;

/// <summary>
/// What the Export dialog remembers for the user, in sections of editor_settings.cfg. It never goes in a
/// project, so a path to an SDK or a licence file is not committed.
/// </summary>
internal sealed class ExportSettings(EditorSettings settings)
{
    /// <summary>The section that holds the dialog's own keys.</summary>
    public const string Section = "export";

    /// <summary>A remembered value, or an empty string.</summary>
    public string Recall(string section, string key) => settings.Section(section).GetValueOrDefault(key) ?? "";

    /// <summary>
    /// Remembers a value. A section holds other keys, so only this one changes. A file that cannot be written
    /// costs only the memory, and the dialog still works for this session.
    /// </summary>
    public void Remember(string section, string key, string value)
    {
        var values = settings.Section(section).ToDictionary(each => each.Key, each => each.Value);
        if (values.GetValueOrDefault(key) == value)
        {
            return;
        }

        values[key] = value;
        try
        {
            settings.SetSection(section, values);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            // See the summary.
        }
    }
}
