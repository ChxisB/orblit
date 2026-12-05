using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Input;
using Orblit.Editor.App.Shell;
using Orblit.Editor.Bridge;
using static Orblit.Editor.App.Tests.PlanarViewportTests;
using static Orblit.Editor.App.Tests.ReferenceWindow;
using Vector2 = System.Numerics.Vector2;

namespace Orblit.Editor.App.Tests;

public sealed class DualViewTests
{
    static bool Frame(out int width, out int height, ref byte[] rgba)
    {
        width = 100;
        height = 50;
        rgba = new byte[width * height * 4];
        return true;
    }

    sealed class Rig
    {
        public required EditorWindow Window { get; init; }

        public required FakeScene Scene { get; init; }

        public required ViewportControl Main { get; init; }

        public ViewportControl? Side { get; set; }

        public int Opened { get; set; }

        public int Closed { get; set; }

        public void Choose(string name)
        {
            ClickOn(TabOf(Window, name), Window);
            Window.UpdateLayout();
            Main.Tick();
            Side?.Tick();
            AvaloniaHeadlessPlatform.ForceRenderTimerTick();
        }

        public Point InSide(Vector2 frame) => InWindow(Side!, Window, frame);

        public Point InMain(Vector2 frame) => InWindow(Main, Window, frame);
    }

    static Rig Open(bool withSide = true)
    {
        var scene = new FakeScene();
        scene.Pivots[FakeScene.Lamp.Handle] = Pivot;
        var window = OpenAtReferenceSize(scene);
        var main = new ViewportControl(() => false, Frame);
        var rig = new Rig { Window = window, Scene = scene, Main = main };
        if (withSide)
        {
            window.ShowViewport(main, () =>
            {
                rig.Opened++;
                return rig.Side = new ViewportControl(() => false, Frame);
            }, () => rig.Closed++);
        }
        else
        {
            window.ShowViewport(main);
        }

        window.UpdateLayout();
        main.Tick();
        return rig;
    }

    [Fact]
    public void Both_opens_one_2D_view_left_of_the_3D_view_and_leaving_closes_it()
    {
        UiThread.Run(() =>
        {
            var rig = Open();
            Assert.Equal(0, rig.Opened);

            rig.Choose(TitleBar.Both);

            Assert.Equal(1, rig.Opened);
            var side = rig.Side!;
            Assert.Same(side, rig.Window.Center.Side.Content);
            var sideEdge = side.TranslatePoint(new Point(side.Bounds.Width, 0), rig.Window)!.Value.X;
            var mainEdge = rig.Main.TranslatePoint(default, rig.Window)!.Value.X;
            Assert.True(side.Bounds.Width > 100 && sideEdge <= mainEdge + 1, $"2D ends at {sideEdge}, 3D starts at {mainEdge}");
            Assert.Equal(side.Bounds.Width, rig.Main.Bounds.Width, 1);
            Assert.Equal([false], rig.Scene.Planar);

            rig.Choose(TitleBar.Spatial);

            Assert.Equal(1, rig.Closed);
            Assert.Null(rig.Window.Center.Side.Content);
            Assert.False(rig.Window.Center.Side.IsVisible);

            rig.Choose(TitleBar.Both);
            Assert.Equal(2, rig.Opened);
        });
    }

    [Fact]
    public void A_click_in_each_view_reaches_only_its_own_picker()
    {
        UiThread.Run(() =>
        {
            var rig = Open();
            rig.Choose(TitleBar.Both);
            rig.Window.ScenePane.Select(0);
            rig.Scene.PlanarPickResult = FakeScene.Sound.Handle;
            rig.Scene.PickResult = FakeScene.Lamp.Handle;

            var inSide = rig.InSide(new Vector2(10, 10));
            rig.Window.MouseDown(inSide, MouseButton.Left);
            rig.Window.MouseUp(inSide, MouseButton.Left);

            Assert.Equal(new Vector2(10, 10), rig.Scene.PlanarPickedAt!.Value, new NearVector());
            Assert.Null(rig.Scene.PickedAt);
            Assert.Equal("Sound", rig.Window.ScenePane.Selected!.Name);

            var inMain = rig.InMain(new Vector2(20, 20));
            rig.Window.MouseDown(inMain, MouseButton.Left);
            rig.Window.MouseUp(inMain, MouseButton.Left);

            Assert.Equal(new Vector2(20, 20), rig.Scene.PickedAt!.Value, new NearVector());
            Assert.Equal(new Vector2(10, 10), rig.Scene.PlanarPickedAt!.Value, new NearVector());
            Assert.Equal("Lamp", rig.Window.ScenePane.Selected!.Name);
        });
    }

    [Fact]
    public void The_2D_tool_keys_go_to_the_view_the_pointer_is_over()
    {
        UiThread.Run(() =>
        {
            var rig = Open();
            rig.Choose(TitleBar.Both);

            rig.Window.MouseMove(rig.InSide(new Vector2(30, 20)));
            Press(rig.Window, Key.E, PhysicalKey.E, "e");

            Assert.Equal(PlanarTool.Rotate, rig.Window.Center.Planar.Tool);
            Assert.Equal(GizmoMode.Transform, rig.Window.Toolbar.Mode);

            rig.Window.MouseMove(rig.InMain(new Vector2(30, 20)));
            Press(rig.Window, Key.W, PhysicalKey.W, "w");

            Assert.Equal(GizmoMode.Move, rig.Window.Toolbar.Mode);
            Assert.Equal(PlanarTool.Rotate, rig.Window.Center.Planar.Tool);
        });
    }

    [Fact]
    public void Both_without_a_second_view_shows_the_3D_view_alone()
    {
        UiThread.Run(() =>
        {
            var rig = Open(withSide: false);

            rig.Choose(TitleBar.Both);

            Assert.Null(rig.Window.Center.Side.Content);
            Assert.True(rig.Main.Bounds.Width > 100);
        });
    }

    static void Press(EditorWindow window, Key key, PhysicalKey physical, string text)
    {
        window.KeyPress(key, RawInputModifiers.None, physical, text);
        window.KeyRelease(key, RawInputModifiers.None, physical, text);
    }

    // A frame point lands within a hundredth of a pixel, as the other 2D tests allow.
    sealed class NearVector : IEqualityComparer<Vector2>
    {
        public bool Equals(Vector2 a, Vector2 b) => Vector2.Distance(a, b) < 0.01f;

        public int GetHashCode(Vector2 value) => 0;
    }
}
