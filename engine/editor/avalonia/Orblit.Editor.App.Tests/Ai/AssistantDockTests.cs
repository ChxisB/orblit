using Avalonia;
using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class AssistantDockTests : IDisposable
{
    const string Chat = "Assistant";
    const string Link = "AI link";

    readonly string _folder = Directory.CreateTempSubdirectory("assistant-dock").FullName;

    EditorSettings Settings => new(Path.Combine(_folder, EditorSettings.FileName));

    public void Dispose() => Directory.Delete(_folder, true);

    EditorWindow Open(bool remember = false)
    {
        var window = remember ? new EditorWindow(settings: Settings) : new EditorWindow();
        window.Show();
        window.Load(new FakeScene());
        Dispatcher.UIThread.RunJobs();
        window.UpdateLayout();
        return window;
    }

    static void Press(EditorWindow window) =>
        window.GetVisualDescendants().OfType<BottomBar>().Single().AiButton.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

    static void Click(EditorWindow window, Control place, string tag) =>
        place.GetVisualDescendants().OfType<Button>().Single(each => Equals(each.Tag, tag)).RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

    // The icon opens the popover and its Dock button moves the chat into the panels.
    static void Dock(EditorWindow window)
    {
        Press(window);
        Click(window, window.Ai.Card, "ai:dock");
        Dispatcher.UIThread.RunJobs();
    }

    static bool Shown(EditorWindow window, string title) => window.Docks.GroupOf(title).IsShown(title);

    [Fact]
    public void The_chat_starts_as_a_popover_with_the_panels_hidden_and_the_inspector_on_show()
    {
        UiThread.Run(() =>
        {
            var window = Open();

            Assert.False(Shown(window, Chat));
            Assert.False(Shown(window, Link));
            Assert.False(window.Ai.Docked);
            Assert.False(window.Ai.IsOpen);
            Assert.Equal("Inspector", window.InspectorDock.Chosen.Title);
        });
    }

    [Fact]
    public void The_icon_opens_the_popover_and_the_next_click_closes_it_without_touching_the_panels()
    {
        UiThread.Run(() =>
        {
            var window = Open();

            Press(window);
            Assert.True(window.Ai.IsOpen);
            Assert.False(Shown(window, Chat));

            Press(window);
            Assert.False(window.Ai.IsOpen);
            Assert.False(Shown(window, Chat));
        });
    }

    [Fact]
    public void Dock_as_panel_shows_the_chat_and_the_link_beside_the_inspector_and_shuts_the_popover()
    {
        UiThread.Run(() =>
        {
            var window = Open();

            Dock(window);

            var group = window.Docks.GroupOf(Chat);
            Assert.Same(window.InspectorDock, group);
            Assert.True(Shown(window, Chat));
            Assert.True(Shown(window, Link));
            Assert.Equal(Chat, group.Chosen.Title);
            Assert.True(window.Ai.Docked);
            Assert.False(window.Ai.IsOpen);
        });
    }

    [Fact]
    public void While_docked_the_icon_hides_the_panels_and_the_chat_is_a_popover_again()
    {
        UiThread.Run(() =>
        {
            var window = Open();
            Dock(window);

            Press(window);

            Assert.False(Shown(window, Chat));
            Assert.False(Shown(window, Link));
            Assert.False(window.Ai.Docked);
            Assert.Equal("Inspector", window.InspectorDock.Chosen.Title);

            Press(window);

            Assert.True(window.Ai.IsOpen);
        });
    }

    [Fact]
    public void Back_to_popover_hides_the_panels_and_opens_the_popover()
    {
        UiThread.Run(() =>
        {
            var window = Open();
            Dock(window);

            Click(window, window.Ai.ChatSeat, "ai:pop");

            Assert.False(Shown(window, Chat));
            Assert.False(Shown(window, Link));
            Assert.False(window.Ai.Docked);
            Assert.True(window.Ai.IsOpen);
            Assert.Equal("Inspector", window.InspectorDock.Chosen.Title);
        });
    }

    [Fact]
    public void Back_to_popover_works_from_the_link_panel_too()
    {
        UiThread.Run(() =>
        {
            var window = Open();
            Dock(window);

            Click(window, window.Ai.LinkSeat, "ai:pop");

            Assert.False(window.Ai.Docked);
            Assert.True(window.Ai.IsOpen);
        });
    }

    [Fact]
    public void Showing_a_panel_from_the_menu_docks_the_chat()
    {
        UiThread.Run(() =>
        {
            var window = Open();
            Press(window);

            window.Docks.Show(Link);

            Assert.True(window.Ai.Docked);
            Assert.False(window.Ai.IsOpen);
        });
    }

    [Fact]
    public void The_icon_shows_the_panels_again_after_the_sides_were_hidden()
    {
        UiThread.Run(() =>
        {
            var window = Open();
            Dock(window);
            window.Docks.PanelsHidden = true;

            Press(window);

            Assert.False(window.Docks.PanelsHidden);
            Assert.True(Shown(window, Chat));
            Assert.True(window.Ai.Docked);
        });
    }

    [Fact]
    public void The_chat_can_float_in_a_window_of_its_own()
    {
        UiThread.Run(() =>
        {
            var window = Open();
            Dock(window);

            window.Docks.Drop(window.Docks.GroupOf(Chat).Tabs.Single(tab => tab.Page.Title == Chat), new DropTarget.Float(window, default), new PixelPoint(100, 90));
            Dispatcher.UIThread.RunJobs();

            var floating = window.Docks.GroupOf(Chat);
            Assert.True(window.Docks.IsFloating(floating));
            Assert.Equal([Chat], floating.Titles);
            Assert.True(window.Ai.Docked);
        });
    }

    [Fact]
    public void The_chat_comes_back_docked_when_the_panels_were_shown_at_close()
    {
        UiThread.Run(() =>
        {
            var first = Open(remember: true);
            Dock(first);
            first.Close();
            Dispatcher.UIThread.RunJobs();

            var next = Open(remember: true);

            Assert.True(Shown(next, Chat));
            Assert.Equal(Chat, next.InspectorDock.Chosen.Title);
            Assert.True(next.Ai.Docked);
            Assert.False(next.Ai.IsOpen);
        });
    }

    [Fact]
    public void The_chat_comes_back_as_a_popover_when_it_was_one_at_close()
    {
        UiThread.Run(() =>
        {
            var first = Open(remember: true);
            Dock(first);
            Click(first, first.Ai.ChatSeat, "ai:pop");
            first.Close();
            Dispatcher.UIThread.RunJobs();

            var next = Open(remember: true);

            Assert.False(Shown(next, Chat));
            Assert.False(next.Ai.Docked);
        });
    }

    [Fact]
    public void A_layout_saved_before_the_chat_existed_leaves_it_a_popover()
    {
        UiThread.Run(() =>
        {
            Settings.SetSection("layout", new Dictionary<string, string>
            {
                ["upper_left"] = "Scene,Import",
                ["lower_left"] = "Files,History",
                ["upper_right"] = "Inspector,Signals",
                ["chosen"] = "Scene,Files,Inspector",
                ["hidden"] = "History",
            });

            var window = Open(remember: true);

            Assert.False(Shown(window, Chat));
            Assert.False(Shown(window, Link));
            Assert.False(window.Ai.Docked);
            Assert.False(Shown(window, "History"));
            Assert.True(Shown(window, "Signals"));
        });
    }
}
