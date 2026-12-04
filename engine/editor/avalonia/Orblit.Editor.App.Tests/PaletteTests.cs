using Avalonia.Controls;
using Avalonia.Controls.Presenters;
using Avalonia.Media;
using Avalonia.Styling;
using Avalonia.VisualTree;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Tests;

public sealed class PaletteTests
{
    // The palette in use is shared by the whole test session, so each test that changes it puts Ember back.
    static void Using(Palette palette, Action body) => UiThread.Run(() =>
    {
        Palette.Use(palette);
        try
        {
            body();
        }
        finally
        {
            Palette.Use(Palette.Ember);
        }
    });

    static Color Resource(Window window, string key)
    {
        Assert.True(window.TryFindResource(key, ThemeVariant.Dark, out var value), key);
        return value is ISolidColorBrush brush ? brush.Color : (Color)value!;
    }

    // The values the design board lists for each palette, written out so a changed colour fails here.
    [Theory]
    [InlineData("Ember", "#0C0908", "#FF7A00", "#F3EEEA")]
    [InlineData("Graphite", "#090A0A", "#E4E7EC", "#EEEFF0")]
    [InlineData("Orchid", "#0B090C", "#BE86FF", "#F2EDF4")]
    [InlineData("Tide", "#080A0C", "#1BA7FF", "#ECEFF4")]
    public void Each_palette_holds_the_ground_the_accent_and_the_text_of_the_board(string name, string window, string accent, string text)
    {
        var palette = Palette.Named(name);

        Assert.Equal((name, Color.Parse(window), Color.Parse(accent), Color.Parse(text)), (palette.Name, palette.Window, palette.Accent, palette.Text));
    }

    [Fact]
    public void The_picker_lists_Ember_Graphite_Orchid_and_Tide_and_a_blank_or_unknown_name_is_Ember()
    {
        Assert.Equal(["Ember", "Graphite", "Orchid", "Tide"], Palette.All.Select(palette => palette.Name));
        Assert.Same(Palette.Ember, Palette.Named(""));
        Assert.Same(Palette.Ember, Palette.Named(null));
        Assert.Same(Palette.Ember, Palette.Named("Rose"));
        Assert.Same(Palette.Tide, Palette.Named("Tide"));
    }

    [Fact]
    public void A_palette_that_is_not_Ember_still_has_a_ground_darker_than_its_panel_and_an_accent_to_read_on()
    {
        Assert.All(Palette.All, palette =>
        {
            Assert.True(Luminance(palette.Window) < Luminance(palette.Panel), palette.Name);
            Assert.True(Luminance(palette.Panel) < Luminance(palette.Lifted), palette.Name);
            Assert.True(Luminance(palette.OnAccent) < Luminance(palette.Accent), palette.Name);
            Assert.True(Luminance(palette.Text) > Luminance(palette.TextDim), palette.Name);
        });
    }

    static double Luminance(Color color) => (0.2126 * color.R) + (0.7152 * color.G) + (0.0722 * color.B);

    [Fact]
    public void Using_a_palette_moves_the_brushes_the_accent_and_the_theme_and_Ember_brings_them_back()
    {
        UiThread.Run(() =>
        {
            var window = new Window { Content = new Button { Content = "Go", Classes = { EditorTheme.TextButton, EditorTheme.Primary } } };
            window.Show();
            window.UpdateLayout();
            var face = ((Button)window.Content).GetVisualDescendants().OfType<ContentPresenter>().First();
            var accent = EditorBrushes.Accent;

            Palette.Use(Palette.Tide);
            try
            {
                window.UpdateLayout();

                Assert.Same(accent, EditorBrushes.Accent);
                Assert.Equal(Palette.Tide.Accent, ((ISolidColorBrush)accent).Color);
                Assert.Equal(Palette.Tide.Window, ((ISolidColorBrush)EditorBrushes.Window).Color);
                Assert.Equal(Palette.Tide.Accent, EditorColors.Accent);
                Assert.Equal(Palette.Tide.Accent, Resource(window, "SystemAccentColor"));
                Assert.Equal(Palette.Tide.Accent, Resource(window, "TextControlBorderBrushFocused"));
                Assert.Equal(Palette.Tide.Popover, Resource(window, "MenuFlyoutPresenterBackground"));
                Assert.Same(accent, face.Background);
            }
            finally
            {
                Palette.Use(Palette.Ember);
            }

            Assert.Equal(Palette.Ember.Accent, ((ISolidColorBrush)accent).Color);
            Assert.Equal(Palette.Ember.Accent, Resource(window, "SystemAccentColor"));
        });
    }

    [Fact]
    public void A_tone_the_board_does_not_list_is_mixed_from_the_palette_in_use()
    {
        Using(Palette.Orchid, () =>
        {
            Assert.Equal(EditorColors.Mix(Palette.Orchid.Field, Palette.Orchid.Panel, 0.5), EditorColors.ClassBar);
            Assert.Equal(Palette.Orchid.Accent.WithAlpha(0x29), EditorColors.AccentSoft);
            Assert.Equal(Palette.Orchid.Line, EditorColors.Hover);
        });
    }

    [Fact]
    public void Choosing_the_palette_already_in_use_changes_nothing()
    {
        UiThread.Run(() =>
        {
            var raised = 0;
            void Count() => raised++;
            Palette.Changed += Count;
            try
            {
                Palette.Use(Palette.Ember);
            }
            finally
            {
                Palette.Changed -= Count;
            }

            Assert.Equal(0, raised);
        });
    }
}
