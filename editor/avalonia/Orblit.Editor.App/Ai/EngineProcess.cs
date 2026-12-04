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

        var tail = new LastLines(TailLines);
        using var process = new Process { StartInfo = start };
        process.OutputDataReceived += (_, line) => tail.Add(line.Data);
        process.ErrorDataReceived += (_, line) => tail.Add(line.Data);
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
        return new EngineRun(finished ? process.ExitCode : -1, !finished, tail.Snapshot());
    }
}

/// <summary>The last few lines a process wrote. Output and error arrive on different threads, so each call takes the lock.</summary>
internal sealed class LastLines(int size)
{
    readonly Queue<string> _lines = new();

    public void Add(string? line)
    {
        if (line is null)
        {
            return;
        }

        lock (_lines)
        {
            _lines.Enqueue(line);
            if (_lines.Count > size)
            {
                _lines.Dequeue();
            }
        }
    }

    public string[] Snapshot()
    {
        lock (_lines)
        {
            return [.. _lines];
        }
    }
}
