namespace Orblit.Editor.App.Ai;

internal sealed record AiCall(DateTimeOffset At, string Tool, bool Ok);

/// <summary>
/// The last calls an assistant made, for the editor's log. It keeps the tool's name and whether it worked. It never
/// keeps the arguments or the answer, so nothing a person typed or a model wrote lands here.
/// </summary>
internal sealed class CallLog(TimeProvider time, int capacity = 100)
{
    readonly Queue<AiCall> _calls = new();

    /// <summary>Raised on the thread that added the call, after it is in the log. A view posts it to the UI thread.</summary>
    public event Action? Added;

    /// <summary>Safe to call from any thread, because the link calls from its own.</summary>
    public void Add(string tool, bool ok)
    {
        lock (_calls)
        {
            _calls.Enqueue(new AiCall(time.GetLocalNow(), tool, ok));
            while (_calls.Count > capacity)
            {
                _calls.Dequeue();
            }
        }

        Added?.Invoke(); // outside the lock, so a listener that reads the log does not wait on it
    }

    /// <summary>The calls, oldest first.</summary>
    public IReadOnlyList<AiCall> Recent()
    {
        lock (_calls)
        {
            return [.. _calls];
        }
    }
}
