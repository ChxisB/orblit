using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai;

/// <summary>What the render tool asks of the editor that holds the open scene. Both run apart from the owner thread.</summary>
/// <param name="HasEdits">Whether the open scene has edits that no file holds.</param>
/// <param name="Save">Saves the open scene, or throws an <see cref="AiToolException"/> when it cannot.</param>
internal sealed record OpenScene(Func<bool> HasEdits, Action Save);

/// <summary>The tool that draws a saved scene, 2D or 3D, so an assistant can look at what it built.</summary>
internal sealed class RenderTools(IProjectFiles project, SceneRender render, OpenScene open)
{
    const int DefaultFrames = 6;
    const int MaxFrames = 120;

    public IEnumerable<AiTool> All() =>
    [
        new("render_scene", "Draws a scene in an engine of its own and answers a picture of the last frame. It draws the file as saved. The answer says saved false when the open scene has edits the picture lacks, so call scene_save, or pass save true. It plays the scene for a few frames, so a script runs in it. The picture has the size the project's window settings give, and the answer states it. A window shows for a moment. A machine with no display cannot draw.",
            AiSchema.Of(
                new AiArg("scene", "string", "The scene file to draw. The open scene when left out.") { Optional = true },
                new AiArg("frames", "integer", $"How many frames to play before the picture, from 1 to {MaxFrames}. The default is {DefaultFrames}. Raise it for a scene that moves into place.") { Optional = true },
                new AiArg("save", "boolean", "Save the open scene first, when it has edits and is the scene drawn. False when left out.") { Optional = true }),
            AiKind.Read, Render) { Slow = true },
    ];

    JsonNode Render(ToolArgs args)
    {
        var scene = Scene(args);
        var frames = Frames(args);
        var lacksEdits = LacksEdits(scene);
        if (lacksEdits && args.Flag("save", false))
        {
            open.Save();
            lacksEdits = false;
        }

        var picture = render.Render(new RenderRequest(project.ProjectFolder, scene, frames));
        return new JsonObject
        {
            ["scene"] = scene,
            ["saved"] = !lacksEdits,
            ["width"] = picture.Width,
            ["height"] = picture.Height,
            ["image"] = new JsonObject { ["mime_type"] = "image/png", ["data"] = Convert.ToBase64String(picture.Png) },
        };
    }

    // The picture comes from the file, so edits of the open scene that no file holds are missing from it.
    bool LacksEdits(string scene) => scene == project.SceneFile && open.HasEdits();

    string Scene(ToolArgs args)
    {
        var scene = args.Optional("scene") ?? project.SceneFile;
        if (scene.Length == 0)
        {
            throw new AiToolException("no_scene", "No scene is open and none was named. Call scene_open, or name a scene in the scene argument.");
        }

        return project.Scenes().Contains(scene)
            ? scene
            : throw new AiToolException("not_found", $"There is no scene {scene}. project_info lists the scenes.");
    }

    static int Frames(ToolArgs args)
    {
        var frames = args.Whole("frames") ?? DefaultFrames;
        return frames is >= 1 and <= MaxFrames
            ? frames
            : throw new AiToolException("bad_argument", $"The argument frames must be from 1 to {MaxFrames}.");
    }
}
