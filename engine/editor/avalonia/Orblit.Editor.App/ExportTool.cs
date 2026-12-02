using System.ComponentModel;
using Avalonia;
using Avalonia.Controls;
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

    /// <summary>Unpacks a .tpz of export templates where the engine looks for them.</summary>
    void InstallTemplates(string tpz);

    /// <summary>Downloads the templates for this engine from the site's mirror and unpacks them, and throws <see cref="IOException"/> with the reason when it cannot.</summary>
    Task DownloadTemplates();

    /// <summary>Exports the game with a preset to a path, and throws <see cref="InvalidOperationException"/> with the reason when it fails.</summary>
    Task Export(string preset, string path);

    /// <summary>The Steam ids the project keeps.</summary>
    SteamSetup Steam();

    void SetSteam(SteamSetup setup);
}

/// <summary>
/// The Export game dialog: the places the game will run, which the engine calls export presets, one for this
/// platform, the build parts the engine builds from, and the export itself. The export runs in an engine of its
/// own, so the editor stays usable meanwhile.
/// </summary>
internal sealed class ExportTool : IShipHost
{
    internal const string NoPlace = "Add a place to export to first.";
    internal const string NoPath = "Pick where to save the app first.";

    // The key under the dialog's section of editor_settings.cfg that keeps the zip box.
    const string ZipKey = "zip";

    // The word for the computer the editor runs on, as a place the game will run.
    internal static readonly string ThisMachine = OperatingSystem.IsMacOS() ? "this Mac" : "this computer";

    readonly ComboBox _presets = new() { HorizontalAlignment = HorizontalAlignment.Stretch };
    readonly ComboBox _platforms = new() { HorizontalAlignment = HorizontalAlignment.Stretch };
    readonly TextBox _path = new() { PlaceholderText = "Where the app goes" };
    readonly CheckBox _zip = new() { Content = "Zip each build", FontSize = 12 };
    readonly ExportSettings _settings;
    readonly ShipPanel _ship;
    readonly TextBox _folder = new() { PlaceholderText = "A folder for every build" };
    readonly TextBlock _status = new() { FontSize = 11, Foreground = EditorBrushes.TextDim, TextWrapping = TextWrapping.Wrap };
    readonly TextBlock _why = new() { FontSize = 12, Foreground = EditorBrushes.TextDim, VerticalAlignment = VerticalAlignment.Center };
    readonly Button _download = new() { Content = "Download", Classes = { EditorTheme.TextButton, EditorTheme.Ghost }, IsEnabled = false };
    readonly Button _install = new() { Content = "Install from a file…", Classes = { EditorTheme.TextButton, EditorTheme.Ghost }, IsEnabled = false };
    readonly Button _change = new() { Content = "Change…", Classes = { EditorTheme.TextButton, EditorTheme.Ghost } };
    readonly Button _changeFolder = new() { Content = "Change…", Classes = { EditorTheme.TextButton, EditorTheme.Ghost } };
    readonly Button _all = new() { Content = "Export all", Classes = { EditorTheme.TextButton, EditorTheme.Ghost }, IsEnabled = false };
    readonly StackPanel _none;
    readonly StackPanel _places;
    IReadOnlyList<ExportPreset> _list = [];
    IExportGame? _project;
    bool _exporting;

    public ExportTool(EditorSettings settings, ToolRunner run)
    {
        _settings = new ExportSettings(settings);
        _ship = new ShipPanel(_settings, run, this);
        _zip.IsChecked = _settings.Recall(ExportSettings.Section, ZipKey) == "true";
        new HoverCard("Zip each build", "Packs each build into a zip beside its folder, to send to a tester.").On(_zip);
        AddPresetButton = new Button { Content = "Add", Classes = { EditorTheme.TextButton, EditorTheme.Ghost } };
        Card(AddPresetButton, "Add", "Makes a place the game will run, with its own settings.", "Every platform has one already.");
        Card(_download, "Download", "Gets the build parts for this version from orblitengine.com.", "Downloading now. It can take a few minutes.");
        Card(_install, "Install from a file…", "Unpacks a .tpz file of build parts you already have.", "Wait for the download to finish.");
        new HoverCard("Change…", "Pick the folder and name of the app.").On(_change);
        new HoverCard("Change…", "Pick the folder every build goes into.").On(_changeFolder);
        Card(_all, "Export all", "Builds every platform in the list, each into its own folder.", "Add a platform and pick a folder first.");
        _none = new StackPanel
        {
            Spacing = Gaps.Tight,
            Children =
            {
                new TextBlock { Text = "Nowhere to export to yet", FontWeight = FontWeight.SemiBold },
                new TextBlock { Text = $"Add a place the game will run, like {ThisMachine}. Each one keeps its own settings.", FontSize = 12, Foreground = EditorBrushes.TextSoft, TextWrapping = TextWrapping.Wrap },
            },
        };
        _places = Parts.Labeled("Runs on", _presets);
        DockPanel.SetDock(_change, Dock.Right);
        _change.Margin = new Thickness(Gaps.Item, 0, 0, 0);
        var saveTo = new DockPanel { Children = { _change, _path } };
        DockPanel.SetDock(AddPresetButton, Dock.Right);
        AddPresetButton.Margin = new Thickness(Gaps.Item, 0, 0, 0);
        DockPanel.SetDock(_all, Dock.Right);
        DockPanel.SetDock(_changeFolder, Dock.Right);
        _all.Margin = _changeFolder.Margin = new Thickness(Gaps.Item, 0, 0, 0);
        var saveAll = new DockPanel { Children = { _all, _changeFolder, _folder } };
        var addPlatform = new DockPanel { Children = { AddPresetButton, _platforms } };
        var parts = new StackPanel { Orientation = Orientation.Horizontal, Spacing = Gaps.Item, Children = { _download, _install } };
        var partsLine = new TextBlock { Text = "Orblit needs these once per version to build apps. Called export templates.", FontSize = 11, Foreground = EditorBrushes.TextDim, TextWrapping = TextWrapping.Wrap };
        var body = new StackPanel { Spacing = Gaps.Group, Children = { _none, _places, Parts.Labeled("Add a platform", addPlatform), Parts.Labeled("Save the app to", saveTo), Parts.Labeled("Save everything to", saveAll, _zip), _ship.Body, Parts.Labeled("Build parts", parts, partsLine), _status } };
        Dialog = new Dialog("Export game", "Builds your game as an app that runs without Orblit.", body) { MainText = "Export", EngineName = "Export", Hint = _why };
        new HoverCard("Export", "Builds the app in the place you picked.").On(Dialog.MainButton);
        _presets.SelectionChanged += (_, _) =>
        {
            _path.Text = Picked?.Path ?? "";
            Refresh();
        };
        // The property changes as the text is set. The TextChanged event waits for a render.
        _path.PropertyChanged += (_, e) =>
        {
            if (e.Property == TextBox.TextProperty)
            {
                Refresh();
            }
        };
        _folder.PropertyChanged += (_, e) =>
        {
            if (e.Property == TextBox.TextProperty)
            {
                Refresh();
            }
        };
        _zip.IsCheckedChanged += (_, _) => _settings.Remember(ExportSettings.Section, ZipKey, _zip.IsChecked == true ? "true" : "false");
        Dialog.Cancelled += _ship.Save;
        AddPresetButton.Click += (_, _) => AddPreset();
        _all.Click += async (_, _) => await ExportAllAsync();
        _changeFolder.Click += async (_, _) =>
        {
            if (await PickFolderAsync() is { } folder)
            {
                _folder.Text = folder;
            }
        };
        _change.Click += async (_, _) =>
        {
            if (await PickPathAsync() is { } path)
            {
                _path.Text = path;
            }
        };
        _download.Click += async (_, _) => await DownloadAsync();
        _install.Click += async (_, _) =>
        {
            if (await PickTpzAsync() is { } tpz)
            {
                InstallFile(tpz);
            }
        };
        Dialog.MainButton.Click += async (_, _) => await ExportAsync();
        Refresh();
    }

    internal Dialog Dialog { get; }

    internal Button AddPresetButton { get; }

    internal Button DownloadButton => _download;

    internal ComboBox PresetBox => _presets;

    /// <summary>The platforms that have no preset yet.</summary>
    internal ComboBox PlatformBox => _platforms;

    internal TextBox PathBox => _path;

    internal TextBox FolderBox => _folder;

    internal Button ExportAllButton => _all;

    internal CheckBox ZipBox => _zip;

    internal TextBlock Status => _status;

    /// <summary>The footer line that says why Export is off.</summary>
    internal TextBlock WhyOff => _why;

    internal Control NoneYet => _none;

    internal Button ChangeButton => _change;

    internal ShipPanel Ship => _ship;

    ExportPreset? Picked => _presets.SelectedIndex >= 0 && _presets.SelectedIndex < _list.Count ? _list[_presets.SelectedIndex] : null;

    public void Show(IExportGame project)
    {
        _project = project;
        _ship.Show(project);
        _download.IsEnabled = true;
        _install.IsEnabled = true;
    }

    /// <summary>Opens the dialog on the project's presets, with the first picked.</summary>
    public void Open()
    {
        ShowPresets(0);
        _ship.Reload();
        // A run that is still going keeps its line.
        if (!_exporting)
        {
            _status.Text = "";
        }

        Dialog.Open();
    }

    void ShowPresets(int pick)
    {
        _list = _project?.Presets() ?? [];
        _presets.ItemsSource = _list.Select(preset => preset.Name).ToArray();
        _presets.SelectedIndex = _list.Count > 0 ? pick : -1;
        _none.IsVisible = _list.Count == 0;
        _places.IsVisible = _list.Count > 0;
        // The engine finds a preset by its name, so a second preset for a platform would never be used.
        var free = ExportPlatform.All.Select(platform => platform.Name).Where(name => _list.All(preset => preset.Platform != name)).ToArray();
        _platforms.ItemsSource = free;
        _platforms.SelectedIndex = free.Length == 0 ? -1 : Math.Max(0, Array.IndexOf(free, ExportPlatform.ThisComputer.Name));
        Refresh();
    }

    void Refresh()
    {
        Dialog.MainButton.IsEnabled = !_exporting && Picked is not null && !string.IsNullOrWhiteSpace(_path.Text);
        _all.IsEnabled = !_exporting && _list.Count > 0 && !string.IsNullOrWhiteSpace(_folder.Text);
        _why.Text = _exporting ? "" : Picked is null ? NoPlace : string.IsNullOrWhiteSpace(_path.Text) ? NoPath : "";
        _why.IsVisible = _why.Text != "";
        AddPresetButton.IsEnabled = _project is not null && _platforms.SelectedItem is not null;
        _ship.SetEnabled(!_exporting);
    }

    void AddPreset()
    {
        var platform = (string)_platforms.SelectedItem!;
        try
        {
            _project!.AddPreset(platform);
            // The new preset is the last one.
            ShowPresets(_list.Count);
            _status.Text = $"Added {platform}. It keeps its own settings.";
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            _status.Text = $"{platform} was not added. {error.Message}";
        }
    }

    Task ExportAsync()
    {
        var job = new ExportJob(Picked!.Name, _path.Text!.Trim());
        return WhileBusy(async () =>
        {
            _status.Text = $"Exporting {job.Preset}. The engine imports and builds the project first, which can take a minute.";
            var failure = (await ExportBatch.Run([job], _project!.Export))[0].Failure;
            _status.Text = failure is null ? $"Exported {job.Preset} to {job.Path}." : $"{job.Preset} did not export. {failure}";
        });
    }

    Task ExportAllAsync() => WhileBusy(async () =>
    {
        try
        {
            var folder = _folder.Text!.Trim();
            var zip = _zip.IsChecked == true;
            var jobs = ExportBatch.Plan(_list, folder);
            var done = 0;
            var results = await ExportBatch.Run(jobs, zip ? ExportAndZip : _project!.Export, job => _status.Text = $"Exporting {job.Preset}, {++done} of {jobs.Count}. The engine imports and builds the project first, which can take a minute.");
            var failed = results.Where(result => result.Failure is not null).ToArray();
            var head = $"Exported {results.Count - failed.Length} of {results.Count} to {folder}.{(zip ? " Each export that worked has a zip beside its folder." : "")}";
            _status.Text = string.Join("\n", failed.Select(result => $"{result.Job.Preset} did not export. {result.Failure}").Prepend(head));
        }
        catch (InvalidOperationException error)
        {
            // The plan found two presets that would share a folder, before anything ran.
            _status.Text = error.Message;
        }
    });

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

    string IShipHost.Folder => _folder.Text?.Trim() ?? "";

    void IShipHost.Say(string text) => _status.Text = text;

    // The build is whole when the zip fails, so the folder stays and the job reports only the zip.
    async Task ExportAndZip(string preset, string path)
    {
        await _project!.Export(preset, path);
        try
        {
            await Task.Run(() => ExportArchive.Pack(Path.GetDirectoryName(path)!));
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
            _status.Text = $"Installed the build parts from {name}.";
        }
        catch (Exception error) when (error is IOException or InvalidDataException or UnauthorizedAccessException)
        {
            _status.Text = $"{name} was not installed. {error.Message}";
        }
    }

    async Task DownloadAsync()
    {
        _download.IsEnabled = _install.IsEnabled = false;
        _status.Text = "Downloading the build parts. They are large, so this can take a few minutes.";
        try
        {
            await _project!.DownloadTemplates();
            _status.Text = "Downloaded and installed the build parts.";
        }
        catch (Exception error) when (error is IOException or InvalidDataException or UnauthorizedAccessException or Win32Exception)
        {
            _status.Text = $"The build parts were not downloaded. {error.Message}";
        }
        finally
        {
            _download.IsEnabled = _install.IsEnabled = true;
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

        var options = new FilePickerSaveOptions { Title = "Save the app to", SuggestedFileName = Path.GetFileName(_path.Text ?? "") };
        var picked = await top.StorageProvider.SaveFilePickerAsync(options);
        return picked?.TryGetLocalPath();
    }

    async Task<string?> PickFolderAsync()
    {
        if (TopLevel.GetTopLevel(Dialog) is not { } top)
        {
            return null;
        }

        var picked = await top.StorageProvider.OpenFolderPickerAsync(new FolderPickerOpenOptions { Title = "Save everything to" });
        return picked.Count > 0 ? picked[0].TryGetLocalPath() : null;
    }

    static void Card(Button button, string title, string does, string whyOff)
    {
        var card = new HoverCard(title, does);
        card.SaysWhyOff(button, whyOff);
        card.On(button);
    }
}
