using Orblit.Editor.App.Shell;

namespace Orblit.Editor.App;

/// <summary>The rows of the Export window's list: every build, each platform under its kind, the stores and consoles, and the build parts.</summary>
internal static class ExportRows
{
    internal const string AllBuilds = "All builds";
    internal const string BuildParts = "Build parts";

    static readonly ChoiceGroup Stores = new("Stores and consoles");
    static readonly ChoiceGroup Setup = new("Setup");

    /// <summary>The rows for a project's presets. A platform row says how far it is set up.</summary>
    internal static IReadOnlyList<Choice> Build(IReadOnlyList<ExportPreset> presets) =>
    [
        new Choice("Folder", AllBuilds) { Line = presets.Count == 0 ? "Nothing set up yet" : Setups(presets.Count) },
        .. ExportPlatform.All.Select(platform => new Choice(platform.Icon, platform.Name)
        {
            Line = Line([.. presets.Where(preset => preset.Platform == platform.Name)]),
            Group = new ChoiceGroup(platform.Group),
        }),
        new Choice("Load", ShipPanel.Steam) { Line = "Uploads with steamcmd", Group = Stores },
        .. ConsoleTarget.Names.Select(name => new Choice("Joypad", name) { Line = "Packages with your SDK", Group = Stores }),
        new Choice("Tools", BuildParts) { Line = "Needed once per version", Group = Setup },
    ];

    // One setup shows the file its app goes to, or its name while it has no path.
    static string Line(IReadOnlyList<ExportPreset> presets) => presets.Count switch
    {
        0 => "Not set up",
        1 => presets[0].Path.Length > 0 ? Path.GetFileName(presets[0].Path) : presets[0].Name,
        _ => Setups(presets.Count),
    };

    static string Setups(int count) => count == 1 ? "1 setup" : $"{count} setups";
}
