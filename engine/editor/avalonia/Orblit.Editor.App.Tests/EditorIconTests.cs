using System.Reflection;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Tests;

public sealed class EditorIconTests
{
    static Dictionary<string, IconDrawing> Table(string field) =>
        (Dictionary<string, IconDrawing>)typeof(EditorIcons).GetField(field, BindingFlags.NonPublic | BindingFlags.Static)!.GetValue(null)!;

    static IEnumerable<KeyValuePair<string, IconDrawing>> All() => Table("s_lucide").Concat(Table("s_icons"));

    [Fact]
    public void Icons_come_from_the_icon_folder()
    {
        Assert.True(All().Count() > 1000);
    }

    [Fact]
    public void No_name_is_in_both_tables()
    {
        Assert.Empty(Table("s_lucide").Keys.Intersect(Table("s_icons").Keys));
    }

    [Theory]
    [InlineData("CameraBoom3D")]
    [InlineData("CameraDirector3D")]
    [InlineData("ControllerSwitch3D")]
    [InlineData("DeviceSampler")]
    [InlineData("FirstPersonController3D")]
    [InlineData("ScreenSampler")]
    [InlineData("ThirdPersonController3D")]
    [InlineData("VirtualCamera3D")]
    public void A_controller_class_draws_an_icon_of_its_own(string className)
    {
        Assert.Equal(className, EditorIcons.ForClass(className));
    }

    [Fact]
    public void An_icon_is_found_by_name_and_an_unknown_name_is_not()
    {
        Assert.True(EditorIcons.Has("Add"));
        Assert.False(EditorIcons.Has("NoSuchIcon"));
    }

    [Fact]
    public void A_themed_Lucide_icon_is_stroked_in_a_24_box()
    {
        var add = EditorIcons.Get("Add");

        Assert.Equal((24, 24), (add.Width, add.Height));
        Assert.All(add.Shapes, shape =>
        {
            Assert.Equal(IconShape.Themed, shape.Stroke);
            Assert.Equal(0u, shape.Fill);
            Assert.Equal((2d, PenLineCap.Round, PenLineJoin.Round, Matrix.Identity), (shape.StrokeWidth, shape.Cap, shape.Join, shape.Transform));
        });
    }

    [Fact]
    public void A_coloured_icon_keeps_its_stroke_colour()
    {
        Assert.All(EditorIcons.Get("Camera3D").Shapes, shape => Assert.Equal(0xFFFC7F7Fu, shape.Stroke));
    }

    [Fact]
    public void A_transform_reaches_the_shape_as_a_matrix()
    {
        var moved = All().SelectMany(pair => pair.Value.Shapes).First(shape => shape.Transform != Matrix.Identity);

        Assert.NotEqual(Matrix.Identity, moved.Transform);
    }

    [Fact]
    public void An_unknown_name_is_refused_with_the_name()
    {
        var error = Assert.Throws<ArgumentException>(() => EditorIcons.Get("NoSuchIcon"));

        Assert.Contains("NoSuchIcon", error.Message);
    }

    [Fact]
    public void Every_path_of_every_icon_parses()
    {
        UiThread.Run(() =>
        {
            foreach (var (name, drawing) in All())
            {
                foreach (var shape in drawing.Shapes)
                {
                    Assert.True(shape.Geometry.Bounds.Width > 0 || shape.Geometry.Bounds.Height > 0, name);
                }
            }
        });
    }

    [Fact]
    public void The_control_is_sixteen_square_and_draws_in_a_window()
    {
        UiThread.Run(() =>
        {
            var icon = new EditorIcon("Add");
            icon.Measure(new Size(100, 100));
            var window = new Window { Content = icon };
            window.Show();

            Assert.Equal(new Size(16, 16), icon.DesiredSize);
            window.Close();
        });
    }

    [Theory]
    [InlineData("Add", 48, 48, 0, 0, 48, 48)]
    [InlineData("GuiTabDropMark", 16, 16, 4, 0, 8, 16)]
    [InlineData("GuiTabDropMark", 32, 32, 8, 0, 16, 32)]
    public void An_icon_keeps_its_own_proportions_in_any_box(string name, double wide, double tall, double x, double y, double width, double height)
    {
        var drawn = new EditorIcon(name).DrawnIn(new Size(wide, tall));

        Assert.Equal(new Rect(x, y, width, height), drawn);
    }

    [Fact]
    public void An_icon_in_a_taller_row_stays_sixteen_square()
    {
        UiThread.Run(() =>
        {
            var icon = new EditorIcon("Add");
            var row = new StackPanel { Orientation = Orientation.Horizontal, Height = 24, Children = { icon } };
            var window = new Window { Content = row };
            window.Show();

            Assert.Equal(new Size(16, 16), icon.Bounds.Size);
            window.Close();
        });
    }

    [Fact]
    public void A_control_for_an_unknown_icon_is_refused_at_build()
    {
        Assert.Throws<ArgumentException>(() => new EditorIcon("NoSuchIcon"));
    }
}
