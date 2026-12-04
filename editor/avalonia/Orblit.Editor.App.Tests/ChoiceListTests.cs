using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.VisualTree;
using Orblit.Editor.App.Shell;

namespace Orblit.Editor.App.Tests;

public sealed class ChoiceListTests
{
    static readonly Choice[] Names = [new("Game", "One"), new("Game", "Two"), new("Game", "Three")];

    static void Down(ChoiceList list) =>
        list.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.Down });

    [Fact]
    public void The_search_box_shows_unless_it_is_turned_off()
    {
        UiThread.Run(() =>
        {
            var list = new ChoiceList("Find");

            Assert.True(list.SearchBox.IsVisible);
            Assert.False(list.Focusable);
        });
    }

    [Fact]
    public void A_list_with_no_search_hides_the_box_and_takes_the_arrow_keys_itself()
    {
        UiThread.Run(() =>
        {
            var list = new ChoiceList("Find") { Searchable = false };
            list.Show(Names);

            Assert.False(list.SearchBox.IsVisible);
            Assert.True(list.Focusable);
            Assert.Equal("One", list.Picked!.Name);

            Down(list);

            Assert.Equal("Two", list.Picked!.Name);
        });
    }

    [Fact]
    public void The_list_height_is_the_most_the_rows_grow_before_they_scroll()
    {
        UiThread.Run(() =>
        {
            Assert.Equal(320, new ChoiceList("Find").GetVisualDescendants().OfType<ScrollViewer>().Single().MaxHeight);
            Assert.Equal(500, new ChoiceList("Find") { ListHeight = 500 }.GetVisualDescendants().OfType<ScrollViewer>().Single().MaxHeight);
        });
    }

    [Fact]
    public void A_row_with_a_line_is_40_high_unless_the_list_says_otherwise()
    {
        UiThread.Run(() =>
        {
            Choice[] lined = [new("Game", "One") { Line = "First" }, new("Game", "Two")];
            var plain = new ChoiceList("Find");
            var tight = new ChoiceList("Find") { LinedHeight = 34 };
            plain.Show(lined);
            tight.Show(lined);

            Assert.Equal([40, 26], plain.RowButtons.Select(row => row.Height));
            Assert.Equal([34, 26], tight.RowButtons.Select(row => row.Height));
        });
    }

    [Fact]
    public void Pick_lights_the_choice_with_that_name_and_ignores_a_name_no_choice_has()
    {
        UiThread.Run(() =>
        {
            var list = new ChoiceList("Find") { Searchable = false };
            list.Show(Names);

            list.Pick("Three");
            Assert.Equal("Three", list.Picked!.Name);

            list.Pick("Nothing");
            Assert.Equal("Three", list.Picked!.Name);
        });
    }

    [Fact]
    public void Pick_skips_a_choice_that_is_off()
    {
        UiThread.Run(() =>
        {
            var list = new ChoiceList("Find") { Searchable = false };
            list.Show([new("Game", "One"), new("Game", "Two") { Off = true, Line = "No." }]);

            list.Pick("Two");

            Assert.Equal("One", list.Picked!.Name);
        });
    }
}
