using Avalonia.Media;

namespace Orblit.Editor.App.Theme;

/// <summary>
/// The editor's icons by name. Most are Lucide icons from <c>EditorIcons.Lucide.g.cs</c>. The drawn
/// icons that have no Lucide stand-in are in <c>EditorIcons.g.cs</c>.
/// </summary>
internal static partial class EditorIcons
{
    static IconShape Stroked(string path, uint tint) =>
        new(path) { Stroke = tint, StrokeWidth = 2, Cap = PenLineCap.Round, Join = PenLineJoin.Round };

    static IconShape Filled(string path, uint tint) => new(path) { Fill = tint };

    public static bool Has(string name) => s_lucide.ContainsKey(name) || s_icons.ContainsKey(name);

    /// <summary>The icon a class draws. A class with no icon of its own draws the one of Entity.</summary>
    public static string ForClass(string className) => Has(className) ? className : "Entity";

    public static IconDrawing Get(string name) =>
        s_lucide.TryGetValue(name, out var drawing) || s_icons.TryGetValue(name, out drawing)
            ? drawing
            : throw new ArgumentException($"No icon is named {name}.", nameof(name));
}
