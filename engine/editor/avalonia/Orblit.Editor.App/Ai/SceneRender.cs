using System.Buffers.Binary;
using System.ComponentModel;

namespace Orblit.Editor.App.Ai;

/// <summary>How an engine process ended. The tail is the last lines it printed, kept for a message when it failed.</summary>
internal sealed record EngineRun(int ExitCode, bool TimedOut, IReadOnlyList<string> Tail);

/// <summary>Runs the engine program with arguments and waits for it. It kills the process when the time is up.</summary>
internal interface IEngineRunner
{
    EngineRun Run(IReadOnlyList<string> arguments, TimeSpan limit);
}

/// <summary>What to draw: a saved scene of a project, for this many frames.</summary>
internal sealed record RenderRequest(string Project, string Scene, int Frames);

/// <summary>A picture the engine drew. The size is the one the file has, which the project's window settings choose.</summary>
internal sealed record RenderedScene(byte[] Png, int Width, int Height);

/// <summary>
/// Draws a saved scene in an engine process of its own, because the editor's engine draws into its own window and
/// there is one engine in a process. The engine plays the scene for a few frames and writes each to a PNG. The
/// last frame is the picture.
/// </summary>
internal sealed class SceneRender(IEngineRunner runner, TimeSpan limit)
{
    const string Stem = "frame";
    const int FramesPerSecond = 10;
    const int TailLines = 6;
    const int PngHeader = 24;
    static readonly byte[] s_signature = [0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A];

    public RenderedScene Render(RenderRequest request)
    {
        var folder = Directory.CreateTempSubdirectory("orblit-render-");
        try
        {
            var run = Run(request, folder.FullName);
            Refuse(run);
            return Read(Last(folder.FullName), run);
        }
        finally
        {
            Delete(folder);
        }
    }

    EngineRun Run(RenderRequest request, string folder)
    {
        try
        {
            return runner.Run(Arguments(request, folder), limit);
        }
        catch (Win32Exception e)
        {
            throw new AiToolException("refused", $"The engine program could not start. {e.Message}", e);
        }
        catch (FileNotFoundException e)
        {
            throw new AiToolException("refused", $"The engine program could not be found. {e.Message}", e);
        }
    }

    // The movie path must be absolute, or the engine reads it as a path under res://. The engine adds the frame number to the name.
    static List<string> Arguments(RenderRequest request, string folder) =>
    [
        "--path", request.Project,
        "--write-movie", Path.Combine(folder, $"{Stem}.png"),
        "--fixed-fps", FramesPerSecond.ToString(),
        "--quit-after", request.Frames.ToString(),
        "--audio-driver", "Dummy",
        request.Scene,
    ];

    void Refuse(EngineRun run)
    {
        if (run.TimedOut)
        {
            throw new AiToolException("refused", $"The engine did not finish in {limit.TotalSeconds:0} seconds and was stopped.{Output(run)}");
        }

        if (run.ExitCode != 0)
        {
            throw new AiToolException("refused", $"The engine stopped with code {run.ExitCode}. A machine with no display cannot draw.{Output(run)}");
        }
    }

    static string Output(EngineRun run) =>
        run.Tail.Count == 0 ? "" : $" It printed: {string.Join(" | ", run.Tail.TakeLast(TailLines))}";

    static string Last(string folder) =>
        Directory.GetFiles(folder, $"{Stem}*.png").Order(StringComparer.Ordinal).LastOrDefault()
        ?? throw new AiToolException("refused", "The engine ended and left no picture.");

    static RenderedScene Read(string file, EngineRun run)
    {
        var bytes = File.ReadAllBytes(file);
        if (bytes.Length < PngHeader || !bytes.AsSpan(0, s_signature.Length).SequenceEqual(s_signature))
        {
            throw new AiToolException("refused", $"The engine wrote a file that is not a PNG picture.{Output(run)}");
        }

        return new RenderedScene(
            bytes,
            BinaryPrimitives.ReadInt32BigEndian(bytes.AsSpan(16)),
            BinaryPrimitives.ReadInt32BigEndian(bytes.AsSpan(20)));
    }

    // The picture is already in memory, so a folder the system will not let go of is only litter in the temp folder.
    static void Delete(DirectoryInfo folder)
    {
        try
        {
            folder.Delete(true);
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException)
        {
        }
    }
}
