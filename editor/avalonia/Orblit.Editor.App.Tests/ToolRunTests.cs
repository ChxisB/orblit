namespace Orblit.Editor.App.Tests;

public sealed class ToolRunTests : IDisposable
{
    readonly string _root = Directory.CreateTempSubdirectory("orblit-tool").FullName;

    public void Dispose() => Directory.Delete(_root, true);

    [Fact]
    public async Task A_program_that_works_returns_code_0_and_both_streams()
    {
        // The stub is a shell script, which Windows does not run.
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        var result = await ToolRun.Start("/bin/sh", ["-c", "echo out; echo err >&2; exit 0"], default);

        Assert.Equal(0, result.ExitCode);
        Assert.Contains("out", result.Output);
        Assert.Contains("err", result.Output);
    }

    [Fact]
    public async Task A_program_that_fails_returns_its_code_and_what_it_printed()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        var result = await ToolRun.Start("/bin/sh", ["-c", "echo no license; exit 4"], default);

        Assert.Equal(4, result.ExitCode);
        Assert.Equal("no license", result.Tail());
    }

    [Fact]
    public async Task A_program_that_reads_a_password_gets_nothing_and_does_not_wait()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        var result = await ToolRun.Start("/bin/sh", ["-c", "read answer; echo got [$answer]"], default).WaitAsync(TimeSpan.FromSeconds(10));

        Assert.Contains("got []", result.Output);
    }

    [Fact]
    public async Task An_argument_with_spaces_and_quotes_arrives_whole()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        var result = await ToolRun.Start("/bin/sh", ["-c", "printf '%s' \"$1\"", "sh", "a b \"c\" ; d"], default);

        Assert.Equal("a b \"c\" ; d", result.Output);
    }

    [Fact]
    public async Task A_program_that_is_not_there_throws()
    {
        await Assert.ThrowsAsync<System.ComponentModel.Win32Exception>(() => ToolRun.Start(Path.Combine(_root, "missing"), [], default));
    }

    [Fact]
    public async Task A_program_that_runs_past_the_limit_is_stopped_and_the_run_says_so()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        var pidFile = Path.Combine(_root, "limit.pid");

        var error = await Assert.ThrowsAsync<TimeoutException>(
            () => ToolRun.Run("/bin/sh", ["-c", $"echo $$ > '{pidFile}'; sleep 30"], TimeSpan.FromMilliseconds(500), default).WaitAsync(TimeSpan.FromSeconds(20)));

        Assert.Contains("sh ran for more than", error.Message);
        await Gone(pidFile);
    }

    [Fact]
    public async Task A_cancel_stops_the_program_and_the_run_is_cancelled()
    {
        if (OperatingSystem.IsWindows())
        {
            return;
        }

        var pidFile = Path.Combine(_root, "cancel.pid");
        using var cancel = new CancellationTokenSource();

        var run = ToolRun.Run("/bin/sh", ["-c", $"echo $$ > '{pidFile}'; sleep 30"], TimeSpan.FromMinutes(5), cancel.Token);
        for (var tries = 0; tries < 500 && !File.Exists(pidFile); tries++)
        {
            await Task.Delay(10);
        }

        await cancel.CancelAsync();

        await Assert.ThrowsAnyAsync<OperationCanceledException>(() => run.WaitAsync(TimeSpan.FromSeconds(20)));
        await Gone(pidFile);
    }

    // The program wrote its process id before it slept. A stopped program is gone soon after the run ends.
    static async Task Gone(string pidFile)
    {
        var pid = int.Parse((await File.ReadAllTextAsync(pidFile)).Trim());
        for (var tries = 0; tries < 200; tries++)
        {
            try
            {
                using var process = System.Diagnostics.Process.GetProcessById(pid);
                if (process.HasExited)
                {
                    return;
                }
            }
            catch (ArgumentException)
            {
                return;
            }

            await Task.Delay(10);
        }

        Assert.Fail($"Process {pid} is still running.");
    }

    [Fact]
    public void The_tail_keeps_the_last_six_lines_that_have_text()
    {
        var output = string.Join("\n", Enumerable.Range(1, 9).Select(n => n % 2 == 0 ? "" : $"line {n}"));

        Assert.Equal("line 1\nline 3\nline 5\nline 7\nline 9", new ToolResult(1, output).Tail());
        Assert.Equal("c\nd\ne\nf\ng\nh", new ToolResult(1, "a\nb\nc\nd\ne\nf\ng\nh\n").Tail());
    }
}
