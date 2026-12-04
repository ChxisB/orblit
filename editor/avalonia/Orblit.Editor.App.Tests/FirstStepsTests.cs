using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.VisualTree;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;

namespace Orblit.Editor.App.Tests;

public sealed class FirstStepsTests : IDisposable
{
    readonly string _folder = Path.Combine(Path.GetTempPath(), $"orblit_first_steps_{Guid.NewGuid():N}");

    EditorSettings Settings => new(Path.Combine(_folder, EditorSettings.FileName));

    public void Dispose()
    {
        if (Directory.Exists(_folder))
        {
            Directory.Delete(_folder, true);
        }
    }

    EditorWindow Opened(bool withScene)
    {
        var window = new EditorWindow(settings: Settings) { Width = 1920, Height = 1080 };
        window.Show();
        if (withScene)
        {
            window.Load(new FakeScene());
        }

        window.UpdateLayout();
        return window;
    }

    static FirstSteps CardOf(EditorWindow window) => window.GetVisualDescendants().OfType<FirstSteps>().Single();

    [Fact]
    public void The_card_shows_three_steps_in_a_264_wide_box_once_a_scene_is_open()
    {
        UiThread.Run(() =>
        {
            var card = CardOf(Opened(withScene: true));

            Assert.True(card.IsVisible);
            Assert.Equal(FirstSteps.CardWidth, card.Bounds.Width);
            var words = card.GetVisualDescendants().OfType<TextBlock>().Select(text => text.Text).ToList();
            Assert.Equal([FirstSteps.Title, "1", "Click a thing in the list.", "2", "Drag an arrow to move it.", "3", "Press Play to run your game."], words);
        });
    }

    [Fact]
    public void The_card_waits_while_no_scene_is_open()
    {
        UiThread.Run(() => Assert.False(CardOf(Opened(withScene: false)).IsVisible));
    }

    [Fact]
    public void The_cross_hides_the_card_and_it_stays_hidden_in_the_next_window()
    {
        UiThread.Run(() =>
        {
            var card = CardOf(Opened(withScene: true));

            card.CloseButton.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

            Assert.False(card.IsVisible);
            Assert.True(Settings.FirstStepsHidden());
            Assert.False(CardOf(Opened(withScene: true)).IsVisible);
        });
    }
}
