using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Launcher;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class AiSettingsTests : IDisposable
{
    readonly string _folder = Directory.CreateTempSubdirectory("ai-settings").FullName;
    readonly EditorSettings _store;

    public AiSettingsTests() => _store = new EditorSettings(Path.Combine(_folder, "editor_settings.cfg"));

    public void Dispose() => Directory.Delete(_folder, true);

    [Fact]
    public void A_new_install_has_the_link_off()
    {
        Assert.False(new AiSettings(_store).LinkOn());
    }

    [Fact]
    public void The_choice_is_kept_for_the_next_start()
    {
        new AiSettings(_store).SetLinkOn(true);

        Assert.True(new AiSettings(new EditorSettings(Path.Combine(_folder, "editor_settings.cfg"))).LinkOn());

        new AiSettings(_store).SetLinkOn(false);

        Assert.False(new AiSettings(_store).LinkOn());
    }

    [Fact]
    public void Setting_the_link_keeps_the_other_keys_and_sections()
    {
        _store.SetSection("ai", new Dictionary<string, string> { ["provider"] = "claude" });
        _store.SetSection("editor", new Dictionary<string, string> { ["theme"] = "dark" });

        new AiSettings(_store).SetLinkOn(true);

        Assert.Equal("claude", _store.Section("ai")["provider"]);
        Assert.Equal("on", _store.Section("ai")["link"]);
        Assert.Equal("dark", _store.Section("editor")["theme"]);
    }

    static readonly AiProvider Claude = AiProvider.Find("claude");
    static readonly AiProvider Gemini = AiProvider.Find("gemini");

    AiSettings Settings(Func<string, string?>? environment = null) => new(_store, environment);

    [Fact]
    public void A_typed_key_is_kept_for_its_service_alone()
    {
        Settings().SetKey(Claude, "sk-ant-123");

        Assert.Equal("sk-ant-123", Settings().KeyOf(Claude));
        Assert.Equal("sk-ant-123", Settings().StoredKey(Claude));
        Assert.Equal("", Settings().StoredKey(Gemini));
    }

    [Fact]
    public void A_key_with_a_quote_or_a_backslash_comes_back_whole()
    {
        Settings().SetKey(Claude, "a\"b\\c");

        Assert.Equal("a\"b\\c", Settings().StoredKey(Claude));
    }

    [Fact]
    public void A_pasted_key_loses_its_spaces_and_line_breaks()
    {
        Settings().SetKey(Claude, "  sk-ant\n123 \r\n");

        Assert.Equal("sk-ant123", Settings().StoredKey(Claude));
        Assert.Equal(1, File.ReadAllLines(Path.Combine(_folder, "editor_settings.cfg")).Count(line => line.StartsWith("key_claude=")));
    }

    [Fact]
    public void An_empty_key_takes_the_stored_one_away_and_keeps_the_rest()
    {
        Settings().SetKey(Claude, "sk-ant-123");
        Settings().SetKey(Gemini, "g-456");
        Settings().SetLinkOn(true);

        Settings().SetKey(Claude, "   ");

        Assert.Equal("", Settings().StoredKey(Claude));
        Assert.Equal("g-456", Settings().StoredKey(Gemini));
        Assert.True(Settings().LinkOn());
        Assert.DoesNotContain("sk-ant-123", File.ReadAllText(Path.Combine(_folder, "editor_settings.cfg")));
    }

    [Fact]
    public void Setting_the_link_keeps_a_key()
    {
        Settings().SetKey(Claude, "sk-ant-123");

        Settings().SetLinkOn(true);

        Assert.Equal("sk-ant-123", Settings().StoredKey(Claude));
    }

    [Fact]
    public void An_empty_box_falls_back_to_the_variable_and_never_writes_it()
    {
        var settings = Settings(name => name == "ANTHROPIC_API_KEY" ? " from-env \n" : null);

        Assert.Equal("from-env", settings.KeyOf(Claude));
        Assert.True(settings.UsesVariable(Claude));
        Assert.Equal("", settings.StoredKey(Claude));
        Assert.Equal("", settings.KeyOf(Gemini));
        Assert.False(settings.UsesVariable(Gemini));
        Assert.False(File.Exists(Path.Combine(_folder, "editor_settings.cfg")));
    }

    [Fact]
    public void A_typed_key_wins_over_the_variable()
    {
        var settings = Settings(_ => "from-env");
        settings.SetKey(Claude, "typed");

        Assert.Equal("typed", settings.KeyOf(Claude));
        Assert.False(settings.UsesVariable(Claude));
    }

    [Fact]
    public void The_settings_file_is_for_its_owner_alone()
    {
        // File modes are a Unix idea, so there is nothing to check on Windows.
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        var file = Path.Combine(_folder, "editor_settings.cfg");
        File.WriteAllText(file, "[editor]\n\nprojects_folder=\"~/Games\"\n");
        File.SetUnixFileMode(file, UnixFileMode.UserRead | UnixFileMode.UserWrite | UnixFileMode.GroupRead | UnixFileMode.OtherRead);

        Settings().SetKey(Claude, "sk-ant-123");

        Assert.Equal(UnixFileMode.UserRead | UnixFileMode.UserWrite, File.GetUnixFileMode(file));
        Assert.Empty(Directory.GetFiles(_folder, "*.tmp"));
    }

    [Fact]
    public void A_new_settings_file_is_for_its_owner_alone()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        Settings().SetKey(Claude, "sk-ant-123");

        Assert.Equal(UnixFileMode.UserRead | UnixFileMode.UserWrite, File.GetUnixFileMode(Path.Combine(_folder, "editor_settings.cfg")));
    }
}
