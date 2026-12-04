using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App;

/// <summary>What the ship panel needs of the dialog around it.</summary>
internal interface IShipHost
{
    /// <summary>The folder Export all saves every build to, or an empty string while none is picked.</summary>
    string Folder { get; }

    void Say(string text);

    /// <summary>Runs the work with the dialog's export buttons off, so no export starts under it.</summary>
    Task WhileBusy(Func<Task> work);

    /// <summary>Asks the user for a folder. Null when they pick none.</summary>
    Task<string?> PickFolder(string title);
}

/// <summary>
/// The panes of the Export window that send the builds Export all made to a store or a console. Steam gets an
/// upload with steamcmd. A console gets the packager command the user wrote, with the SDK and the license file
/// the user's own agreement gives them. The ids are kept in the project and the paths, the account and the
/// command in the user's settings, so no path or license is committed.
/// </summary>
internal sealed class ShipPanel
{
    internal const string Steam = "Steam";
    const string SteamcmdKey = "steamcmd";
    const string AccountKey = "steam_account";
    const string SdkKey = "sdk";
    const string LicenseKey = "license";
    const string CommandKey = "command";
    const string BuildKey = "build";

    /// <summary>The stores and consoles the window lists, in order.</summary>
    internal static readonly string[] Targets = [Steam, .. ConsoleTarget.Names];

    readonly ExportSettings _settings;
    readonly ToolRunner _run;
    readonly IShipHost _host;
    readonly TextBlock _from = new() { FontSize = 11, Foreground = EditorBrushes.TextDim, TextWrapping = TextWrapping.Wrap };
    readonly TextBox _appId = new() { PlaceholderText = "The number Steam gave the game" };
    readonly TextBox _setLive = new() { PlaceholderText = "Leave empty to set no branch live" };
    readonly TextBox[] _depots = [.. SteamBuild.Platforms.Select(_ => new TextBox { PlaceholderText = "A number, or empty to skip" })];
    readonly TextBox _steamcmd = new() { PlaceholderText = "Where steamcmd is" };
    readonly TextBox _account = new() { PlaceholderText = "The Steam account that uploads" };
    readonly Button _upload = new() { Content = "Upload to Steam", Classes = { EditorTheme.TextButton, EditorTheme.Primary }, HorizontalAlignment = HorizontalAlignment.Left };
    readonly TextBox _sdk = new() { PlaceholderText = "The folder the maker's SDK is in. Needed when the command uses {sdk}" };
    readonly TextBox _license = new() { PlaceholderText = "The license file. Needed when the command uses {license}" };
    readonly TextBox _command = new() { PlaceholderText = "pack {content} --sdk {sdk} --license {license}" };
    readonly TextBox _build = new() { PlaceholderText = "Empty uses the folder Export all made" };
    readonly Button _changeBuild = new() { Content = "Change…", Margin = new Thickness(Gaps.Item, 0, 0, 0), Classes = { EditorTheme.TextButton, EditorTheme.Ghost } };
    readonly Button _package = new() { Content = "Package", Classes = { EditorTheme.TextButton, EditorTheme.Primary }, HorizontalAlignment = HorizontalAlignment.Left };
    readonly Button _stop = new() { Content = "Stop", IsVisible = false, Classes = { EditorTheme.TextButton, EditorTheme.Ghost }, HorizontalAlignment = HorizontalAlignment.Left };
    readonly StackPanel _steamGroup;
    readonly StackPanel _consoleGroup;
    IExportGame? _project;

    // Set while a packager or an upload runs, so Stop can end it.
    CancellationTokenSource? _running;

    // The target the pane shows, and the console whose settings the console boxes hold, or null for none.
    string? _picked;
    string? _shown;

    public ShipPanel(ExportSettings settings, ToolRunner run, IShipHost host)
    {
        _settings = settings;
        _run = run;
        _host = host;
        DockPanel.SetDock(_changeBuild, Dock.Right);
        _steamGroup = SteamGroup();
        _consoleGroup = ConsoleGroup();
        Body = new StackPanel { Spacing = Gaps.Group, IsVisible = false, Children = { _from, _steamGroup, _consoleGroup, _stop } };
        new HoverCard("Upload to Steam", "Sends the macOS, Windows and Linux builds Export all made to Steam with steamcmd.").On(_upload);
        new HoverCard("Package", "Runs your packager command on the build folder.").On(_package);
        new HoverCard("Change…", "Pick the folder to package.").On(_changeBuild);
        new HoverCard("Stop", "Ends the program that is running.").On(_stop);
        foreach (var box in new[] { _appId, _setLive, _steamcmd, _account, _sdk, _license, _command, _build }.Concat(_depots))
        {
            box.LostFocus += (_, _) => Save();
        }

        // The line at the top says which folder is packaged, so it follows the box.
        _build.PropertyChanged += (_, e) =>
        {
            if (e.Property == TextBox.TextProperty)
            {
                ShowFrom();
            }
        };
        _upload.Click += async (_, _) => await UploadAsync();
        _changeBuild.Click += async (_, _) => await ChangeBuildAsync();
        _package.Click += async (_, _) => await PackageAsync();
        _stop.Click += (_, _) => _running?.Cancel();
        _steamGroup.IsVisible = _consoleGroup.IsVisible = false;
    }

    internal Control Body { get; }

    internal TextBlock FromLine => _from;

    internal TextBox AppIdBox => _appId;

    internal TextBox SetLiveBox => _setLive;

    internal IReadOnlyList<TextBox> DepotBoxes => _depots;

    internal TextBox SteamcmdBox => _steamcmd;

    internal TextBox AccountBox => _account;

    internal Button UploadButton => _upload;

    internal TextBox SdkBox => _sdk;

    internal TextBox LicenseBox => _license;

    internal TextBox CommandBox => _command;

    internal TextBox BuildBox => _build;

    internal Button ChangeBuildButton => _changeBuild;

    internal Button PackageButton => _package;

    internal Button StopButton => _stop;

    internal Control SteamControls => _steamGroup;

    internal Control ConsoleControls => _consoleGroup;

    public void Show(IExportGame project) => _project = project;

    /// <summary>Shows what the project and the user's settings hold.</summary>
    public void Reload()
    {
        if (_project?.Steam() is { } steam)
        {
            _appId.Text = steam.AppId;
            _setLive.Text = steam.Branch;
            for (var at = 0; at < _depots.Length; at++)
            {
                _depots[at].Text = steam.Depots.GetValueOrDefault(SteamBuild.Platforms[at].Preset, "");
            }
        }

        _steamcmd.Text = _settings.Recall(ExportSettings.Section, SteamcmdKey);
        _account.Text = _settings.Recall(ExportSettings.Section, AccountKey);
        ShowConsole(_shown);
        ShowFrom();
    }

    /// <summary>Keeps what the boxes hold. A fault is said in the dialog, and the boxes keep their text.</summary>
    public void Save()
    {
        _settings.Remember(ExportSettings.Section, SteamcmdKey, Text(_steamcmd));
        _settings.Remember(ExportSettings.Section, AccountKey, Text(_account));
        if (_shown is { } console)
        {
            var section = ConsoleSection(console);
            _settings.Remember(section, SdkKey, Text(_sdk));
            _settings.Remember(section, LicenseKey, Text(_license));
            _settings.Remember(section, CommandKey, Text(_command));
            _settings.Remember(section, BuildKey, Text(_build));
        }

        try
        {
            _project?.SetSteam(SteamIds());
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            _host.Say($"The Steam ids were not saved. {error.Message}");
        }
    }

    /// <summary>Turns the buttons on or off, which the dialog does while an export runs.</summary>
    public void SetEnabled(bool enabled) => _upload.IsEnabled = _package.IsEnabled = enabled;

    StackPanel SteamGroup()
    {
        var depots = SteamBuild.Platforms.Select((platform, at) => (Control)Row(platform.Preset, _depots[at])).ToArray();
        return new StackPanel
        {
            Spacing = Gaps.Item,
            Children =
            {
                Parts.Labeled("Steam app id", _appId),
                Parts.Labeled("Depot ids", depots),
                Parts.Labeled("Branch to set live", _setLive),
                Parts.Labeled("steamcmd", _steamcmd),
                Parts.Labeled("Steam account", _account),
                _upload,
                Parts.Hint("Log in once in a terminal with steamcmd, so Steam can ask for your password and code. Orblit never reads or keeps them."),
            },
        };
    }

    StackPanel ConsoleGroup() => new()
    {
        Spacing = Gaps.Item,
        Children =
        {
            Parts.Labeled("SDK folder", _sdk),
            Parts.Labeled("License file", _license),
            Parts.Labeled("Packager command", _command, Parts.Hint("Write {content}, {sdk} and {license} where the paths go. {content} is the build folder. No shell runs it.")),
            Parts.Labeled("Build to package", new DockPanel { Children = { _changeBuild, _build } }),
            _package,
            Parts.Hint("Orblit checks the pieces your command names and runs it. It cannot tell what the command does."),
        },
    };

    static DockPanel Row(string label, TextBox box)
    {
        var name = new TextBlock { Text = label, Width = 120, FontSize = 12, VerticalAlignment = VerticalAlignment.Center };
        DockPanel.SetDock(name, Dock.Left);
        return new DockPanel { Children = { name, box } };
    }

    /// <summary>
    /// Shows the settings of a store or a console, or none for null. The console boxes belong to one console at a
    /// time, so the one that was showing is kept before the next loads.
    /// </summary>
    public void Pick(string? target)
    {
        if (target == _picked)
        {
            return;
        }

        Save();
        _picked = target;
        Body.IsVisible = target is not null;
        _steamGroup.IsVisible = target == Steam;
        _consoleGroup.IsVisible = target is not null && target != Steam;
        ShowConsole(_consoleGroup.IsVisible ? target : null);
        ShowFrom();
    }

    void ShowFrom() => _from.Text = From(_picked);

    string From(string? target) => (target, _host.Folder, Text(_build)) switch
    {
        (null, _, _) => "",
        (Steam, "", _) => "Pick a folder for every build under All builds first.",
        (Steam, var folder, _) => $"Uploads what Export all made in {folder}.",
        (_, "", "") => "Pick a folder to package below, or a folder for every build under All builds first.",
        (_, _, { Length: > 0 } build) => $"Packages the build in {build}.",
        (_, var folder, _) => $"Packages what Export all made in {folder}.",
    };

    void ShowConsole(string? console)
    {
        _shown = console;
        if (console is null)
        {
            return;
        }

        var section = ConsoleSection(console);
        _sdk.Text = _settings.Recall(section, SdkKey);
        _license.Text = _settings.Recall(section, LicenseKey);
        _command.Text = _settings.Recall(section, CommandKey);
        _build.Text = _settings.Recall(section, BuildKey);
    }

    async Task UploadAsync()
    {
        Save();
        var setup = SteamIds();
        var (steamcmd, account) = (Text(_steamcmd), Text(_account));
        var problem = NoFolder() ?? SteamBuild.Problem(setup, _host.Folder, steamcmd, account);
        if (problem is not null)
        {
            _host.Say(problem);
            return;
        }

        await Send("Uploading to Steam. steamcmd can take several minutes.", "Uploaded to Steam.", run => SteamBuild.Upload(setup, _host.Folder, (steamcmd, account), run));
    }

    async Task PackageAsync()
    {
        Save();
        var target = new ConsoleTarget(_shown!, Text(_sdk), Text(_license), Text(_command)); // the button shows only with a console picked
        var build = Build(target.Name);
        if (target.Problem(build) is { } problem)
        {
            _host.Say(problem);
            return;
        }

        await Send($"Running the {target.Name} packager.", $"The {target.Name} packager finished.", run => target.Package(build, run));
    }

    async Task ChangeBuildAsync()
    {
        if (await _host.PickFolder("Build to package") is { } folder)
        {
            _build.Text = folder;
            Save();
        }
    }

    // The folder the user picked, or else the one Export all made for the console. Empty when neither is set.
    string Build(string console) => Text(_build) is { Length: > 0 } picked ? picked
        : _host.Folder.Length == 0 ? ""
        : Path.Combine(_host.Folder, ExportBatch.FolderName(console));

    string? NoFolder() => _host.Folder.Length == 0 ? "Pick the folder for every build first." : null;

    // The work gets the runner tied to a token that Stop cancels.
    async Task Send(string doing, string done, Func<ToolCall, Task<string?>> work) =>
        await _host.WhileBusy(async () =>
        {
            using var stop = new CancellationTokenSource();
            _running = stop;
            _stop.IsVisible = true;
            try
            {
                _host.Say(doing);
                _host.Say(await work((program, arguments) => _run(program, arguments, stop.Token)) ?? done);
            }
            finally
            {
                _stop.IsVisible = false;
                _running = null;
            }
        });

    SteamSetup SteamIds() => new(Text(_appId), Text(_setLive), SteamBuild.Platforms.Zip(_depots).ToDictionary(pair => pair.First.Preset, pair => Text(pair.Second)));

    static string Text(TextBox box) => box.Text?.Trim() ?? "";

    static string ConsoleSection(string console) => $"{ExportSettings.Section}.{console}";
}
