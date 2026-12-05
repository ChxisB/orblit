using Avalonia;
using Orblit.Editor.App;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.Live;

// The Both workspace step. It runs after the 2D step, which leaves planar.oscn open with its green and blue boxes.
internal sealed partial class EditorRun
{
    const double DraggedShare = 0.35;
    const double LineGrab = 4;

    ViewportControl Side => (ViewportControl)window.Center.Side.Content!;

    async Task ShowsBoth()
    {
        await Go("Both");
        await Wait(() => window.Center.Side.Content is ViewportControl { Frame: not null } && Viewport.Frame is not null, "both views to hold a frame");
        await Settle();
        Expect(FrameHas(Side, (r, g, b) => g > 200 && r < 80 && b < 80) && FrameHas(Side, (r, g, b) => b > 200 && r < 80 && g < 80), "the 2D view holds no green box and no blue box");
        Expect(window.Toolbar.IsEffectivelyVisible, "the 3D toolbar is out of the Both workspace");
        Expect(Side.Bounds.Width >= CenterArea.LeastSide && Viewport.Bounds.Width >= CenterArea.LeastSide, $"the views are {Side.Bounds.Width} and {Viewport.Bounds.Width} wide");
        Shots.Save(window, Path.Combine(output, "both.png"));

        var level = engine.Outline()!;
        var left = level.Children.Single(node => node.Name == "Left").Handle;
        var pivot = engine.PlanarPivotOf(left)!.Value;
        await _input.Click(window, InWindow(Side, Local(Side, pivot)));
        Expect(window.Outline.SelectedItem is OutlineNode { Name: "Left" }, $"a click on a pivot in the 2D view selected {(window.Outline.SelectedItem as OutlineNode)?.Name ?? "nothing"}");

        await DragTheLine();
        await Go("3D");
        await Wait(() => window.Center.Side.Content is null, "the 2D view to go");
        await Go("Both");
        await Wait(() => window.Center.Side.Content is ViewportControl { Frame: not null }, "the 2D view to come back");
        await Settle();
        Expect(Math.Abs(window.Center.Ratio - DraggedShare) < 0.01, $"the split came back as {window.Center.Ratio}, not {DraggedShare}");
        await Go("3D");
    }

    // The line sits just right of the 2D view. The drag ends at the point where the share would be 0.35.
    async Task DragTheLine()
    {
        var total = Side.Bounds.Width + Viewport.Bounds.Width;
        var origin = Side.TranslatePoint(default, window)!.Value;
        var before = Side.Frame!.Size;
        var edge = new Point(origin.X + Side.Bounds.Width + LineGrab, origin.Y + (Side.Bounds.Height / 2));
        await _input.Drag(window, edge, edge.WithX(origin.X + (total * DraggedShare) + LineGrab));
        await Settle();
        Expect(Math.Abs(window.Center.Ratio - DraggedShare) < 0.01, $"the split is {window.Center.Ratio} after a drag to {DraggedShare}");
        Expect(Math.Abs(Side.Bounds.Width - (total * DraggedShare)) < 2, $"the 2D view is {Side.Bounds.Width} wide, not {total * DraggedShare}");
        await Wait(() => Side.Frame!.Size != before, "the 2D frame to follow the new width");
        Expect(FrameHas(Side, (r, g, b) => g > 200 && r < 80 && b < 80), "the 2D view lost its green box after the drag");
        var kept = new EditorSettings(Path.Combine(output, EditorSettings.FileName)).BothSplit();
        Expect(Math.Abs(kept - DraggedShare) < 0.01, $"the settings file holds {kept}");
        Shots.Save(window, Path.Combine(output, "both-dragged.png"));
    }
}
