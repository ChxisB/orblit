using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.VisualTree;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Tests;

public sealed class ExportToolTests : IDisposable
{
    readonly string _root = Directory.CreateTempSubdirectory("orblit-export").FullName;

    public void Dispose() => Directory.Delete(_root, true);

    EditorSettings Settings() => new(Path.Combine(_root, "editor_settings.cfg"));

    static readonly string Here = ExportPlatform.ThisComputer.Name;

    // The zip is made off the UI thread, so a run with the zip box on ends some time after the press.
    static async Task Finished(ExportTool tool)
    {
        for (var tries = 0; tries < 500 && !tool.AllBuilds.ExportAllButton.IsEnabled; tries++)
        {
            await Task.Delay(10);
        }

        Assert.True(tool.AllBuilds.ExportAllButton.IsEnabled);
    }

    static void Press(Button button) => button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

    // A run that touches no program, for the tests of the parts of the dialog that start none.
    static Task<ToolResult> Unused(string program, IReadOnlyList<string> arguments, CancellationToken _) => throw new InvalidOperationException($"{program} should not run.");

    ExportTool Opened(FakeScene scene, EditorSettings? settings = null, ToolRunner? run = null)
    {
        var tool = new ExportTool(settings ?? Settings(), run ?? Unused);
        tool.Show(scene);
        tool.Open();
        return tool;
    }

    [Fact]
    public void Open_lists_every_platform_under_its_group_and_lights_the_first_set_up()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.AddRange([new ExportPreset("Desktop", Here, "/games/a/build/Game"), new ExportPreset("Web", "Web", "/games/a/web/index.html")]);

            var tool = Opened(scene);

            Assert.True(tool.Dialog.IsVisible);
            Assert.Equal("Export game", tool.Dialog.Title);
            Assert.Equal("Export", tool.Dialog.EngineName);
            Assert.Equal("Builds your game as an app that runs without Orblit.", tool.Dialog.Why.Text);
            Assert.Equal(860, tool.Dialog.CardWidth);
            Assert.Equal(
                ["All builds", "macOS", "Windows Desktop", "Linux", "Web", "Android", "iOS", "visionOS", "Steam", "Switch", "PlayStation", "Xbox", "Build parts"],
                tool.Rows.Shown.Select(choice => choice.Name));
            Assert.Equal(
                [null, "Desktop", "Desktop", "Desktop", "Web", "Mobile", "Mobile", "Mobile", "Stores and consoles", "Stores and consoles", "Stores and consoles", "Stores and consoles", "Setup"],
                tool.Rows.Shown.Select(choice => choice.Group?.Name));
            Assert.Equal(Here, tool.Rows.Picked!.Name);
            Assert.Equal("/games/a/build/Game", tool.Platform.PathBox.Text);
            Assert.False(tool.WhyOff.IsVisible);
            Assert.True(tool.Dialog.MainButton.IsEnabled);
        });
    }

    [Fact]
    public void Each_row_says_how_far_it_is_set_up()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.AddRange(
            [
                new ExportPreset("Desktop", Here, "/games/a/build/Game"),
                new ExportPreset("Web", "Web", "/games/a/web/index.html"),
                new ExportPreset("Web again", "Web", ""),
                new ExportPreset("Phone", "Android", ""),
            ]);

            var tool = Opened(scene);

            string Line(string name) => tool.Rows.Shown.Single(choice => choice.Name == name).Line;
            Assert.Equal("4 setups", Line("All builds"));
            Assert.Equal("Game", Line(Here));
            Assert.Equal("2 setups", Line("Web"));
            Assert.Equal("Phone", Line("Android"));
            Assert.Equal("Not set up", Line("iOS"));
        });
    }

    [Fact]
    public void Every_row_names_an_icon_the_editor_draws()
    {
        Assert.All(ExportRows.Build([]), row => Assert.True(EditorIcons.Has(row.Icon), $"{row.Name} names an icon that does not exist."));
    }

    [Fact]
    public void A_project_with_no_presets_opens_on_this_computer_and_Set_up_makes_one()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var tool = Opened(scene);

            Assert.Equal(Here, tool.Rows.Picked!.Name);
            Assert.Equal("All builds", tool.Rows.Shown[0].Name);
            Assert.Equal("Nothing set up yet", tool.Rows.Shown[0].Line);
            Assert.True(tool.Platform.NoSetup.IsVisible);
            Assert.False(tool.Platform.HasSetup.IsVisible);
            Assert.Equal($"{Here} is not set up. A setup keeps where the app goes and the options this platform needs.", tool.Platform.Note.Text);
            Assert.Equal($"Set up {Here}", tool.Platform.SetUpButton.Content);
            Assert.False(tool.Dialog.MainButton.IsEnabled);
            Assert.Equal(ExportTool.NoPlace, tool.WhyOff.Text);
            Assert.True(tool.WhyOff.IsVisible);

            Press(tool.Platform.SetUpButton);

            Assert.Equal(1, scene.PresetsAdded);
            Assert.Equal(Here, tool.Rows.Picked!.Name);
            Assert.False(tool.Platform.NoSetup.IsVisible);
            Assert.True(tool.Platform.HasSetup.IsVisible);
            Assert.Equal("/games/a/build/Game", tool.Platform.PathBox.Text);
            Assert.Equal($"Set up {Here}. It keeps its own settings.", tool.Status.Text);
            Assert.False(tool.WhyOff.IsVisible);
            Assert.True(tool.Dialog.MainButton.IsEnabled);
        });
    }

    [Fact]
    public void Set_up_makes_a_preset_for_the_platform_lit_and_keeps_that_row_lit()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var tool = Opened(scene);

            tool.Rows.Pick("Android");
            Press(tool.Platform.SetUpButton);

            Assert.Equal(["Android"], scene.ExportList.Select(preset => preset.Platform));
            Assert.Equal("Android", tool.Rows.Picked!.Name);
            Assert.Equal("Set up Android. It keeps its own settings.", tool.Status.Text);
            Assert.Equal("Game", tool.Rows.Shown.Single(choice => choice.Name == "Android").Line);
        });
    }

    [Fact]
    public void A_platform_with_several_presets_offers_a_picker_and_exports_the_one_picked()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.AddRange([new ExportPreset("Web fast", "Web", "/a/web/index.html"), new ExportPreset("Web slow", "Web", "/b/web/index.html"), new ExportPreset("Phone", "Android", "/a/Game.apk")]);
            var tool = Opened(scene);

            tool.Rows.Pick("Web");
            Assert.Equal(["Web fast", "Web slow"], tool.Platform.PresetBox.Items.Cast<string>());
            Assert.Equal("/a/web/index.html", tool.Platform.PathBox.Text);

            tool.Platform.PresetBox.SelectedIndex = 1;
            Assert.Equal("/b/web/index.html", tool.Platform.PathBox.Text);
            Press(tool.Dialog.MainButton);

            Assert.Equal([("Web slow", "/b/web/index.html")], scene.Exports);

            tool.Rows.Pick("Android");
            Assert.Equal(["Phone"], tool.Platform.PresetBox.Items.Cast<string>());
        });
    }

    [Fact]
    public void New_setup_asks_for_a_name_and_makes_a_copy_of_the_setup_shown_that_then_shows()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game"));
            var tool = Opened(scene);
            Assert.False(tool.Platform.NameRow.IsVisible);

            Press(tool.Platform.NewButton);

            Assert.True(tool.Platform.NameRow.IsVisible);
            Assert.Equal("Name the setup.", tool.Platform.NameProblem);
            Assert.False(tool.Platform.CreateButton.IsEnabled);

            tool.Platform.NameBox.Text = "Test build";
            Assert.Equal("", tool.Platform.NameProblem);
            Assert.True(tool.Platform.CreateButton.IsEnabled);
            Press(tool.Platform.CreateButton);

            Assert.Equal([("Desktop", "Test build")], scene.Copies);
            Assert.Equal(["Desktop", "Test build"], tool.Platform.PresetBox.Items.Cast<string>());
            Assert.Equal("Test build", tool.Platform.Picked!.Name);
            Assert.Equal("/games/a/build/Test build/Game", tool.Platform.PathBox.Text);
            Assert.Equal("Made Test build from Desktop. It starts with the same options.", tool.Status.Text);
            Assert.False(tool.Platform.NameRow.IsVisible);

            Press(tool.Dialog.MainButton);
            Assert.Equal([("Test build", "/games/a/build/Test build/Game")], scene.Exports);
        });
    }

    [Fact]
    public void A_name_another_setup_has_is_refused_with_the_reason_and_makes_nothing()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.AddRange([new ExportPreset("Desktop", Here, "/games/a/build/Game"), new ExportPreset("Web", "Web", "/games/a/web/index.html")]);
            var tool = Opened(scene);
            Press(tool.Platform.NewButton);

            tool.Platform.NameBox.Text = "web";

            Assert.Equal("A setup called Web already exists.", tool.Platform.NameProblem);
            Assert.False(tool.Platform.CreateButton.IsEnabled);
            Assert.Empty(scene.Copies);
        });
    }

    [Fact]
    public void Enter_in_the_name_box_makes_the_setup_and_never_starts_an_export()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game"));
            var tool = Opened(scene);
            Press(tool.Platform.NewButton);
            tool.Platform.NameBox.Text = "Test build";

            tool.Platform.NameBox.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.Enter });

            Assert.Equal([("Desktop", "Test build")], scene.Copies);
            Assert.Empty(scene.Exports);
        });
    }

    [Fact]
    public void A_copy_that_fails_is_said_on_the_status_line_and_the_name_box_stays()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game"));
            var tool = Opened(scene);
            Press(tool.Platform.NewButton);
            tool.Platform.NameBox.Text = "Test build";
            scene.ExportList.Add(new ExportPreset("Test build", "Web", ""));

            Press(tool.Platform.CreateButton);

            Assert.Equal("Test build was not set up. A setup called Test build already exists.", tool.Status.Text);
            Assert.Single(tool.Platform.PresetBox.Items.Cast<string>());
        });
    }

    static IEnumerable<bool?> Ticks(ExportTool tool) => tool.Platform.SceneBoxes.Select(box => box.IsChecked);

    static void Tick(CheckBox box, bool on) => box.IsChecked = on;

    static void Leave(TextBox box) => box.RaiseEvent(new FocusChangedEventArgs(InputElement.LostFocusEvent));

    [Fact]
    public void A_setup_lists_the_scene_files_ticked_and_each_tick_writes_the_scenes_left()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ScenePaths.Add("res://levels/");
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game"));
            var tool = Opened(scene);

            Assert.Equal(["res://field.oscn", "res://levels/second.oscn"], tool.Platform.SceneBoxes.Select(box => box.Content));
            Assert.Equal([true, true], Ticks(tool));

            Tick(tool.Platform.SceneBoxes[0], false);
            Assert.Equal(["res://levels/second.oscn"], Assert.Single(scene.SceneEdits).Scenes);
            Assert.Equal([false, true], Ticks(tool));

            Tick(tool.Platform.SceneBoxes[0], true);
            Assert.Equal(2, scene.SceneEdits.Count);
            Assert.Null(scene.SceneEdits[1].Scenes);
        });
    }

    [Fact]
    public void A_setup_that_picks_scenes_shows_only_those_ticked_and_showing_writes_nothing()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game") { Scenes = ["res://field.oscn"] });

            var tool = Opened(scene);

            Assert.Equal([true, false], Ticks(tool));
            Assert.Empty(scene.SceneEdits);
        });
    }

    [Fact]
    public void With_no_scene_ticked_the_pane_says_so_writes_nothing_and_turns_Export_off()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game") { Scenes = ["res://field.oscn"] });
            var tool = Opened(scene);

            Tick(tool.Platform.SceneBoxes[0], false);

            Assert.Equal("Pick at least one scene.", tool.Platform.ScenesLine.Text);
            Assert.Equal("Pick at least one scene.", tool.WhyOff.Text);
            Assert.False(tool.Dialog.MainButton.IsEnabled);
            Assert.Empty(scene.SceneEdits);

            Tick(tool.Platform.SceneBoxes[1], true);
            Assert.Equal("", tool.Platform.ScenesLine.Text);
            Assert.True(tool.Dialog.MainButton.IsEnabled);
            Assert.Equal(["res://levels/second.oscn"], Assert.Single(scene.SceneEdits).Scenes);
        });
    }

    [Fact]
    public void A_filter_the_window_does_not_edit_leaves_the_scene_boxes_off_and_says_why()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game") { CustomFilter = true });

            var tool = Opened(scene);

            Assert.All(tool.Platform.SceneBoxes, box => Assert.False(box.IsEnabled));
            Assert.Equal("This setup picks files with a filter this window does not edit, so it is left as it is.", tool.Platform.ScenesLine.Text);
            Assert.True(tool.Dialog.MainButton.IsEnabled);
        });
    }

    [Fact]
    public void A_project_with_no_scene_files_says_so()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ScenePaths.Clear();
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game"));

            var tool = Opened(scene);

            Assert.Empty(tool.Platform.SceneBoxes);
            Assert.Equal("The project has no scene files yet.", tool.Platform.ScenesLine.Text);
            Assert.True(tool.Dialog.MainButton.IsEnabled);
        });
    }

    [Fact]
    public void A_scene_write_that_fails_is_said_on_the_status_line()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game"));
            var tool = Opened(scene);
            scene.EditFault = new IOException("The disk is full.");

            Tick(tool.Platform.SceneBoxes[0], false);

            Assert.Equal("The scenes were not saved. The disk is full.", tool.Status.Text);
        });
    }

    [Fact]
    public void The_scene_boxes_follow_the_setup_picked()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.AddRange([new ExportPreset("Web fast", "Web", "/a/index.html") { Scenes = ["res://field.oscn"] }, new ExportPreset("Web slow", "Web", "/b/index.html")]);
            var tool = Opened(scene);
            tool.Rows.Pick("Web");
            Assert.Equal([true, false], Ticks(tool));

            tool.Platform.PresetBox.SelectedIndex = 1;

            Assert.Equal([true, true], Ticks(tool));
        });
    }

    [Fact]
    public void A_platform_with_an_app_id_shows_it_and_a_changed_id_is_kept_when_the_box_loses_focus()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("iOS", "iOS", "/a/Game.ipa") { AppId = "com.example.game" });
            var tool = Opened(scene);
            tool.Rows.Pick("iOS");
            Assert.True(tool.Platform.IdRow.IsVisible);
            Assert.Equal("com.example.game", tool.Platform.IdBox.Text);

            tool.Platform.IdBox.Text = " com.me.game ";
            Assert.Empty(scene.IdEdits);
            Leave(tool.Platform.IdBox);

            Assert.Equal([("iOS", "com.me.game")], scene.IdEdits);
            Leave(tool.Platform.IdBox);
            Assert.Single(scene.IdEdits);
        });
    }

    [Fact]
    public void A_platform_with_no_app_id_hides_the_box()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("Linux", "Linux", "/a/Game"));
            var tool = Opened(scene);

            tool.Rows.Pick("Linux");

            Assert.False(tool.Platform.IdRow.IsVisible);
        });
    }

    [Fact]
    public void An_app_id_that_is_no_good_says_why_turns_Export_off_and_is_not_written()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("iOS", "iOS", "/a/Game.ipa") { AppId = "com.example.game" });
            var tool = Opened(scene);
            tool.Rows.Pick("iOS");

            tool.Platform.IdBox.Text = "nope";
            Leave(tool.Platform.IdBox);

            Assert.Equal("An app id is words joined by dots, such as com.studio.game.", tool.Platform.IdLine.Text);
            Assert.Equal("An app id is words joined by dots, such as com.studio.game.", tool.WhyOff.Text);
            Assert.False(tool.Dialog.MainButton.IsEnabled);
            Assert.Empty(scene.IdEdits);

            tool.Platform.IdBox.Text = "com.studio.game";
            Assert.Equal("", tool.Platform.IdLine.Text);
            Assert.True(tool.Dialog.MainButton.IsEnabled);
        });
    }

    [Fact]
    public void Export_keeps_an_app_id_typed_but_not_yet_left_before_it_runs()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("iOS", "iOS", "/a/Game.ipa") { AppId = "com.example.game" });
            var tool = Opened(scene);
            tool.Rows.Pick("iOS");
            tool.Platform.IdBox.Text = "com.me.game";

            Press(tool.Dialog.MainButton);

            Assert.Equal([("iOS", "com.me.game")], scene.IdEdits);
            Assert.Equal([("iOS", "/a/Game.ipa")], scene.Exports);
        });
    }

    [Fact]
    public void An_app_id_write_that_fails_is_said_on_the_status_line()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("iOS", "iOS", "/a/Game.ipa") { AppId = "com.example.game" });
            var tool = Opened(scene);
            tool.Rows.Pick("iOS");
            scene.EditFault = new IOException("The disk is full.");

            tool.Platform.IdBox.Text = "com.me.game";
            Leave(tool.Platform.IdBox);

            Assert.Equal("The app id was not saved. The disk is full.", tool.Status.Text);
        });
    }

    [Fact]
    public void The_app_id_follows_the_setup_picked()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.AddRange([new ExportPreset("iOS", "iOS", "/a/Game.ipa") { AppId = "com.a.one" }, new ExportPreset("iOS test", "iOS", "/b/Game.ipa") { AppId = "com.a.two" }]);
            var tool = Opened(scene);
            tool.Rows.Pick("iOS");

            tool.Platform.PresetBox.SelectedIndex = 1;

            Assert.Equal("com.a.two", tool.Platform.IdBox.Text);
        });
    }

    [Fact]
    public void Only_a_platform_with_a_setup_can_be_exported_from_its_own_pane()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game"));
            var tool = Opened(scene);

            foreach (var name in new[] { "All builds", "Steam", "Switch", "Build parts" })
            {
                tool.Rows.Pick(name);

                Assert.False(tool.Dialog.MainButton.IsEnabled);
                Assert.Equal(ExportTool.NoPlatform, tool.WhyOff.Text);
                Assert.True(tool.WhyOff.IsVisible);
            }

            tool.Rows.Pick(Here);
            Assert.True(tool.Dialog.MainButton.IsEnabled);
        });
    }

    [Fact]
    public void Each_row_shows_its_own_pane_and_the_status_line_stays()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(new FakeScene());
            tool.InstallFile("/downloads/orblit-1.0.0-export-templates.tpz");
            var said = tool.Status.Text;

            var panes = new (string Row, Control Body)[]
            {
                ("All builds", tool.AllBuilds.Body),
                (Here, tool.Platform.Body),
                ("Steam", tool.Ship.Body),
                ("Build parts", tool.Parts.Body),
            };
            foreach (var (row, body) in panes)
            {
                tool.Rows.Pick(row);

                Assert.Equal(row, tool.Heading.Text);
                Assert.Equal([row], panes.Where(pane => pane.Body.IsVisible).Select(pane => pane.Row));
                Assert.Equal(said, tool.Status.Text);
                Assert.True(body.IsVisible);
            }
        });
    }

    [Fact]
    public void A_debug_build_is_asked_for_in_the_pane_and_said_on_the_status_line()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game"));
            var tool = Opened(scene);
            Assert.Equal(false, tool.Platform.DebugBox.IsChecked);
            tool.Platform.DebugBox.IsChecked = true;

            Press(tool.Dialog.MainButton);

            Assert.Equal(["Desktop"], scene.DebugExports);
            Assert.Equal("Exported Desktop as a debug build to /games/a/build/Game.", tool.Status.Text);
        });
    }

    [Fact]
    public void The_debug_box_is_kept_for_each_setup_in_the_users_settings_and_showing_one_writes_nothing()
    {
        UiThread.Run(() =>
        {
            var settings = Settings();
            var scene = new FakeScene();
            scene.ExportList.AddRange([new ExportPreset("Desktop", Here, "/a/Game"), new ExportPreset("Desktop test", Here, "/b/Game")]);
            var tool = Opened(scene, settings);
            Assert.False(File.Exists(Path.Combine(_root, "editor_settings.cfg")) && File.ReadAllText(Path.Combine(_root, "editor_settings.cfg")).Contains("debug"));

            tool.Platform.DebugBox.IsChecked = true;
            tool.Platform.PresetBox.SelectedIndex = 1;
            Assert.Equal(false, tool.Platform.DebugBox.IsChecked);
            tool.Platform.PresetBox.SelectedIndex = 0;
            Assert.Equal(true, tool.Platform.DebugBox.IsChecked);

            Assert.Equal(true, Opened(scene, settings).Platform.DebugBox.IsChecked);
        });
    }

    [Fact]
    public void Export_all_gives_each_setup_its_own_debug_choice()
    {
        UiThread.Run(() =>
        {
            var settings = Settings();
            new ExportSettings(settings).SetDebug("Web", true);
            var scene = new FakeScene();
            scene.ExportList.AddRange([new ExportPreset("macOS", "macOS", "/a/Game.app"), new ExportPreset("Web", "Web", "/a/index.html")]);
            var tool = Opened(scene, settings);
            tool.AllBuilds.FolderBox.Text = "/games/out";

            Press(tool.AllBuilds.ExportAllButton);

            Assert.Equal(["Web"], scene.DebugExports);
            Assert.Equal("Exported 2 of 2 to /games/out.", tool.Status.Text);
        });
    }

    [Fact]
    public void A_setup_name_with_an_equals_sign_is_kept_apart_from_the_name_before_it()
    {
        var settings = new ExportSettings(Settings());

        settings.SetDebug("a=b", true);

        Assert.True(settings.IsDebug("a=b"));
        Assert.False(settings.IsDebug("a"));
    }

    [Fact]
    public void Export_hands_the_engine_the_preset_and_the_path_in_the_box_and_says_where_it_went()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game"));
            var tool = Opened(scene);
            tool.Platform.PathBox.Text = "/games/out/Game";

            Press(tool.Dialog.MainButton);

            Assert.Equal([("Desktop", "/games/out/Game")], scene.Exports);
            Assert.Equal("Exported Desktop to /games/out/Game.", tool.Status.Text);
            Assert.True(tool.Dialog.MainButton.IsEnabled);
        });
    }

    [Fact]
    public void A_failed_export_says_why()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene { ExportFault = new InvalidOperationException("No export template found.") };
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game"));
            var tool = Opened(scene);

            Press(tool.Dialog.MainButton);

            Assert.Equal("Desktop did not export. No export template found.", tool.Status.Text);
            Assert.True(tool.Dialog.MainButton.IsEnabled);
        });
    }

    [Fact]
    public void A_preset_with_no_path_waits_for_one()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("Desktop", Here, ""));
            var tool = Opened(scene);

            Assert.False(tool.Dialog.MainButton.IsEnabled);
            Assert.Equal(ExportTool.NoPath, tool.WhyOff.Text);

            tool.Platform.PathBox.Text = "/games/out/Game";

            Assert.True(tool.Dialog.MainButton.IsEnabled);
            Assert.False(tool.WhyOff.IsVisible);
        });
    }

    [Fact]
    public void Installed_templates_are_said_in_the_status_and_refused_ones_say_why()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var tool = Opened(scene);

            tool.InstallFile("/downloads/orblit-1.0.0-export-templates.tpz");

            Assert.Equal(["/downloads/orblit-1.0.0-export-templates.tpz"], scene.Templates);
            Assert.Equal("Installed the build parts from orblit-1.0.0-export-templates.tpz.", tool.Status.Text);

            scene.TemplateFault = new InvalidDataException("The file holds no templates/version.txt with a version such as 1.0.stable.");
            tool.InstallFile("/downloads/other.tpz");

            Assert.Equal("other.tpz was not installed. The file holds no templates/version.txt with a version such as 1.0.stable.", tool.Status.Text);
        });
    }

    [Fact]
    public void A_download_says_it_installed_the_templates_or_says_why_not()
    {
        UiThread.Run(async () =>
        {
            var scene = new FakeScene();
            var tool = Opened(scene);

            Press(tool.Parts.DownloadButton);
            await Task.Yield();

            Assert.Equal(1, scene.Downloads);
            Assert.Equal("Downloaded and installed the build parts.", tool.Status.Text);
            Assert.True(tool.Parts.DownloadButton.IsEnabled);

            scene.DownloadFault = new IOException("No export templates are published for 1.0.stable. Install a .tpz from a release instead.");
            Press(tool.Parts.DownloadButton);
            await Task.Yield();

            Assert.Equal("The build parts were not downloaded. No export templates are published for 1.0.stable. Install a .tpz from a release instead.", tool.Status.Text);
        });
    }

    [Fact]
    public void Export_all_needs_presets_and_a_folder_and_says_why_not()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var tool = Opened(scene);

            tool.AllBuilds.FolderBox.Text = "/games/out";
            Assert.False(tool.AllBuilds.ExportAllButton.IsEnabled);
            Assert.Equal("Set up a platform and pick a folder first.", ((HoverCard)ToolTip.GetTip(tool.AllBuilds.ExportAllButton)!).Line);

            scene.ExportList.Add(new ExportPreset("Desktop", Here, ""));
            tool.Open();
            Assert.True(tool.AllBuilds.ExportAllButton.IsEnabled);

            tool.AllBuilds.FolderBox.Text = " ";
            Assert.False(tool.AllBuilds.ExportAllButton.IsEnabled);
        });
    }

    [Fact]
    public void The_all_builds_pane_names_the_presets_it_builds()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var tool = Opened(scene);
            Assert.Equal("Nothing is set up yet. Pick a platform and set it up first.", tool.AllBuilds.Builds.Text);

            scene.ExportList.AddRange([new ExportPreset("macOS", "macOS", ""), new ExportPreset("Web", "Web", "")]);
            tool.Open();

            Assert.Equal("Builds macOS and Web, each into its own folder.", tool.AllBuilds.Builds.Text);
        });
    }

    [Fact]
    public void Export_all_exports_each_preset_into_its_own_folder_and_counts_them()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.AddRange([new ExportPreset("macOS", "macOS", "/games/a/build/Game.app"), new ExportPreset("Web", "Web", "/games/a/build/web/index.html")]);
            var tool = Opened(scene);
            tool.AllBuilds.FolderBox.Text = "/games/out";

            Press(tool.AllBuilds.ExportAllButton);

            Assert.Equal([("macOS", Path.Combine("/games/out", "macOS", "Game.app")), ("Web", Path.Combine("/games/out", "Web", "index.html"))], scene.Exports);
            Assert.Equal("Exported 2 of 2 to /games/out.", tool.Status.Text);
            Assert.True(tool.AllBuilds.ExportAllButton.IsEnabled);
        });
    }

    [Fact]
    public void Export_all_goes_on_after_a_failure_and_says_why_for_each()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.AddRange([new ExportPreset("macOS", "macOS", ""), new ExportPreset("Web", "Web", ""), new ExportPreset("Linux", "Linux", "")]);
            scene.PresetFaults["Web"] = new InvalidOperationException("No export template found.");
            var tool = Opened(scene);
            tool.AllBuilds.FolderBox.Text = "/games/out";

            Press(tool.AllBuilds.ExportAllButton);

            Assert.Equal(["macOS", "Web", "Linux"], scene.Exports.Select(export => export.Preset));
            Assert.Equal("Exported 2 of 3 to /games/out.\nWeb did not export. No export template found.", tool.Status.Text);
            Assert.True(tool.AllBuilds.ExportAllButton.IsEnabled);
        });
    }

    [Fact]
    public void Export_all_refuses_presets_that_share_a_folder_before_it_runs_any()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.AddRange([new ExportPreset("a/b", "Web", ""), new ExportPreset("A_B", "Web", "")]);
            var tool = Opened(scene);
            tool.AllBuilds.FolderBox.Text = "/games/out";

            Press(tool.AllBuilds.ExportAllButton);

            Assert.Empty(scene.Exports);
            Assert.Equal("a/b and A_B would export to the same folder.", tool.Status.Text);
            Assert.True(tool.AllBuilds.ExportAllButton.IsEnabled);
        });
    }

    [Fact]
    public void The_zip_box_is_remembered_and_leaves_the_other_keys_of_its_section_alone()
    {
        UiThread.Run(() =>
        {
            var settings = Settings();
            settings.SetSection("export", [new("steamcmd", "/tools/steamcmd")]);
            Assert.False(Opened(new FakeScene(), settings).AllBuilds.ZipBox.IsChecked);

            Opened(new FakeScene(), settings).AllBuilds.ZipBox.IsChecked = true;

            Assert.True(Opened(new FakeScene(), settings).AllBuilds.ZipBox.IsChecked);
            Assert.Equal("/tools/steamcmd", settings.Section("export")["steamcmd"]);
            Assert.Equal("true", settings.Section("export")["zip"]);
        });
    }

    [Fact]
    public void With_the_zip_box_on_each_build_that_worked_is_packed_beside_its_folder()
    {
        UiThread.Run(async () =>
        {
            var scene = new FakeScene { WritesBuilds = true };
            scene.ExportList.AddRange([new ExportPreset("macOS", "macOS", "Game.app"), new ExportPreset("Web", "Web", "index.html"), new ExportPreset("Linux", "Linux", "Game")]);
            scene.PresetFaults["Web"] = new InvalidOperationException("No export template found.");
            var tool = Opened(scene);
            var folder = Path.Combine(_root, "out");
            tool.AllBuilds.FolderBox.Text = folder;
            tool.AllBuilds.ZipBox.IsChecked = true;

            Press(tool.AllBuilds.ExportAllButton);
            await Finished(tool);

            Assert.True(File.Exists(Path.Combine(folder, "macOS.zip")));
            Assert.True(File.Exists(Path.Combine(folder, "Linux.zip")));
            Assert.False(File.Exists(Path.Combine(folder, "Web.zip")));
            Assert.True(File.Exists(Path.Combine(folder, "macOS", "Game.app")));
            Assert.Equal($"Exported 2 of 3 to {folder}. Each export that worked has a zip beside its folder.\nWeb did not export. No export template found.", tool.Status.Text);
        });
    }

    [Fact]
    public void With_the_zip_box_off_nothing_is_packed()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene { WritesBuilds = true };
            scene.ExportList.Add(new ExportPreset("macOS", "macOS", "Game.app"));
            var tool = Opened(scene);
            var folder = Path.Combine(_root, "out");
            tool.AllBuilds.FolderBox.Text = folder;

            Press(tool.AllBuilds.ExportAllButton);

            Assert.Equal([Path.Combine(folder, "macOS")], Directory.GetFileSystemEntries(folder));
            Assert.Equal($"Exported 1 of 1 to {folder}.", tool.Status.Text);
        });
    }

    [Fact]
    public void A_zip_that_cannot_be_made_is_that_presets_failure()
    {
        UiThread.Run(async () =>
        {
            // The fake writes no files, so there is no folder to pack.
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("macOS", "macOS", "Game.app"));
            var tool = Opened(scene);
            tool.AllBuilds.FolderBox.Text = Path.Combine(_root, "out");
            tool.AllBuilds.ZipBox.IsChecked = true;

            Press(tool.AllBuilds.ExportAllButton);
            await Finished(tool);

            Assert.Contains("macOS did not export. The zip was not made.", tool.Status.Text);
            Assert.StartsWith($"Exported 0 of 1 to {Path.Combine(_root, "out")}.", tool.Status.Text);
        });
    }

    [Fact]
    public void The_list_shows_every_row_without_scrolling_and_the_card_fits_a_720_high_window()
    {
        UiThread.Run(() =>
        {
            var tool = new ExportTool(Settings(), Unused);
            tool.Show(new FakeScene());
            var window = new Window { Width = 1280, Height = 720, Content = tool.Dialog };
            window.Show();
            tool.Open();
            window.UpdateLayout();

            var scroll = tool.Rows.GetVisualDescendants().OfType<ScrollViewer>().Single();
            var card = tool.Dialog.GetVisualDescendants().OfType<Border>().First(border => border.Width == 860);

            Assert.True(scroll.Extent.Height <= scroll.Viewport.Height, $"The rows need {scroll.Extent.Height} and the list gives {scroll.Viewport.Height}.");
            foreach (var row in tool.Rows.Shown.Select(choice => choice.Name).ToList())
            {
                tool.Rows.Pick(row);
                window.UpdateLayout();
                Assert.True(card.Bounds.Height <= 720, $"The card is {card.Bounds.Height} high with {row} picked.");
            }

            window.Close();
        });
    }
}
