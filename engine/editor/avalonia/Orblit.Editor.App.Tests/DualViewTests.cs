using Avalonia;
using Avalonia.Controls;
using Avalonia.Headless;
using Avalonia.Input;
using Orblit.Editor.App.Launcher;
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

    static Rig Open(bool withSide = true, EditorSettings? settings = null)
    {
        var scene = new FakeScene();
        scene.Pivots[FakeScene.Lamp.Handle] = Pivot;
        var window = settings is null ? OpenAtReferenceSize(scene) : OpenWith(settings, scene);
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

    // The reference window, with settings to read and keep the split in.
    static EditorWindow OpenWith(EditorSettings settings, FakeScene scene)
    {
        var window = new EditorWindow(settings: settings) { Width = Width, Height = Height };
        window.Center.SlideDrawer(false);
        window.Show();
        window.Load(scene);
        window.UpdateLayout();
        return window;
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
    public void Dragging_the_line_between_the_views_moves_the_split_and_reports_it_once_at_the_end()
    {
        UiThread.Run(() =>
        {
            var rig = Open();
            var told = new List<double>();
            rig.Window.Center.RatioChanged += told.Add;
            rig.Choose(TitleBar.Both);
            var total = rig.Side!.Bounds.Width + rig.Main.Bounds.Width;
            var left = rig.Side.TranslatePoint(default, rig.Window)!.Value;
            var edge = new Point(left.X + rig.Side.Bounds.Width + 4, left.Y + rig.Side.Bounds.Height / 2);

            rig.Window.MouseDown(edge, MouseButton.Left);
            rig.Window.MouseMove(edge.WithX(left.X + (total * 0.4) + 4));
            rig.Window.MouseMove(edge.WithX(left.X + (total * 0.35) + 4));
            Assert.Empty(told);
            rig.Window.MouseUp(edge.WithX(left.X + (total * 0.35) + 4), MouseButton.Left);
            rig.Window.UpdateLayout();

            Assert.Equal([rig.Window.Center.Ratio], told);
            Assert.Equal(0.35, rig.Window.Center.Ratio, 2);
            Assert.Equal(total * 0.35, rig.Side.Bounds.Width, 0);
            Assert.Equal(total * 0.65, rig.Main.Bounds.Width, 0);
        });
    }

    [Theory]
    [InlineData(0.5)]
    [InlineData(0.35)]
    [InlineData(0.65)]
    [InlineData(0.0)]
    [InlineData(1.0)]
    public void Each_view_keeps_its_own_tools_in_its_own_column_at_any_split(double ratio)
    {
        UiThread.Run(() =>
        {
            var rig = Open();
            rig.Window.Center.SetRatio(ratio);
            rig.Choose(TitleBar.Both);
            var center = rig.Window.Center;
            var (sideLeft, sideRight) = Span(rig.Side!, rig.Window);
            var (mainLeft, mainRight) = Span(rig.Main, rig.Window);

            var planar = Span(center.Planar, rig.Window);
            var tools = Span(center.Toolbar, rig.Window);
            var overlay = Span(center.Overlay, rig.Window);

            Assert.True(planar.Left >= sideLeft - 1 && planar.Right <= sideRight + 1, $"2D tools {planar} in 2D view {sideLeft} to {sideRight}");
            Assert.True(tools.Left >= mainLeft - 1 && tools.Right <= mainRight + 1, $"3D tools {tools} in 3D view {mainLeft} to {mainRight}");
            Assert.True(overlay.Left >= mainLeft - 1 && overlay.Right <= mainRight + 1, $"3D overlay {overlay} in 3D view {mainLeft} to {mainRight}");
        });
    }

    [Theory]
    [InlineData(0.5)]
    [InlineData(0.35)]
    [InlineData(0.0)]
    [InlineData(1.0)]
    public void The_3D_tool_rows_stay_clear_of_the_view_menu_at_any_split(double ratio)
    {
        UiThread.Run(() =>
        {
            var rig = Open();
            rig.Window.Center.SetRatio(ratio);
            rig.Choose(TitleBar.Both);
            var center = rig.Window.Center;
            var view = center.Overlay.View;
            var viewBox = new Rect(view.TranslatePoint(default, rig.Window)!.Value, view.Bounds.Size);

            var tools = ((ViewportToolbar)center.Toolbar).Tools;
            var rows = tools.Children.Where(child => child.IsVisible).Select(child => new Rect(child.TranslatePoint(default, rig.Window)!.Value, child.Bounds.Size)).ToList();
            Assert.NotEmpty(rows);
            Assert.DoesNotContain(rows, row => row.Intersects(viewBox.Deflate(1)));
        });
    }

    static (double Left, double Right) Span(Control control, Visual window)
    {
        var left = control.TranslatePoint(default, window)!.Value.X;
        return (left, left + control.Bounds.Width);
    }

    [Fact]
    public void A_drag_cannot_squeeze_a_view_below_its_least_width()
    {
        UiThread.Run(() =>
        {
            var rig = Open();
            rig.Choose(TitleBar.Both);
            var side = rig.Side!;
            var left = side.TranslatePoint(default, rig.Window)!.Value;
            var edge = new Point(left.X + side.Bounds.Width + 4, left.Y + side.Bounds.Height / 2);

            rig.Window.MouseDown(edge, MouseButton.Left);
            rig.Window.MouseMove(edge.WithX(left.X + 4));
            rig.Window.MouseUp(edge.WithX(left.X + 4), MouseButton.Left);
            rig.Window.UpdateLayout();

            Assert.True(side.Bounds.Width >= 239, $"2D is {side.Bounds.Width} wide");
            Assert.True(rig.Window.Center.Ratio > 0);
        });
    }

    [Fact]
    public void A_saved_split_comes_back_when_the_editor_opens_again_and_a_drag_is_saved()
    {
        var file = Path.Combine(Path.GetTempPath(), $"orblit_both_{Guid.NewGuid():N}", "editor_settings.cfg");
        try
        {
            var settings = new EditorSettings(file);
            settings.SetBothSplit(0.4);
            UiThread.Run(() =>
            {
                var rig = Open(settings: settings);
                rig.Choose(TitleBar.Both);
                var total = rig.Side!.Bounds.Width + rig.Main.Bounds.Width;
                Assert.Equal(total * 0.4, rig.Side.Bounds.Width, 0);

                var left = rig.Side.TranslatePoint(default, rig.Window)!.Value;
                var edge = new Point(left.X + rig.Side.Bounds.Width + 4, left.Y + rig.Side.Bounds.Height / 2);
                rig.Window.MouseDown(edge, MouseButton.Left);
                rig.Window.MouseMove(edge.WithX(left.X + (total * 0.6) + 4));
                rig.Window.MouseUp(edge.WithX(left.X + (total * 0.6) + 4), MouseButton.Left);

                Assert.Equal(0.6, new EditorSettings(file).BothSplit(), 2);
            });
        }
        finally
        {
            Directory.Delete(Path.GetDirectoryName(file)!, true);
        }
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
