using Avalonia;
using Avalonia.Animation;
using Avalonia.Animation.Easings;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Media;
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

    // A drawer keeps room for its strip and a few lines, and leaves the stage at least this much height.
    const double LeastDrawer = 96;
    const double LeastStage = 240;

    // The strip of the island's top edge that takes the drag.
    const double GripHeight = 6;

    // The strip between the two views of the Both workspace that takes the drag, and the least width each view keeps.
    const double SplitterWidth = 8;

    /// <summary>The least width each view of the Both workspace keeps. The 3D tools need this much to stay whole.</summary>
    internal const double LeastSide = 256;

    /// <summary>The least width of the middle in the Both workspace: two views and the line between them.</summary>
    internal const double LeastBoth = (2 * LeastSide) + SplitterWidth;

    internal const double EvenRatio = 0.5;

    static readonly TimeSpan DrawerTime = TimeSpan.FromMilliseconds(160);

    readonly Dictionary<string, Control> _views = [];
    readonly Grid _stage = new() { RowDefinitions = new RowDefinitions($"{DockTabs.StripHeight},*") };
    // Two views and the line between them. Every layer spans all three, except in the Both workspace, which gives the
    // left to the 2D view and the right to the 3D view.
    readonly Grid _main = new() { ColumnDefinitions = new ColumnDefinitions($"*,{SplitterWidth},*") };
    readonly Control _viewport;
    // Clipped, so a panel taller than the drawer shows only the part the drawer has opened.
    readonly Border _drawer = new() { Height = 0, ClipToBounds = true };
    // The height of the open panel. The drawer is this and the line under it, and the user drags it.
    readonly Grid _panels = new() { Height = OutputPanel.PanelHeight, VerticalAlignment = Avalonia.Layout.VerticalAlignment.Bottom };
    readonly Border _grip = new() { Height = GripHeight, Background = Brushes.Transparent, Cursor = new Cursor(StandardCursorType.SizeNorthSouth), VerticalAlignment = Avalonia.Layout.VerticalAlignment.Top, IsVisible = false };
    readonly Border _splitter = new()
    {
        Background = Brushes.Transparent,
        Cursor = new Cursor(StandardCursorType.SizeWestEast),
        IsVisible = false,
    };
    // The share of the middle the 2D view wants. A narrow window fits it without forgetting it.
    double _ratio = EvenRatio;
    bool _splitting;
    bool _slides = true;
    // The pointer's height in this column and the panel's height where a drag of the grip began.
    (double At, double Height)? _grabbed;

    public CenterArea(CenterParts parts)
    {
        var (tabs, toolbar, viewport, bottom, command, coach) = parts;
        _viewport = viewport;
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
        Todo = new TodoPane();
        var todo = new NotePanel("Todo", Todo, Todo.RefreshButton);
        // The panel sits shut in the drawer, so a script edited meanwhile is read when the drawer opens it.
        todo.GetObservable(IsVisibleProperty).Subscribe(new AnonymousObserver<bool>(opens =>
        {
            if (opens)
            {
                Todo.Refresh();
            }
        }));
        NoScene = new NoScene(command) { IsVisible = false };
        // In the order of the bar's tabs.
        Panels =
        [
            Output,
            new NotePanel("Debugger", Debugger),
            todo,
        ];
        Output.ErrorsAdded += bottom.AddErrors;
        bottom.PanelChanged += open =>
        {
            // A shut drawer keeps its last panel on show while it closes. The height watch below hides it.
            for (var at = 0; open >= 0 && at < Panels.Count; at++)
            {
                Panels[at].IsVisible = at == open;
            }

            _drawer.Height = open < 0 ? 0 : _panels.Height + DrawerEdge;
        };
        _drawer.GetObservable(HeightProperty).Subscribe(new AnonymousObserver<double>(OnDrawerHeight));
        _main.Children.Add(viewport);
        _main.Children.Add(Side);
        _main.Children.Add(Overlay);
        _main.Children.Add(toolbar);
        _main.Children.Add(Planar);
        _main.Children.Add(coach);
        _main.Children.Add(NoScene);
        _main.Children.Add(_splitter);
        SetColumn(_splitter, 1);
        AttachSplitter();
        Grid.SetColumnSpan(coach, 3);
        Grid.SetColumnSpan(NoScene, 3);
        Split(false);
        Place(_stage, SceneTabs, 0);
        Place(_stage, _main, 1);
        Place(this, Stage, 0);
        // Anchored to the bar, so the panel slides up out of it as the drawer opens and is clipped as it shuts.
        foreach (var panel in Panels)
        {
            panel.IsVisible = false;
            _panels.Children.Add(panel);
        }

        SlideDrawer(true);
        _drawer.BorderBrush = EditorBrushes.Line;
        _drawer.BorderThickness = new Thickness(0, 0, 0, DrawerEdge);
        _drawer.Child = _panels;
        AttachGrip();
        // The bar is as high as the island was, less the island's two edges. The grip lies over the top of the drawer.
        var dock = new Grid { RowDefinitions = new RowDefinitions($"Auto,{BottomBarHeight - 2}"), Children = { _drawer, _grip, bottom } };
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
    internal void SlideDrawer(bool slide)
    {
        _slides = slide;
        _drawer.Transitions = slide ? [new DoubleTransition { Property = HeightProperty, Duration = DrawerTime, Easing = new CubicEaseOut() }] : null;
    }

    /// <summary>Above the bar inside its island, and hidden until the bar's Output button opens it.</summary>
    internal OutputPanel Output { get; }

    internal DebuggerNote Debugger { get; }

    internal TodoPane Todo { get; }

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

    /// <summary>Holds the 2D view in the left half while the Both workspace is chosen. The window puts it there.</summary>
    internal ContentControl Side { get; } = new() { IsVisible = false };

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
    /// one, both side by side for the Both workspace, and the view added under this name for any other.
    /// </summary>
    public void ShowWorkspace(string name)
    {
        var both = name == TitleBar.Both;
        var spatial = name == TitleBar.Spatial || both;
        var planar = name == TitleBar.Planar || both;
        Toolbar.IsVisible = spatial;
        Planar.IsVisible = planar;
        Side.IsVisible = _splitter.IsVisible = both;
        Split(both);
        _main.IsVisible = spatial || planar;
        // An added view brings islands of its own and takes the place of this one.
        Stage.IsVisible = !_views.ContainsKey(name);
        foreach (var (key, view) in _views)
        {
            view.IsVisible = key == name;
        }
    }

    // Side by side, the 3D view and its tools take the right column and the 2D tools the left. Alone, each fills all three.
    void Split(bool both)
    {
        foreach (var layer in new Control[] { _viewport, Overlay, Toolbar })
        {
            SetColumn(layer, both ? 2 : 0);
            SetColumnSpan(layer, both ? 1 : 3);
        }

        SetColumnSpan(Planar, both ? 1 : 3);
    }

    /// <summary>Raised when a drag of the line between the two views of the Both workspace ends. It gives the 2D view's share.</summary>
    internal event Action<double>? RatioChanged;

    /// <summary>The share of the middle the 2D view takes in the Both workspace, from 0 to 1.</summary>
    internal double Ratio => _ratio;

    /// <summary>Sets the share the 2D view takes. Each view keeps a least width, so a narrow window shows less than asked.</summary>
    internal void SetRatio(double ratio)
    {
        _ratio = double.IsFinite(ratio) ? Math.Clamp(ratio, 0, 1) : EvenRatio;
        FitColumns();
    }

    // The share shown. It leaves each view its least width, and halves a middle too narrow for two.
    double FittedRatio()
    {
        var width = ViewsWidth;
        var least = width > 2 * LeastSide ? LeastSide / width : EvenRatio;
        return Math.Clamp(_ratio, least, 1 - least);
    }

    void FitColumns()
    {
        var share = FittedRatio();
        _main.ColumnDefinitions[0].Width = new GridLength(share, GridUnitType.Star);
        _main.ColumnDefinitions[2].Width = new GridLength(1 - share, GridUnitType.Star);
    }

    // The room the two views share, which is the middle less the line between them.
    double ViewsWidth => _main.Bounds.Width - SplitterWidth;

    // The pointer holds the middle of the line. A drag sets the share, and the saved value waits for its end.
    void AttachSplitter()
    {
        _splitter.PointerPressed += (_, e) =>
        {
            if (!e.GetCurrentPoint(this).Properties.IsLeftButtonPressed)
            {
                return;
            }

            _splitting = true;
            e.Pointer.Capture(_splitter);
            e.Handled = true;
        };
        _splitter.PointerMoved += (_, e) =>
        {
            if (_splitting && ViewsWidth > 0)
            {
                _ratio = (e.GetPosition(_main).X - (SplitterWidth / 2)) / ViewsWidth;
                _ratio = FittedRatio();
                FitColumns();
            }
        };
        _splitter.PointerReleased += (_, e) => e.Pointer.Capture(null);
        _splitter.PointerCaptureLost += (_, _) =>
        {
            if (_splitting)
            {
                _splitting = false;
                RatioChanged?.Invoke(_ratio);
            }
        };
        _main.PropertyChanged += (_, e) =>
        {
            if (e.Property == BoundsProperty)
            {
                FitColumns();
            }
        };
    }

    // A drawer of no height leaves its panel with the box it had when open, so it goes out of view as well.
    void OnDrawerHeight(double height)
    {
        _drawer.IsVisible = _grip.IsVisible = height > 0;
        if (height > 0)
        {
            return;
        }

        foreach (var panel in Panels)
        {
            panel.IsVisible = false;
        }
    }

    // Dragging the top edge of the open drawer sets the panel's height. No slide runs during the drag, as it would trail
    // the pointer. The window's size can leave the panel too tall, so a new size fits it again.
    void AttachGrip()
    {
        _grip.PointerPressed += (_, e) =>
        {
            if (!e.GetCurrentPoint(this).Properties.IsLeftButtonPressed)
            {
                return;
            }

            _grabbed = (e.GetPosition(this).Y, _panels.Height);
            _drawer.Transitions = null;
            e.Pointer.Capture(_grip);
            e.Handled = true;
        };
        _grip.PointerMoved += (_, e) =>
        {
            // The island grows upward, so a pointer that moves up makes the panel taller.
            if (_grabbed is { } from)
            {
                SetPanelHeight(from.Height + from.At - e.GetPosition(this).Y);
            }
        };
        _grip.PointerReleased += (_, e) => e.Pointer.Capture(null);
        _grip.PointerCaptureLost += (_, _) =>
        {
            _grabbed = null;
            SlideDrawer(_slides);
        };
        PropertyChanged += (_, e) =>
        {
            if (e.Property == BoundsProperty)
            {
                SetPanelHeight(_panels.Height);
            }
        };
    }

    void SetPanelHeight(double height)
    {
        var most = Math.Max(LeastDrawer, Bounds.Height - BottomBarHeight - GapHeight - DrawerEdge - LeastStage);
        _panels.Height = Math.Clamp(height, LeastDrawer, most);
        if (_drawer.Height > 0)
        {
            _drawer.Height = _panels.Height + DrawerEdge;
        }
    }

    static void Place(Grid grid, Control child, int row)
    {
        SetRow(child, row);
        grid.Children.Add(child);
    }
}
