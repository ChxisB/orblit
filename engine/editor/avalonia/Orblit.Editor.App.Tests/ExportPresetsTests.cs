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
            [new ExportPreset("Desktop", "Linux", Path.Combine(_project, "build", "game.x86_64")), new ExportPreset("Mac", "macOS", Path.GetFullPath("/builds/Game.app")) { AppId = "com.example.game" }],
            ExportPresets.Read(_project));
    }

    [Fact]
    public void A_preset_for_a_mac_names_its_bundle_and_turns_on_the_textures_a_mac_build_needs()
    {
        Write("project.orblit", "config_version=5\n\n[application]\n\nconfig/name=\"Cs Game!\"\n");

        ExportPresets.Add(_project, "macOS");

        Assert.Equal([new ExportPreset("macOS", "macOS", Path.Combine(_project, "build", "Cs Game.app")) { AppId = "com.example.csgame" }], ExportPresets.Read(_project));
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

        var id = ExportPlatform.All.Single(each => each.Name == platform).IdKey is null ? "" : "com.example.game";
        Assert.Equal([new ExportPreset(platform, platform, Path.GetFullPath(Path.Combine("build", file), _project)) { AppId = id }], ExportPresets.Read(_project));
        Assert.Contains($"[preset.0.options]\n\n{option}\n", Read("export_presets.cfg"));
    }

    const string TwoPresets = "[preset.0]\n\nname=\"Mac\"\nplatform=\"macOS\"\nrunnable=true\nexport_filter=\"scenes\"\ninclude_filter=\"*.txt\"\nexclude_filter=\"\"\nexport_path=\"build/Game.app\"\n\n[preset.0.options]\n\nbinary_format/architecture=\"universal\"\nname=\"kept\"\n\n[preset.1]\n\nname=\"Web\"\nplatform=\"Web\"\nexport_path=\"\"\n";

    [Fact]
    public void A_copy_keeps_the_platform_the_filters_and_the_options_and_takes_its_own_number_name_and_folder()
    {
        Write("export_presets.cfg", TwoPresets);

        ExportPresets.Copy(_project, "Mac", "Mac test");

        var made = ExportPresets.Read(_project)[2];
        Assert.Equal(new ExportPreset("Mac test", "macOS", Path.Combine(_project, "build", "Mac test", "Game.app")), made with { Scenes = null });
        Assert.Empty(made.Scenes!);
        var copy = Read("export_presets.cfg").Split("[preset.2]")[1];
        Assert.Contains("export_filter=\"scenes\"\ninclude_filter=\"*.txt\"", copy);
        Assert.Contains("[preset.2.options]\n\nbinary_format/architecture=\"universal\"\nname=\"kept\"\n", copy);
        Assert.StartsWith(TwoPresets, Read("export_presets.cfg"));
    }

    [Fact]
    public void A_copy_of_a_preset_with_no_path_has_none_and_a_copy_can_be_copied()
    {
        Write("export_presets.cfg", TwoPresets);

        ExportPresets.Copy(_project, "Web", "Web test");
        ExportPresets.Copy(_project, "Web test", "Web again");

        Assert.Equal(["Mac", "Web", "Web test", "Web again"], ExportPresets.Read(_project).Select(preset => preset.Name));
        Assert.All(ExportPresets.Read(_project).Skip(1), preset => Assert.Equal("Web", preset.Platform));
        Assert.Equal("", ExportPresets.Read(_project)[3].Path);
    }

    [Theory]
    [InlineData("Mac", "A setup called Mac already exists.")]
    [InlineData("mac", "A setup called Mac already exists.")]
    [InlineData("  ", "Name the setup.")]
    [InlineData("a\"b", "A name cannot hold a quote, a backslash or a line break.")]
    [InlineData("a\\b", "A name cannot hold a quote, a backslash or a line break.")]
    [InlineData("a\nb", "A name cannot hold a quote, a backslash or a line break.")]
    public void A_name_that_is_taken_or_cannot_be_written_is_refused_and_the_file_is_left_alone(string name, string reason)
    {
        Write("export_presets.cfg", TwoPresets);

        Assert.Equal(reason, ExportPresets.Problem(["Mac", "Web"], name));
        Assert.Equal(reason, Assert.Throws<InvalidOperationException>(() => ExportPresets.Copy(_project, "Mac", name)).Message);
        Assert.Equal(TwoPresets, Read("export_presets.cfg"));
    }

    [Fact]
    public void Two_names_that_make_one_folder_in_Export_all_count_as_taken()
    {
        Assert.Equal("A setup called a_b already exists.", ExportPresets.Problem(["a_b"], "a/b"));
    }

    [Fact]
    public void A_free_name_has_no_problem()
    {
        Assert.Null(ExportPresets.Problem(["Mac"], "Mac test"));
    }

    [Fact]
    public void A_copy_of_a_setup_that_is_not_there_fails_and_adds_nothing()
    {
        Write("export_presets.cfg", TwoPresets);

        Assert.Equal("There is no setup called Linux.", Assert.Throws<InvalidOperationException>(() => ExportPresets.Copy(_project, "Linux", "Linux test")).Message);
        Assert.Equal(TwoPresets, Read("export_presets.cfg"));
    }

    [Fact]
    public void A_platform_cannot_be_set_up_when_another_setup_already_has_its_name()
    {
        Write("project.orblit", "config_version=5\n");
        Write("export_presets.cfg", "[preset.0]\n\nname=\"Linux\"\nplatform=\"Web\"\nexport_path=\"\"\n");

        Assert.Equal("A setup called Linux already exists.", Assert.Throws<InvalidOperationException>(() => ExportPresets.Add(_project, "Linux")).Message);
        Assert.Single(ExportPresets.Read(_project));
    }

    const string Native = "[preset.0]\r\n\r\nname=\"Mac\"\r\nplatform=\"macOS\"\r\nexport_filter=\"all_resources\"\r\nexport_path=\"build/Game.app\"\r\n\r\n[preset.0.options]\r\n\r\nbinary_format/architecture=\"universal\"\r\napplication/bundle_identifier=\"com.example.game\"\r\n\r\n[preset.1]\r\n\r\nname=\"Linux\"\r\nplatform=\"Linux\"\r\nexport_filter=\"scenes\"\r\nexport_files=PackedStringArray(\"res://a.oscn\", \"res://levels/b.oscn\")\r\nexport_path=\"\"\r\n\r\n[preset.1.options]\r\n\r\nbinary_format/architecture=\"x86_64\"\r\n\r\n[other]\r\n\r\nkeep=1\r\n";

    [Fact]
    public void A_preset_reads_back_its_scenes_its_filter_and_the_id_its_platform_keeps()
    {
        Write("export_presets.cfg", Native);

        var presets = ExportPresets.Read(_project);

        Assert.Equal("com.example.game", presets[0].AppId);
        Assert.Null(presets[0].Scenes);
        Assert.Equal(["res://a.oscn", "res://levels/b.oscn"], presets[1].Scenes);
        Assert.Equal("", presets[1].AppId);
        Assert.All(presets, preset => Assert.False(preset.CustomFilter));
    }

    [Theory]
    [InlineData("resources")]
    [InlineData("exclude")]
    [InlineData("customized")]
    public void A_filter_the_window_does_not_edit_is_marked_and_gives_no_scenes(string filter)
    {
        Write("export_presets.cfg", $"[preset.0]\n\nname=\"Mac\"\nplatform=\"macOS\"\nexport_filter=\"{filter}\"\nexport_files=PackedStringArray(\"res://a.oscn\")\nexport_path=\"\"\n");

        var preset = ExportPresets.Read(_project).Single();

        Assert.True(preset.CustomFilter);
        Assert.Null(preset.Scenes);
    }

    [Fact]
    public void Setting_an_option_changes_that_one_line_and_keeps_every_other_line_and_the_line_endings()
    {
        Write("export_presets.cfg", Native);

        ExportPresets.SetOption(_project, "Mac", "application/bundle_identifier", "com.me.mygame");

        Assert.Equal(Native.Replace("com.example.game", "com.me.mygame"), Read("export_presets.cfg"));
        Assert.Equal("com.me.mygame", ExportPresets.Read(_project)[0].AppId);
    }

    [Fact]
    public void An_option_the_preset_lacks_is_added_to_its_own_options_after_the_last_key()
    {
        Write("export_presets.cfg", Native);

        ExportPresets.SetOption(_project, "Linux", "application/short_version", "1.0");

        Assert.Equal(Native.Replace("binary_format/architecture=\"x86_64\"\r\n", "binary_format/architecture=\"x86_64\"\r\napplication/short_version=\"1.0\"\r\n"), Read("export_presets.cfg"));
    }

    [Fact]
    public void A_key_of_another_preset_with_the_same_name_is_left_alone()
    {
        Write("export_presets.cfg", "[preset.0]\n\nname=\"A\"\nplatform=\"macOS\"\n\n[preset.0.options]\n\nk=\"a\"\n\n[preset.1]\n\nname=\"B\"\nplatform=\"macOS\"\n\n[preset.1.options]\n\nk=\"b\"\n");

        ExportPresets.SetOption(_project, "B", "k", "new");

        Assert.Equal("[preset.0]\n\nname=\"A\"\nplatform=\"macOS\"\n\n[preset.0.options]\n\nk=\"a\"\n\n[preset.1]\n\nname=\"B\"\nplatform=\"macOS\"\n\n[preset.1.options]\n\nk=\"new\"\n", Read("export_presets.cfg"));
    }

    [Fact]
    public void Picking_scenes_writes_the_scenes_filter_and_the_list_and_picking_all_writes_all_resources()
    {
        Write("export_presets.cfg", Native);

        ExportPresets.SetScenes(_project, "Mac", ["res://a.oscn", "res://b.oscn"]);
        Assert.Equal(["res://a.oscn", "res://b.oscn"], ExportPresets.Read(_project)[0].Scenes);
        Assert.Contains("export_filter=\"scenes\"\r\nexport_path=\"build/Game.app\"", Read("export_presets.cfg").Replace("export_files=PackedStringArray(\"res://a.oscn\", \"res://b.oscn\")\r\n", ""));
        Assert.Contains("export_files=PackedStringArray(\"res://a.oscn\", \"res://b.oscn\")\r\n", Read("export_presets.cfg"));

        ExportPresets.SetScenes(_project, "Mac", null);
        Assert.Null(ExportPresets.Read(_project)[0].Scenes);
        Assert.Contains("export_filter=\"all_resources\"", Read("export_presets.cfg").Split("[preset.1]")[0]);
        Assert.Equal(Native.Split("[preset.1]")[1], Read("export_presets.cfg").Split("[preset.1]")[1]);
    }

    [Fact]
    public void An_edit_leaves_a_preset_the_native_tools_wrote_whole()
    {
        Write("export_presets.cfg", Native);

        ExportPresets.SetScenes(_project, "Linux", ["res://a.oscn"]);
        ExportPresets.SetScenes(_project, "Linux", ["res://a.oscn", "res://levels/b.oscn"]);

        Assert.Equal(Native, Read("export_presets.cfg"));
    }

    [Theory]
    [InlineData("Nope", "k", "v", "There is no setup called Nope.")]
    [InlineData("Mac", "k", "a\"b", "A value cannot hold a quote, a backslash or a line break.")]
    [InlineData("Mac", "k", "a\\b", "A value cannot hold a quote, a backslash or a line break.")]
    public void An_edit_to_a_missing_setup_or_with_a_value_that_breaks_the_line_fails_and_changes_nothing(string preset, string key, string value, string reason)
    {
        Write("export_presets.cfg", Native);

        Assert.Equal(reason, Assert.Throws<InvalidOperationException>(() => ExportPresets.SetOption(_project, preset, key, value)).Message);
        Assert.Equal(Native, Read("export_presets.cfg"));
    }

    [Fact]
    public void A_scene_path_that_breaks_the_line_is_refused()
    {
        Write("export_presets.cfg", Native);

        Assert.Throws<InvalidOperationException>(() => ExportPresets.SetScenes(_project, "Mac", ["res://a\".oscn"]));
        Assert.Equal(Native, Read("export_presets.cfg"));
    }

    [Fact]
    public void A_preset_with_no_options_section_cannot_take_an_option()
    {
        Write("export_presets.cfg", "[preset.0]\n\nname=\"Mac\"\nplatform=\"macOS\"\n");

        Assert.Equal("Mac has no options section.", Assert.Throws<InvalidOperationException>(() => ExportPresets.SetOption(_project, "Mac", "k", "v")).Message);
    }

    [Theory]
    [InlineData("com.studio.game", null)]
    [InlineData("com.my-studio.game_2", null)]
    [InlineData("", "An app id is words joined by dots, such as com.studio.game.")]
    [InlineData("game", "An app id is words joined by dots, such as com.studio.game.")]
    [InlineData("com..game", "An app id is words joined by dots, such as com.studio.game.")]
    [InlineData("com.studio game", "An app id is words joined by dots, such as com.studio.game.")]
    [InlineData("com.\"game", "An app id is words joined by dots, such as com.studio.game.")]
    public void An_app_id_is_words_joined_by_dots(string id, string? reason)
    {
        Assert.Equal(reason, ExportPresets.IdProblem(id));
    }

    [Fact]
    public void An_app_id_goes_to_the_option_the_platform_keeps_it_in()
    {
        Write("export_presets.cfg", Native);

        ExportPresets.SetAppId(_project, "Mac", "com.me.mygame");

        Assert.Equal(Native.Replace("com.example.game", "com.me.mygame"), Read("export_presets.cfg"));
    }

    [Theory]
    [InlineData("Nope", "com.me.game", "There is no setup called Nope.")]
    [InlineData("Linux", "com.me.game", "Linux has no app id.")]
    [InlineData("Mac", "nope", "An app id is words joined by dots, such as com.studio.game.")]
    public void An_app_id_for_a_setup_that_cannot_take_it_fails_and_changes_nothing(string preset, string id, string reason)
    {
        Write("export_presets.cfg", Native);

        Assert.Equal(reason, Assert.Throws<InvalidOperationException>(() => ExportPresets.SetAppId(_project, preset, id)).Message);
        Assert.Equal(Native, Read("export_presets.cfg"));
    }

    [Theory]
    [InlineData("macOS", "application/bundle_identifier")]
    [InlineData("iOS", "application/bundle_identifier")]
    [InlineData("visionOS", "application/bundle_identifier")]
    [InlineData("Android", "package/unique_name")]
    public void The_platforms_with_an_app_id_name_the_option_that_holds_it_and_the_others_have_none(string platform, string key)
    {
        Assert.Equal(key, ExportPlatform.All.Single(each => each.Name == platform).IdKey);
        Assert.All(ExportPlatform.All.Where(each => each.IdKey is null), each => Assert.DoesNotContain("com.example", string.Concat(each.Options)));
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
