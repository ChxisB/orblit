using Orblit.Editor.App.Launcher;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// What the person chose about the AI link, kept per user in the [ai] section of the editor settings. Nothing here
/// goes in the project, so the choice does not follow a project to someone else's machine.
/// </summary>
internal sealed class AiSettings(EditorSettings store)
{
    const string Section = "ai";
    const string LinkKey = "link";
    const string On = "on";
    const string Off = "off";

    /// <summary>Whether the link was left on at the last run. A new install has it off.</summary>
    public bool LinkOn() => store.Section(Section).GetValueOrDefault(LinkKey) == On;

    /// <summary>Keeps the choice for the next start. The other keys of the section stay as they are.</summary>
    public void SetLinkOn(bool on) => Set(LinkKey, on ? On : Off);

    void Set(string key, string value)
    {
        var values = new Dictionary<string, string>(store.Section(Section), StringComparer.Ordinal) { [key] = value };
        store.SetSection(Section, values);
    }
}
