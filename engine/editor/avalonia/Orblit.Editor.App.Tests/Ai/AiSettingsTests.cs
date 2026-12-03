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
}
