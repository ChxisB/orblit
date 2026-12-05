using System.Numerics;
using Avalonia.Controls;
using Avalonia.Input;
using Orblit.Editor.Bridge;
using static Orblit.Editor.App.Tests.ReferenceWindow;

namespace Orblit.Editor.App.Tests;

public sealed class InspectorCurveTests
{
    const nint OtherCurve = 9001;

    // Both rivers are added first, because the outline lists only what the scene held when the window opened.
    static (EditorWindow Window, FakeScene Scene, nint River, nint Other) Rivers()
    {
        var scene = new FakeScene();
        var river = scene.AddChild(FakeScene.Field.Handle, "River3D", "Stream");
        var other = scene.AddChild(FakeScene.Field.Handle, "River3D", "Brook");
        scene.SetProperty(other, "curve", OtherCurve);
        scene.Curves[OtherCurve] = [new CurvePoint(new Vector3(5, 0, 0), Vector3.Zero, Vector3.Zero, 0), new CurvePoint(new Vector3(5, 0, -4), Vector3.Zero, Vector3.Zero, 0)];
        var window = OpenAtReferenceSize(scene);
        return (window, scene, river, other);
    }

    static void Pick(EditorWindow window, FakeScene scene, params nint[] handles)
    {
        window.Outline.SelectedItem = scene.Outline()!.Find(handles[0]);
        foreach (var handle in handles.Skip(1))
        {
            window.Outline.SelectedItems!.Add(scene.Outline()!.Find(handle));
        }
        window.UpdateLayout();
    }

    static void Undo(EditorWindow window) =>
        window.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.Z, KeyModifiers = window.CommandKey });

    static void Type(TextBox box, string text)
    {
        box.Text = text;
        box.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.Enter });
    }

    [Fact]
    public void A_river_shows_the_points_of_its_curve_under_the_curve_row()
    {
        UiThread.Run(() =>
        {
            var (window, scene, river, _) = Rivers();
            Pick(window, scene, river);

            var rows = Assert.Single(window.Inspector.Paths);

            Assert.True(rows.AddButton.IsEffectivelyVisible);
            Assert.Equal(["Point 1", "Point 2", "Point 3"], rows.Points.Select(row => row.Label));
            Assert.Equal(new[] { 0f, -4f, -8f }, scene.Curves[FakeScene.RiverCurve].Select(point => point.Position.Z));
        });
    }

    [Fact]
    public void An_entity_with_no_curve_setting_has_no_path_rows()
    {
        UiThread.Run(() =>
        {
            var scene = new FakeScene();
            var eye = scene.AddChild(FakeScene.Field.Handle, "Camera3D", "Eye");
            var window = OpenAtReferenceSize(scene);
            Pick(window, scene, eye);

            Assert.Empty(window.Inspector.Paths);
        });
    }

    [Fact]
    public void Typing_a_position_writes_the_curve_and_undo_puts_the_points_back()
    {
        UiThread.Run(() =>
        {
            var (window, scene, river, _) = Rivers();
            Pick(window, scene, river);
            var before = scene.Curves[FakeScene.RiverCurve];

            Type(window.Inspector.Paths[0].Points[1].Axes[0], "3");

            Assert.Equal(new Vector3(3, 0, -4), scene.Curves[FakeScene.RiverCurve][1].Position);
            Undo(window);
            Assert.Equal(before, scene.Curves[FakeScene.RiverCurve]);
            Assert.Equal("0", window.Inspector.Paths[0].Points[1].Axes[0].Text);
        });
    }

    [Fact]
    public void Add_a_point_writes_a_longer_curve_and_the_rows_grow()
    {
        UiThread.Run(() =>
        {
            var (window, scene, river, _) = Rivers();
            Pick(window, scene, river);

            Click(window.Inspector.Paths[0].AddButton);

            Assert.Equal(4, scene.Curves[FakeScene.RiverCurve].Count);
            Assert.Equal(4, window.Inspector.Paths[0].Points.Count);
        });
    }

    [Fact]
    public void Two_rivers_picked_together_hide_the_path_because_a_curve_may_be_shared()
    {
        UiThread.Run(() =>
        {
            var (window, scene, river, other) = Rivers();
            Pick(window, scene, river, other);

            Assert.False(window.Inspector.Paths[0].AddButton.IsEffectivelyVisible);
        });
    }

    [Fact]
    public void Picking_another_river_shows_its_own_points()
    {
        UiThread.Run(() =>
        {
            var (window, scene, river, other) = Rivers();
            Pick(window, scene, river);
            Pick(window, scene, other);

            var rows = window.Inspector.Paths[0];

            Assert.True(rows.AddButton.IsEffectivelyVisible);
            Assert.Equal(2, rows.Points.Count);
        });
    }

    [Fact]
    public void A_filter_that_hides_the_curve_row_hides_its_points_too()
    {
        UiThread.Run(() =>
        {
            var (window, scene, river, _) = Rivers();
            Pick(window, scene, river);

            window.Inspector.SetFilter("width");
            Assert.False(window.Inspector.Paths[0].AddButton.IsEffectivelyVisible);

            window.Inspector.SetFilter("curve");
            Assert.True(window.Inspector.Paths[0].AddButton.IsEffectivelyVisible);
        });
    }
}
