using System.ComponentModel;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Platform.Storage;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App;

/// <summary>What the Export dialog asks of the open project.</summary>
internal interface IExportGame
{
    IReadOnlyList<ExportPreset> Presets();

    /// <summary>Adds a preset for a platform named in <see cref="ExportPlatform.All"/>.</summary>
    void AddPreset(string platform);

    /// <summary>Adds a preset with the options of another under a new name. Throws <see cref="InvalidOperationException"/> with the reason when the name is no good.</summary>
    void CopyPreset(string source, string name);

    /// <summary>Unpacks a .tpz of export templates where the engine looks for them.</summary>
    void InstallTemplates(string tpz);

    /// <summary>Downloads the templates for this engine from the site's mirror and unpacks them, and throws <see cref="IOException"/> with the reason when it cannot.</summary>
    Task DownloadTemplates();

    /// <summary>Exports the game with a preset to a path, as a debug build when the job says so, and throws <see cref="InvalidOperationException"/> with the reason when it fails.</summary>
    Task Export(ExportJob job);

    /// <summary>The Steam ids the project keeps.</summary>
    SteamSetup Steam();

    void SetSteam(SteamSetup setup);

    /// <summary>The res:// paths of the project's scene files and, with a slash on the end, of its folders.</summary>
    IReadOnlyList<string> Scenes();

    /// <summary>Makes a preset export only these scenes, or every resource for null. Throws <see cref="InvalidOperationException"/> with the reason when it cannot.</summary>
    void SetScenes(string preset, IReadOnlyList<string>? scenes);

    /// <summary>Sets the app id of a preset. Throws <see cref="InvalidOperationException"/> with the reason when the id is no good or the platform has none.</summary>
    void SetAppId(string preset, string id);
}

/// <summary>
/// The Export game window. A list of platforms stands at the left and the picked one's pane at the right: its
/// setup and where its app goes, every build at once, a store or a console, or the build parts the engine builds
/// from. The export runs in an engine of its own, so the editor stays usable meanwhile.
/// </summary>
internal sealed class ExportTool : IShipHost
{
    internal const string NoPlace = "Set up this platform first.";
    internal const string NoPath = "Pick where to save the app first.";
    internal const string NoPlatform = "Pick a platform on the left to export it.";

    // The list and the tallest pane share one height, so the card does not change size as rows are picked. The card
    // is this and 140 more, and it must fit a 720 high window, so the list shows every row without scrolling at 570
    // when its two-line rows are 34 high.
    const double PaneHeight = 570;

    // The key under the window's section of editor_settings.cfg that keeps the zip box.
    const string ZipKey = "zip";

    readonly ExportSettings _settings;
    readonly ShipPanel _ship;
    readonly TextBlock _why = new() { FontSize = 12, Foreground = EditorBrushes.TextDim, VerticalAlignment = VerticalAlignment.Center };
    IReadOnlyList<ExportPreset> _list = [];
    IExportGame? _project;

    // The platform whose pane shows, or null while the pane is a store, a console, every build or the build parts.
    ExportPlatform? _platform;
    bool _exporting;

    public ExportTool(EditorSettings settings, ToolRunner run)
    {
        _settings = new ExportSettings(settings);
        _ship = new ShipPanel(_settings, run, this);
        AllBuilds.ZipBox.IsChecked = _settings.Recall(ExportSettings.Section, ZipKey) == "true";
        Dialog = new Dialog("Export game", "Builds your game as an app that runs without Orblit.", Layout()) { MainText = "Export", EngineName = "Export", CardWidth = 860, Hint = _why };
        new HoverCard("Export", "Builds the app for the platform you picked.").On(Dialog.MainButton);
        WatchBoxes();
        WireButtons();
        WireNewSetup();
        Refresh();
    }

    internal Dialog Dialog { get; }

    /// <summary>The platforms, the stores and consoles, every build and the build parts, as rows.</summary>
    internal ChoiceList Rows { get; } = new("Find a platform") { Searchable = false, ListHeight = PaneHeight, LinedHeight = 34 };

    /// <summary>The name of the picked row, over its pane.</summary>
    internal TextBlock Heading { get; } = new() { FontSize = 15, FontWeight = FontWeight.SemiBold };

    internal PlatformPane Platform { get; } = new();

    internal AllBuildsPane AllBuilds { get; } = new();

    internal BuildPartsPane Parts { get; } = new();

    internal ShipPanel Ship => _ship;

    internal TextBlock Status { get; } = new() { FontSize = 11, Foreground = EditorBrushes.TextDim, TextWrapping = TextWrapping.Wrap };

    /// <summary>The footer line that says why Export is off.</summary>
    internal TextBlock WhyOff => _why;

    public void Show(IExportGame project)
    {
        _project = project;
        _ship.Show(project);
        Parts.DownloadButton.IsEnabled = true;
        Parts.InstallButton.IsEnabled = true;
    }

    /// <summary>Opens the window on the first platform the project has set up, or this computer when it has none.</summary>
    public void Open()
    {
        // The boxes load first, because drawing the rows saves what they hold and an old value would reach the project.
        _ship.Reload();
        ShowRows(null);
        // A run that is still going keeps its line.
        if (!_exporting)
        {
            Status.Text = "";
        }

        Dialog.Open();
    }

    // The list sits at the left and the picked row's pane at the right, with a line between that says where one ends.
    Grid Layout()
    {
        var panes = new StackPanel { Spacing = Gaps.Group, Children = { Heading, Platform.Body, AllBuilds.Body, Parts.Body, _ship.Body, Status } };
        var divider = new Border { Width = 1, Background = EditorBrushes.Line, Margin = new Thickness(Gaps.Dialog, 0) };
        Grid.SetColumn(divider, 1);
        Grid.SetColumn(panes, 2);
        return new Grid { MinHeight = PaneHeight, ColumnDefinitions = new ColumnDefinitions("220,Auto,*"), Children = { Rows, divider, panes } };
    }

    void WatchBoxes()
    {
        Rows.PickedChanged += ShowPane;
        // The property changes as the text is set. The TextChanged event waits for a render.
        foreach (var box in new[] { Platform.PathBox, AllBuilds.FolderBox })
        {
            box.PropertyChanged += (_, e) =>
            {
                if (e.Property == TextBox.TextProperty)
                {
                    Refresh();
                }
            };
        }

        Platform.PresetBox.SelectionChanged += (_, _) =>
        {
            ShowDebug();
            Refresh();
        };
        WatchSetup();
        AllBuilds.ZipBox.IsCheckedChanged += (_, _) => _settings.Remember(ExportSettings.Section, ZipKey, AllBuilds.ZipBox.IsChecked == true ? "true" : "false");
        Dialog.Cancelled += _ship.Save;
        Dialog.Cancelled += KeepId;
    }

    // The scenes and the app id are written to the setup as they are edited, so the file always matches the pane.
    void WatchSetup()
    {
        Platform.ScenesChanged += KeepScenes;
        Platform.DebugBox.IsCheckedChanged += (_, _) => KeepDebug();
        Platform.IdBox.LostFocus += (_, _) => KeepId();
        Platform.IdBox.PropertyChanged += (_, e) =>
        {
            if (e.Property == TextBox.TextProperty)
            {
                CheckId();
            }
        };
    }

    void WireButtons()
    {
        Platform.SetUpButton.Click += (_, _) => SetUp();
        Platform.ChangeButton.Click += async (_, _) =>
        {
            if (await PickPathAsync() is { } path)
            {
                Platform.PathBox.Text = path;
            }
        };
        AllBuilds.ChangeButton.Click += async (_, _) =>
        {
            if (await PickFolderAsync("Save everything to") is { } folder)
            {
                AllBuilds.FolderBox.Text = folder;
            }
        };
        AllBuilds.ExportAllButton.Click += async (_, _) => await ExportAllAsync();
        Parts.DownloadButton.Click += async (_, _) => await DownloadAsync();
        Parts.InstallButton.Click += async (_, _) =>
        {
            if (await PickTpzAsync() is { } tpz)
            {
                InstallFile(tpz);
            }
        };
        Dialog.MainButton.Click += async (_, _) => await ExportAsync();
    }

    // The name box says at once why a name will not do, and Enter in it makes the setup and never starts an export.
    void WireNewSetup()
    {
        Platform.NewButton.Click += (_, _) => CheckName();
        Platform.CreateButton.Click += (_, _) => CreateSetup();
        Platform.NameBox.PropertyChanged += (_, e) =>
        {
            if (e.Property == TextBox.TextProperty)
            {
                CheckName();
            }
        };
        Platform.NameBox.KeyDown += (_, e) =>
        {
            if (e.Key == Key.Enter)
            {
                e.Handled = true;
                if (Platform.CreateButton.IsEnabled)
                {
                    CreateSetup();
                }
            }
        };
    }

    void CheckName() => Platform.NameProblem = ExportPresets.Problem(_list.Select(preset => preset.Name), Platform.NameBox.Text?.Trim() ?? "") ?? "";

    // Draws the rows for the project's presets and lights one, by name or else the first platform that is set up.
    void ShowRows(string? lit)
    {
        _list = _project?.Presets() ?? [];
        AllBuilds.Show(_list);
        Rows.Show(ExportRows.Build(_list));
        Rows.Pick(lit ?? FirstSetUp());
    }

    string FirstSetUp() =>
        _list.Select(preset => preset.Platform).FirstOrDefault(name => ExportPlatform.All.Any(platform => platform.Name == name)) ?? ExportPlatform.ThisComputer.Name;

    // Shows the pane of the lit row and hides the others. A row opens its pane and starts nothing.
    void ShowPane()
    {
        var name = Rows.Picked?.Name;
        Heading.Text = name ?? "";
        _platform = ExportPlatform.All.FirstOrDefault(platform => platform.Name == name);
        Platform.Body.IsVisible = _platform is not null;
        AllBuilds.Body.IsVisible = name == ExportRows.AllBuilds;
        Parts.Body.IsVisible = name == ExportRows.BuildParts;
        _ship.Pick(name is not null && ShipPanel.Targets.Contains(name) ? name : null);
        if (_platform is not null)
        {
            Platform.Show(_platform, ForPlatform(), _project?.Scenes() ?? []);
            ShowDebug();
        }

        Refresh();
    }

    IReadOnlyList<ExportPreset> ForPlatform() => [.. _list.Where(preset => preset.Platform == _platform!.Name)]; // only a platform's pane asks

    // An empty list of ticks has no scene to export, so nothing is written until one is ticked again.
    void KeepScenes()
    {
        var scenes = Platform.PickedScenes;
        Platform.ScenesProblem = scenes is { Count: 0 } ? "Pick at least one scene." : "";
        Refresh();
        if (scenes is not { Count: 0 } && Platform.Picked is { } preset)
        {
            Keep(() => _project!.SetScenes(preset.Name, scenes), "The scenes were not saved.", Platform.ShowScenes);
        }
    }

    void ShowDebug() => Platform.DebugBox.IsChecked = Platform.Picked is { } preset && _settings.IsDebug(preset.Name);

    // Showing a setup sets the box to what is kept, so only a change the user made reaches the settings.
    void KeepDebug()
    {
        var on = Platform.DebugBox.IsChecked == true;
        if (Platform.Picked is { } preset && on != _settings.IsDebug(preset.Name))
        {
            _settings.SetDebug(preset.Name, on);
        }
    }

    void CheckId()
    {
        Platform.IdProblem = Platform.NewId is { } id ? ExportPresets.IdProblem(id) ?? "" : "";
        Refresh();
    }

    void KeepId()
    {
        if (Platform.NewId is { } id && Platform.IdProblem == "" && Platform.Picked is { } preset)
        {
            Keep(() => _project!.SetAppId(preset.Name, id), "The app id was not saved.");
        }
    }

    // Runs the write and takes the setups again, so the pane holds what the file holds. A fault is said on the status line.
    void Keep(Action write, string failed, Action? undo = null)
    {
        try
        {
            write();
            _list = _project!.Presets();
            Platform.Update(ForPlatform());
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidOperationException)
        {
            undo?.Invoke();
            Status.Text = $"{failed} {error.Message}";
        }
    }

    void Refresh()
    {
        var why = WhyNot();
        Dialog.MainButton.IsEnabled = !_exporting && why == "";
        AllBuilds.ExportAllButton.IsEnabled = !_exporting && _list.Count > 0 && !string.IsNullOrWhiteSpace(AllBuilds.FolderBox.Text);
        _why.Text = why;
        _why.IsVisible = why != "";
        _ship.SetEnabled(!_exporting);
    }

    // The reason Export is off, or an empty string. A run in progress says nothing, because the status line does.
    string WhyNot()
    {
        if (_exporting)
        {
            return "";
        }

        if (_platform is null)
        {
            return NoPlatform;
        }

        if (Platform.Picked is null)
        {
            return NoPlace;
        }

        return string.IsNullOrWhiteSpace(Platform.PathBox.Text) ? NoPath : Platform.Problem;
    }

    void SetUp()
    {
        var platform = _platform!.Name; // the button shows only on a platform's pane
        Make(platform, platform, () => _project!.AddPreset(platform), $"Set up {platform}. It keeps its own settings.");
    }

    void CreateSetup()
    {
        var (source, name) = (Platform.Picked!.Name, Platform.NameBox.Text!.Trim()); // the button is on only with a setup and a good name
        Make(_platform!.Name, name, () => _project!.CopyPreset(source, name), $"Made {name} from {source}. It starts with the same options.");
    }

    // Runs the change, draws the rows again and shows the setup it made. A fault is said on the status line.
    void Make(string platform, string name, Action change, string done)
    {
        try
        {
            change();
            ShowRows(platform);
            Platform.PresetBox.SelectedItem = name;
            Status.Text = done;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidOperationException)
        {
            Status.Text = $"{name} was not set up. {error.Message}";
        }
    }

    Task ExportAsync()
    {
        // An id typed and not yet left is written first. When the write fails the status says so and nothing runs.
        KeepId();
        if (Platform.NewId is not null)
        {
            return Task.CompletedTask;
        }

        // The button is on only with a setup and a path.
        var job = new ExportJob(Platform.Picked!.Name, Platform.PathBox.Text!.Trim()) { Development = Platform.DebugBox.IsChecked == true };
        return WhileBusy(async () =>
        {
            Status.Text = $"Exporting {job.Preset}{Kind(job)}. The engine imports and builds the project first, which can take a minute.";
            var failure = (await ExportBatch.Run([job], _project!.Export))[0].Failure;
            Status.Text = failure is null ? $"Exported {job.Preset}{Kind(job)} to {job.Path}." : $"{job.Preset} did not export. {failure}";
        });
    }

    Task ExportAllAsync() => WhileBusy(async () =>
    {
        try
        {
            var folder = AllBuilds.FolderBox.Text!.Trim();
            var zip = AllBuilds.ZipBox.IsChecked == true;
            var jobs = ExportBatch.Plan(_list, folder).Select(job => job with { Development = _settings.IsDebug(job.Preset) }).ToList();
            var done = 0;
            var results = await ExportBatch.Run(jobs, zip ? ExportAndZip : _project!.Export, job => Status.Text = $"Exporting {job.Preset}{Kind(job)}, {++done} of {jobs.Count}. The engine imports and builds the project first, which can take a minute.");
            var failed = results.Where(result => result.Failure is not null).ToArray();
            var head = $"Exported {results.Count - failed.Length} of {results.Count} to {folder}.{(zip ? " Each export that worked has a zip beside its folder." : "")}";
            Status.Text = string.Join("\n", failed.Select(result => $"{result.Job.Preset} did not export. {result.Failure}").Prepend(head));
        }
        catch (InvalidOperationException error)
        {
            // The plan found two presets that would share a folder, before anything ran.
            Status.Text = error.Message;
        }
    });

    static string Kind(ExportJob job) => job.Development ? " as a debug build" : "";

    /// <summary>Runs work with every button that starts a build off, and on again after, whatever happens.</summary>
    public async Task WhileBusy(Func<Task> work)
    {
        _exporting = true;
        Refresh();
        try
        {
            await work();
        }
        finally
        {
            _exporting = false;
            Refresh();
        }
    }

    string IShipHost.Folder => AllBuilds.FolderBox.Text?.Trim() ?? "";

    void IShipHost.Say(string text) => Status.Text = text;

    // The build is whole when the zip fails, so the folder stays and the job reports only the zip.
    async Task ExportAndZip(ExportJob job)
    {
        await _project!.Export(job);
        try
        {
            await Task.Run(() => ExportArchive.Pack(Path.GetDirectoryName(job.Path)!));
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            throw new IOException($"The zip was not made. {error.Message}", error);
        }
    }

    /// <summary>Installs a .tpz of export templates and says so in the status line, or says why not.</summary>
    internal void InstallFile(string tpz)
    {
        var name = Path.GetFileName(tpz);
        try
        {
            _project!.InstallTemplates(tpz);
            Status.Text = $"Installed the build parts from {name}.";
        }
        catch (Exception error) when (error is IOException or InvalidDataException or UnauthorizedAccessException)
        {
            Status.Text = $"{name} was not installed. {error.Message}";
        }
    }

    async Task DownloadAsync()
    {
        Parts.DownloadButton.IsEnabled = Parts.InstallButton.IsEnabled = false;
        Status.Text = "Downloading the build parts. They are large, so this can take a few minutes.";
        try
        {
            await _project!.DownloadTemplates();
            Status.Text = "Downloaded and installed the build parts.";
        }
        catch (Exception error) when (error is IOException or InvalidDataException or UnauthorizedAccessException or Win32Exception)
        {
            Status.Text = $"The build parts were not downloaded. {error.Message}";
        }
        finally
        {
            Parts.DownloadButton.IsEnabled = Parts.InstallButton.IsEnabled = true;
        }
    }

    async Task<string?> PickTpzAsync()
    {
        if (TopLevel.GetTopLevel(Dialog) is not { } top)
        {
            return null;
        }

        var options = new FilePickerOpenOptions { Title = "Install build parts", FileTypeFilter = [new FilePickerFileType("Build parts") { Patterns = ["*.tpz"] }] };
        var picked = await top.StorageProvider.OpenFilePickerAsync(options);
        return picked.Count > 0 ? picked[0].TryGetLocalPath() : null;
    }

    async Task<string?> PickPathAsync()
    {
        if (TopLevel.GetTopLevel(Dialog) is not { } top)
        {
            return null;
        }

        var options = new FilePickerSaveOptions { Title = "Save the app to", SuggestedFileName = Path.GetFileName(Platform.PathBox.Text ?? "") };
        var picked = await top.StorageProvider.SaveFilePickerAsync(options);
        return picked?.TryGetLocalPath();
    }

    Task<string?> IShipHost.PickFolder(string title) => PickFolderAsync(title);

    async Task<string?> PickFolderAsync(string title)
    {
        if (TopLevel.GetTopLevel(Dialog) is not { } top)
        {
            return null;
        }

        var picked = await top.StorageProvider.OpenFolderPickerAsync(new FolderPickerOpenOptions { Title = title });
        return picked.Count > 0 ? picked[0].TryGetLocalPath() : null;
    }
}
