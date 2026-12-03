using Orblit.Editor.App;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Tests;
using Orblit.Editor.App.Tests.Ai;

namespace Orblit.Editor.Layout.Checks;

/// <summary>The AI popover over the status bar, with the link off and with it on and a client connected.</summary>
internal static class AiViews
{
    // One folder for every view, removed when the checks end, so the client files are real and no view leaves any behind.
    static readonly Lazy<string> s_folder = new(() =>
    {
        var folder = Directory.CreateTempSubdirectory("orblit-ai-views").FullName;
        AppDomain.CurrentDomain.ProcessExit += (_, _) => Directory.Delete(folder, true);
        return folder;
    });

    public static void Open(EditorWindow window, bool on)
    {
        var time = new ManualTime();
        var link = new FakeAssistantLink(time);
        var clients = new ClientConfig(Path.Combine(s_folder.Value, "home"), Path.Combine(s_folder.Value, "settings"), new EditorLaunch("/apps/orblit", []), "/games/Hero");
        if (on)
        {
            link.TurnOn();
            clients.Connect(ClientConfig.Clients.Single(client => client.Name == "Cursor"));
            foreach (var (tool, ok) in new[] { ("guide", true), ("scene_outline", true), ("entity_add", true), ("entity_set", false), ("scene_save", true) })
            {
                link.Log.Add(tool, ok);
                time.Advance(TimeSpan.FromSeconds(7));
            }
        }

        var settings = new AiSettings(new EditorSettings(Path.Combine(s_folder.Value, "editor_settings.cfg")));
        window.AttachAssistant(new AssistantParts(link, settings, clients));
        window.Ai.Popup.IsOpen = true;
    }
}
