using System.Net;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// One editor's live link for an assistant. Turning it on opens the loopback listener and writes the record a
/// program outside the editor reads to find it. Turning it off, or closing the editor, closes the listener and
/// removes the record, so a client never reads a port that nobody listens on.
/// </summary>
internal sealed class AiSession(Func<AiCatalogue> tools, string recordFile, string version, TimeProvider time) : IDisposable
{
    AiCatalogue? _catalogue;
    LiveLink? _link;
    LinkRecord? _record;

    public CallLog Log { get; } = new(time);

    public bool IsOn => _link is not null;

    public void TurnOn()
    {
        if (IsOn)
        {
            return;
        }
        var catalogue = tools();
        LiveLink? link = null;
        LinkRecord record;
        try
        {
            var token = LinkRecord.NewToken();
            link = new LiveLink(new McpServer(catalogue, version), token);
            record = new LinkRecord(link.Port, token);
            record.Write(recordFile);
        }
        // A link with no record cannot be found, so it is closed rather than left listening.
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or HttpListenerException)
        {
            link?.Dispose();
            catalogue.Dispose();
            throw;
        }
        catalogue.Called += Log.Add;
        (_catalogue, _link, _record) = (catalogue, link, record);
    }

    public void TurnOff()
    {
        if (_link is null)
        {
            return;
        }
        _link.Dispose();
        _catalogue!.Called -= Log.Add; // set together with the link
        _catalogue.Dispose();
        // Another editor may have opened the same project since, and its record is not ours to remove.
        if (LinkRecord.Read(recordFile) == _record)
        {
            RemoveRecord();
        }
        (_catalogue, _link, _record) = (null, null, null);
    }

    public void Dispose() => TurnOff();

    // A client may hold the file open for a moment. Closing the editor must not fail on that, and a record left behind
    // names a closed port, which a client reads as no editor.
    void RemoveRecord()
    {
        try
        {
            File.Delete(recordFile);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            // Nothing else to do: the editor is closing or the link is off.
        }
    }
}
