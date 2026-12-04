using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>
/// The row under the header that picks a mode of the workspace group: 2D or 3D under World, Visual or Code under
/// Logic. Game has no modes, so the row folds away.
/// </summary>
internal sealed class SubBar : Border
{
    readonly Border _world;
    readonly Border _logic;

    public SubBar(IEnumerable<WorkspaceTab> world, IEnumerable<WorkspaceTab> logic)
    {
        _world = Parts.TabGroup(world);
        _logic = Parts.TabGroup(logic);
        HorizontalAlignment = HorizontalAlignment.Center;
        Margin = new Thickness(0, 0, 0, Gaps.Island);
        Child = new Panel { Children = { _world, _logic } };
    }

    /// <summary>Shows the modes of the group, or nothing for a group that has none.</summary>
    internal void Show(WorkspaceGroup group)
    {
        _world.IsVisible = group == WorkspaceGroup.World;
        _logic.IsVisible = group == WorkspaceGroup.Logic;
        IsVisible = group != WorkspaceGroup.Game;
    }
}
