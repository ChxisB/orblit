using Avalonia.Controls;
using Avalonia.LogicalTree;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests;

public sealed class GameInViewTests
{
    static readonly string[] s_embedFlags = ["--embedded", "--wid", "1", "--editor-pid", Environment.ProcessId.ToString()];

    static void ShowGame(EditorWindow window) => ClickOn(window.Bar.Groups[2], window);

    static string[] Words(Control control) => [.. control.GetLogicalDescendants().OfType<TextBlock>().Select(text => text.Text!)];

    [Fact]
    public void Play_starts_the_game_to_draw_in_the_view_and_the_view_offers_pop_out()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var window = OpenAtReferenceSize(scene, layer: new FakeGameLayer());
            ShowGame(window);
            Assert.Contains("The game plays here", Words(window.Game.Stopped));

            Click(window.Game.RunButton);

            Assert.Equal(s_embedFlags, scene.PlayedFlags.Take(5));
            Assert.False(window.Game.Playing.IsVisible);
            Assert.False(window.Game.ShowWindowButton.IsVisible);
            Assert.True(window.Game.PopOutButton.IsVisible);
        });
    }

    [Fact]
    public void Pop_out_starts_the_game_again_in_a_window_of_its_own()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var window = OpenAtReferenceSize(scene, layer: new FakeGameLayer());
            ShowGame(window);
            Click(window.Game.RunButton);

            Click(window.Game.PopOutButton);

            Assert.Equal(2, scene.Plays);
            Assert.DoesNotContain("--embedded", scene.PlayedFlags);
            Assert.True(window.Game.Playing.IsVisible);
            Assert.True(window.Game.ShowWindowButton.IsVisible);
            Assert.False(window.Game.PopOutButton.IsVisible);

            Click(window.Game.StopButton);
            Click(window.Game.RunButton);

            Assert.Contains("--embedded", scene.PlayedFlags);
        });
    }

    [Fact]
    public void More_than_one_copy_keeps_each_game_in_a_window()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var window = OpenAtReferenceSize(scene, layer: new FakeGameLayer());
            ShowGame(window);
            window.Game.CopiesChoice.SelectedIndex = 1;

            Click(window.Game.RunButton);

            Assert.DoesNotContain("--embedded", scene.PlayedFlags);
            Assert.True(window.Game.Playing.IsVisible);
        });
    }

    [Fact]
    public void A_system_with_no_layer_keeps_the_game_in_a_window()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var window = OpenAtReferenceSize(scene);
            ShowGame(window);

            Click(window.Game.RunButton);

            Assert.DoesNotContain("--embedded", scene.PlayedFlags);
            Assert.False(window.Game.PopOutButton.IsVisible);
        });
    }

    [Fact]
    public void The_picture_shows_while_the_game_plays_and_goes_when_it_stops()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var layer = new FakeGameLayer();
            var window = OpenAtReferenceSize(scene, layer: layer);
            ShowGame(window);
            Click(window.Game.RunButton);
            Assert.Empty(layer.Placed);

            scene.Game.ContextId = 7;
            window.Poll();
            Assert.Equal(7, Assert.Single(layer.Placed).Context);
            Assert.Equal([window.Game.Stage.Bounds.Size], layer.Placed.Select(placed => placed.Area.Size));

            Click(window.Game.StopButton);

            Assert.Equal(1, layer.Cleared);
        });
    }
}
