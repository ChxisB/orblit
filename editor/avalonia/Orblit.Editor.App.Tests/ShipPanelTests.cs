using Avalonia.Controls;
using Avalonia.Interactivity;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;

namespace Orblit.Editor.App.Tests;

public sealed class ShipPanelTests : IDisposable
{
    readonly string _root = Directory.CreateTempSubdirectory("orblit-ship").FullName;

    public void Dispose() => Directory.Delete(_root, true);

    string Out => Path.Combine(_root, "out");

    EditorSettings Settings() => new(Path.Combine(_root, "editor_settings.cfg"));

    static void Press(Button button) => button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

    // The upload writes its script off the UI thread, so a run ends some time after the press.
    static async Task Idle(ExportTool tool)
    {
        for (var tries = 0; tries < 500 && !tool.Ship.UploadButton.IsEnabled; tries++)
        {
            await Task.Delay(10);
        }

        Assert.True(tool.Ship.UploadButton.IsEnabled);
    }

    // A run that records what it was asked and answers with the code.
    static ToolRunner Runs(List<(string Program, string[] Arguments)> calls, int code = 0, string output = "") => (program, arguments, _) =>
    {
        calls.Add((program, [.. arguments]));
        return Task.FromResult(new ToolResult(code, output));
    };

    ExportTool Opened(FakeScene scene, ToolRunner run, EditorSettings? settings = null)
    {
        var tool = new ExportTool(settings ?? Settings(), run);
        tool.Show(scene);
        tool.Open();
        return tool;
    }

    static void Pick(ExportTool tool, string target) => tool.Rows.Pick(target);

    // The folders Export all would have made, and a file for steamcmd.
    string Steamcmd(params string[] presets)
    {
        foreach (var preset in presets)
        {
            Directory.CreateDirectory(Path.Combine(Out, preset));
        }

        var program = Path.Combine(_root, "steamcmd.sh");
        File.WriteAllText(program, "");
        return program;
    }

    static void FillSteam(ExportTool tool, string steamcmd)
    {
        tool.AllBuilds.FolderBox.Text = Path.Combine(Path.GetDirectoryName(steamcmd)!, "out");
        tool.Ship.AppIdBox.Text = "480";
        tool.Ship.DepotBoxes[0].Text = "481";
        tool.Ship.SteamcmdBox.Text = steamcmd;
        tool.Ship.AccountBox.Text = "builder";
    }

    [Fact]
    public void Nothing_shows_until_a_store_or_a_console_is_lit()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(new FakeScene(), Unused());

            Assert.Equal(["Steam", "Switch", "PlayStation", "Xbox"], ShipPanel.Targets);
            Assert.False(tool.Ship.Body.IsVisible);
            Assert.False(tool.Ship.SteamControls.IsVisible);
            Assert.False(tool.Ship.ConsoleControls.IsVisible);

            Pick(tool, "Steam");
            Assert.True(tool.Ship.Body.IsVisible);
            Assert.True(tool.Ship.SteamControls.IsVisible);
            Assert.False(tool.Ship.ConsoleControls.IsVisible);

            Pick(tool, "PlayStation");
            Assert.False(tool.Ship.SteamControls.IsVisible);
            Assert.True(tool.Ship.ConsoleControls.IsVisible);

            Pick(tool, "Web");
            Assert.False(tool.Ship.Body.IsVisible);
            Assert.False(tool.Ship.ConsoleControls.IsVisible);
        });
    }

    [Fact]
    public void The_pane_says_which_folder_it_sends_from()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(new FakeScene(), Unused());

            Pick(tool, "Steam");
            Assert.Equal("Pick a folder for every build under All builds first.", tool.Ship.FromLine.Text);

            tool.AllBuilds.FolderBox.Text = Out;
            Pick(tool, "Switch");
            Assert.Equal($"Packages what Export all made in {Out}.", tool.Ship.FromLine.Text);

            Pick(tool, "Steam");
            Assert.Equal($"Uploads what Export all made in {Out}.", tool.Ship.FromLine.Text);
        });
    }

    [Fact]
    public void A_console_pane_says_which_build_it_packages()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(new FakeScene(), Unused());

            Pick(tool, "Switch");
            Assert.Equal("Pick a folder to package below, or a folder for every build under All builds first.", tool.Ship.FromLine.Text);

            tool.Ship.BuildBox.Text = "/builds/switch";
            Assert.Equal("Packages the build in /builds/switch.", tool.Ship.FromLine.Text);

            tool.Ship.BuildBox.Text = "";
            tool.AllBuilds.FolderBox.Text = Out;
            Pick(tool, "Xbox");
            Assert.Equal($"Packages what Export all made in {Out}.", tool.Ship.FromLine.Text);
        });
    }

    [Fact]
    public void Clicking_round_the_platforms_does_not_rewrite_the_steam_ids()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var tool = Opened(scene, Unused());
            scene.SteamFault = new IOException("The disk is full.");

            Pick(tool, "Web");
            Pick(tool, "Android");
            Pick(tool, "All builds");

            Assert.Equal("", tool.Status.Text);
        });
    }

    [Fact]
    public void Opening_the_window_again_keeps_ids_that_changed_in_the_project()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var tool = Opened(scene, Unused());
            Pick(tool, "Steam");
            tool.Ship.AppIdBox.Text = "111";
            tool.Ship.Save();
            scene.SteamIds = new SteamSetup("222", "", new Dictionary<string, string>());

            tool.Open();

            Assert.Equal("222", scene.SteamIds.AppId);
            Assert.Equal("222", tool.Ship.AppIdBox.Text);
        });
    }

    static ToolRunner Unused() => (program, _, _) => throw new InvalidOperationException($"{program} should not run.");

    // A run that waits until its token is cancelled, as a program that hangs does.
    static ToolRunner Hangs() => async (_, _, cancel) =>
    {
        await Task.Delay(Timeout.Infinite, cancel);
        return new ToolResult(0, "");
    };

    static async Task Until(Func<bool> done)
    {
        for (var tries = 0; tries < 500 && !done(); tries++)
        {
            await Task.Delay(10);
        }

        Assert.True(done());
    }

    [Fact]
    public void Stop_ends_an_upload_that_hangs_and_the_buttons_come_back()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        UiThread.Run(async () =>
        {
            var tool = Opened(new FakeScene(), Hangs());
            Pick(tool, "Steam");
            FillSteam(tool, Steamcmd("macOS"));
            Assert.False(tool.Ship.StopButton.IsVisible);

            Press(tool.Ship.UploadButton);
            await Until(() => tool.Ship.StopButton.IsVisible);
            Assert.False(tool.Ship.UploadButton.IsEnabled);

            Press(tool.Ship.StopButton);
            await Idle(tool);

            Assert.Equal("The steamcmd upload was stopped.", tool.Status.Text);
            Assert.False(tool.Ship.StopButton.IsVisible);
        });
    }

    [Fact]
    public void Stop_ends_a_console_packager_that_hangs()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        UiThread.Run(async () =>
        {
            var tool = Opened(new FakeScene(), Hangs());
            Pick(tool, "Switch");
            FillConsole(tool);
            tool.Ship.BuildBox.Text = Directory.CreateDirectory(Path.Combine(_root, "my build")).FullName;

            Press(tool.Ship.PackageButton);
            await Until(() => tool.Ship.StopButton.IsVisible);

            Press(tool.Ship.StopButton);
            await Idle(tool);

            Assert.Equal("The Switch packager was stopped.", tool.Status.Text);
            Assert.False(tool.Ship.StopButton.IsVisible);
            Assert.True(tool.Ship.PackageButton.IsEnabled);
        });
    }

    [Fact]
    public void The_boxes_open_on_the_projects_ids_and_the_users_own_settings()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene { SteamIds = new SteamSetup("480", "beta", new Dictionary<string, string> { ["macOS"] = "481", ["Linux"] = "483" }) };
            var settings = Settings();
            settings.SetSection("export", [new("steamcmd", "/tools/steamcmd"), new("steam_account", "builder")]);

            var tool = Opened(scene, Unused(), settings);

            Assert.Equal("480", tool.Ship.AppIdBox.Text);
            Assert.Equal("beta", tool.Ship.SetLiveBox.Text);
            Assert.Equal(["481", "", "483"], tool.Ship.DepotBoxes.Select(box => box.Text));
            Assert.Equal("/tools/steamcmd", tool.Ship.SteamcmdBox.Text);
            Assert.Equal("builder", tool.Ship.AccountBox.Text);
        });
    }

    [Fact]
    public void An_upload_with_no_folder_or_a_missing_piece_says_what_to_fix_and_runs_nothing()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(new FakeScene(), Unused());
            Pick(tool, "Steam");

            Press(tool.Ship.UploadButton);
            Assert.Equal("Pick the folder for every build first.", tool.Status.Text);

            tool.AllBuilds.FolderBox.Text = Out;
            Press(tool.Ship.UploadButton);
            Assert.Equal("Enter the Steam app id. It is a number.", tool.Status.Text);
            Assert.True(tool.Ship.UploadButton.IsEnabled);
        });
    }

    [Fact]
    public void An_upload_runs_steamcmd_on_a_script_and_keeps_the_ids_and_the_users_settings()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        UiThread.Run(async () =>
        {
            var scene = new FakeScene();
            var calls = new List<(string Program, string[] Arguments)>();
            var settings = Settings();
            var tool = Opened(scene, Runs(calls), settings);
            Pick(tool, "Steam");
            var steamcmd = Steamcmd("macOS");
            FillSteam(tool, steamcmd);

            Press(tool.Ship.UploadButton);
            await Idle(tool);

            var script = Path.Combine(Out, "steam_upload", "app_build_480.vdf");
            var call = Assert.Single(calls);
            Assert.Equal(steamcmd, call.Program);
            Assert.Equal(["+login", "builder", "+run_app_build", script, "+quit"], call.Arguments);
            Assert.Contains("\"481\"", File.ReadAllText(script));
            Assert.Equal("Uploaded to Steam.", tool.Status.Text);
            Assert.Equal(("480", "481"), (scene.SteamIds.AppId, scene.SteamIds.Depots["macOS"]));
            Assert.Equal(steamcmd, settings.Section("export")["steamcmd"]);
            Assert.Equal("builder", settings.Section("export")["steam_account"]);
        });
    }

    [Fact]
    public void An_upload_that_fails_says_the_code_and_the_end_of_what_steamcmd_printed()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        UiThread.Run(async () =>
        {
            var tool = Opened(new FakeScene(), Runs([], 5, "Logging in\nFAILED login\n"));
            Pick(tool, "Steam");
            FillSteam(tool, Steamcmd("macOS"));

            Press(tool.Ship.UploadButton);
            await Idle(tool);

            Assert.Equal("steamcmd stopped with code 5. Logging in\nFAILED login", tool.Status.Text);
        });
    }

    [Fact]
    public void While_an_upload_runs_every_button_that_starts_a_build_is_off()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        UiThread.Run(async () =>
        {
            var release = new TaskCompletionSource<ToolResult>();
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("macOS", "macOS", "Game.app"));
            var tool = Opened(scene, (_, _, _) => release.Task);
            Pick(tool, "Steam");
            FillSteam(tool, Steamcmd("macOS"));

            Press(tool.Ship.UploadButton);
            for (var tries = 0; tries < 500 && !release.Task.IsCompleted && tool.Ship.UploadButton.IsEnabled; tries++)
            {
                await Task.Delay(10);
            }

            Assert.False(tool.Ship.UploadButton.IsEnabled);
            Assert.False(tool.Ship.PackageButton.IsEnabled);
            Assert.False(tool.AllBuilds.ExportAllButton.IsEnabled);

            release.SetResult(new ToolResult(0, ""));
            await Idle(tool);

            Assert.True(tool.AllBuilds.ExportAllButton.IsEnabled);
        });
    }

    [Fact]
    public void An_export_that_runs_turns_off_the_upload_and_the_package_buttons()
    {
        UiThread.Run(async () =>
        {
            var release = new TaskCompletionSource();
            var scene = new FakeScene();
            scene.ExportList.Add(new ExportPreset("macOS", "macOS", "Game.app"));
            scene.ExportGate = release.Task;
            var tool = Opened(scene, Unused());
            tool.AllBuilds.FolderBox.Text = Out;

            Press(tool.AllBuilds.ExportAllButton);

            Assert.False(tool.Ship.UploadButton.IsEnabled);
            Assert.False(tool.Ship.PackageButton.IsEnabled);

            release.SetResult();
            await Idle(tool);
        });
    }

    [Fact]
    public void A_fault_saving_the_ids_is_said_in_the_status_and_the_boxes_keep_their_text()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene { SteamFault = new IOException("The disk is full.") };
            var tool = Opened(scene, Unused());
            Pick(tool, "Steam");

            tool.Ship.AppIdBox.Text = "480";
            tool.Ship.Save();

            Assert.Equal("The Steam ids were not saved. The disk is full.", tool.Status.Text);
            Assert.Equal("480", tool.Ship.AppIdBox.Text);
        });
    }

    [Fact]
    public void A_console_keeps_its_own_sdk_license_and_command_and_each_console_loads_its_own()
    {
        UiThread.Run(() =>
        {
            var settings = Settings();
            var tool = Opened(new FakeScene(), Unused(), settings);

            Pick(tool, "Switch");
            tool.Ship.SdkBox.Text = "/sdk/switch";
            tool.Ship.LicenseBox.Text = "/keys/switch.key";
            tool.Ship.CommandBox.Text = "nxpack {content}";
            tool.Ship.BuildBox.Text = "/builds/switch";
            Pick(tool, "Xbox");

            Assert.Equal(["", "", "", ""], new[] { tool.Ship.SdkBox.Text, tool.Ship.LicenseBox.Text, tool.Ship.CommandBox.Text, tool.Ship.BuildBox.Text });
            Assert.Equal("/sdk/switch", settings.Section("export.Switch")["sdk"]);
            Assert.Equal("/builds/switch", settings.Section("export.Switch")["build"]);

            tool.Ship.SdkBox.Text = "/sdk/xbox";
            Pick(tool, "Switch");

            Assert.Equal(["/sdk/switch", "/keys/switch.key", "nxpack {content}", "/builds/switch"], new[] { tool.Ship.SdkBox.Text, tool.Ship.LicenseBox.Text, tool.Ship.CommandBox.Text, tool.Ship.BuildBox.Text });
            Assert.Equal("/sdk/xbox", settings.Section("export.Xbox")["sdk"]);
            Assert.False(File.ReadAllText(Path.Combine(_root, "editor_settings.cfg")).Contains("/sdk/xbox\n/sdk/switch", StringComparison.Ordinal));
        });
    }

    [Fact]
    public void A_console_package_says_what_is_missing_and_otherwise_runs_the_users_command()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        UiThread.Run(async () =>
        {
            var calls = new List<(string Program, string[] Arguments)>();
            var tool = Opened(new FakeScene(), Runs(calls));
            Pick(tool, "Switch");
            tool.AllBuilds.FolderBox.Text = Out;

            Press(tool.Ship.PackageButton);
            Assert.Equal("Enter the Switch packager command.", tool.Status.Text);

            var sdk = Directory.CreateDirectory(Path.Combine(_root, "sdk")).FullName;
            var license = Path.Combine(_root, "license.key");
            File.WriteAllText(license, "key");
            Directory.CreateDirectory(Path.Combine(Out, "Switch"));
            tool.Ship.SdkBox.Text = sdk;
            tool.Ship.LicenseBox.Text = license;
            tool.Ship.CommandBox.Text = "nxpack {content} {license}";

            Press(tool.Ship.PackageButton);
            await Idle(tool);

            var call = Assert.Single(calls);
            Assert.Equal("nxpack", call.Program);
            Assert.Equal([Path.Combine(Out, "Switch"), license], call.Arguments);
            Assert.Equal("The Switch packager finished.", tool.Status.Text);
        });
    }

    // An SDK folder, a license file and a command that takes the build, as a console needs.
    void FillConsole(ExportTool tool)
    {
        var sdk = Directory.CreateDirectory(Path.Combine(_root, "sdk")).FullName;
        var license = Path.Combine(_root, "license.key");
        File.WriteAllText(license, "key");
        tool.Ship.SdkBox.Text = sdk;
        tool.Ship.LicenseBox.Text = license;
        tool.Ship.CommandBox.Text = "nxpack {content}";
    }

    [Fact]
    public void A_console_packages_the_folder_picked_with_no_folder_for_every_build()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        UiThread.Run(async () =>
        {
            var calls = new List<(string Program, string[] Arguments)>();
            var tool = Opened(new FakeScene(), Runs(calls));
            Pick(tool, "Switch");
            FillConsole(tool);

            Press(tool.Ship.PackageButton);
            Assert.Equal("Pick the folder to package for Switch. Use Build to package, or pick a folder for every build under All builds.", tool.Status.Text);

            var build = Directory.CreateDirectory(Path.Combine(_root, "my build")).FullName;
            tool.Ship.BuildBox.Text = build;
            Press(tool.Ship.PackageButton);
            await Idle(tool);

            Assert.Equal([build], Assert.Single(calls).Arguments);
        });
    }

    [Fact]
    public void A_folder_picked_wins_over_the_one_export_all_made()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        UiThread.Run(async () =>
        {
            var calls = new List<(string Program, string[] Arguments)>();
            var tool = Opened(new FakeScene(), Runs(calls));
            Pick(tool, "Switch");
            FillConsole(tool);
            Directory.CreateDirectory(Path.Combine(Out, "Switch"));
            tool.AllBuilds.FolderBox.Text = Out;
            var build = Directory.CreateDirectory(Path.Combine(_root, "my build")).FullName;
            tool.Ship.BuildBox.Text = build;

            Press(tool.Ship.PackageButton);
            await Idle(tool);

            Assert.Equal([build], Assert.Single(calls).Arguments);
        });
    }

    [Fact]
    public void A_build_folder_that_is_not_there_is_named_and_nothing_runs()
    {
        UiThread.Run(() =>
        {
            var calls = new List<(string Program, string[] Arguments)>();
            var tool = Opened(new FakeScene(), Runs(calls));
            Pick(tool, "Switch");
            FillConsole(tool);
            tool.Ship.BuildBox.Text = Path.Combine(_root, "gone");

            Press(tool.Ship.PackageButton);

            Assert.Equal($"The Switch build folder was not found at {Path.Combine(_root, "gone")}. Export a preset named Switch with Export all, or pick the folder in Build to package.", tool.Status.Text);
            Assert.Empty(calls);
        });
    }

    [Fact]
    public void Change_puts_the_folder_the_user_picks_in_the_box_and_keeps_it()
    {
        UiThread.Run(async () =>
        {
            var settings = Settings();
            var host = new PickingHost { Picks = "/builds/chosen" };
            var panel = new ShipPanel(new ExportSettings(settings), Unused(), host);
            panel.Pick("Switch");

            Press(panel.ChangeBuildButton);
            for (var tries = 0; tries < 500 && panel.BuildBox.Text != "/builds/chosen"; tries++)
            {
                await Task.Delay(10);
            }

            Assert.Equal("/builds/chosen", panel.BuildBox.Text);
            Assert.Equal("Build to package", host.AskedFor);
            Assert.Equal("/builds/chosen", settings.Section("export.Switch")["build"]);

            host.Picks = null;
            Press(panel.ChangeBuildButton);
            await Task.Delay(50);

            Assert.Equal("/builds/chosen", panel.BuildBox.Text);
        });
    }

    sealed class PickingHost : IShipHost
    {
        public string? Picks { get; set; }

        public string? AskedFor { get; private set; }

        public string Folder => "";

        public void Say(string text)
        {
        }

        public Task WhileBusy(Func<Task> work) => work();

        public Task<string?> PickFolder(string title)
        {
            AskedFor = title;
            return Task.FromResult(Picks);
        }
    }
}
