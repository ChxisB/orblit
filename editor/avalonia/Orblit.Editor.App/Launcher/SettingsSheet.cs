using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Launcher;

/// <summary>
/// Settings: the folder New project puts each new project in, the colour palette and the way to the sheet of
/// every key. Done saves the folder and closes it. Escape and Cancel leave the folder as it was. A palette takes
/// effect and is saved the moment it is chosen, so the sheet shows the colors it offers.
/// </summary>
internal sealed class SettingsSheet
{
    /// <summary>What Settings holds, as the cards and menu notes that open it say.</summary>
    public const string Holds = "Where new projects go, the colors, and every key.";

    readonly EditorSettings _settings;
    readonly TextBox _folder = new() { PlaceholderText = EditorSettings.DefaultProjectsFolder, FontFamily = EditorTheme.Mono, Classes = { EditorTheme.Field } };
    readonly Button _choose = new() { Content = "Choose…", Margin = new Thickness(0, 0, Gaps.Tight, 0), VerticalAlignment = VerticalAlignment.Center, Classes = { EditorTheme.TextButton, EditorTheme.Small } };
    readonly TextBlock _fault = Parts.FaultLine();
    readonly Segments _palette = new([.. Palette.All.Select(palette => palette.Name)]);

    public SettingsSheet(EditorSettings settings)
    {
        _settings = settings;
        _folder.InnerRightContent = new HoverCard("Choose…", "Picks the folder from disk.").On(_choose);
        AllKeysButton = new HoverCard("All keys", "Every shortcut on one sheet.").On(new Button { Content = "All keys", Classes = { EditorTheme.TextButton } });
        var body = new StackPanel
        {
            Spacing = Gaps.Dialog,
            Children =
            {
                Parts.Labeled("New projects go in", _folder, _fault, Parts.Hint("New project puts each new folder here. Orblit makes the folder if it is not there yet.")),
                Parts.Labeled("Colors", _palette, Parts.Hint("Ember is warm, Graphite is neutral, Orchid is violet and Tide is blue.")),
                Parts.Labeled("Keys", new StackPanel { Spacing = Gaps.Item, Children = { new Border { HorizontalAlignment = HorizontalAlignment.Left, Child = AllKeysButton }, Parts.Hint("Every shortcut in the editor, on one sheet.") } }),
            },
        };
        Dialog = new Dialog("Settings", Holds, body) { MainText = "Done" };
        _palette.Changed += ChoosePalette;
        Dialog.MainButton.Click += (_, _) => Save(() => { });
        AllKeysButton.Click += (_, _) => Save(() => KeysAsked?.Invoke());
        _choose.Click += async (_, _) =>
        {
            if (await NewProjectPanel.PickFolderAsync(_folder, "Choose where new projects go") is { } folder)
            {
                _folder.Text = HomeFolder.Shorten(folder);
            }
        };
    }

    /// <summary>Raised once Settings has saved and closed, for the owner to show the sheet of every key.</summary>
    public event Action? KeysAsked;

    internal Dialog Dialog { get; }

    internal TextBox FolderBox => _folder;

    internal Button ChooseButton => _choose;

    internal Segments PaletteChoice => _palette;

    internal Button AllKeysButton { get; }

    internal TextBlock Fault => _fault;

    /// <summary>Opens on the saved folder, with no fault.</summary>
    public void Open()
    {
        _folder.Text = _settings.ProjectsFolder();
        _palette.SelectedIndex = Array.IndexOf(Palette.All, Palette.Current);
        _fault.IsVisible = false;
        Dialog.Open();
    }

    /// <summary>The rows Search shows for Settings. Each opens Settings on its part, and shows the value it has.</summary>
    internal IEnumerable<PickerRow> Rows() =>
    [
        new(Search.Settings, "Sliders", "New projects go in", () =>
        {
            Open();
            _folder.Focus();
        })
        { Note = "Where New project makes each folder", Key = _settings.ProjectsFolder() },
        new(Search.Settings, "Sliders", "Color palette", Open) { Note = "Ember, Graphite, Orchid or Tide", Key = Palette.Current.Name },
    ];

    // The colors change at once and the choice is kept for the next start. A file that cannot be written leaves the
    // colors changed for this session and says so.
    void ChoosePalette()
    {
        var chosen = Palette.All[_palette.SelectedIndex];
        if (chosen == Palette.Current)
        {
            return;
        }

        Palette.Use(chosen);
        try
        {
            _settings.SetPalette(chosen.Name);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            _fault.Text = error.Message;
            _fault.IsVisible = true;
        }
    }

    // A blank folder saves as blank, which reads back as the default the placeholder shows.
    void Save(Action then)
    {
        try
        {
            _settings.SetProjectsFolder((_folder.Text ?? "").Trim());
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            _fault.Text = error.Message;
            _fault.IsVisible = true;
            return;
        }

        Dialog.Close();
        then();
    }
}
