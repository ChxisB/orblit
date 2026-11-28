using Avalonia.Controls;
using Avalonia.LogicalTree;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests;

public sealed class StartupScreensTests : IDisposable
{
    readonly string _root = Directory.CreateTempSubdirectory("orblit_screens_").FullName;
    readonly string _project;

    public StartupScreensTests()
    {
        _project = Directory.CreateDirectory(Path.Combine(_root, "game")).FullName;
        File.WriteAllText(Path.Combine(_project, "project.orblit"), "[application]\n\nconfig/name=\"Game\"\n");
    }

    public void Dispose() => Directory.Delete(_root, true);

    static string Make(string folder, string name, string text)
    {
        var path = Path.Combine(Directory.CreateDirectory(folder).FullName, name);
        File.WriteAllText(path, text);
        return path;
    }

    static (StartupScreensTool Tool, FakeScene Scene) Opened(params string[] screens)
    {
        var scene = new FakeScene();
        scene.Screens.AddRange(screens);
        var tool = new StartupScreensTool();
        tool.Show(scene);
        tool.Open();
        return (tool, scene);
    }

    [Fact]
    public void Writing_the_list_copies_a_file_from_outside_into_the_project_and_never_writes_over_one()
    {
        var inside = Make(Path.Combine(_project, "art"), "intro.ogv", "video");
        var logo = Make(_root, "studio logo.png", "first");

        StartupScreenList.Write(_project, ["res://kept.png", "uid://b4x1", inside, logo]);

        Assert.Equal(["res://kept.png", "uid://b4x1", "res://art/intro.ogv", "res://startup/studio logo.png"], StartupScreenList.Read(_project));

        File.WriteAllText(logo, "second");
        StartupScreenList.Write(_project, [logo]);

        Assert.Equal(["res://startup/studio logo 2.png"], StartupScreenList.Read(_project));
        Assert.Equal("first", File.ReadAllText(Path.Combine(_project, "startup", "studio logo.png")));
    }

    [Fact]
    public void The_dialog_adds_and_removes_and_saves_only_on_Save()
    {
        UiThread.Run(() =>
        {
            var (tool, scene) = Opened("res://intro.ogv");
            Assert.Equal(["1. intro.ogv"], Texts(tool.Rows));
            Assert.False(tool.NoneYet.IsVisible);

            tool.Add("/art/logo.png");
            Assert.Equal(["1. intro.ogv", "2. logo.png"], Texts(tool.Rows));
            Click(tool.Rows.GetLogicalDescendants().OfType<Button>().First());

            Assert.Equal(["1. logo.png"], Texts(tool.Rows));
            Assert.Equal(["res://intro.ogv"], scene.Screens);
            Click(tool.Dialog.MainButton);

            Assert.Equal(["/art/logo.png"], scene.Screens);
            Assert.False(tool.Dialog.IsVisible);
        });
    }

    [Fact]
    public void Cancel_keeps_the_saved_list_and_an_empty_list_says_so()
    {
        UiThread.Run(() =>
        {
            var (tool, scene) = Opened();
            Assert.True(tool.NoneYet.IsVisible);

            tool.Add("/art/logo.png");
            Click(tool.Dialog.CancelButton);
            tool.Open();

            Assert.Empty(scene.Screens);
            Assert.Empty(Texts(tool.Rows));
            Assert.True(tool.NoneYet.IsVisible);
        });
    }

    [Fact]
    public void A_save_that_fails_keeps_the_dialog_open_and_says_why()
    {
        UiThread.Run(() =>
        {
            var (tool, scene) = Opened("res://intro.ogv");
            scene.ScreensFault = new IOException("The disk is full.");

            Click(tool.Dialog.MainButton);

            Assert.True(tool.Dialog.IsVisible);
            Assert.Equal("Not saved. The disk is full.", tool.Status.Text);
            Assert.True(tool.Status.IsVisible);
        });
    }

    [Fact]
    public void Before_a_project_is_open_nothing_can_be_added_or_saved()
    {
        UiThread.Run(() =>
        {
            var tool = new StartupScreensTool();
            tool.Open();

            Assert.False(tool.AddButton.IsEnabled);
            Assert.False(tool.Dialog.MainButton.IsEnabled);
            Assert.Equal(StartupScreensTool.StillOpening, tool.Status.Text);
        });
    }
}
