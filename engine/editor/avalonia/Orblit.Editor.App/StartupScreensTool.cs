using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Platform.Storage;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App;

/// <summary>What the Startup screens dialog asks of the open project.</summary>
internal interface IStartupScreens
{
    /// <summary>The res:// paths of the files an exported game shows before its main scene, in order.</summary>
    IReadOnlyList<string> StartupScreens();

    /// <summary>Saves the list. Each entry is a res:// or uid:// address, or a file on disk that is copied in when it is outside the project.</summary>
    void SetStartupScreens(IReadOnlyList<string> screens);
}

/// <summary>
/// The Startup screens dialog: the videos and images an exported game shows after the Orblit screen, such as the
/// logo of whoever made it. Nothing is saved or copied until Save.
/// </summary>
internal sealed class StartupScreensTool
{
    internal const string StillOpening = "The project is still opening. Try again in a moment.";

    // The engine plays only Ogg Theora video.
    static readonly string[] Patterns = ["*.ogv", "*.png", "*.jpg", "*.jpeg", "*.webp", "*.svg"];

    readonly List<string> _screens = [];
    readonly StackPanel _rows = new() { Spacing = Gaps.Tight };
    readonly StackPanel _none;
    readonly Button _add = new() { Content = "Add video or image…", Classes = { EditorTheme.TextButton, EditorTheme.Ghost }, HorizontalAlignment = HorizontalAlignment.Left };
    readonly TextBlock _status = Parts.FaultLine();
    IStartupScreens? _project;

    public StartupScreensTool()
    {
        new HoverCard("Add video or image…", "Picks a file to show as the game starts.").On(_add);
        _none = new StackPanel
        {
            Spacing = Gaps.Tight,
            Children =
            {
                new TextBlock { Text = "No screens of your own yet", FontWeight = FontWeight.SemiBold },
                new TextBlock { Text = "Add a video or a picture that shows who made the game.", FontSize = 12, Foreground = EditorBrushes.TextSoft, TextWrapping = TextWrapping.Wrap },
            },
        };
        var formats = Parts.Hint("Videos must be Theora .ogv files. To turn an MP4 or MOV into one, use an ffmpeg that has libtheora: ffmpeg -i in.mp4 -c:v libtheora -q:v 7 -c:a libvorbis -q:a 5 out.ogv");
        var body = new StackPanel { Spacing = Gaps.Group, Children = { _none, _rows, _add, formats, _status } };
        Dialog = new Dialog("Startup screens", "Players see these in order after the Orblit screen. A key or a click skips one.", body) { MainText = "Save" };
        new HoverCard("Save", "Writes the list to the project.").On(Dialog.MainButton);
        _add.Click += async (_, _) =>
        {
            if (await PickAsync() is { } file)
            {
                Add(file);
            }
        };
        Dialog.MainButton.Click += (_, _) => Save();
    }

    internal Dialog Dialog { get; }

    internal Button AddButton => _add;

    internal Panel Rows => _rows;

    internal Control NoneYet => _none;

    internal TextBlock Status => _status;

    public void Show(IStartupScreens project) => _project = project;

    /// <summary>Opens the dialog on the saved list.</summary>
    public void Open()
    {
        _screens.Clear();
        _screens.AddRange(_project?.StartupScreens() ?? []);
        _add.IsEnabled = Dialog.MainButton.IsEnabled = _project is not null;
        Say(_project is null ? StillOpening : "");
        ShowRows();
        Dialog.Open();
    }

    /// <summary>Puts a file at the end of the list.</summary>
    internal void Add(string file)
    {
        _screens.Add(file);
        ShowRows();
    }

    void ShowRows()
    {
        _rows.Children.Clear();
        _rows.Children.AddRange(_screens.Select(Row));
        _none.IsVisible = _screens.Count == 0;
    }

    Control Row(string screen, int at)
    {
        var remove = new Button { Content = "Remove", Classes = { EditorTheme.TextButton, EditorTheme.Ghost } };
        new HoverCard("Remove", "Takes it off the list. The file stays.").On(remove);
        remove.Click += (_, _) =>
        {
            _screens.RemoveAt(at);
            ShowRows();
        };
        DockPanel.SetDock(remove, Dock.Right);
        return new DockPanel { Children = { remove, Parts.Trimmed($"{at + 1}. {Path.GetFileName(screen)}", screen) } };
    }

    void Say(string words)
    {
        _status.Text = words;
        _status.IsVisible = words != "";
    }

    void Save()
    {
        try
        {
            _project!.SetStartupScreens(_screens);
            Dialog.Close();
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            Say($"Not saved. {error.Message}");
        }
    }

    async Task<string?> PickAsync()
    {
        if (TopLevel.GetTopLevel(Dialog) is not { } top)
        {
            return null;
        }

        var options = new FilePickerOpenOptions { Title = "Add a startup screen", FileTypeFilter = [new FilePickerFileType("Videos and pictures") { Patterns = Patterns }] };
        var picked = await top.StorageProvider.OpenFilePickerAsync(options);
        return picked.Count > 0 ? picked[0].TryGetLocalPath() : null;
    }
}
