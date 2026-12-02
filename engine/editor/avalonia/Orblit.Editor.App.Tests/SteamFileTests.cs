namespace Orblit.Editor.App.Tests;

public sealed class SteamFileTests : IDisposable
{
    readonly string _project = Directory.CreateTempSubdirectory("orblit-steamfile").FullName;

    public void Dispose() => Directory.Delete(_project, true);

    string Settings => Path.Combine(_project, "project.orblit");

    void Start(string text = "config_version=5\n\n[application]\n\nconfig/name=\"Game\"\n") => File.WriteAllText(Settings, text);

    static SteamSetup Setup(string app, string branch, params (string Preset, string Id)[] depots) =>
        new(app, branch, depots.ToDictionary(depot => depot.Preset, depot => depot.Id));

    [Fact]
    public void A_project_with_no_steam_section_reads_as_empty()
    {
        Start();

        var setup = SteamFile.Read(_project);

        Assert.Equal("", setup.AppId);
        Assert.Equal("", setup.Branch);
        Assert.Equal(["macOS", "Windows Desktop", "Linux"], setup.Depots.Keys);
        Assert.All(setup.Depots.Values, id => Assert.Equal("", id));
    }

    [Fact]
    public void Written_ids_read_back_and_land_in_a_steam_section()
    {
        Start();

        SteamFile.Write(_project, Setup("480", "beta", ("macOS", "481"), ("Linux", "483")));

        var read = SteamFile.Read(_project);
        Assert.Equal(("480", "beta"), (read.AppId, read.Branch));
        Assert.Equal(["481", "", "483"], read.Depots.Values);
        var text = File.ReadAllText(Settings);
        Assert.Equal(1, text.Split("[steam]").Length - 1);
        Assert.Contains("app_id=\"480\"", text);
        Assert.Contains("config/name=\"Game\"", text);
    }

    [Fact]
    public void A_change_replaces_the_old_id_and_leaves_the_rest_alone()
    {
        Start();
        SteamFile.Write(_project, Setup("480", "beta", ("macOS", "481")));

        SteamFile.Write(_project, Setup("480", "", ("macOS", "490")));

        var read = SteamFile.Read(_project);
        Assert.Equal(("480", ""), (read.AppId, read.Branch));
        Assert.Equal("490", read.Depots["macOS"]);
        Assert.Equal(1, File.ReadAllText(Settings).Split("app_id=").Length - 1);
    }

    [Fact]
    public void Nothing_to_change_leaves_the_file_as_it_was()
    {
        Start();
        var before = File.ReadAllText(Settings);

        SteamFile.Write(_project, Setup("", "", ("macOS", "")));

        Assert.Equal(before, File.ReadAllText(Settings));
    }
}
