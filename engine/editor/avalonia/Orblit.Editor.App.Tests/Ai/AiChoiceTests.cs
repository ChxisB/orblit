using Orblit.Editor.App.Ai;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class AiChoiceTests : IDisposable
{
    const string Original = "config_version=5\n\n[application]\n\nconfig/name=\"Cube\"\n";

    static readonly AiProvider Claude = AiProvider.Find("claude");
    static readonly AiProvider Gemini = AiProvider.Find("gemini");

    readonly string _project = Directory.CreateTempSubdirectory("ai-choice").FullName;

    public AiChoiceTests() => File.WriteAllText(ProjectFile, Original);

    public void Dispose() => Directory.Delete(_project, true);

    string ProjectFile => Path.Combine(_project, "project.orblit");

    string Text() => File.ReadAllText(ProjectFile);

    [Fact]
    public void A_project_that_has_not_chosen_starts_on_the_first_service_and_its_default_model()
    {
        var choice = new AiChoice(_project);

        Assert.Equal(AiProvider.All[0], choice.Provider());
        Assert.Equal(Claude.DefaultModel, choice.Model(Claude));
        Assert.Equal(Original, Text());
    }

    [Fact]
    public void The_service_and_a_model_for_each_service_are_kept_in_the_project()
    {
        var choice = new AiChoice(_project);

        choice.SetProvider(Gemini);
        choice.SetModel(Gemini, " gemini-custom ");
        choice.SetModel(Claude, "claude-custom");

        var again = new AiChoice(_project);
        Assert.Equal(Gemini, again.Provider());
        Assert.Equal("gemini-custom", again.Model(Gemini));
        Assert.Equal("claude-custom", again.Model(Claude));
        Assert.Equal(AiProvider.Find("openai").DefaultModel, again.Model(AiProvider.Find("openai")));
        Assert.Contains("[ai]", Text());
        Assert.StartsWith(Original.TrimEnd(), Text());
    }

    [Fact]
    public void An_empty_model_gives_the_default_again()
    {
        var choice = new AiChoice(_project);
        choice.SetModel(Claude, "claude-custom");

        choice.SetModel(Claude, "  ");

        Assert.Equal(Claude.DefaultModel, choice.Model(Claude));
    }

    [Fact]
    public void A_model_pasted_with_a_line_break_cannot_add_a_setting_to_the_project()
    {
        var choice = new AiChoice(_project);

        choice.SetModel(Claude, "claude-custom\nrun/main_scene=\"res://x.oscn\"");

        Assert.DoesNotContain(Text().Split('\n'), line => line.StartsWith("run/main_scene", StringComparison.Ordinal));
    }

    [Fact]
    public void An_id_the_editor_does_not_know_gives_the_first_service()
    {
        Assert.Equal(AiProvider.All[0], AiProvider.Find("something-else"));
    }
}
