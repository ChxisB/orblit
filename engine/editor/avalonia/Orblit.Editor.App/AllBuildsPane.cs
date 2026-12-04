using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App;

/// <summary>The Export window's pane that builds every setup into one folder, each into a folder of its own.</summary>
internal sealed class AllBuildsPane
{
    public AllBuildsPane()
    {
        Builds = Parts.Hint("");
        FolderBox = new TextBox { PlaceholderText = "A folder for every build" };
        ChangeButton = new Button { Content = "Change…", Margin = new Thickness(Gaps.Item, 0, 0, 0), Classes = { EditorTheme.TextButton, EditorTheme.Ghost } };
        ExportAllButton = new Button { Content = "Export all", Classes = { EditorTheme.TextButton, EditorTheme.Primary }, HorizontalAlignment = HorizontalAlignment.Left, IsEnabled = false };
        ZipBox = new CheckBox { Content = "Zip each build", FontSize = 12 };
        DockPanel.SetDock(ChangeButton, Dock.Right);
        Body = new StackPanel
        {
            Spacing = Gaps.Group,
            Children = { Builds, Parts.Labeled("Save everything to", new DockPanel { Children = { ChangeButton, FolderBox } }, ZipBox), ExportAllButton },
        };
        new HoverCard("Zip each build", "Packs each build into a zip beside its folder, to send to a tester.").On(ZipBox);
        new HoverCard("Change…", "Pick the folder every build goes into.").On(ChangeButton);
        var card = new HoverCard("Export all", "Builds every setup in the project, each into its own folder.");
        card.SaysWhyOff(ExportAllButton, "Set up a platform and pick a folder first.");
        card.On(ExportAllButton);
    }

    internal Control Body { get; }

    internal TextBlock Builds { get; }

    internal TextBox FolderBox { get; }

    internal Button ChangeButton { get; }

    internal Button ExportAllButton { get; }

    internal CheckBox ZipBox { get; }

    /// <summary>Says which setups Export all builds.</summary>
    public void Show(IReadOnlyList<ExportPreset> presets) => Builds.Text = presets.Count == 0
        ? "Nothing is set up yet. Pick a platform and set it up first."
        : $"Builds {Joined([.. presets.Select(preset => preset.Name)])}, each into its own folder.";

    static string Joined(IReadOnlyList<string> names) => names.Count == 1 ? names[0] : $"{string.Join(", ", names.Take(names.Count - 1))} and {names[^1]}";
}
