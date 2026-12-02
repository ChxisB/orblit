using Avalonia.Controls;
using Avalonia.Layout;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App;

/// <summary>The Export window's pane for the build parts the engine builds from, which the engine calls export templates.</summary>
internal sealed class BuildPartsPane
{
    public BuildPartsPane()
    {
        DownloadButton = new Button { Content = "Download", Classes = { EditorTheme.TextButton, EditorTheme.Primary }, IsEnabled = false };
        InstallButton = new Button { Content = "Install from a file…", Classes = { EditorTheme.TextButton, EditorTheme.Ghost }, IsEnabled = false };
        Body = new StackPanel
        {
            Spacing = Gaps.Group,
            Children =
            {
                Parts.Hint("Orblit needs these once per version to build apps. They are called export templates."),
                new StackPanel { Orientation = Orientation.Horizontal, Spacing = Gaps.Item, Children = { DownloadButton, InstallButton } },
            },
        };
        var download = new HoverCard("Download", "Gets the build parts for this version from orblitengine.com.");
        download.SaysWhyOff(DownloadButton, "Downloading now. It can take a few minutes.");
        download.On(DownloadButton);
        var install = new HoverCard("Install from a file…", "Unpacks a .tpz file of build parts you already have.");
        install.SaysWhyOff(InstallButton, "Wait for the download to finish.");
        install.On(InstallButton);
    }

    internal Control Body { get; }

    internal Button DownloadButton { get; }

    internal Button InstallButton { get; }
}
