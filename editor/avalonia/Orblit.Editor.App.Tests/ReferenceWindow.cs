using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Headless;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.LogicalTree;
using Avalonia.VisualTree;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Tests;

/// <summary>The editor window at the size of the reference screen, and the helpers that measure it.</summary>
internal static class ReferenceWindow
{
    // The reference editor window, measured on a 3440 by 1279 screen.
    internal const double Width = 3440;
    internal const double Height = 1279;

    public static EditorWindow OpenAtReferenceSize() => OpenAtReferenceSize(new FakeScene());

    public static EditorWindow OpenAtReferenceSize(FakeScene scene, TimeProvider? time = null, bool? globalMenu = null, IGameLayer? layer = null)
    {
        var window = new EditorWindow(globalMenu, time) { Width = Width, Height = Height, LayerFor = _ => layer };
        // A headless window has no render tick, so a slide would stop half way and leave no box to pin.
        window.Center.SlideDrawer(false);
        window.Show();
        window.Load(scene);
        window.UpdateLayout();
        return window;
    }

    public static Rect BoxOf(Visual visual, Visual window) => new(visual.TranslatePoint(new Point(0, 0), window)!.Value, visual.Bounds.Size);

    public static void AssertBox(double x, double y, double width, double height, Rect actual)
    {
        Assert.Equal(new Rect(x, y, width, height), actual);
    }

    // Layout rounds to whole pixels, and a half or a third of a size is not one.
    /// <summary>The icon a tree row draws for its entry. The arrow in front of it is an icon too.</summary>
    public static EditorIcon RowIconOf(Visual item) =>
        item.GetVisualDescendants().OfType<EditorIcon>().First(icon => icon.FindAncestorOfType<ToggleButton>() is null);

    public static void Near(double expected, double actual) => Assert.InRange(actual, expected - 1, expected + 1);

    /// <summary>The text of every text block in the control, in order, such as a worded button's word and key.</summary>
    public static IEnumerable<string> Texts(Control control) => control.GetLogicalDescendants().OfType<TextBlock>().Select(text => text.Text ?? "");

    // Ticks the dock menu's "Move all tabs", so a move or a float from its map takes the whole group.
    public static void MoveAllTabs(DockTabs dock) =>
        ((MenuFlyout)dock.MenuButton.Flyout!).Items.OfType<MenuItem>().Single(item => AutomationProperties.GetName(item) == "Move all tabs").IsChecked = true;

    // Raises the click event only, so the handlers on it run and the control's own press code does not.
    public static void Click(Button button) => button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));

    // Duplicates the first entity under the root, which is an edit the file does not hold yet.
    public static void MakeAnEdit(EditorWindow window)
    {
        window.Outline.SelectedItem = window.Outline.ItemsSource!.Cast<OutlineNode>().Single().Children[0];
        Click(window.Tools.DuplicateButton);
    }

    // A real press and release, so the control runs its own click code and not only the handlers on the event.
    public static void ClickOn(Control control, EditorWindow window)
    {
        // The list of the header switcher is not in the window until it shows, so a press on a row or a mode in it raises the click only.
        if (control is Button hidden && TopLevel.GetTopLevel(hidden) is null)
        {
            Click(hidden);
            return;
        }

        var center = control.TranslatePoint(new Point(control.Bounds.Width / 2, control.Bounds.Height / 2), window)!.Value;
        window.MouseDown(center, MouseButton.Left);
        window.MouseUp(center, MouseButton.Left);
    }

    // Game is a place with no mode, so its control is the open button of its row in the switcher.
    public static Control TabOf(EditorWindow window, string label) =>
        label == TitleBar.Game ? window.Bar.Groups[(int)WorkspaceGroup.Game] : window.Bar.Tabs.Single(tab => tab.Label == label);

    /// <summary>Shows the list of the header switcher and lays it out, as a press on the switcher does.</summary>
    public static void OpenList(EditorWindow window)
    {
        window.Bar.Switcher.Flyout!.ShowAt(window.Bar.Switcher);
        window.UpdateLayout();
    }

    /// <summary>What the header switcher says: the place, and its mode when it has one.</summary>
    public static string PlaceOf(EditorWindow window) => string.Join(" ", Texts(window.Bar.Switcher)).Trim();

    // Every row of the file tree, parents before their children, including the rows of closed folders.
    public static FileNode[] FileNodes(EditorWindow window) => [.. Flatten((IEnumerable<FileNode>)window.Scenes.Tree.ItemsSource!)];

    // Selects the scene's row and presses Enter, as a user does to open it.
    public static void OpenScene(EditorWindow window, string path)
    {
        window.Scenes.Tree.SelectedItem = FileNodes(window).Single(node => node.Path == path);
        window.Scenes.Tree.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.Enter });
    }

    static IEnumerable<FileNode> Flatten(IEnumerable<FileNode> nodes) => nodes.SelectMany(node => Flatten(node.Children).Prepend(node));
}
