using System.Text.Json.Nodes;
using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.VisualTree;
using Orblit.Editor.App;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Ai.Chat;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Tests;
using Orblit.Editor.App.Tests.Ai;
using static Orblit.Editor.App.Tests.Ai.Turns;

namespace Orblit.Editor.Layout.Checks;

/// <summary>
/// The AI chat and link as the docked panel in the right column of the editor, and as the popover over it: the chat empty,
/// after a conversation and waiting for a yes, the link with the link off and with it on and a client connected, and the
/// keys in Project settings.
/// </summary>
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
        Attach(window, on, null);
        window.Docks.Show(EditorWindow.AssistantTab);
        window.Ai.Settings.IsChecked = true;
    }

    // The icon opens the popover, as it does for a person, so the card is anchored the way it is in use.
    public static void OpenPopover(EditorWindow window, bool connect)
    {
        if (connect)
        {
            Attach(window, true, null);
        }
        else
        {
            Attach(window, false, null, Conversation());
        }

        window.GetVisualDescendants().OfType<BottomBar>().Single().AiButton.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
        if (connect)
        {
            window.Ai.Settings.IsChecked = true;
        }
    }

    public static void OpenChat(EditorWindow window, ChatShot shot)
    {
        Attach(window, false, null, shot switch
        {
            ChatShot.Talked => Conversation(),
            ChatShot.Asking => Session(Calls(("script_write", Args("path", "res://player.cs")))),
            _ => null,
        });
        if (shot == ChatShot.Asking)
        {
            Ask(window.Ai.Chat!);
        }

        window.Docks.Show(EditorWindow.AssistantTab);
    }

    // The keys view has one key typed and another service's variable set, so the dots and both placeholders show.
    public static void Attach(EditorWindow window) => Attach(window, false, settings => settings.SetKey(AiProvider.Find("claude"), "sk-ant-api03-not-a-real-key"));

    static void Attach(EditorWindow window, bool on, Action<AiSettings>? seed, ChatSession? chat = null)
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

        var settings = new AiSettings(new EditorSettings(Path.Combine(s_folder.Value, "editor_settings.cfg")), name => name == "GEMINI_API_KEY" ? "set" : null);
        seed?.Invoke(settings);
        window.AttachAssistant(new AssistantParts(link, settings, new AiChoice(Path.Combine(s_folder.Value, "project")), clients, chat ?? Session()));
    }

    // Two sends, so the lines show a tool that worked, one that failed, the answer, and a service that would not answer.
    static ChatSession Conversation()
    {
        var chat = Session(
            Calls(("scene_outline", Args("scene", "res://main.oscn")), ("entity_add", Args("name", "Player"))),
            Calls(("entity_set", Args("name", "Player"))),
            Says("I added a Player entity. Setting its speed failed because the entity has no Speed value. Tell me which script holds it and I will set it there."),
            () => throw new ChatException("Could not reach Claude. Check the connection."));
        // A pool thread has no UI context to return to, so the wait cannot stall the window.
        Task.Run(async () =>
        {
            await chat.Send("Add a player to the main scene and make it faster.", _ => Task.FromResult(true), CancellationToken.None);
            await chat.Send("Now give it a camera.", _ => Task.FromResult(true), CancellationToken.None);
        }).GetAwaiter().GetResult();
        return chat;
    }

    // The send runs on the window's thread up to the question, which stays open because nobody answers it.
    static void Ask(ChatView view)
    {
        view.Input.Text = "Make the player move with the arrow keys.";
        view.SendButton.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
    }

    // The session asks for a provider on every send, so one is made here and its turns carry across sends.
    static ChatSession Session(params Func<ChatTurn>[] turns)
    {
        var provider = new FakeProvider("Claude", turns);
        return new(() => provider, Tools);
    }

    static FakeTools Tools() => new(
        (name, _) => name == "entity_set"
            ? AiResult.Failed("not_found", "No entity named Player has a Speed value.")
            : new AiResult(false, new JsonObject { ["ok"] = true }));
}

/// <summary>What the chat panel holds when a view is drawn.</summary>
internal enum ChatShot
{
    Empty,
    Talked,
    Asking,
}
