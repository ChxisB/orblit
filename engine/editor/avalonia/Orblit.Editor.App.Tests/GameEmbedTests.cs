using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;

namespace Orblit.Editor.App.Tests;

public sealed class GameEmbedTests
{
    // A window with one stage in it, 200 by 100 and 30 from the left and 20 from the top.
    static (Window Window, Border Stage) Open()
    {
        var stage = new Border { Background = Brushes.Black, Width = 200, Height = 100, Margin = new Thickness(30, 20, 0, 0), HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top };
        var window = new Window { Width = 400, Height = 300, Content = stage };
        window.Show();
        window.UpdateLayout();
        return (window, stage);
    }

    [Fact]
    public void The_picture_goes_over_the_stage_once_the_game_has_a_layer()
    {
        UiThread.Run(() =>
        {
            var (window, stage) = Open();
            var layer = new FakeGameLayer();
            var game = new FakeEmbeddedGame();
            var embed = new GameEmbed(layer, stage, window);

            embed.Follow(game);
            Assert.Empty(layer.Placed);
            Assert.Null(embed.Showing);

            game.ContextId = 7;
            embed.Follow(game);

            Assert.Equal([(7L, new Rect(30, 20, 200, 100))], layer.Placed);
            Assert.Same(game, embed.Showing);
            Assert.Equal([new PixelSize(200, 100)], game.Sizes);
        });
    }

    [Fact]
    public void Following_again_with_nothing_changed_places_nothing_more()
    {
        UiThread.Run(() =>
        {
            var (window, stage) = Open();
            var layer = new FakeGameLayer();
            var game = new FakeEmbeddedGame { ContextId = 7 };
            var embed = new GameEmbed(layer, stage, window);

            embed.Follow(game);
            embed.Follow(game);
            window.UpdateLayout();

            Assert.Single(layer.Placed);
            Assert.Single(game.Sizes);
        });
    }

    [Fact]
    public void A_stage_that_moves_or_grows_takes_the_picture_with_it()
    {
        UiThread.Run(() =>
        {
            var (window, stage) = Open();
            var layer = new FakeGameLayer();
            var game = new FakeEmbeddedGame { ContextId = 7 };
            new GameEmbed(layer, stage, window).Follow(game);

            stage.Margin = new Thickness(50, 20, 0, 0);
            stage.Width = 240;
            window.UpdateLayout();

            Assert.Equal(new Rect(50, 20, 240, 100), layer.Placed[^1].Area);
            Assert.Equal(new PixelSize(240, 100), game.Sizes[^1]);
        });
    }

    [Fact]
    public void A_hidden_stage_takes_the_picture_out_and_showing_it_again_puts_it_back()
    {
        UiThread.Run(() =>
        {
            var (window, stage) = Open();
            var layer = new FakeGameLayer();
            var game = new FakeEmbeddedGame { ContextId = 7 };
            var embed = new GameEmbed(layer, stage, window);
            embed.Follow(game);

            stage.IsVisible = false;
            window.UpdateLayout();
            embed.Follow(game);

            Assert.Equal(1, layer.Cleared);
            Assert.Null(embed.Showing);

            stage.IsVisible = true;
            window.UpdateLayout();
            embed.Follow(game);

            Assert.Equal(2, layer.Placed.Count);
        });
    }

    [Fact]
    public void The_picture_leaves_when_the_game_does()
    {
        UiThread.Run(() =>
        {
            var (window, stage) = Open();
            var layer = new FakeGameLayer();
            var game = new FakeEmbeddedGame { ContextId = 7 };
            var embed = new GameEmbed(layer, stage, window);
            embed.Follow(game);

            embed.Follow(null);
            embed.Follow(null);

            Assert.Equal(1, layer.Cleared);
            Assert.Null(embed.Showing);
        });
    }

    [Fact]
    public void Keys_and_the_mouse_go_to_the_game_that_shows_and_the_editor_keeps_its_shortcuts()
    {
        UiThread.Run(() =>
        {
            var (window, stage) = Open();
            var game = new FakeEmbeddedGame { ContextId = 7 };
            var embed = new GameEmbed(new FakeGameLayer(), stage, window);
            _ = new GameInput(stage, () => embed.Showing);
            embed.Follow(game);
            var middle = new Point(130, 70);

            window.MouseDown(middle, MouseButton.Left);
            window.MouseUp(middle, MouseButton.Left);
            window.MouseWheel(middle, new Vector(0, 1));
            window.KeyPress(Key.W, RawInputModifiers.None, PhysicalKey.W, "w");
            window.KeyRelease(Key.W, RawInputModifiers.None, PhysicalKey.W, "w");
            window.KeyPress(Key.S, RawInputModifiers.Meta, PhysicalKey.S, "s");

            var w = EngineKeys.CodeOf(PhysicalKey.W);
            Assert.Contains("button 1 True", game.Input);
            Assert.Contains("button 1 False", game.Input);
            Assert.Contains("button 4 True", game.Input);
            Assert.Contains("button 4 False", game.Input);
            Assert.Contains($"key {w} True", game.Input);
            Assert.Contains($"key {w} False", game.Input);
            Assert.DoesNotContain(game.Input, line => line.StartsWith($"key {EngineKeys.CodeOf(PhysicalKey.S)}", StringComparison.Ordinal));
        });
    }

    [Fact]
    public void With_no_game_showing_the_input_goes_nowhere()
    {
        UiThread.Run(() =>
        {
            var (window, stage) = Open();
            var game = new FakeEmbeddedGame();
            var embed = new GameEmbed(new FakeGameLayer(), stage, window);
            _ = new GameInput(stage, () => embed.Showing);
            embed.Follow(game);

            window.MouseDown(new Point(130, 70), MouseButton.Left);
            window.KeyPress(Key.W, RawInputModifiers.None, PhysicalKey.W, "w");

            Assert.Empty(game.Input);
        });
    }
}
