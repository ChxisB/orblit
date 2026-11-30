namespace Orblit.Editor.Bridge;

/// <summary>
/// The settings of the project, as the running engine lists them. A change writes one key of project.orblit. It
/// never saves the engine's whole set, which holds values the running game changed.
/// </summary>
public sealed class EngineProjectSettings(EngineHost host, string project)
{
    const long UsageEditor = 1 << 2;
    const long UsageRestart = 1 << 11;
    const long UsageBasic = 1 << 27;

    static readonly string[] s_keys = ["name", "type", "hint", "hint_string", "usage"];

    readonly string _file = Path.Combine(project, "project.orblit");

    nint Settings => host.Singleton("ProjectSettings");

    /// <summary>Every setting, in the engine's order, with the value project.orblit holds where it holds one.</summary>
    public IReadOnlyList<ProjectSetting> List()
    {
        var settings = Settings;
        return WithFile(file => host.ObjectGetPropertyList(settings, s_keys)
            .Where(row => ((long)row[4]! & UsageEditor) != 0 && ((string)row[0]!).Contains('/'))
            .Select(row => Read(file, row))
            .ToList());
    }

    /// <summary>Writes the setting to project.orblit and gives it to the engine.</summary>
    public void Set(string name, object value)
    {
        var (section, key) = Split(name);
        Write(file => host.ConfigFileSetValue(file, section, key, value));
        host.ObjectSet(Settings, name, value);
    }

    /// <summary>Takes the setting out of project.orblit, so the engine holds its default again.</summary>
    public void Reset(string name)
    {
        var (section, key) = Split(name);
        Write(file =>
        {
            // The engine reports an error for a key the file does not hold.
            if (host.ConfigFileHasSectionKey(file, section, key))
            {
                host.ConfigFileEraseSectionKey(file, section, key);
            }
        });
        // Setting a null takes a setting away altogether.
        if (host.ObjectPropertyGetRevert(Settings, name) is { } initial)
        {
            host.ObjectSet(Settings, name, initial);
        }
    }

    ProjectSetting Read(nint file, object?[] row)
    {
        var (name, usage) = ((string)row[0]!, (long)row[4]!);
        var (section, key) = Split(name);
        var value = host.ConfigFileHasSectionKey(file, section, key)
            ? host.ConfigFileGetValue(file, section, key)
            : host.ObjectGet(Settings, name);
        return new ProjectSetting(name, (int)(long)row[1]!, value)
        {
            Hint = (int)(long)row[2]!,
            HintString = (string?)row[3] ?? "",
            Default = host.ObjectPropertyGetRevert(Settings, name),
            Basic = (usage & UsageBasic) != 0,
            NeedsRestart = (usage & UsageRestart) != 0,
        };
    }

    // project.orblit keys a setting by the first part of its name, as the section, and the rest.
    static (string Section, string Key) Split(string name)
    {
        var slash = name.IndexOf('/');
        return (name[..slash], name[(slash + 1)..]);
    }

    T WithFile<T>(Func<nint, T> use)
    {
        var file = host.Construct("ConfigFile");
        try
        {
            Check(host.ConfigFileLoad(file, _file), "load");
            return use(file);
        }
        finally
        {
            host.Release(file);
        }
    }

    // ConfigFile drops comments, so the ones at the head of the file are put back.
    void Write(Action<nint> change) => WithFile(file =>
    {
        var header = File.ReadLines(_file).TakeWhile(line => line.Length == 0 || line.StartsWith(';')).ToList();
        change(file);
        Check(host.ConfigFileSave(file, _file), "save");
        if (header.Count > 0)
        {
            File.WriteAllText(_file, string.Join('\n', header) + "\n" + File.ReadAllText(_file));
        }

        return true;
    });

    void Check(long error, string verb)
    {
        if (error != 0)
        {
            throw new IOException($"{Path.GetFileName(_file)} did not {verb}. The engine's error is {error}.");
        }
    }
}
