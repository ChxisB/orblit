using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Interactivity;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;
using Orblit.Editor.Bridge;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests;

public sealed class ProjectSettingsToolTests
{
    const string Name = "application/config/name";
    const string Width = "display/window/size/viewport_width";
    const string Stretch = "display/window/stretch/mode";
    const string PrintFps = "debug/settings/stdout/print_fps";

    static void Press(Button button) => button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

    static ProjectSetting Setting(string name, int type, object? value, bool basic = true) => new(name, type, value) { Default = value, Basic = basic };

    static FakeScene Scene()
    {
        var scene = new FakeScene();
        scene.SettingList.AddRange(
        [
            Setting(Name, 4, "Cube") with { Default = "" },
            Setting(Width, 2, 1152L),
            Setting(Stretch, 4, "disabled") with { Hint = 2, HintString = "disabled,canvas_items,viewport" },
            Setting(PrintFps, 1, false, basic: false),
            Setting("input/ui_accept", 27, null),
        ]);
        return scene;
    }

    static ProjectSettingsTool Opened(FakeScene scene)
    {
        var tool = new ProjectSettingsTool();
        tool.Show(scene);
        tool.Open();
        return tool;
    }

    static string[] Sections(ProjectSettingsTool tool) => [.. tool.Sections.Items.Cast<string>()];

    [Fact]
    public void Open_lists_the_sections_of_basic_settings_and_shows_the_first()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(Scene());

            Assert.True(tool.Dialog.IsVisible);
            Assert.Equal("Project settings", tool.Dialog.Title);
            Assert.Equal("Project Settings", tool.Dialog.EngineName);
            Assert.Equal(["Application › Config", "Display › Window"], Sections(tool));
            Assert.Equal([Name], tool.Rows.Keys);
            Assert.Equal("Name", tool.Rows[Name].Label);
            Assert.Equal("Cube", ((TextBox)tool.Rows[Name].Editor).Text);
        });
    }

    [Fact]
    public void A_section_shows_its_settings_under_their_headings()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(Scene());

            tool.Sections.SelectedItem = "Display › Window";

            Assert.Equal([Width, Stretch], tool.Rows.Keys);
            Assert.Equal(["Size", "Stretch"], tool.Headings);
            Assert.Equal("Viewport Width", tool.Rows[Width].Label);
            Assert.Equal("disabled", ((ComboBox)tool.Rows[Stretch].Editor).SelectedItem);
        });
    }

    [Fact]
    public void All_settings_adds_the_advanced_ones_and_a_search_finds_them_without_it()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(Scene());

            tool.SearchBox.Text = "print fps";

            Assert.Equal(["Debug › Settings"], Sections(tool));
            Assert.Equal([PrintFps], tool.Rows.Keys);

            tool.SearchBox.Text = "";
            tool.AllBox.IsChecked = true;

            Assert.Equal(["Application › Config", "Display › Window", "Debug › Settings"], Sections(tool));
        });
    }

    [Fact]
    public void A_change_is_written_by_the_setting_s_full_name_and_Reset_puts_the_default_back()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);
            tool.Sections.SelectedItem = "Display › Window";
            Assert.False(tool.ResetOf(Width).IsVisible);

            ((ComboBox)tool.Rows[Stretch].Editor).SelectedItem = "viewport";

            Assert.Equal([(Stretch, (object?)"viewport")], scene.SettingChanges);
            Assert.True(tool.ResetOf(Stretch).IsVisible);

            Press(tool.ResetOf(Stretch));

            Assert.Equal((Stretch, null), scene.SettingChanges[^1]);
            Assert.Equal("disabled", ((ComboBox)tool.Rows[Stretch].Editor).SelectedItem);
            Assert.False(tool.ResetOf(Stretch).IsVisible);
        });
    }

    [Fact]
    public void A_setting_that_needs_a_restart_says_so_once_changed()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            scene.SettingList[0] = scene.SettingList[0] with { NeedsRestart = true };
            var tool = Opened(scene);

            Press(tool.ResetOf(Name));

            Assert.Equal(ProjectSettingsTool.Restart, tool.Status.Text);
        });
    }

    [Fact]
    public void A_write_that_fails_says_why_and_keeps_the_old_value()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);
            scene.SettingFault = new IOException("The disk is full.");

            Press(tool.ResetOf(Name));

            Assert.Equal($"{Name} did not change. The disk is full.", tool.Status.Text);
            Assert.Equal("Cube", ((TextBox)tool.Rows[Name].Editor).Text);
            Assert.True(tool.ResetOf(Name).IsVisible);
        });
    }

    [Fact]
    public void A_project_file_that_cannot_be_read_says_why_and_lists_nothing()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            scene.SettingFault = new IOException("project.orblit did not load.");

            var tool = Opened(scene);

            Assert.Empty(Sections(tool));
            Assert.Empty(tool.Rows);
            Assert.Equal("project.orblit did not load.", tool.Status.Text);
        });
    }

    static AiKeysPane Pane(string folder)
    {
        File.WriteAllText(Path.Combine(folder, "project.orblit"), "config_version=5\n\n[application]\n\nconfig/name=\"Cube\"\n");
        return new AiKeysPane(new AiSettings(new EditorSettings(Path.Combine(folder, "editor_settings.cfg")), _ => null), new AiChoice(folder));
    }

    [Fact]
    public void The_AI_section_comes_last_and_shows_the_pane_when_it_is_picked()
    {
        var folder = Directory.CreateTempSubdirectory("ai-section").FullName;
        try
        {
            UiThread.Run(() =>
            {
                var tool = new ProjectSettingsTool();
                tool.Show(Scene());
                tool.ShowAi(Pane(folder));
                tool.Open();

                Assert.Equal(["Application › Config", "Display › Window", "AI"], Sections(tool));
                Assert.Null(tool.AiPane!.View.Parent);

                tool.Sections.SelectedIndex = 2;

                Assert.NotNull(tool.AiPane.View.Parent);
                Assert.Empty(tool.Rows);

                tool.Sections.SelectedIndex = 0;

                Assert.Null(tool.AiPane.View.Parent);
            });
        }
        finally
        {
            Directory.Delete(folder, true);
        }
    }

    [Fact]
    public void A_search_for_a_service_finds_the_AI_section_and_a_search_for_a_setting_does_not()
    {
        var folder = Directory.CreateTempSubdirectory("ai-search").FullName;
        try
        {
            UiThread.Run(() =>
            {
                var tool = new ProjectSettingsTool();
                tool.Show(Scene());
                tool.ShowAi(Pane(folder));
                tool.Open();

                tool.SearchBox.Text = "gemini";

                Assert.Equal(["AI"], Sections(tool));

                tool.SearchBox.Text = "width";

                Assert.Equal(["Display › Window"], Sections(tool));
            });
        }
        finally
        {
            Directory.Delete(folder, true);
        }
    }

    [Fact]
    public void Without_the_AI_parts_there_is_no_AI_section()
    {
        UiThread.Run(() => Assert.DoesNotContain("AI", Sections(Opened(Scene()))));
    }
}
