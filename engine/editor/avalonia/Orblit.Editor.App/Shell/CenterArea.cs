using Avalonia;
using Avalonia.Animation;
using Avalonia.Animation.Easings;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Reactive;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>What the window hands the middle column: the scene tabs, the 3D tools, the viewport, the bar and the command key.</summary>
internal sealed record CenterParts(Control Tabs, ViewportToolbar Toolbar, Control Viewport, BottomBar Bottom, KeyModifiers Command, FirstSteps Coach);

/// <summary>
/// The middle column. One island holds the scene tabs and the viewport, with the viewport's tools floating over it.
/// With no scene open, the middle says so and offers the next steps. The bottom bar is an island of its own. Its
/// panels open inside that island, above the bar, so the bar and the panel stay one surface that grows upward.
/// </summary>
internal sealed class CenterArea : Grid
{
    internal const double BottomBarHeight = 38;

    internal const double GapHeight = Gaps.Island;

    // The line between the drawer and the bar.
    internal const double DrawerEdge = 1;

    static readonly TimeSpan DrawerTime = TimeSpan.FromMilliseconds(160);

    readonly Dictionary<string, Control> _views = [];
    readonly Grid _stage = new() { RowDefinitions = new RowDefinitions($"{DockTabs.StripHeight},*") };
    readonly Grid _main = new();
    // Clipped, so a panel taller than the drawer shows only the part the drawer has opened.
    readonly Border _drawer = new() { Height = 0, ClipToBounds = true };

    public CenterArea(CenterParts parts)
    {
        var (tabs, toolbar, viewport, bottom, command, coach) = parts;
        Bar = bottom;
        FirstSteps = coach;
        RowDefinitions = new RowDefinitions("*,Auto");
        SceneTabs = new Border { BorderBrush = EditorBrushes.Line, BorderThickness = new Thickness(0, 0, 0, 1), Child = tabs };
        Toolbar = toolbar;
        Stage = new Border { Classes = { EditorTheme.Island }, Child = _stage };
        Overlay = new ViewportOverlay(toolbar.FrameButton) { IsVisible = false };
        Planar = new PlanarOverlay(toolbar.LockButton, toolbar.GroupButton, toolbar.SnapButton, command) { IsVisible = false };
        // The tools wrap before they would run under the view pill at the top right.
        Overlay.View.GetObservable(BoundsProperty).Subscribe(new AnonymousObserver<Rect>(box => toolbar.Tools.Margin = new Thickness(0, 0, box.Width + Gaps.Section, 0)));
        Output = new OutputPanel();
        Debugger = new DebuggerNote(command);
        NoScene = new NoScene(command) { IsVisible = false };
        // In the order of the bar's tabs.
        Panels =
        [
            Output,
            new NotePanel("Debugger", Debugger),
        ];
        Output.ErrorsAdded += bottom.AddErrors;
        bottom.PanelChanged += open =>
        {
            // A shut drawer keeps its last panel on show while it closes. The height watch below hides it.
            for (var at = 0; open >= 0 && at < Panels.Count; at++)
            {
                Panels[at].IsVisible = at == open;
            }

            _drawer.Height = open < 0 ? 0 : OutputPanel.PanelHeight + DrawerEdge;
        };
        _drawer.GetObservable(HeightProperty).Subscribe(new AnonymousObserver<double>(OnDrawerHeight));
        _main.Children.Add(viewport);
        _main.Children.Add(Overlay);
        _main.Children.Add(toolbar);
        _main.Children.Add(Planar);
        _main.Children.Add(coach);
        _main.Children.Add(NoScene);
        Place(_stage, SceneTabs, 0);
        Place(_stage, _main, 1);
        Place(this, Stage, 0);
        // Anchored to the bar, so the panel slides up out of it as the drawer opens and is clipped as it shuts.
        var panels = new Grid { Height = OutputPanel.PanelHeight, VerticalAlignment = Avalonia.Layout.VerticalAlignment.Bottom };
        foreach (var panel in Panels)
        {
            panel.IsVisible = false;
            panels.Children.Add(panel);
        }

        SlideDrawer(true);
        _drawer.BorderBrush = EditorBrushes.Line;
        _drawer.BorderThickness = new Thickness(0, 0, 0, DrawerEdge);
        _drawer.Child = panels;
        // The bar is as high as the island was, less the island's two edges.
        var dock = new Grid { RowDefinitions = new RowDefinitions($"Auto,{BottomBarHeight - 2}"), Children = { _drawer, bottom } };
        Grid.SetRow(bottom, 1);
        BottomBar = new Border { Classes = { EditorTheme.Island }, Margin = new Thickness(0, GapHeight, 0, 0), Child = dock };
        Place(this, BottomBar, 1);
    }

    /// <summary>The island that holds the scene tabs, the viewport and every other workspace's view.</summary>
    internal Border Stage { get; }

    internal Border SceneTabs { get; }

    /// <summary>The pills of the 3D tools over the viewport.</summary>
    internal Control Toolbar { get; }

    /// <summary>The island of the bar. Its panels open inside it, above the bar.</summary>
    internal Border BottomBar { get; }

    internal BottomBar Bar { get; }

    /// <summary>Sets whether the drawer slides open and shut. A window with no render tick turns it off.</summary>
    internal void SlideDrawer(bool slide) =>
        _drawer.Transitions = slide ? [new DoubleTransition { Property = HeightProperty, Duration = DrawerTime, Easing = new CubicEaseOut() }] : null;

    /// <summary>Above the bar inside its island, and hidden until the bar's Output button opens it.</summary>
    internal OutputPanel Output { get; }

    internal DebuggerNote Debugger { get; }

    /// <summary>The card of three first things to do, over the viewport until it is hidden.</summary>
    internal FirstSteps FirstSteps { get; }

    /// <summary>Covers the viewport while no scene is open.</summary>
    internal NoScene NoScene { get; }

    /// <summary>The panels the bar's tabs open, in the order of the tabs. One shows at a time.</summary>
    internal IReadOnlyList<Border> Panels { get; }

    /// <summary>Over the viewport, and hidden until a viewport is shown.</summary>
    internal ViewportOverlay Overlay { get; }

    /// <summary>The rulers and pills of the 2D tools over the viewport.</summary>
    internal PlanarOverlay Planar { get; }

    /// <summary>
    /// Adds a view that takes the place of the whole island, scene tabs and all, while its workspace is chosen. It
    /// brings islands of its own. It starts hidden.
    /// </summary>
    public void AddBareWorkspace(string name, Control view)
    {
        view.IsVisible = false;
        Place(this, view, 0);
        _views.Add(name, view);
    }

    /// <summary>
    /// Shows the viewport with the 3D tools for the spatial workspace, the viewport with the 2D tools for the planar
    /// one, and the view added under this name for any other.
    /// </summary>
    public void ShowWorkspace(string name)
    {
        var spatial = name == TitleBar.Spatial;
        var planar = name == TitleBar.Planar;
        Toolbar.IsVisible = spatial;
        Planar.IsVisible = planar;
        _main.IsVisible = spatial || planar;
        // An added view brings islands of its own and takes the place of this one.
        Stage.IsVisible = !_views.ContainsKey(name);
        foreach (var (key, view) in _views)
        {
            view.IsVisible = key == name;
        }
    }

    // A drawer of no height leaves its panel with the box it had when open, so it goes out of view as well.
    void OnDrawerHeight(double height)
    {
        _drawer.IsVisible = height > 0;
        if (height > 0)
        {
            return;
        }

        foreach (var panel in Panels)
        {
            panel.IsVisible = false;
        }
    }

    static void Place(Grid grid, Control child, int row)
    {
        SetRow(child, row);
        grid.Children.Add(child);
    }
}
