using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Tests;

public sealed class ExportPresetsTests : IDisposable
{
    readonly string _project = Path.Combine(Path.GetTempPath(), $"orblit_presets_{Guid.NewGuid():N}");

    public ExportPresetsTests() => Directory.CreateDirectory(_project);

    public void Dispose() => Directory.Delete(_project, true);

    string Read(string file) => File.ReadAllText(Path.Combine(_project, file));

    void Write(string file, string text) => File.WriteAllText(Path.Combine(_project, file), text);

    [Fact]
    public void A_project_with_no_presets_file_has_no_presets()
    {
        Assert.Empty(ExportPresets.Read(_project));
    }

    [Fact]
    public void Each_preset_section_gives_its_name_its_platform_and_its_full_export_path()
    {
        Write("export_presets.cfg", """
            [preset.0]

            name="Desktop"
            platform="Linux"
            export_path="build/game.x86_64"

            [preset.0.options]

            binary_format/architecture="x86_64"

            [preset.1]

            name="Mac"
            platform="macOS"
            export_path="/builds/Game.app"

            [preset.1.options]

            application/bundle_identifier="com.example.game"

            """);

        Assert.Equal(
            [new ExportPreset("Desktop", "Linux", Path.Combine(_project, "build", "game.x86_64")), new ExportPreset("Mac", "macOS", Path.GetFullPath("/builds/Game.app"))],
            ExportPresets.Read(_project));
    }

    [Fact]
    public void A_preset_for_a_mac_names_its_bundle_and_turns_on_the_textures_a_mac_build_needs()
    {
        Write("project.orblit", "config_version=5\n\n[application]\n\nconfig/name=\"Cs Game!\"\n");

        ExportPresets.Add(_project, "macOS");

        Assert.Equal([new ExportPreset("macOS", "macOS", Path.Combine(_project, "build", "Cs Game.app"))], ExportPresets.Read(_project));
        Assert.Contains("[preset.0.options]\n\nbinary_format/architecture=\"universal\"\napplication/bundle_identifier=\"com.example.csgame\"\n", Read("export_presets.cfg"));
        Assert.EndsWith("\n[rendering]\n\ntextures/vram_compression/import_etc2_astc=true\n", Read("project.orblit"));
    }

    [Fact]
    public void A_second_preset_takes_the_next_number_and_a_linux_one_leaves_the_settings_alone()
    {
        const string settings = "config_version=5\n";
        Write("project.orblit", settings);
        Write("export_presets.cfg", "[preset.0]\n\nname=\"Mac\"\nplatform=\"macOS\"\nexport_path=\"\"\n\n[preset.0.options]\n\nbinary_format/architecture=\"universal\"\n");

        ExportPresets.Add(_project, "Linux");

        Assert.Equal(new ExportPreset("Linux", "Linux", Path.Combine(_project, "build", "Game.x86_64")), ExportPresets.Read(_project)[1]);
        var added = Read("export_presets.cfg").Split("[preset.1]")[1];
        Assert.Contains("[preset.1.options]\n\nbinary_format/architecture=\"x86_64\"\n", added);
        Assert.DoesNotContain("bundle_identifier", added);
        Assert.Equal(settings, Read("project.orblit"));
    }

    [Fact]
    public void A_preset_with_no_export_path_keeps_it_empty()
    {
        Write("export_presets.cfg", "[preset.0]\n\nname=\"Mac\"\nplatform=\"macOS\"\nexport_path=\"\"\n");

        Assert.Equal("", ExportPresets.Read(_project)[0].Path);
    }

    [Fact]
    public void The_platforms_are_each_named_once_and_this_computer_is_one_of_them()
    {
        var names = ExportPlatform.All.Select(platform => platform.Name).ToList();

        Assert.Equal(["macOS", "Windows Desktop", "Linux", "Web", "Android", "iOS", "visionOS"], names);
        Assert.Contains(ExportPlatform.ThisComputer.Name, names);
    }

    [Fact]
    public void Each_platform_sits_in_a_group_and_has_an_icon_the_editor_draws()
    {
        var groups = ExportPlatform.All.Select(platform => platform.Group).ToList();

        Assert.Equal(["Desktop", "Desktop", "Desktop", "Web", "Mobile", "Mobile", "Mobile"], groups);
        Assert.All(ExportPlatform.All, platform => Assert.True(EditorIcons.Has(platform.Icon), $"{platform.Name} names an icon that does not exist."));
    }

    [Fact]
    public void A_group_is_one_run_of_platforms_so_the_list_draws_its_heading_once()
    {
        var groups = ExportPlatform.All.Select(platform => platform.Group).ToList();

        foreach (var group in groups.Distinct())
        {
            var run = groups.Skip(groups.IndexOf(group)).Take(groups.Count(each => each == group));
            Assert.All(run, each => Assert.Equal(group, each));
        }
    }

    [Theory]
    [InlineData("macOS", "Game.app", "binary_format/architecture=\"universal\"")]
    [InlineData("Windows Desktop", "Game.exe", "binary_format/architecture=\"x86_64\"")]
    [InlineData("Linux", "Game.x86_64", "binary_format/architecture=\"x86_64\"")]
    [InlineData("Web", "web/index.html", "vram_texture_compression/for_desktop=true")]
    [InlineData("Android", "Game.apk", "package/unique_name=\"com.example.game\"")]
    [InlineData("iOS", "ios/Game.ipa", "application/bundle_identifier=\"com.example.game\"")]
    [InlineData("visionOS", "visionos/Game.ipa", "application/bundle_identifier=\"com.example.game\"")]
    public void Every_platform_adds_a_preset_that_reads_back_with_its_path_and_its_option(string platform, string file, string option)
    {
        Write("project.orblit", "config_version=5\n");

        ExportPresets.Add(_project, platform);

        Assert.Equal([new ExportPreset(platform, platform, Path.GetFullPath(Path.Combine("build", file), _project))], ExportPresets.Read(_project));
        Assert.Contains($"[preset.0.options]\n\n{option}\n", Read("export_presets.cfg"));
    }

    [Fact]
    public void The_mobile_platforms_turn_on_their_textures_once_between_them()
    {
        Write("project.orblit", "config_version=5\n");

        ExportPresets.Add(_project, "Android");
        ExportPresets.Add(_project, "iOS");
        ExportPresets.Add(_project, "visionOS");

        Assert.Equal(1, Read("project.orblit").Split("import_etc2_astc=true").Length - 1);
    }

    [Theory]
    [InlineData("1st Quest", "com.example.game1stquest")]
    [InlineData("!!!", "com.example.game")]
    public void A_bundle_id_starts_with_a_letter_whatever_the_project_is_called(string name, string id)
    {
        Write("project.orblit", $"config_version=5\n\n[application]\n\nconfig/name=\"{name}\"\n");

        ExportPresets.Add(_project, "iOS");

        Assert.Contains($"application/bundle_identifier=\"{id}\"", Read("export_presets.cfg"));
    }
}
