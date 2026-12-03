using System.Text.Json.Nodes;
using Orblit.Editor.App.Ai;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class ScriptToolsTests
{
    const string Spin = "res://spin.cs";
    const string Text = "public partial class spin : Entity3D\n{\n    int speed = 1;\n    int turn = 1;\n}\n";

    readonly FakeScene _fake = new();
    readonly EditHistory _history = new(TimeProvider.System);
    readonly AiCatalogue _catalogue;

    public ScriptToolsTests()
    {
        _fake.ScriptText[Spin] = Text;
        _catalogue = new AiCatalogue(new UndoableScene(_fake, _history), _history);
    }

    AiResult Call(string tool, string arguments = "{}") => _catalogue.Call(tool, JsonNode.Parse(arguments)!.AsObject());

    JsonObject Ok(string tool, string arguments = "{}")
    {
        var result = Call(tool, arguments);
        Assert.False(result.IsError, result.Content.ToJsonString());
        return result.Content.AsObject();
    }

    string Failure(string tool, string arguments, string code)
    {
        var result = Call(tool, arguments);
        Assert.True(result.IsError, "The call should have failed.");
        Assert.Equal(code, result.Content["error"]!.GetValue<string>());
        return result.Content["message"]!.GetValue<string>();
    }

    static string Args(string path, string more = "") => $$"""{"path":"{{path}}"{{more}}}""";

    [Fact]
    public void The_list_names_every_script_of_the_project()
    {
        var scripts = Ok("script_list")["scripts"]!.AsArray().Select(script => script!.GetValue<string>());

        Assert.Equal([Spin, "res://enemies/slime.cs"], scripts);
    }

    [Fact]
    public void A_read_answers_the_text_of_the_script()
    {
        Assert.Equal(Text, Ok("script_read", Args(Spin))["text"]!.GetValue<string>());
    }

    [Fact]
    public void A_read_of_a_script_the_project_lacks_is_not_found_and_points_to_the_list()
    {
        var message = Failure("script_read", Args("res://missing.cs"), "not_found");

        Assert.Contains("script_list", message);
    }

    [Fact]
    public void A_write_replaces_the_text()
    {
        Ok("script_write", Args(Spin, ",\"text\":\"class spin {}\""));

        Assert.Equal([(Spin, "class spin {}")], _fake.ScriptsWritten);
    }

    [Fact]
    public void A_write_to_a_script_that_is_not_there_points_to_create()
    {
        var message = Failure("script_write", Args("res://new.cs", ",\"text\":\"x\""), "not_found");

        Assert.Contains("script_create", message);
        Assert.Empty(_fake.ScriptsWritten);
    }

    [Fact]
    public void A_write_that_fails_on_disk_is_an_io_error()
    {
        _fake.ScriptWriteFails = true;

        var message = Failure("script_write", Args(Spin, ",\"text\":\"x\""), "io");

        Assert.Contains("disk is full", message);
    }

    [Fact]
    public void A_create_writes_a_script_and_answers_its_text()
    {
        var created = Ok("script_create", Args("res://hero.cs", ",\"base_type\":\"Entity3D\""));

        Assert.Equal("res://hero.cs", created["path"]!.GetValue<string>());
        Assert.Contains("Entity3D", created["text"]!.GetValue<string>());
        Assert.Single(_fake.ScriptsWritten);
    }

    [Fact]
    public void A_create_refuses_a_script_that_is_there()
    {
        var message = Failure("script_create", Args(Spin, ",\"base_type\":\"Entity3D\""), "refused");

        Assert.Contains("already", message);
        Assert.Empty(_fake.ScriptsWritten);
    }

    [Theory]
    [InlineData("res://../outside.cs")]
    [InlineData("res://.git/hook.cs")]
    [InlineData("res://levels/./a.cs")]
    public void A_path_that_leaves_the_project_or_hides_in_a_dot_folder_is_refused_by_every_tool(string path)
    {
        Failure("script_create", Args(path, ",\"base_type\":\"Entity3D\""), "bad_argument");
        Failure("script_write", Args(path, ",\"text\":\"x\""), "bad_argument");
        Failure("script_read", Args(path), "bad_argument");
        Assert.Empty(_fake.ScriptsWritten);
    }

    [Theory]
    [InlineData("spin.cs")]
    [InlineData("res://spin.txt")]
    [InlineData("C:/spin.cs")]
    public void A_path_that_is_no_cs_file_under_res_is_refused(string path)
    {
        var message = Failure("script_read", Args(path), "bad_argument");

        Assert.Contains("res://", message);
    }

    [Fact]
    public void A_patch_replaces_one_exact_string()
    {
        var patched = Ok("script_patch", Args(Spin, ",\"find\":\"speed = 1\",\"replace\":\"speed = 5\""));

        Assert.Equal(Text.Replace("speed = 1", "speed = 5"), _fake.ScriptText[Spin]);
        Assert.Equal(Spin, patched["path"]!.GetValue<string>());
    }

    [Fact]
    public void A_patch_of_a_string_that_is_not_there_changes_nothing()
    {
        var message = Failure("script_patch", Args(Spin, ",\"find\":\"speed = 9\",\"replace\":\"x\""), "bad_argument");

        Assert.Contains("not in", message);
        Assert.Empty(_fake.ScriptsWritten);
    }

    [Fact]
    public void A_patch_of_a_string_that_is_there_twice_changes_nothing()
    {
        var message = Failure("script_patch", Args(Spin, ",\"find\":\" = 1\",\"replace\":\" = 2\""), "bad_argument");

        Assert.Contains("2 times", message);
        Assert.Empty(_fake.ScriptsWritten);
    }

    [Fact]
    public void A_patch_needs_something_to_find()
    {
        Failure("script_patch", Args(Spin, ",\"find\":\"\",\"replace\":\"x\""), "bad_argument");
    }

    [Fact]
    public void A_check_lists_each_problem_with_its_place_and_code()
    {
        _fake.Problems.Add(new ScriptProblem(Spin, 3, 9, true, "CS0103: The name 'speeed' does not exist in the current context"));
        _fake.Problems.Add(new ScriptProblem(Spin, 4, 9, false, "CS0414: The field 'spin.turn' is assigned but its value is never used"));

        var check = Ok("script_check");

        Assert.False(check["ok"]!.GetValue<bool>());
        var first = check["problems"]![0]!;
        Assert.Equal(Spin, first["path"]!.GetValue<string>());
        Assert.Equal(3, first["line"]!.GetValue<int>());
        Assert.Equal(9, first["column"]!.GetValue<int>());
        Assert.Equal("error", first["severity"]!.GetValue<string>());
        Assert.Equal("CS0103", first["code"]!.GetValue<string>());
        Assert.Equal("The name 'speeed' does not exist in the current context", first["text"]!.GetValue<string>());
        Assert.Equal("warning", check["problems"]![1]!["severity"]!.GetValue<string>());
    }

    [Fact]
    public void A_check_with_only_warnings_is_ok()
    {
        _fake.Problems.Add(new ScriptProblem(Spin, 4, 9, false, "CS0414: Unused."));

        Assert.True(Ok("script_check")["ok"]!.GetValue<bool>());
    }

    [Fact]
    public void A_check_that_cannot_build_is_an_io_error()
    {
        _fake.CheckFault = new IOException("dotnet was not found, so the C# cannot be checked.");

        var message = Failure("script_check", "{}", "io");

        Assert.Contains("dotnet was not found", message);
    }

    [Theory]
    [InlineData("script_write", ",\"text\":\"x\"")]
    [InlineData("script_create", ",\"base_type\":\"Entity3D\"")]
    [InlineData("script_patch", ",\"find\":\"a\",\"replace\":\"b\"")]
    public void A_batch_refuses_a_tool_that_writes_a_file(string tool, string more)
    {
        var calls = """{"calls":[{"tool":"TOOL","args":{"path":"res://spin.cs"MORE}}]}""".Replace("TOOL", tool).Replace("MORE", more);

        var message = Failure("batch", calls, "refused");

        Assert.Contains(tool, message);
    }
}
