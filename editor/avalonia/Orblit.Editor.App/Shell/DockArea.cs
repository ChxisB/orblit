using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Threading;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>
/// The body under the title bar: the middle, with groups of panels in four places round it. A group moves and floats
/// here, a panel moves from group to group, and the two sides hide together. The groups it is made with, and their
/// tabs and places, are the layout Reset gives back.
/// </summary>
internal sealed class DockArea : Grid
{
    public static readonly StyledProperty<bool> LockedProperty = AvaloniaProperty.Register<DockArea, bool>(nameof(Locked));

    readonly List<DockTabs> _groups;
    readonly (DockTabs Group, DockTab[] Tabs, DockSlot Slot)[] _homes;
    readonly Dictionary<DockTabs, Window> _floats = [];
    readonly Dictionary<DockSlot, Border> _places = Enum.GetValues<DockSlot>().ToDictionary(slot => slot, _ => new Border());
    readonly SideColumns _columns = new();
    // Whether the user hid the sides. A workspace that starts with them hidden has its own answer while it shows.
    bool _usersHidden;
    bool? _workspaceHidden;

    public DockArea(Control center, params DockTabs[] groups)
    {
        _groups = [.. groups];
        _homes = [.. groups.Select(group => (group, group.Tabs.ToArray(), group.Slot))];
        Middle = center;
        Margin = new Thickness(Gaps.Island, 0, Gaps.Island, Gaps.Island);
        Left = new DockSide(_places[DockSlot.UpperLeft], _places[DockSlot.LowerLeft]);
        Right = new DockSide(_places[DockSlot.UpperRight], _places[DockSlot.LowerRight]);
        Control[] columns = [Left, Left.Splitter, center, Right.Splitter, Right];
        for (var i = 0; i < columns.Length; i++)
        {
            SetColumn(columns[i], i);
            _columns.Children.Add(columns[i]);
        }

        Children.Add(_columns);
        foreach (var tab in groups.SelectMany(group => group.Tabs))
        {
            TabDrag.Follow(tab, this);
        }

        Wire();
        Refresh();
    }

    /// <summary>Raised with what just happened, for the status line.</summary>
    public event Action<string>? Said;

    /// <summary>
    /// Raised after anything the layout keeps may have changed: a group moves, floats or locks, a tab is picked or
    /// hidden, the sides hide or show, or a splitter is let go. A move can raise it before it is whole.
    /// </summary>
    public event Action? Changed;

    /// <summary>Raised with a key pressed in a floating panel's window.</summary>
    public event Action<Window, KeyEventArgs>? FloatKeyDown;

    /// <summary>Every panel, with the place it starts in.</summary>
    internal IReadOnlyList<(string Title, DockSlot Home)> Panels =>
        [.. _homes.SelectMany(home => home.Tabs.Select(tab => (tab.Page.Title, home.Slot)))];

    internal DockSide Left { get; }

    internal DockSide Right { get; }

    internal Control Middle { get; }

    /// <summary>While true, no panel drags, moves or resizes. Closing a window and hiding panels or tabs still work.</summary>
    internal bool Locked
    {
        get => GetValue(LockedProperty);
        set => SetValue(LockedProperty, value);
    }

    /// <summary>Says why a drag does nothing while the layout is locked.</summary>
    internal void Refuse() => Said?.Invoke("The layout is locked. Unlock it in View or a panel's menu.");

    /// <summary>The narrowest the middle may get, as what it shows needs.</summary>
    internal double LeastMiddle
    {
        set => _columns.LeastMiddle = value;
    }

    /// <summary>While true, neither side shows. Floating panels stay.</summary>
    internal bool PanelsHidden
    {
        get => _workspaceHidden ?? _usersHidden;
        set
        {
            if (_workspaceHidden is null)
            {
                _usersHidden = value;
            }
            else
            {
                _workspaceHidden = value;
            }

            Refresh();
        }
    }

    /// <summary>Starts a workspace with the sides hidden, or gives back what the user had.</summary>
    internal void UseWorkspaceHides(bool hides)
    {
        _workspaceHidden = hides ? true : null;
        Refresh();
    }

    /// <summary>The group that holds the panel with this title now.</summary>
    internal DockTabs GroupOf(string title) => TabOf(title).Owner;

    /// <summary>Whether the panel with this title shows. Unlike its group's answer, this holds while a layout moves it between groups.</summary>
    internal bool IsShown(string title) => TabOf(title).IsVisible;

    /// <summary>Brings the panel with this title into view.</summary>
    internal void Show(string title)
    {
        var tab = TabOf(title);
        if (!tab.IsVisible)
        {
            tab.Owner.Toggle(tab);
        }

        tab.Owner.Select(tab);
        Uncover(tab.Owner);
    }

    /// <summary>Shows or hides a panel's tab. A tab turned on comes into view.</summary>
    internal void ToggleTab(string title)
    {
        var group = GroupOf(title);
        group.ToggleTab(title);
        if (group.IsShown(title))
        {
            Uncover(group);
        }
    }

    /// <summary>Whether the panel's tab shows, now and after each change.</summary>
    internal IObservable<bool> Shown(string title) => GroupOf(title).Shown(title);

    /// <summary>Carries out the drop of a dragged tab.</summary>
    /// <param name="tab">The tab dropped.</param>
    /// <param name="target">Where it goes.</param>
    /// <param name="at">The pointer on the screen, where a new window starts.</param>
    internal void Drop(DockTab tab, DropTarget target, PixelPoint at)
    {
        switch (target)
        {
            case DropTarget.Join join:
                Join(tab, join.Group);
                break;
            case DropTarget.Place place:
                Place(tab, place.Slot);
                break;
            default:
                FloatOut(tab, at);
                break;
        }
    }

    /// <summary>The layout as it is now, to save. Hidden sides are not part of it.</summary>
    internal SavedLayout Capture() => new()
    {
        Groups = [.. _groups.Select(group => new SavedGroup(group.Slot, group.Titles, SpotOf(group)))],
        Chosen = [.. _groups.Select(group => group.Chosen.Title)],
        Hidden = [.. _groups.SelectMany(group => group.Titles.Where(title => !group.IsShown(title)))],
        Locked = Locked,
        LeftWidth = Math.Round(_columns.Asked(Left)),
        RightWidth = Math.Round(_columns.Asked(Right)),
        LeftSplit = Math.Round(Left.Split, 3),
        RightSplit = Math.Round(Right.Split, 3),
    };

    /// <summary>
    /// Lays out a saved layout over the one the area started with. Its windows wait for <see cref="ShowFloats"/>.
    /// </summary>
    internal void Apply(SavedLayout layout)
    {
        // The sizes go first, as a side that empties on the way keeps the size it had.
        Resize(Left, layout.LeftWidth, layout.LeftSplit);
        Resize(Right, layout.RightWidth, layout.RightSplit);
        var taken = new HashSet<DockTabs>();
        foreach (var saved in layout.Groups)
        {
            Regroup(saved, taken);
        }

        _groups.RemoveAll(group => group.Tabs.Count == 0);
        foreach (var tab in layout.Hidden.Select(TabOf))
        {
            tab.Owner.Toggle(tab);
        }

        foreach (var tab in layout.Chosen.Select(TabOf).Where(tab => tab.IsVisible))
        {
            tab.Owner.Select(tab);
        }

        Locked = layout.Locked;
        Refresh();
        foreach (var (group, window) in _floats)
        {
            window.Content = group;
        }
    }

    /// <summary>Shows the windows a saved layout made, once the editor's own window is up, each on a screen.</summary>
    internal void ShowFloats()
    {
        var editor = (Window)TopLevel.GetTopLevel(this)!;
        var screens = editor.Screens.All.Select(screen => screen.WorkingArea).ToList();
        foreach (var window in _floats.Values.Where(window => !window.IsVisible))
        {
            window.Position = SavedLayout.OnScreen(window.Position, screens, editor.Position);
            window.Show(editor);
        }
    }

    internal bool IsFloating(DockTabs group) => _floats.ContainsKey(group);

    /// <summary>The group whose window is under this point of the screen, if any.</summary>
    internal DockTabs? FloatingAt(PixelPoint screen) =>
        _floats.FirstOrDefault(each => new Rect(each.Value.ClientSize).Contains(each.Value.PointToClient(screen))).Key;

    /// <summary>The docked group shown under this point of the area, if any.</summary>
    internal DockTabs? ShownGroupAt(Point at) =>
        _groups.FirstOrDefault(group => !IsFloating(group) && group.IsEffectivelyVisible && Box(group).Contains(at));

    /// <summary>Whether a group would still sit in a place once this tab has left where it is.</summary>
    internal bool IsTaken(DockSlot slot, DockTab tab) =>
        _groups.Any(group => group.Slot == slot && !IsFloating(group) && !(group == tab.Owner && group.Tabs.Count == 1));

    /// <summary>Where a control of the area sits in it.</summary>
    internal Rect Box(Control control) => new(control.TranslatePoint(default, this)!.Value, control.Bounds.Size);

    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change)
    {
        base.OnPropertyChanged(change);
        if (change.Property == LockedProperty)
        {
            ApplyLock();
        }
    }

    // shortcut: the system still moves a floating window by its title bar while locked. Take the title bar's drag away
    // if that matters.
    void ApplyLock()
    {
        Left.Locked = Right.Locked = Locked;
        foreach (var window in _floats.Values)
        {
            window.CanResize = !Locked;
        }

        Refresh();
        Said?.Invoke(Locked ? "Locked the layout. Panels stay where they are." : "Unlocked the layout. Panels can move again.");
    }

    DockTab TabOf(string title) => _homes.SelectMany(home => home.Tabs).Single(tab => tab.Page.Title == title);

    void Wire()
    {
        foreach (var side in new[] { Left, Right })
        {
            side.Resized += () => Changed?.Invoke();
        }

        foreach (var group in _groups)
        {
            Wire(group);
        }
    }

    void Wire(DockTabs group)
    {
        group.MoveRequested += to => MoveFromMenu(group, to);
        group.FloatRequested += () => FloatFromMenu(group);
        group.ResetRequested += Reset;
        group.LockRequested += () => Locked = !Locked;
        group.TabsChanged += () =>
        {
            Changed?.Invoke();
            // Settled once the move or menu that changed the tabs has ended.
            Dispatcher.UIThread.Post(() => Settle(group));
        };
        group.PropertyChanged += (_, e) =>
        {
            if (e.Property == IsVisibleProperty)
            {
                Refresh();
            }
        };
    }

    // A window takes its name from the group's tabs, and one with none to show closes.
    void Settle(DockTabs group)
    {
        if (!group.IsVisible && _floats.TryGetValue(group, out var window))
        {
            window.Close();
        }
        else if (IsFloating(group))
        {
            Refresh();
        }
    }

    // Puts each group in its place, then lays out the sides.
    void Refresh()
    {
        // Every place lets go before any takes a group, as a control has one parent.
        foreach (var (slot, place) in _places)
        {
            if (place.Child != Docked(slot))
            {
                place.Child = null;
            }
        }

        foreach (var (slot, place) in _places)
        {
            place.Child ??= Docked(slot);
        }

        var taken = _groups.Select(group => group.Slot).ToHashSet();
        foreach (var group in _groups)
        {
            // A floating group whose home is taken has no place to trade, so a move makes the two one.
            group.ShowPlaces(taken, Locked, IsFloating(group) && Docked(group.Slot) is not null);
        }

        foreach (var (group, window) in _floats)
        {
            window.Title = group.Title;
        }

        Left.Show(Showing(DockSlot.UpperLeft), Showing(DockSlot.LowerLeft));
        Right.Show(Showing(DockSlot.UpperRight), Showing(DockSlot.LowerRight));
        Changed?.Invoke();
    }

    DockTabs? Docked(DockSlot slot, DockTabs? except = null) =>
        _groups.FirstOrDefault(group => group.Slot == slot && group != except && !IsFloating(group));

    // A group with every tab hidden takes no room, and no group does while the sides hide.
    DockTabs? Showing(DockSlot slot) => !PanelsHidden && Docked(slot) is { IsVisible: true } group ? group : null;

    void Uncover(DockTabs group)
    {
        if (_floats.TryGetValue(group, out var window))
        {
            window.Activate();
        }
        else
        {
            PanelsHidden = false;
        }
    }

    void Reset()
    {
        foreach (var floating in _floats.Keys.ToList())
        {
            Detach(floating);
        }

        foreach (var (group, tabs, slot) in _homes)
        {
            foreach (var tab in tabs)
            {
                tab.Owner.Remove(tab);
                group.Add(tab);
            }

            group.Slot = slot;
            group.ShowAllTabs();
            group.Select(tabs[0]);
        }

        _groups.Clear();
        _groups.AddRange(_homes.Select(home => home.Group));
        _usersHidden = false;
        PanelsHidden = false;
        // Both sides are open now, so each can take its first width.
        Resize(Left, SideColumns.LeftStart, 0.5);
        Resize(Right, SideColumns.RightStart, 0.5);
        Said?.Invoke("Reset the layout. Every dock is back in its place with all its tabs.");
    }

    // A floating group docks before it moves. A group sent to a taken place trades with the group there, and a floating
    // group that held the place comes back to the one traded for it. With nothing to trade, the two become one.
    void Move(DockTabs group, DockSlot to)
    {
        var from = group.Slot;
        Detach(group);
        if (Docked(to, group) is { } there)
        {
            if (Docked(from, group) is not null)
            {
                var moved = group.Chosen.Title;
                Merge(group, there);
                PanelsHidden = false;
                Said?.Invoke($"Moved {moved} in with {there.Title}.");
                return;
            }

            there.Slot = from;
        }

        foreach (var floating in _floats.Keys.Where(each => each.Slot == to))
        {
            floating.Slot = from;
        }

        group.Slot = to;
        PanelsHidden = false;
        Said?.Invoke($"Moved {group.Title} to the {to.Label().ToLowerInvariant()}.");
    }

    // The menu moves the tab on show, and the whole group when its tick says so or the tab is all it holds.
    void MoveFromMenu(DockTabs group, DockSlot to)
    {
        var tab = group.ChosenTab;
        if (group.MovesGroup)
        {
            Move(group, to);
        }
        else if (Docked(to) is { } there && IsTaken(to, tab))
        {
            Join(tab, there);
        }
        else
        {
            Place(tab, to);
        }
    }

    void FloatFromMenu(DockTabs group)
    {
        if (group.MovesGroup)
        {
            Float(group);
        }
        else
        {
            FloatOut(group.ChosenTab, group.PointToScreen(new Point(-Gaps.Item, -Gaps.Item)));
        }
    }

    void Join(DockTab tab, DockTabs into)
    {
        var from = tab.Owner;
        from.Remove(tab);
        into.Add(tab);
        into.Select(tab);
        if (from.Tabs.Count == 0)
        {
            Detach(from);
            _groups.Remove(from);
        }

        Uncover(into);
        Refresh();
        Said?.Invoke($"Moved {tab.Page.Title} in with {into.Title}.");
    }

    // The group in the place moves to the other place of the side, and the tab takes the one it asked for.
    void Place(DockTab tab, DockSlot slot)
    {
        var group = Alone(tab);
        Detach(group);
        if (Docked(slot, group) is { } there)
        {
            there.Slot = slot.Sibling();
        }

        group.Slot = slot;
        group.Select(tab);
        PanelsHidden = false;
        Said?.Invoke($"Moved {tab.Page.Title} to the {slot.Label().ToLowerInvariant()}.");
    }

    void FloatOut(DockTab tab, PixelPoint at)
    {
        var size = tab.Owner.Bounds.Size;
        OpenWindow(Alone(tab), size, at);
    }

    // The tab's group when it is the only one there, or a new group for it.
    DockTabs Alone(DockTab tab)
    {
        var from = tab.Owner;
        if (from.Tabs.Count == 1)
        {
            return from;
        }

        from.Remove(tab);
        var group = NewGroup();
        group.Slot = from.Slot;
        group.Add(tab);
        return group;
    }

    DockTabs NewGroup()
    {
        var group = new DockTabs();
        Wire(group);
        _groups.Add(group);
        return group;
    }

    void Resize(DockSide side, double? width, double? split)
    {
        if (width is { } across)
        {
            _columns.Ask(side, across);
        }

        if (split is { } share)
        {
            side.Split = share;
        }
    }

    // A saved group takes the group its first panel is in, unless another saved group has taken that one.
    void Regroup(SavedGroup saved, HashSet<DockTabs> taken)
    {
        var tabs = saved.Titles.Select(TabOf).ToList();
        var group = taken.Add(tabs[0].Owner) ? tabs[0].Owner : NewGroup();
        taken.Add(group);
        foreach (var tab in tabs)
        {
            tab.Owner.Remove(tab);
            group.Add(tab);
        }

        group.Slot = saved.Slot;
        if (saved.Window is { } spot)
        {
            MakeWindow(group, spot);
        }
    }

    FloatSpot? SpotOf(DockTabs group) =>
        _floats.TryGetValue(group, out var window) ? new FloatSpot(window.Position, new Size(window.Width, window.Height)) : null;

    // Every tab of one group moves into another, with the chosen one still chosen. The empty group goes.
    void Merge(DockTabs from, DockTabs into)
    {
        var chosen = from.Tabs[from.SelectedIndex];
        foreach (var tab in from.Tabs.ToList())
        {
            from.Remove(tab);
            into.Add(tab);
        }

        if (chosen.IsVisible)
        {
            into.Select(chosen);
        }

        _groups.Remove(from);
    }

    // Takes a group out of its window without putting it back, for a caller that places it.
    void Detach(DockTabs group)
    {
        if (_floats.Remove(group, out var window))
        {
            window.Content = null;
            group.Floats = false;
            window.Close();
        }
    }

    // A window that closes puts its group back, in with the group that has taken its place meanwhile.
    void PutBack(DockTabs group)
    {
        if (Docked(group.Slot, group) is { } there)
        {
            Merge(group, there);
        }

        PanelsHidden = false;
    }

    void Float(DockTabs group)
    {
        // The window is larger than the group by its edge, and starts that far up and left, so the group stays put.
        OpenWindow(group, group.Bounds.Size, group.PointToScreen(new Point(-Gaps.Item, -Gaps.Item)));
    }

    void OpenWindow(DockTabs group, Size size, PixelPoint at)
    {
        var edges = new Size(2 * Gaps.Item, 2 * Gaps.Item);
        var window = MakeWindow(group, new FloatSpot(at, new Size(size.Width + edges.Width, size.Height + edges.Height)));
        Refresh();
        window.Content = group;
        // The area is in the editor's window while its groups can be asked to float.
        window.Show((Window)TopLevel.GetTopLevel(this)!);
        Said?.Invoke($"{group.Title} is in a window of its own. Close it to put it back.");
    }

    // A window for the group, not yet shown and without the group in it, as the group may still sit in a place.
    Window MakeWindow(DockTabs group, FloatSpot spot)
    {
        var window = new Window
        {
            Title = group.Title,
            Width = spot.Size.Width,
            Height = spot.Size.Height,
            Padding = new Thickness(Gaps.Item),
            ShowInTaskbar = false,
            CanResize = !Locked,
            WindowStartupLocation = WindowStartupLocation.Manual,
            Position = spot.At,
        };
        // shortcut: moving or resizing the window is saved at the next change or on close. Raise Changed on both if
        // losing it to a crash matters.
        window.KeyDown += (_, e) => FloatKeyDown?.Invoke(window, e);
        window.Closed += (_, _) =>
        {
            // A window that Detach closed holds nothing any more.
            if (_floats.GetValueOrDefault(group) == window)
            {
                _floats.Remove(group);
                window.Content = null;
                group.Floats = false;
                PutBack(group);
            }
        };
        _floats[group] = window;
        group.Floats = true;
        return window;
    }
}
