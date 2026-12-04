using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>
/// A card over the viewport with the three first things to do: click a thing, drag an arrow, press Play. Its cross
/// hides it for good, and the choice is kept in the editor's settings so it does not return.
/// </summary>
internal sealed class FirstSteps : Border
{
    internal const string Title = "First steps";
    internal const double CardWidth = 264;

    // Below the tools at the top left of both views, and clear of the 2D view's left ruler. The bottom left holds
    // the 3D view's chip for the chosen thing, so the card does not go there.
    const double ToolsClearance = 80;

    static readonly string[] s_steps = ["Click a thing in the list.", "Drag an arrow to move it.", "Press Play to run your game."];

    readonly EditorSettings _settings;
    bool _hidden;

    public FirstSteps(EditorSettings settings)
    {
        _settings = settings;
        _hidden = settings.FirstStepsHidden();
        CloseButton = Parts.Dress(new Button(), "Close", new HoverCard("Hide first steps", "It stays hidden the next time you open the editor."));
        CloseButton.Margin = new Thickness(0, -Gaps.Tight, -Gaps.Tight, -Gaps.Tight);
        CloseButton.Click += (_, _) => Hide();
        var head = new DockPanel { Children = { CloseButton, new TextBlock { Text = Title, FontSize = 15, FontWeight = FontWeight.SemiBold, VerticalAlignment = VerticalAlignment.Center } } };
        DockPanel.SetDock(CloseButton, Dock.Right);
        var steps = new StackPanel { Spacing = Gaps.Item + Gaps.Joined };
        for (var at = 0; at < s_steps.Length; at++)
        {
            steps.Children.Add(Step(at + 1, s_steps[at]));
        }

        Width = CardWidth;
        Padding = new Thickness(Gaps.Dialog);
        Background = EditorBrushes.Popover;
        BorderBrush = EditorBrushes.Line;
        BorderThickness = new Thickness(1);
        CornerRadius = EditorTheme.PopoverCorners;
        BoxShadow = BoxShadows.Parse("0 12 32 0 #73000000");
        HorizontalAlignment = HorizontalAlignment.Left;
        VerticalAlignment = VerticalAlignment.Top;
        Margin = new Thickness(Gaps.Section, ToolsClearance, 0, 0);
        Child = new StackPanel { Spacing = Gaps.Group, Children = { head, steps } };
        IsVisible = false;
    }

    internal Button CloseButton { get; }

    /// <summary>Shows the card while a scene is open and the card has not been hidden.</summary>
    internal void Show(bool sceneOpen) => IsVisible = sceneOpen && !_hidden;

    void Hide()
    {
        _hidden = true;
        IsVisible = false;
        try
        {
            _settings.HideFirstSteps();
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            // The card stays hidden for this session and shows again next time, which costs nothing.
        }
    }

    static StackPanel Step(int number, string words)
    {
        var mark = new Border
        {
            Width = 22,
            Height = 22,
            CornerRadius = new CornerRadius(11),
            Background = EditorBrushes.AccentSoft,
            VerticalAlignment = VerticalAlignment.Top,
            Child = new TextBlock { Text = number.ToString(System.Globalization.CultureInfo.InvariantCulture), FontSize = 12, FontWeight = FontWeight.SemiBold, Foreground = EditorBrushes.AccentText, HorizontalAlignment = HorizontalAlignment.Center, VerticalAlignment = VerticalAlignment.Center },
        };
        return new StackPanel { Orientation = Orientation.Horizontal, Spacing = Gaps.Item + Gaps.Joined, Children = { mark, new TextBlock { Text = words, TextWrapping = TextWrapping.Wrap, MaxWidth = CardWidth - 2 * Gaps.Dialog - 22 - Gaps.Item - Gaps.Joined, VerticalAlignment = VerticalAlignment.Center } } };
    }
}
