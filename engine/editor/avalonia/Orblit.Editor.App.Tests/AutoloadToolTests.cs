using Avalonia.Controls;
using Avalonia.Interactivity;

namespace Orblit.Editor.App.Tests;

public sealed class AutoloadToolTests
{
    static void Press(Button button) => button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

    static FakeScene Scene()
    {
        var scene = new FakeScene();
        scene.AutoloadList.AddRange([new Autoload("Sound", "res://sound.cs"), new Autoload("Hud", "res://hud.oscn")]);
        scene.AutoloadFileList.AddRange(["res://sound.cs", "res://save_game.cs"]);
        return scene;
    }

    static AutoloadTool Opened(FakeScene scene)
    {
        var tool = new AutoloadTool();
        tool.Show(scene);
        tool.Open();
        return tool;
    }

    static string[] Names(FakeScene scene) => [.. scene.AutoloadList.Select(autoload => autoload.Name)];

    [Fact]
    public void Open_lists_them_in_load_order()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(Scene());

            Assert.True(tool.Dialog.IsVisible);
            Assert.Equal("Always loaded", tool.Dialog.Title);
            Assert.Equal("Autoload", tool.Dialog.EngineName);
            Assert.Equal(["Sound", "Hud"], tool.Rows.Keys);
            Assert.False(tool.Rows["Sound"].Up.IsEnabled);
            Assert.False(tool.Rows["Hud"].Down.IsEnabled);
        });
    }

    [Fact]
    public void Up_Down_and_Remove_write_the_new_list()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);

            Press(tool.Rows["Hud"].Up);

            Assert.Equal(["Hud", "Sound"], Names(scene));
            Assert.Equal(["Hud", "Sound"], tool.Rows.Keys);

            Press(tool.Rows["Hud"].Down);

            Assert.Equal(["Sound", "Hud"], Names(scene));

            Press(tool.Rows["Sound"].Remove);

            Assert.Equal(["Hud"], Names(scene));
            Assert.Equal(["Hud"], tool.Rows.Keys);
        });
    }

    [Fact]
    public void A_picked_file_offers_its_name_and_Add_puts_it_last()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);
            Assert.False(tool.AddButton.IsEnabled);

            tool.FileBox.SelectedItem = "res://save_game.cs";

            Assert.Equal("SaveGame", tool.NameBox.Text);

            Press(tool.AddButton);

            Assert.Equal(new Autoload("SaveGame", "res://save_game.cs"), scene.AutoloadList[^1]);
            Assert.Equal(["Sound", "Hud", "SaveGame"], tool.Rows.Keys);
            Assert.Null(tool.FileBox.SelectedItem);
            Assert.Equal("", tool.NameBox.Text);
        });
    }

    [Theory]
    [InlineData("2fast", "Use letters, digits and _, and start with no digit.")]
    [InlineData("my sound", "Use letters, digits and _, and start with no digit.")]
    [InlineData("Sound", "Sound is on the list already.")]
    [InlineData("Camera3D", "Camera3D is an engine class.")]
    [InlineData("Vector3", "Vector3 is a built-in type.")]
    [InlineData("class", "class is a C# keyword.")]
    public void A_name_that_will_not_do_says_why_and_Add_is_off(string name, string why)
    {
        UiThread.Run(() =>
        {
            var tool = Opened(Scene());
            tool.FileBox.SelectedItem = "res://save_game.cs";

            tool.NameBox.Text = name;

            Assert.False(tool.AddButton.IsEnabled);
            Assert.Equal(why, tool.Status.Text);
        });
    }

    [Fact]
    public void A_name_that_was_on_the_list_can_be_added_once_it_is_taken_off()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(Scene());
            tool.FileBox.SelectedItem = "res://save_game.cs";
            tool.NameBox.Text = "Hud";
            Assert.False(tool.AddButton.IsEnabled);

            Press(tool.Rows["Hud"].Remove);

            Assert.True(tool.AddButton.IsEnabled);
            Assert.Equal("", tool.Status.Text);
        });
    }

    [Fact]
    public void A_write_that_fails_says_why_and_keeps_the_list()
    {
        UiThread.Run(() =>
        {
            var scene = Scene();
            var tool = Opened(scene);
            scene.AutoloadFault = new IOException("The disk is full.");

            Press(tool.Rows["Sound"].Remove);

            Assert.Equal("The list did not change. The disk is full.", tool.Status.Text);
            Assert.Equal(["Sound", "Hud"], tool.Rows.Keys);
        });
    }

    [Fact]
    public void An_empty_list_says_what_goes_there()
    {
        UiThread.Run(() =>
        {
            var tool = Opened(new FakeScene());

            Assert.Empty(tool.Rows);
            Assert.True(tool.Empty.IsVisible);
        });
    }

    [Fact]
    public void A_name_typed_before_the_project_loads_says_so_and_adds_nothing()
    {
        UiThread.Run(() =>
        {
            var tool = new AutoloadTool();
            tool.Open();

            tool.NameBox.Text = "Sound";

            Assert.Contains("still loading", tool.Status.Text);
            Assert.False(tool.AddButton.IsEnabled);
        });
    }
}
