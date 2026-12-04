using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Reactive;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>What the window hands the middle column: the scene tabs, the 3D tools, the viewport, the bar and the command key.</summary>
internal sealed record CenterParts(Control Tabs, ViewportToolbar Toolbar, Control Viewport, BottomBar Bottom, KeyModifiers Command, FirstSteps Coach);

/// <summary>
/// The middle column. One island holds the scene tabs and the viewport, with the viewport's tools floating over it.
/// With no scene open, the middle says so and offers the next steps. The bar's panels open under it one at a time,
/// and the bottom bar is an island of its own.
/// </summary>
internal sealed class CenterArea : Grid
{
    internal const double BottomBarHeight = 38;

    internal const double GapHeight = Gaps.Island;

    readonly Dictionary<string, Control> _views = [];
    readonly Grid _stage = new() { RowDefinitions = new RowDefinitions($"{DockTabs.StripHeight},*") };
    readonly Grid _main = new();

    public CenterArea(CenterParts parts)
    {
        var (tabs, toolbar, viewport, bottom, command, coach) = parts;
        FirstSteps = coach;
        RowDefinitions = new RowDefinitions($"*,Auto,{GapHeight},{BottomBarHeight}");
        SceneTabs = new Border { BorderBrush = EditorBrushes.Line, BorderThickness = new Thickness(0, 0, 0, 1), Child = tabs };
        Toolbar = toolbar;
        Stage = new Border { Classes = { EditorTheme.Island }, Child = _stage };
        BottomBar = new Border { Classes = { EditorTheme.Island }, Child = bottom };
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
            for (var at = 0; at < Panels.Count; at++)
            {
                Panels[at].IsVisible = at == open;
            }
        };
        _main.Children.Add(viewport);
        _main.Children.Add(Overlay);
        _main.Children.Add(toolbar);
        _main.Children.Add(Planar);
        _main.Children.Add(coach);
        _main.Children.Add(NoScene);
        Place(_stage, SceneTabs, 0);
        Place(_stage, _main, 1);
        Place(this, Stage, 0);
        foreach (var panel in Panels)
        {
            panel.IsVisible = false;
            panel.Margin = new Thickness(0, GapHeight, 0, 0);
            Place(this, panel, 1);
        }

        Place(this, BottomBar, 3);
    }

    /// <summary>The island that holds the scene tabs, the viewport and every other workspace's view.</summary>
    internal Border Stage { get; }

    internal Border SceneTabs { get; }

    /// <summary>The pills of the 3D tools over the viewport.</summary>
    internal Control Toolbar { get; }

    internal Border BottomBar { get; }

    /// <summary>Between the viewport and the bar, and hidden until the bar's Output button opens it.</summary>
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

    static void Place(Grid grid, Control child, int row)
    {
        SetRow(child, row);
        grid.Children.Add(child);
    }
}
