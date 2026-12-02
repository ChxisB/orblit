namespace Orblit.Editor.App;

/// <summary>
/// A platform the engine exports to, and what a new preset for it needs. The path and the options name the game
/// as {game} and the lowercase word a bundle id ends in as {word}. Every platform has an option, because the
/// engine logs an error for an options section with no keys. The group is the heading the Export window lists it
/// under, and the icon is a name from the editor's own set.
/// </summary>
internal sealed record ExportPlatform(string Name, string Path, string[] Options, bool MobileTextures = false)
{
    const string BundleKey = "application/bundle_identifier";
    const string PackageKey = "package/unique_name";
    const string BundleId = $"{BundleKey}=\"com.example.{{word}}\"";

    public required string Group { get; init; }

    public required string Icon { get; init; }

    /// <summary>The option that holds the id the stores know the game by, or null for a platform with none.</summary>
    public string? IdKey { get; init; }

    /// <summary>The platforms in the order the Export dialog lists them.</summary>
    public static IReadOnlyList<ExportPlatform> All { get; } =
    [
        new("macOS", "build/{game}.app", ["binary_format/architecture=\"universal\"", BundleId], MobileTextures: true) { Group = "Desktop", Icon = "Window", IdKey = BundleKey },
        new("Windows Desktop", "build/{game}.exe", ["binary_format/architecture=\"x86_64\""]) { Group = "Desktop", Icon = "Window" },
        new("Linux", "build/{game}.x86_64", ["binary_format/architecture=\"x86_64\""]) { Group = "Desktop", Icon = "Window" },
        // The web build and an Xcode project write several files, so each has a folder.
        new("Web", "build/web/index.html", ["vram_texture_compression/for_desktop=true"]) { Group = "Web", Icon = "Environment" },
        new("Android", "build/{game}.apk", [$"{PackageKey}=\"com.example.{{word}}\""], MobileTextures: true) { Group = "Mobile", Icon = "InputEventScreenTouch", IdKey = PackageKey },
        new("iOS", "build/ios/{game}.ipa", [BundleId], MobileTextures: true) { Group = "Mobile", Icon = "InputEventScreenTouch", IdKey = BundleKey },
        new("visionOS", "build/visionos/{game}.ipa", [BundleId], MobileTextures: true) { Group = "Mobile", Icon = "InputEventScreenTouch", IdKey = BundleKey },
    ];

    /// <summary>The platform of the computer the editor runs on, which is where a game is first tried.</summary>
    public static ExportPlatform ThisComputer { get; } = All.Single(platform => platform.Name ==
        (OperatingSystem.IsMacOS() ? "macOS" : OperatingSystem.IsWindows() ? "Windows Desktop" : "Linux"));
}
