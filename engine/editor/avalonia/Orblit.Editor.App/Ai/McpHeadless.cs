using System.ComponentModel;
using System.Text;
using Orblit.Editor.App.Shell;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// Runs the engine with no window and serves the catalogue on standard input and output. The engine lives on the
/// thread that starts it, so the loop runs on that thread and no Avalonia starts. A scene edit is an undo step
/// here too, so a batch that fails is taken back.
/// </summary>
internal static class McpHeadless
{
    public static int Run(EditorOptions options)
    {
        try
        {
            // The protocol owns standard output. Anything else that prints goes to standard error, or a client would read it as a message.
            using var protocol = new StreamWriter(NativeStdout.Take(), new UTF8Encoding(false)) { NewLine = "\n", AutoFlush = true };
            Console.SetOut(Console.Error);
            using var engine = EditorEngine.Start(options);
            var history = new EditHistory(TimeProvider.System);
            using var catalogue = new AiCatalogue(new UndoableScene(engine, history), history);
            using var input = new StreamReader(Console.OpenStandardInput(), new UTF8Encoding(false));
            new McpServer(catalogue, BottomBar.Version).Run(input, protocol);
            return 0;
        }
        // The client reads standard error, so it is the only place a start failure can be shown.
        catch (Exception error) when (error is IOException or InvalidOperationException or TimeoutException or DllNotFoundException or Win32Exception)
        {
            Console.Error.WriteLine($"The editor could not start: {error.Message}");
            return 1;
        }
    }
}
