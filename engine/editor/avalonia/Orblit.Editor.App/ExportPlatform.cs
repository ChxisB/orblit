namespace Orblit.Editor.App;

/// <summary>
/// A platform the engine exports to, and what a new preset for it needs. The path and the options name the game
/// as {game} and the lowercase word a bundle id ends in as {word}. Every platform has an option, because the
/// engine logs an error for an options section with no keys.
/// </summary>
internal sealed record ExportPlatform(string Name, string Path, string[] Options, bool MobileTextures = false)
{
    const string BundleId = "application/bundle_identifier=\"com.example.{word}\"";

    /// <summary>The platforms in the order the Export dialog lists them.</summary>
    public static IReadOnlyList<ExportPlatform> All { get; } =
    [
        new("macOS", "build/{game}.app", ["binary_format/architecture=\"universal\"", BundleId], MobileTextures: true),
        new("Windows Desktop", "build/{game}.exe", ["binary_format/architecture=\"x86_64\""]),
        new("Linux", "build/{game}.x86_64", ["binary_format/architecture=\"x86_64\""]),
        // The web build and an Xcode project write several files, so each has a folder.
        new("Web", "build/web/index.html", ["vram_texture_compression/for_desktop=true"]),
        new("Android", "build/{game}.apk", ["package/unique_name=\"com.example.{word}\""], MobileTextures: true),
        new("iOS", "build/ios/{game}.ipa", [BundleId], MobileTextures: true),
        new("visionOS", "build/visionos/{game}.ipa", [BundleId], MobileTextures: true),
    ];

    /// <summary>The platform of the computer the editor runs on, which is where a game is first tried.</summary>
    public static ExportPlatform ThisComputer { get; } = All.Single(platform => platform.Name ==
        (OperatingSystem.IsMacOS() ? "macOS" : OperatingSystem.IsWindows() ? "Windows Desktop" : "Linux"));
}
