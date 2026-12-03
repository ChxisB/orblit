using System.Diagnostics;
using Orblit.Editor.Bridge;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// Runs the engine program beside the editor. Its output is read as it comes and only the last lines are kept, so a
/// chatty engine cannot fill a pipe and stall. A process that runs past the limit is killed with its children.
/// </summary>
internal sealed class EngineProcess : IEngineRunner
{
    const int TailLines = 20;

    public EngineRun Run(IReadOnlyList<string> arguments, TimeSpan limit)
    {
        var start = new ProcessStartInfo(EditorEngine.PlayerPath(EngineLibrary.Find()))
        {
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            RedirectStandardInput = true, // an engine that read the inherited stdin would take the assistant's requests in --mcp mode
        };
        foreach (var argument in arguments)
        {
            start.ArgumentList.Add(argument);
        }

        Queue<string> tail = new();
        void Keep(object sender, DataReceivedEventArgs line)
        {
            if (line.Data is null)
            {
                return;
            }

            lock (tail)
            {
                tail.Enqueue(line.Data);
                if (tail.Count > TailLines)
                {
                    tail.Dequeue();
                }
            }
        }

        using var process = new Process { StartInfo = start };
        process.OutputDataReceived += Keep;
        process.ErrorDataReceived += Keep;
        process.Start();
        process.StandardInput.Close();
        process.BeginOutputReadLine();
        process.BeginErrorReadLine();
        var finished = process.WaitForExit(limit);
        if (!finished)
        {
            process.Kill(true);
        }

        // The parameterless wait returns once the output streams have closed, so the tail is whole.
        process.WaitForExit();
        lock (tail)
        {
            return new EngineRun(finished ? process.ExitCode : -1, !finished, [.. tail]);
        }
    }
}
