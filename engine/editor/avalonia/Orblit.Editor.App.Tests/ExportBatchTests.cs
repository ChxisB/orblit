namespace Orblit.Editor.App.Tests;

public sealed class ExportBatchTests
{
    static readonly string Out = Path.Combine(Path.GetTempPath(), "orblit-out");

    static ExportPreset Preset(string name, string path = "") => new(name, name, path);

    [Fact]
    public void The_plan_gives_each_preset_a_folder_and_keeps_the_file_name_of_its_own_path()
    {
        var jobs = ExportBatch.Plan([Preset("macOS", "/games/a/build/Game.app"), Preset("Web", "/games/a/build/web/index.html"), Preset("Linux")], Out);

        Assert.Equal(
            [
                new ExportJob("macOS", Path.Combine(Out, "macOS", "Game.app")),
                new ExportJob("Web", Path.Combine(Out, "Web", "index.html")),
                new ExportJob("Linux", Path.Combine(Out, "Linux", "Linux")),
            ],
            jobs);
    }

    [Fact]
    public void Two_setups_of_one_platform_export_into_folders_of_their_own()
    {
        var jobs = ExportBatch.Plan([new ExportPreset("Mac", "macOS", "/a/build/Game.app"), new ExportPreset("Mac test", "macOS", "/a/build/Mac test/Game.app")], Out);

        Assert.Equal([new ExportJob("Mac", Path.Combine(Out, "Mac", "Game.app")), new ExportJob("Mac test", Path.Combine(Out, "Mac test", "Game.app"))], jobs);
    }

    [Theory]
    [InlineData("Win/Mac", "Win_Mac")]
    [InlineData("a\\b", "a_b")]
    [InlineData("..", "_")]
    [InlineData(".", "_")]
    [InlineData("", "_")]
    public void A_name_that_could_leave_the_folder_is_cleaned(string name, string folder)
    {
        var job = Assert.Single(ExportBatch.Plan([Preset(name)], Out));

        Assert.Equal(Path.Combine(Out, folder, folder), job.Path);
        Assert.Equal(name, job.Preset);
    }

    [Fact]
    public void Two_presets_that_share_a_folder_fail_the_plan()
    {
        var error = Assert.Throws<InvalidOperationException>(() => ExportBatch.Plan([Preset("a/b"), Preset("A_B")], Out));

        Assert.Equal("a/b and A_B would export to the same folder.", error.Message);
    }

    [Fact]
    public async Task A_run_goes_through_the_jobs_in_order_and_keeps_going_after_a_failure()
    {
        ExportJob[] jobs = [new("a", "/o/a"), new("b", "/o/b"), new("c", "/o/c")];
        List<string> seen = [];
        List<string> started = [];

        var results = await ExportBatch.Run(
            jobs,
            (preset, path) =>
            {
                seen.Add($"{preset} {path}");
                return preset == "b" ? throw new InvalidOperationException("No template.") : Task.CompletedTask;
            },
            job => started.Add(job.Preset));

        Assert.Equal(["a /o/a", "b /o/b", "c /o/c"], seen);
        Assert.Equal(["a", "b", "c"], started);
        Assert.Equal([null, "No template.", null], results.Select(result => result.Failure));
        Assert.Equal(jobs, results.Select(result => result.Job));
    }

    [Fact]
    public async Task A_fault_that_is_not_an_export_failure_is_not_swallowed()
    {
        await Assert.ThrowsAsync<ArgumentException>(() => ExportBatch.Run([new("a", "/o/a")], (_, _) => throw new ArgumentException("bug")));
    }
}
