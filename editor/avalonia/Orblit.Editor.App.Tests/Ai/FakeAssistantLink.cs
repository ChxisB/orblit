using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Shell;

namespace Orblit.Editor.App.Tests.Ai;

/// <summary>A link that opens no socket. It turns on, turns off, or refuses with the exception it is given.</summary>
internal sealed class FakeAssistantLink(TimeProvider time) : IAssistantLink
{
    public bool IsOn { get; private set; }

    public CallLog Log { get; } = new(time);

    public Exception? Refuses { get; set; }

    public void TurnOn()
    {
        if (Refuses is not null)
        {
            throw Refuses;
        }

        IsOn = true;
    }

    public void TurnOff() => IsOn = false;
}
