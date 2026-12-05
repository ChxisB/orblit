using Avalonia;
using Avalonia.Controls;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;

namespace Orblit.Editor.App.Tests;

public sealed class FlexRowTests
{
    static Border Box(double? width = null, double height = 20) => new() { Width = width ?? double.NaN, Height = height };

    static Border Grower(double basis, double max = double.PositiveInfinity)
    {
        var box = new Border { Height = 20, MaxWidth = max };
        FlexRow.SetBasis(box, basis);
        FlexRow.SetGrow(box, true);
        return box;
    }

    static void Lay(Control row, double width)
    {
        row.Measure(new Size(width, double.PositiveInfinity));
        row.Arrange(new Rect(0, 0, width, row.DesiredSize.Height));
    }

    [Fact]
    public void A_row_that_fits_stays_one_row_and_a_grower_takes_what_is_left()
    {
        UiThread.Run(() =>
        {
            var search = Grower(280);
            var sort = Box(100);
            var row = new FlexRow { Spacing = 12, Children = { search, sort } };

            Lay(row, 600);

            Assert.Equal(new Rect(0, 0, 488, 20), search.Bounds);
            Assert.Equal(new Rect(500, 0, 100, 20), sort.Bounds);
            Assert.Equal(20, row.DesiredSize.Height);
        });
    }

    [Fact]
    public void A_child_that_does_not_fit_wraps_to_the_next_row_after_the_spacing()
    {
        UiThread.Run(() =>
        {
            var first = Grower(280);
            var second = Box(100);
            var third = Box(200);
            var row = new FlexRow { Spacing = 12, Children = { first, second, third } };

            Lay(row, 500);

            Assert.Equal(new Rect(0, 0, 388, 20), first.Bounds);
            Assert.Equal(new Rect(388 + 12, 0, 100, 20), second.Bounds);
            Assert.Equal(new Rect(0, 32, 200, 20), third.Bounds);
            Assert.Equal(52, row.DesiredSize.Height);
        });
    }

    [Fact]
    public void A_grower_stops_at_its_MaxWidth_and_hands_the_rest_to_the_other_grower()
    {
        UiThread.Run(() =>
        {
            var picture = Grower(320, 440);
            var text = Grower(260);
            var row = new FlexRow { Spacing = 28, Children = { picture, text } };

            Lay(row, 1000);

            Assert.Equal(440, picture.Bounds.Width);
            Assert.Equal(1000 - 440 - 28, text.Bounds.Width);
        });
    }

    [Fact]
    public void Two_growers_that_do_not_fit_side_by_side_each_take_a_whole_row()
    {
        UiThread.Run(() =>
        {
            var picture = Grower(320, 440);
            var text = Grower(260);
            var row = new FlexRow { Spacing = 28, Children = { picture, text } };

            Lay(row, 430);

            Assert.Equal(new Rect(0, 0, 430, 20), picture.Bounds);
            Assert.Equal(new Rect(0, 48, 430, 20), text.Bounds);
        });
    }

    [Fact]
    public void The_children_of_a_row_sit_in_its_middle()
    {
        UiThread.Run(() =>
        {
            var short1 = Box(50, 10);
            var tall = Box(50, 30);
            var row = new FlexRow { Spacing = 0, Children = { short1, tall } };

            Lay(row, 200);

            Assert.Equal(10, short1.Bounds.Y);
            Assert.Equal(0, tall.Bounds.Y);
        });
    }

    [Fact]
    public void A_picture_is_as_tall_as_its_sheet_for_the_width_it_is_given()
    {
        UiThread.Run(() =>
        {
            var thumb = new ProjectThumb("3D", 0, 12);

            thumb.Measure(new Size(320, double.PositiveInfinity));
            Assert.Equal(new Size(320, 200), thumb.DesiredSize);
            thumb.Measure(Size.Infinity);
            Assert.Equal(new Size(160, 100), thumb.DesiredSize);
        });
    }
}
