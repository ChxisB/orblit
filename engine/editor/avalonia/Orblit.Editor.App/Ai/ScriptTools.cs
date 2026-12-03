using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// The tools that read, write and check the project's C# scripts. A script is named by its res:// path. A path
/// that is no .cs file under res://, that climbs out with .. or that sits in a dot folder such as .git is refused
/// before the project is asked.
/// </summary>
internal sealed class ScriptTools(IEditorScene scene)
{
    const string Prefix = "res://";
    const int ProblemLimit = 100;

    static readonly AiArg s_path = new("path", "string", "The script's path under res://, ending in .cs, such as res://enemies/slime.cs.");

    public IEnumerable<AiTool> All() =>
    [
        new("script_list", "Lists the C# scripts of the project by path.", AiSchema.Of(), AiKind.Read, List),
        new("script_read", "Reads the text of a C# script.", AiSchema.Of(s_path), AiKind.Read, Read),
        new("script_write", "Replaces the whole text of a script that is there. Prefer script_patch for a small change. It is not an undo step, so call script_check after it.", AiSchema.Of(s_path, new AiArg("text", "string", "The new text of the file.")), AiKind.File, Write),
        new("script_create", "Writes a new script that extends a class, with OnStart and OnFrame, and answers its text. The file's name is the class's name, so use letters, digits and _.", AiSchema.Of(s_path, new AiArg("base_type", "string", "The class the script extends, such as Entity3D. The classes tool lists them.")), AiKind.File, Create),
        new("script_patch", "Replaces one exact piece of a script. It fails and changes nothing when the piece is not in the file, or is in it more than once. Give enough of the text around it to match once.", AiSchema.Of(s_path, new AiArg("find", "string", "The exact text to replace, with its spaces and line breaks."), new AiArg("replace", "string", "The text to put in its place. Empty deletes the piece.")), AiKind.File, Patch),
        new("script_check", "Builds the project's C# and answers each error and warning with its file, line, column and compiler code. Call it after a run of script edits.", AiSchema.Of(), AiKind.Read, Check) { Slow = true },
    ];

    JsonNode List(ToolArgs args) => new JsonObject { ["scripts"] = new JsonArray([.. scene.Scripts().Select(path => (JsonNode)path)]) };

    JsonNode Read(ToolArgs args)
    {
        var path = Existing(args);
        return new JsonObject { ["path"] = path, ["text"] = scene.ReadScript(path) };
    }

    JsonNode Write(ToolArgs args)
    {
        var path = Existing(args);
        scene.WriteScript(path, args.Text("text"));
        return new JsonObject { ["path"] = path };
    }

    JsonNode Create(ToolArgs args)
    {
        var path = Checked(args.Text("path"));
        if (scene.Scripts().Contains(path))
        {
            throw new AiToolException("refused", $"{path} already exists. script_write replaces its text and script_patch changes a piece.");
        }
        scene.CreateScript(path, args.Text("base_type"));
        return new JsonObject { ["path"] = path, ["text"] = scene.ReadScript(path) };
    }

    // shortcut: the match is exact, so a file with Windows line ends needs \r\n in find. Match line ends loosely when that shows.
    JsonNode Patch(ToolArgs args)
    {
        var path = Existing(args);
        var find = args.Text("find");
        if (find.Length == 0)
        {
            throw new AiToolException("bad_argument", "The argument find must not be empty.");
        }
        var text = scene.ReadScript(path);
        var found = Occurrences(text, find);
        if (found != 1)
        {
            throw new AiToolException("bad_argument", found == 0
                ? $"The text to find is not in {path}. script_read shows the file."
                : $"The text to find is in {path} {found} times. Give more of the text around it so it matches once.");
        }
        scene.WriteScript(path, text.Replace(find, args.Text("replace"), StringComparison.Ordinal));
        return new JsonObject { ["path"] = path };
    }

    // shortcut: the build runs on a worker thread and the caller waits for it, so the live editor stops responding for the length of a build. Run it off the UI thread there.
    JsonNode Check(ToolArgs args)
    {
        var found = Task.Run(() => scene.CheckScripts()).GetAwaiter().GetResult();
        return new JsonObject
        {
            ["ok"] = !found.Any(problem => problem.IsError),
            ["errors"] = found.Count(problem => problem.IsError),
            ["warnings"] = found.Count(problem => !problem.IsError),
            ["problems"] = new JsonArray([.. found.Take(ProblemLimit).Select(Problem)]),
        };
    }

    static JsonNode Problem(ScriptProblem problem)
    {
        var shape = new JsonObject
        {
            ["path"] = problem.Path,
            ["line"] = problem.Line,
            ["column"] = problem.Column,
            ["severity"] = problem.IsError ? "error" : "warning",
        };
        if (problem.Code.Length > 0)
        {
            shape["code"] = problem.Code;
        }
        shape["text"] = problem.Words;
        return shape;
    }

    string Existing(ToolArgs args)
    {
        var path = Checked(args.Text("path"));
        return scene.Scripts().Contains(path)
            ? path
            : throw new AiToolException("not_found", $"There is no script {path}. script_list names the scripts and script_create makes one.");
    }

    static string Checked(string path)
    {
        if (!path.StartsWith(Prefix, StringComparison.Ordinal) || !path.EndsWith(".cs", StringComparison.Ordinal))
        {
            throw new AiToolException("bad_argument", $"{path} is no C# script. A script path starts with {Prefix} and ends in .cs.");
        }
        if (path[Prefix.Length..].Split('/').Any(part => part.StartsWith('.')))
        {
            throw new AiToolException("bad_argument", $"{path} leaves the project or sits in a hidden folder. Use a plain path under {Prefix}.");
        }
        return path;
    }

    static int Occurrences(string text, string find)
    {
        var count = 0;
        for (var at = text.IndexOf(find, StringComparison.Ordinal); at >= 0; at = text.IndexOf(find, at + find.Length, StringComparison.Ordinal))
        {
            count++;
        }
        return count;
    }
}
