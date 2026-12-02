using Avalonia.Controls;
using Avalonia.Interactivity;
using Orblit.Editor.App.Shell;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests;

public sealed class ExportToolTests
{
    static readonly string Here = ExportPlatform.ThisComputer.Name;

    static readonly string[] Platforms = [.. ExportPlatform.All.Select(platform => platform.Name)];

    static void Press(Button button) => button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

    static ExportTool Opened(FakeScene scene)
    {
        var tool = new ExportTool();
        tool.Show(scene);
        tool.Open();
        return tool;
    }

    [Fact]
    public void Open_lists_the_presets_and_fills_in_where_the_first_exports_to()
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
            Assert.False(tool.NoneYet.IsVisible);
            Assert.False(tool.WhyOff.IsVisible);
            Assert.Equal(["Desktop", "Web"], tool.PresetBox.Items.Cast<string>());
            Assert.Equal("/games/a/build/Game", tool.PathBox.Text);
            Assert.True(tool.Dialog.MainButton.IsEnabled);
            Assert.Equal(Platforms.Where(name => name != Here && name != "Web"), tool.PlatformBox.Items.Cast<string>());
        });
    }

    [Fact]
    public void A_project_with_no_presets_waits_for_one_and_Add_Preset_makes_it()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var tool = Opened(scene);

            Assert.False(tool.Dialog.MainButton.IsEnabled);
            Assert.True(tool.NoneYet.IsVisible);
            Assert.Equal(["Nowhere to export to yet", $"Add a place the game will run, like {ExportTool.ThisMachine}. Each one keeps its own settings."], Texts(tool.NoneYet));
            Assert.Equal(ExportTool.NoPlace, tool.WhyOff.Text);
            Assert.True(tool.WhyOff.IsVisible);
            Assert.Equal(Platforms, tool.PlatformBox.Items.Cast<string>());
            Assert.Equal(Here, tool.PlatformBox.SelectedItem);

            Press(tool.AddPresetButton);

            Assert.Equal(1, scene.PresetsAdded);
            Assert.Equal([Here], tool.PresetBox.Items.Cast<string>());
            Assert.False(tool.NoneYet.IsVisible);
            Assert.False(tool.WhyOff.IsVisible);
            Assert.Equal($"Added {Here}. It keeps its own settings.", tool.Status.Text);
            Assert.True(tool.Dialog.MainButton.IsEnabled);
            Assert.DoesNotContain(Here, tool.PlatformBox.Items.Cast<string>());
        });
    }

    [Fact]
    public void Add_makes_a_preset_for_the_platform_picked()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var tool = Opened(scene);

            tool.PlatformBox.SelectedItem = "Android";
            Press(tool.AddPresetButton);

            Assert.Equal(["Android"], tool.PresetBox.Items.Cast<string>());
            Assert.Equal("Added Android. It keeps its own settings.", tool.Status.Text);
        });
    }

    [Fact]
    public void Add_is_off_once_every_platform_has_a_preset()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.AddRange(Platforms.Select(name => new ExportPreset(name, name, "")));

            var tool = Opened(scene);

            Assert.Empty(tool.PlatformBox.Items.Cast<string>());
            Assert.False(tool.AddPresetButton.IsEnabled);
            Assert.Equal("Every platform has one already.", ((HoverCard)ToolTip.GetTip(tool.AddPresetButton)!).Line);
        });
    }

    [Fact]
    public void Export_hands_the_engine_the_preset_and_the_path_in_the_box_and_says_where_it_went()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("Desktop", Here, "/games/a/build/Game"));
            var tool = Opened(scene);
            tool.PathBox.Text = "/games/out/Game";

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

            tool.PathBox.Text = "/games/out/Game";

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

            Press(tool.DownloadButton);
            await Task.Yield();

            Assert.Equal(1, scene.Downloads);
            Assert.Equal("Downloaded and installed the build parts.", tool.Status.Text);
            Assert.True(tool.DownloadButton.IsEnabled);

            scene.DownloadFault = new IOException("No export templates are published for 1.0.stable. Install a .tpz from a release instead.");
            Press(tool.DownloadButton);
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

            tool.FolderBox.Text = "/games/out";
            Assert.False(tool.ExportAllButton.IsEnabled);
            Assert.Equal("Add a platform and pick a folder first.", ((HoverCard)ToolTip.GetTip(tool.ExportAllButton)!).Line);

            scene.ExportList.Add(new ExportPreset("Desktop", Here, ""));
            tool.Open();
            Assert.True(tool.ExportAllButton.IsEnabled);

            tool.FolderBox.Text = " ";
            Assert.False(tool.ExportAllButton.IsEnabled);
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
            tool.FolderBox.Text = "/games/out";

            Press(tool.ExportAllButton);

            Assert.Equal([("macOS", Path.Combine("/games/out", "macOS", "Game.app")), ("Web", Path.Combine("/games/out", "Web", "index.html"))], scene.Exports);
            Assert.Equal("Exported 2 of 2 to /games/out.", tool.Status.Text);
            Assert.True(tool.ExportAllButton.IsEnabled);
            Assert.True(tool.Dialog.MainButton.IsEnabled);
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
            tool.FolderBox.Text = "/games/out";

            Press(tool.ExportAllButton);

            Assert.Equal(["macOS", "Web", "Linux"], scene.Exports.Select(export => export.Preset));
            Assert.Equal("Exported 2 of 3 to /games/out.\nWeb did not export. No export template found.", tool.Status.Text);
            Assert.True(tool.ExportAllButton.IsEnabled);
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
            tool.FolderBox.Text = "/games/out";

            Press(tool.ExportAllButton);

            Assert.Empty(scene.Exports);
            Assert.Equal("a/b and A_B would export to the same folder.", tool.Status.Text);
            Assert.True(tool.ExportAllButton.IsEnabled);
        });
    }
}
