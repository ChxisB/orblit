namespace Orblit.Editor.App;

/// <summary>
/// The Steam ids in the project's [steam] section. They are the same for everyone on the team and are no secret,
/// so they live in the project. The account and the path to steamcmd are the user's own and do not.
/// </summary>
internal static class SteamFile
{
    const string Section = "steam";
    const string AppKey = "app_id=";
    const string BranchKey = "set_live=";

    public static SteamSetup Read(string project) => new(
        ProjectSettings.StringOf(project, AppKey),
        ProjectSettings.StringOf(project, BranchKey),
        SteamBuild.Platforms.ToDictionary(platform => platform.Preset, platform => ProjectSettings.StringOf(project, platform.Key + "=")));

    /// <summary>Writes the ids that changed, so a project that never uses Steam never gets the section.</summary>
    public static void Write(string project, SteamSetup setup)
    {
        var old = Read(project);
        Change(project, AppKey, old.AppId, setup.AppId);
        Change(project, BranchKey, old.Branch, setup.Branch);
        foreach (var (preset, key) in SteamBuild.Platforms)
        {
            Change(project, key + "=", old.Depots[preset], setup.Depots.GetValueOrDefault(preset, ""));
        }
    }

    static void Change(string project, string key, string was, string now)
    {
        if (was != now)
        {
            ProjectSettings.SetValue(project, Section, key + ProjectSettings.Quote(now));
        }
    }
}
