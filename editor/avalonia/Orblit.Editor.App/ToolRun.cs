using System.Diagnostics;

namespace Orblit.Editor.App;

/// <summary>How a program ended and what it printed, standard output and error together.</summary>
internal sealed record ToolResult(int ExitCode, string Output)
{
    /// <summary>The last lines that have text, which is where a program says why it failed.</summary>
    public string Tail() =>
        string.Join("\n", Output.Split('\n').Select(line => line.TrimEnd()).Where(line => line.Length > 0).TakeLast(6));
}

/// <summary>
/// Runs a program with arguments and returns its result. Throws <see cref="System.ComponentModel.Win32Exception"/> when it
/// cannot start, <see cref="OperationCanceledException"/> when the token is cancelled, and <see cref="TimeoutException"/>
/// when it runs too long. A program that was cancelled or ran too long is stopped first.
/// </summary>
internal delegate Task<ToolResult> ToolRunner(string program, IReadOnlyList<string> arguments, CancellationToken cancel);

/// <summary>A <see cref="ToolRunner"/> with its cancel token already given, which is what a packager or an upload runs through.</summary>
internal delegate Task<ToolResult> ToolCall(string program, IReadOnlyList<string> arguments);

/// <summary>The real <see cref="ToolRunner"/>. The editor wires it in one place, and tests give a stub.</summary>
internal static class ToolRun
{
    // steamcmd and a packager take minutes on a large build. An hour is a program that hung.
    static readonly TimeSpan Limit = TimeSpan.FromHours(1);

    public static Task<ToolResult> Start(string program, IReadOnlyList<string> arguments, CancellationToken cancel) => Run(program, arguments, Limit, cancel);

    public static async Task<ToolResult> Run(string program, IReadOnlyList<string> arguments, TimeSpan limit, CancellationToken cancel)
    {
        var start = new ProcessStartInfo(program)
        {
            RedirectStandardInput = true,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            UseShellExecute = false,
            CreateNoWindow = true,
        };
        foreach (var argument in arguments)
        {
            start.ArgumentList.Add(argument);
        }

        using var process = Process.Start(start)!; // UseShellExecute is off, so a program that did not start threw
        // A program that asks for a password gets none, so it fails with its own message and does not wait.
        process.StandardInput.Close();
        var output = process.StandardOutput.ReadToEndAsync();
        var errors = process.StandardError.ReadToEndAsync();
        using var stop = CancellationTokenSource.CreateLinkedTokenSource(cancel);
        stop.CancelAfter(limit);
        try
        {
            await process.WaitForExitAsync(stop.Token);
        }
        catch (OperationCanceledException)
        {
            Kill(process);
            if (cancel.IsCancellationRequested)
            {
                throw;
            }

            throw new TimeoutException($"{Path.GetFileName(program)} ran for more than {limit.TotalMinutes:0.##} minutes and was stopped.");
        }

        return new ToolResult(process.ExitCode, await output + await errors);
    }

    // The program may have ended between the cancel and the kill, which is the outcome wanted, so that is not a fault.
    static void Kill(Process process)
    {
        try
        {
            process.Kill(entireProcessTree: true);
        }
        catch (InvalidOperationException)
        {
        }
    }
}
