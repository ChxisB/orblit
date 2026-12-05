using System.Numerics;
using Avalonia.Controls;
using Avalonia.Input;
using Orblit.Editor.Bridge;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests;

public sealed class CurveRowsTests
{
    static readonly Vector3 Handle = new(0, 1, 0);

    static CurvePoint At(float x, float z) => new(new Vector3(x, 0, z), Handle, -Handle, 0.5);

    static (CurveRows Rows, List<IReadOnlyList<CurvePoint>> Heard) Shown(params CurvePoint[] points)
    {
        var rows = new CurveRows();
        var heard = new List<IReadOnlyList<CurvePoint>>();
        rows.Entered += heard.Add;
        rows.Show(points);
        return (rows, heard);
    }

    static void Type(TextBox box, string text)
    {
        box.Text = text;
        box.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.Enter });
    }

    [Fact]
    public void Each_point_gets_a_row_and_a_remove_button()
    {
        UiThread.Run(() =>
        {
            var (rows, _) = Shown(At(0, 0), At(0, -4), At(0, -8));

            Assert.Equal(["Point 1", "Point 2", "Point 3"], rows.Points.Select(row => row.Label));
            Assert.Equal(3, rows.RemoveButtons.Count);
            Assert.All(rows.RemoveButtons, button => Assert.True(button.IsEnabled));
        });
    }

    [Fact]
    public void A_path_keeps_two_points_so_remove_is_off_at_two()
    {
        UiThread.Run(() =>
        {
            var (rows, heard) = Shown(At(0, 0), At(0, -4));

            Assert.All(rows.RemoveButtons, button => Assert.False(button.IsEnabled));
            Assert.Empty(heard);
        });
    }

    [Fact]
    public void Round_needs_a_bend_so_it_is_off_below_three_points()
    {
        UiThread.Run(() =>
        {
            var (rows, _) = Shown(At(0, 0), At(0, -4));
            Assert.False(rows.RoundButton.IsEnabled);

            rows.Show([At(0, 0), At(0, -4), At(2, -8)]);
            Assert.True(rows.RoundButton.IsEnabled);
        });
    }

    [Fact]
    public void Typing_a_position_changes_that_point_only_and_keeps_its_handles()
    {
        UiThread.Run(() =>
        {
            var (rows, heard) = Shown(At(0, 0), At(0, -4), At(0, -8));

            Type(rows.Points[1].Axes[0], "3");

            var points = Assert.Single(heard);
            Assert.Equal([At(0, 0), At(3, -4), At(0, -8)], points);
            Assert.Equal(3, rows.Points.Count);
        });
    }

    [Fact]
    public void Add_repeats_the_last_step_of_the_path()
    {
        UiThread.Run(() =>
        {
            var (rows, heard) = Shown(At(0, 0), At(1, -4));

            Click(rows.AddButton);

            var points = Assert.Single(heard);
            Assert.Equal(new Vector3(2, 0, -8), points[^1].Position);
            Assert.Equal((Vector3.Zero, Vector3.Zero, 0d), (points[^1].In, points[^1].Out, points[^1].Tilt));
            Assert.Equal(3, rows.Points.Count);
        });
    }

    [Fact]
    public void Add_to_a_path_with_no_step_goes_four_metres_ahead()
    {
        UiThread.Run(() =>
        {
            var (rows, heard) = Shown(At(2, 2), At(2, 2));

            Click(rows.AddButton);

            Assert.Equal(new Vector3(2, 0, -2), Assert.Single(heard)[^1].Position);
        });
    }

    [Fact]
    public void Remove_drops_that_point_and_the_rows_follow()
    {
        UiThread.Run(() =>
        {
            var (rows, heard) = Shown(At(0, 0), At(0, -4), At(0, -8));

            Click(rows.RemoveButtons[1]);

            Assert.Equal([At(0, 0), At(0, -8)], Assert.Single(heard));
            Assert.Equal(2, rows.Points.Count);
            Assert.All(rows.RemoveButtons, button => Assert.False(button.IsEnabled));
        });
    }

    [Fact]
    public void Round_the_bends_sets_the_handles_and_keeps_the_positions()
    {
        UiThread.Run(() =>
        {
            var (rows, heard) = Shown(At(0, 0), At(6, -6), At(12, 0));

            Click(rows.RoundButton);

            var points = Assert.Single(heard);
            Assert.Equal((new Vector3(-2, 0, 0), new Vector3(2, 0, 0)), (points[1].In, points[1].Out));
            Assert.Equal([new Vector3(0, 0, 0), new Vector3(6, 0, -6), new Vector3(12, 0, 0)], points.Select(point => point.Position));
        });
    }

    [Fact]
    public void Round_on_a_path_that_is_already_round_says_nothing()
    {
        UiThread.Run(() =>
        {
            var (rows, heard) = Shown(At(0, 0), At(6, -6), At(12, 0));
            Click(rows.RoundButton);
            heard.Clear();

            Click(rows.RoundButton);

            Assert.Empty(heard);
        });
    }

    [Fact]
    public void Showing_the_same_points_again_leaves_the_boxes_and_their_caret_alone()
    {
        UiThread.Run(() =>
        {
            var (rows, _) = Shown(At(0, 0), At(0, -4), At(0, -8));
            var box = rows.Points[0].Axes[0];

            rows.Show([At(0, 0), At(0, -4), At(0, -8)]);

            Assert.Same(box, rows.Points[0].Axes[0]);
        });
    }

    [Fact]
    public void Showing_nothing_hides_the_rows_and_the_buttons()
    {
        UiThread.Run(() =>
        {
            var (rows, _) = Shown(At(0, 0), At(0, -4));

            rows.Show(null);

            Assert.False(rows.AddButton.IsEffectivelyVisible);
            Assert.All(rows.Points, row => Assert.False(row.IsEffectivelyVisible));
        });
    }
}
