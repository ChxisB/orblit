using Orblit.Editor.App.Launcher;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// What the person chose about the AI link, and the API keys they typed, kept per user in the [ai] section of the
/// editor settings. Nothing here goes in the project, so a key never follows a project to someone else's machine.
/// The environment reads a variable by name. A test hands in its own.
/// </summary>
internal sealed class AiSettings(EditorSettings store, Func<string, string?>? environment = null)
{
    const string Section = "ai";
    const string LinkKey = "link";
    const string KeyPrefix = "key_";
    const string On = "on";
    const string Off = "off";

    readonly Func<string, string?> _environment = environment ?? Environment.GetEnvironmentVariable;

    /// <summary>Whether the link was left on at the last run. A new install has it off.</summary>
    public bool LinkOn() => store.Section(Section).GetValueOrDefault(LinkKey) == On;

    /// <summary>Keeps the choice for the next start. The other keys of the section stay as they are.</summary>
    public void SetLinkOn(bool on) => Set(LinkKey, on ? On : Off);

    /// <summary>The key the person typed for the service, or an empty string. A variable never shows here.</summary>
    public string StoredKey(AiProvider provider) => store.Section(Section).GetValueOrDefault(KeyPrefix + provider.Id) ?? "";

    /// <summary>The key a request uses: the typed one, else the one in the service's variable, else an empty string.</summary>
    public string KeyOf(AiProvider provider) =>
        StoredKey(provider) is { Length: > 0 } key ? key : (_environment(provider.KeyVariable) ?? "").Trim();

    /// <summary>Whether the key in use comes from the service's variable, because none was typed.</summary>
    public bool UsesVariable(AiProvider provider) => StoredKey(provider).Length == 0 && KeyOf(provider).Length > 0;

    /// <summary>Keeps a typed key for the service. An empty key takes the stored one away. The variable is never written.</summary>
    public void SetKey(AiProvider provider, string key)
    {
        var clean = Clean(key);
        Edit(values =>
        {
            if (clean.Length == 0)
            {
                values.Remove(KeyPrefix + provider.Id);
            }
            else
            {
                values[KeyPrefix + provider.Id] = clean;
            }
        });
    }

    /// <summary>A key as it is kept. A key has no spaces, so a paste with a trailing newline or a stray space is cleaned and no line breaks the file.</summary>
    public static string Clean(string key) => string.Concat(key.Where(each => !char.IsWhiteSpace(each)));

    void Set(string key, string value) => Edit(values => values[key] = value);

    void Edit(Action<Dictionary<string, string>> change)
    {
        var values = new Dictionary<string, string>(store.Section(Section), StringComparer.Ordinal);
        change(values);
        store.SetSection(Section, values);
    }
}
