using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class SceneRenderTests
{
    const string Field = "res://field.oscn";

    readonly FakeScene _fake = new() { SceneFile = Field };
    readonly FakeRunner _runner = new();
    readonly AiTool _tool;
    bool _edited;
    int _saves;

    public SceneRenderTests()
    {
        _tool = new RenderTools(_fake, new SceneRender(_runner, TimeSpan.FromSeconds(7)), new OpenScene(() => _edited, Save)).All().Single();
    }

    void Save()
    {
        _saves++;
        _edited = false;
    }

    // The signature and a header chunk with the size, which is all the reader looks at.
    static byte[] Png(int width, int height)
    {
        byte[] bytes = [0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0, 0, 0, 13, (byte)'I', (byte)'H', (byte)'D', (byte)'R', 0, 0, 0, 0, 0, 0, 0, 0, 8, 6, 0, 0, 0, 0, 0, 0, 0];
        System.Buffers.Binary.BinaryPrimitives.WriteInt32BigEndian(bytes.AsSpan(16), width);
        System.Buffers.Binary.BinaryPrimitives.WriteInt32BigEndian(bytes.AsSpan(20), height);
        return bytes;
    }

    JsonObject Call(string arguments = "{}") => _tool.Run(new ToolArgs(JsonNode.Parse(arguments)!.AsObject())).AsObject();

    AiToolException Fails(string arguments = "{}") => Assert.Throws<AiToolException>(() => Call(arguments));

    [Fact]
    public void The_tool_runs_apart_from_the_editor_so_the_interface_thread_stays_free()
    {
        Assert.Equal("render_scene", _tool.Name);
        Assert.True(_tool.Slow);
    }

    [Fact]
    public void The_engine_gets_the_project_the_scene_and_a_movie_path_outside_the_project()
    {
        _runner.Frames = [Png(960, 540)];

        Call();

        var arguments = _runner.Arguments;
        Assert.Equal(_fake.ProjectFolder, arguments[arguments.IndexOf("--path") + 1]);
        Assert.Equal(Field, arguments[^1]);
        var movie = arguments[arguments.IndexOf("--write-movie") + 1];
        Assert.True(Path.IsPathRooted(movie), "A relative movie path would land in res://.");
        Assert.False(movie.StartsWith(_fake.ProjectFolder, StringComparison.Ordinal), "The picture must not be written into the project.");
        Assert.Equal("6", arguments[arguments.IndexOf("--quit-after") + 1]);
        Assert.Equal("Dummy", arguments[arguments.IndexOf("--audio-driver") + 1]);
    }

    [Fact]
    public void The_answer_holds_the_last_frame_and_its_real_size()
    {
        _runner.Frames = [Png(10, 10), Png(1152, 648)];

        var answer = Call("""{"frames":2}""");

        Assert.Equal(Field, answer["scene"]!.GetValue<string>());
        Assert.Equal(1152, answer["width"]!.GetValue<int>());
        Assert.Equal(648, answer["height"]!.GetValue<int>());
        Assert.Equal("image/png", answer["image"]!["mime_type"]!.GetValue<string>());
        Assert.Equal(Convert.ToBase64String(Png(1152, 648)), answer["image"]!["data"]!.GetValue<string>());
    }

    [Fact]
    public void A_scene_with_no_edits_answers_saved_and_does_not_save()
    {
        _runner.Frames = [Png(960, 540)];

        Assert.True(Call()["saved"]!.GetValue<bool>());
        Assert.Equal(0, _saves);
    }

    [Fact]
    public void A_picture_that_lacks_edits_says_so_and_leaves_the_file_alone()
    {
        _runner.Frames = [Png(960, 540)];
        _edited = true;

        Assert.False(Call()["saved"]!.GetValue<bool>());
        Assert.Equal(0, _saves);
    }

    [Fact]
    public void Save_true_saves_the_open_scene_before_the_engine_draws_it()
    {
        _runner.Frames = [Png(960, 540)];
        _edited = true;

        var answer = Call("""{"save":true}""");

        Assert.True(answer["saved"]!.GetValue<bool>());
        Assert.Equal(1, _saves);
        Assert.Equal(Field, _runner.Arguments[^1]);
    }

    [Fact]
    public void Save_true_does_not_save_when_another_scene_is_drawn()
    {
        _runner.Frames = [Png(960, 540)];
        _edited = true;

        var answer = Call("""{"scene":"res://levels/second.oscn","save":true}""");

        Assert.True(answer["saved"]!.GetValue<bool>());
        Assert.Equal(0, _saves);
    }

    [Fact]
    public void A_bad_argument_saves_nothing()
    {
        _edited = true;

        Assert.Equal("bad_argument", Fails("""{"frames":0,"save":true}""").Code);
        Assert.Equal(0, _saves);
    }

    [Fact]
    public void A_save_that_fails_stops_the_draw()
    {
        var failing = new RenderTools(_fake, new SceneRender(_runner, TimeSpan.FromSeconds(7)), new OpenScene(() => true, () => throw new AiToolException("io", "The scene could not be saved first.")));
        var tool = failing.All().Single();

        var error = Assert.Throws<AiToolException>(() => tool.Run(new ToolArgs(new JsonObject { ["save"] = true })));

        Assert.Equal("io", error.Code);
        Assert.Empty(_runner.Arguments);
    }

    [Fact]
    public void The_catalogue_counts_the_edits_its_tools_made_as_unsaved_until_a_save()
    {
        _runner.Frames = [Png(960, 540)];
        var history = new EditHistory(TimeProvider.System);
        using var catalog = new AiCatalogue(new UndoableScene(_fake, history), history, new AiHost { Runner = _runner });

        Assert.True(Saved(catalog));
        Assert.False(catalog.Call("entity_rename", new JsonObject { ["path"] = "Lamp", ["name"] = "Torch" }).IsError);
        Assert.False(Saved(catalog));
        Assert.True(Saved(catalog, save: true));
        Assert.Equal(1, _fake.Saves);
        Assert.True(Saved(catalog));
    }

    [Fact]
    public void A_host_that_knows_the_edits_is_believed_over_the_tools_count()
    {
        _runner.Frames = [Png(960, 540)];
        var history = new EditHistory(TimeProvider.System);
        var personEdited = true;
        using var catalog = new AiCatalogue(new UndoableScene(_fake, history), history, new AiHost { Runner = _runner, SceneEdited = () => personEdited });

        Assert.False(Saved(catalog));
        personEdited = false;
        Assert.True(Saved(catalog));
    }

    static bool Saved(AiCatalogue catalog, bool save = false)
    {
        var answer = catalog.Call("render_scene", new JsonObject { ["save"] = save });
        return (bool?)answer.Content["saved"] ?? throw new InvalidOperationException(answer.Content.ToJsonString());
    }

    [Fact]
    public void A_named_scene_is_drawn_in_place_of_the_open_one()
    {
        _runner.Frames = [Png(960, 540)];

        Call("""{"scene":"res://levels/second.oscn"}""");

        Assert.Equal("res://levels/second.oscn", _runner.Arguments[^1]);
    }

    [Fact]
    public void The_limit_is_given_to_the_runner()
    {
        _runner.Frames = [Png(960, 540)];

        Call();

        Assert.Equal(TimeSpan.FromSeconds(7), _runner.Limit);
    }

    [Fact]
    public void The_folder_the_frames_were_written_to_is_gone_afterwards()
    {
        _runner.Frames = [Png(960, 540)];

        Call();

        Assert.False(Directory.Exists(_runner.Folder));
    }

    [Fact]
    public void An_engine_that_fails_is_refused_with_the_last_lines_it_printed_and_leaves_no_folder()
    {
        _runner.Outcome = new EngineRun(1, false, ["booting", "ERROR: no display"]);

        var failure = Fails();

        Assert.Equal("refused", failure.Code);
        Assert.Contains("ERROR: no display", failure.Message);
        Assert.False(Directory.Exists(_runner.Folder));
    }

    [Fact]
    public void An_engine_that_runs_out_of_time_is_refused_and_says_how_long_it_waited()
    {
        _runner.Outcome = new EngineRun(-1, true, ["loading"]);

        var failure = Fails();

        Assert.Equal("refused", failure.Code);
        Assert.Contains("7 seconds", failure.Message);
    }

    [Fact]
    public void An_engine_that_ends_without_a_picture_is_refused()
    {
        _runner.Frames = [];

        var failure = Fails();

        Assert.Equal("refused", failure.Code);
        Assert.Contains("no picture", failure.Message);
    }

    [Fact]
    public void A_file_that_is_no_picture_is_refused()
    {
        _runner.Frames = [[1, 2, 3]];

        Assert.Equal("refused", Fails().Code);
    }

    [Fact]
    public void An_engine_program_that_cannot_start_is_refused_in_plain_words()
    {
        _runner.Throws = new System.ComponentModel.Win32Exception("No such file");

        var failure = Fails();

        Assert.Equal("refused", failure.Code);
        Assert.Contains("No such file", failure.Message);
    }

    [Fact]
    public void With_no_scene_open_and_none_named_the_call_says_no_scene()
    {
        _fake.SceneFile = "";

        Assert.Equal("no_scene", Fails().Code);
    }

    [Fact]
    public void A_scene_the_project_lacks_is_not_found_and_points_to_project_info()
    {
        var failure = Fails("""{"scene":"res://missing.oscn"}""");

        Assert.Equal("not_found", failure.Code);
        Assert.Contains("project_info", failure.Message);
        Assert.Empty(_runner.Arguments);
    }

    [Theory]
    [InlineData("""{"frames":0}""")]
    [InlineData("""{"frames":1000}""")]
    public void A_frame_count_out_of_range_is_a_bad_argument_and_starts_nothing(string arguments)
    {
        Assert.Equal("bad_argument", Fails(arguments).Code);
        Assert.Empty(_runner.Arguments);
    }

    [Fact]
    public void The_catalogue_lists_the_tool_and_runs_it_off_the_owner_thread()
    {
        var history = new EditHistory(TimeProvider.System);
        List<string> owned = [];
        using var catalog = new AiCatalogue(new UndoableScene(_fake, history), history, new AiHost
        {
            OnOwner = (tool, work) =>
            {
                owned.Add(tool.Name);
                return work();
            },
        });

        Assert.Contains(catalog.Tools, tool => tool.Name == "render_scene" && tool.Slow);
        catalog.Call("render_scene", new JsonObject { ["scene"] = "res://missing.oscn" });

        Assert.Empty(owned);
    }

    [Fact]
    public void A_picture_in_an_answer_goes_out_as_an_image_block_and_leaves_the_text_short()
    {
        var answer = new JsonObject
        {
            ["scene"] = Field,
            ["image"] = new JsonObject { ["mime_type"] = "image/png", ["data"] = "AAAA" },
        };

        var content = McpServer.ContentOf(new AiResult(false, answer));

        Assert.Equal(2, content.Count);
        Assert.Equal("text", content[0]!["type"]!.GetValue<string>());
        Assert.DoesNotContain("AAAA", content[0]!["text"]!.GetValue<string>());
        Assert.Contains(Field, content[0]!["text"]!.GetValue<string>());
        Assert.Equal("image", content[1]!["type"]!.GetValue<string>());
        Assert.Equal("AAAA", content[1]!["data"]!.GetValue<string>());
        Assert.Equal("image/png", content[1]!["mimeType"]!.GetValue<string>());
        Assert.NotNull(answer["image"]);
    }

    [Fact]
    public void An_answer_with_no_picture_is_one_text_block()
    {
        var content = McpServer.ContentOf(new AiResult(false, new JsonObject { ["scene"] = Field }));

        Assert.Single(content);
    }

    sealed class FakeRunner : IEngineRunner
    {
        public List<string> Arguments { get; private set; } = [];

        public TimeSpan Limit { get; private set; }

        public string Folder { get; private set; } = "";

        // The frames the engine writes, oldest first, or an outcome to answer with instead.
        public IReadOnlyList<byte[]> Frames { get; set; } = [];

        public EngineRun? Outcome { get; set; }

        public Exception? Throws { get; set; }

        public EngineRun Run(IReadOnlyList<string> arguments, TimeSpan limit)
        {
            Arguments = [.. arguments];
            Limit = limit;
            if (Throws is not null)
            {
                throw Throws;
            }

            var movie = arguments[arguments.ToList().IndexOf("--write-movie") + 1];
            Folder = Path.GetDirectoryName(movie)!;
            var stem = Path.Combine(Folder, Path.GetFileNameWithoutExtension(movie));
            for (var at = 0; at < Frames.Count; at++)
            {
                File.WriteAllBytes($"{stem}{at:D8}.png", Frames[at]);
            }

            return Outcome ?? new EngineRun(0, false, []);
        }
    }
}
