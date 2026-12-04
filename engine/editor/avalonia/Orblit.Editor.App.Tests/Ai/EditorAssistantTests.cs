using System.Text.Json.Nodes;
using Avalonia.Input;
using Avalonia.Interactivity;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Tests.Graph;
using Orblit.Editor.Bridge;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class EditorAssistantTests
{
    const string Graph = "res://hero.ograph";
    const string Spin = "res://spin.cs";

    static (EditorWindow Window, FakeScene Scene, AiCatalogue Tools) Open()
    {
        var scene = new FakeScene();
        scene.Graphs[Graph] = FakeGraphSource.Sample();
        var window = new EditorWindow();
        window.Show();
        window.Load(scene);
        return (window, scene, window.AssistantTools());
    }

    // The Script panel has the script open, as it is after a person chose it in the list.
    static (EditorWindow Window, FakeScene Scene, AiCatalogue Tools) OpenWithScript()
    {
        var (window, scene, tools) = Open();
        scene.ScriptText[Spin] = "class Spin { }";
        window.Script.Choose(Spin);
        return (window, scene, tools);
    }

    static AiResult Call(AiCatalogue tools, string name, string arguments = "{}") =>
        tools.Call(name, JsonNode.Parse(arguments)!.AsObject());

    static OutlineNode Root(EditorWindow window) => window.Outline.ItemsSource!.Cast<OutlineNode>().Single();

    [Fact]
    public void An_assistants_edit_shows_in_the_outline_and_marks_the_scene_edited()
    {
        UiThread.Run(() =>
        {
            var (window, _, tools) = Open();

            var result = Call(tools, "entity_add", """{"class":"Marker3D","name":"Spot"}""");

            Assert.False(result.IsError);
            Assert.Contains(Root(window).Children, child => child.Name == "Spot");
            Assert.StartsWith("(*)", window.Title);
        });
    }

    [Fact]
    public void A_call_from_another_thread_runs_on_the_interface_thread_and_shows_in_the_window()
    {
        UiThread.Run(async () =>
        {
            var (window, _, tools) = Open();

            var result = await Task.Run(() => Call(tools, "entity_add", """{"class":"Marker3D","name":"Spot"}"""));

            Assert.False(result.IsError, result.Content.ToJsonString());
            Assert.Contains(Root(window).Children, child => child.Name == "Spot");
        });
    }

    [Fact]
    public void An_assistants_edit_is_one_step_the_person_can_undo_with_the_keyboard()
    {
        UiThread.Run(() =>
        {
            var (window, _, tools) = Open();
            Call(tools, "entity_add", """{"class":"Marker3D","name":"Spot"}""");

            window.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.Z, KeyModifiers = window.CommandKey });

            Assert.DoesNotContain(Root(window).Children, child => child.Name == "Spot");
        });
    }

    [Fact]
    public void A_call_that_fails_leaves_the_window_as_it_was()
    {
        UiThread.Run(() =>
        {
            var (window, _, tools) = Open();

            var result = Call(tools, "entity_set", """{"path":"Missing","values":{"visible":true}}""");

            Assert.True(result.IsError);
            Assert.DoesNotContain("(*)", window.Title);
        });
    }

    [Fact]
    public void A_scene_the_assistant_opens_is_refused_while_the_scene_has_edits_that_are_not_saved()
    {
        UiThread.Run(() =>
        {
            var (window, scene, tools) = Open();
            Call(tools, "entity_add", """{"class":"Marker3D","name":"Spot"}""");

            var result = Call(tools, "scene_open", """{"scene":"res://other.oscn"}""");

            Assert.True(result.IsError);
            Assert.Equal("refused", result.Content["error"]!.GetValue<string>());
            Assert.Empty(scene.Opened);
            Assert.Contains(Root(window).Children, child => child.Name == "Spot");
        });
    }

    [Fact]
    public void A_scene_the_assistant_creates_is_refused_while_the_scene_has_edits_that_are_not_saved()
    {
        UiThread.Run(() =>
        {
            var (_, _, tools) = Open();
            Call(tools, "entity_add", """{"class":"Marker3D","name":"Spot"}""");

            var result = Call(tools, "scene_create", """{"scene":"res://new.oscn","class":"Entity3D"}""");

            Assert.Equal("refused", result.Content["error"]!.GetValue<string>());
        });
    }

    [Fact]
    public void After_the_assistant_saves_the_scene_it_can_open_another_and_the_window_shows_it()
    {
        UiThread.Run(() =>
        {
            var (window, scene, tools) = Open();
            Call(tools, "entity_add", """{"class":"Marker3D","name":"Spot"}""");
            Call(tools, "scene_save");
            Assert.DoesNotContain("(*)", window.Title);

            var result = Call(tools, "scene_open", """{"scene":"res://other.oscn"}""");

            Assert.False(result.IsError, result.Content.ToJsonString());
            Assert.Equal(["res://other.oscn"], scene.Opened);
            Assert.Equal("other", Root(window).Name);
            Assert.Contains("other.oscn", window.Title);
        });
    }

    [Fact]
    public void A_scene_the_assistant_opens_with_no_edits_pending_replaces_the_one_on_show()
    {
        UiThread.Run(() =>
        {
            var (window, _, tools) = Open();

            Call(tools, "scene_open", """{"scene":"res://other.oscn"}""");

            Assert.Equal("other", Root(window).Name);
            Assert.DoesNotContain("(*)", window.Title);
        });
    }

    [Fact]
    public void A_graph_script_the_assistant_edits_is_the_one_in_the_graph_workspace_with_an_edited_tab()
    {
        UiThread.Run(() =>
        {
            var (window, _, tools) = Open();

            var result = Call(tools, "graph_variable", $$"""{"path":"{{Graph}}","action":"add","name":"health","type":"Int"}""");

            Assert.Equal(Graph, window.Graph.Current);
            Assert.Equal(["hero.ograph *"], window.Graph.Tabs.Select(tab => tab.Label.Text));
            Assert.False(result.IsError, result.Content.ToJsonString());
        });
    }

    [Fact]
    public void Dropping_the_assistants_tools_leaves_the_open_graph_script_open()
    {
        UiThread.Run(() =>
        {
            var (window, scene, tools) = Open();
            Call(tools, "graph_read", $$"""{"path":"{{Graph}}"}""");

            tools.Dispose();

            Assert.False(scene.Graphs[Graph].Disposed);
            Assert.Equal(Graph, window.Graph.Current);
        });
    }

    [Fact]
    public void A_file_the_assistant_makes_shows_in_the_files_list()
    {
        UiThread.Run(() =>
        {
            var (window, _, tools) = Open();

            Call(tools, "graph_create", """{"path":"res://enemy.ograph","base_type":"Entity3D"}""");

            Assert.Contains(FileNodes(window), node => node.Path == "res://enemy.ograph");
        });
    }

    [Theory]
    [InlineData("script_write", """{"path":"res://spin.cs","text":"class Spin { int lives; }"}""")]
    [InlineData("script_patch", """{"path":"res://spin.cs","find":"class Spin { int turns; }","replace":"class Spin { int lives; }"}""")]
    public void A_script_the_assistant_writes_is_refused_while_the_Script_panel_has_edits_that_are_not_saved(string tool, string arguments)
    {
        UiThread.Run(() =>
        {
            var (window, scene, tools) = OpenWithScript();
            window.Script.Editor.Text = "class Spin { int turns; }";

            var result = Call(tools, tool, arguments);

            Assert.Equal("refused", result.Content["error"]!.GetValue<string>());
            Assert.Empty(scene.ScriptsWritten);
            Assert.Equal("class Spin { int turns; }", window.Script.Editor.Text);
        });
    }

    [Fact]
    public void A_script_the_assistant_writes_shows_its_new_text_in_the_Script_panel()
    {
        UiThread.Run(() =>
        {
            var (window, _, tools) = OpenWithScript();

            var result = Call(tools, "script_write", $$"""{"path":"{{Spin}}","text":"class Spin { int lives; }"}""");

            Assert.False(result.IsError, result.Content.ToJsonString());
            Assert.Equal("class Spin { int lives; }", window.Script.Editor.Text);
            Assert.False(window.Script.IsDirty);
        });
    }
}
