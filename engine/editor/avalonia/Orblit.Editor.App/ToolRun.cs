using System.Diagnostics;

namespace Orblit.Editor.App;

/// <summary>How a program ended and what it printed, standard output and error together.</summary>
internal sealed record ToolResult(int ExitCode, string Output)
{
    /// <summary>The last lines that have text, which is where a program says why it failed.</summary>
    public string Tail() =>
        string.Join("\n", Output.Split('\n').Select(line => line.TrimEnd()).Where(line => line.Length > 0).TakeLast(6));
}

/// <summary>Runs a program with arguments and returns its result. Throws <see cref="System.ComponentModel.Win32Exception"/> when it cannot start.</summary>
internal delegate Task<ToolResult> ToolRunner(string program, IReadOnlyList<string> arguments);

/// <summary>The real <see cref="ToolRunner"/>. The editor wires it in one place, and tests give a stub.</summary>
internal static class ToolRun
{
    public static async Task<ToolResult> Start(string program, IReadOnlyList<string> arguments)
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
        await process.WaitForExitAsync();
        return new ToolResult(process.ExitCode, await output + await errors);
    }
}
