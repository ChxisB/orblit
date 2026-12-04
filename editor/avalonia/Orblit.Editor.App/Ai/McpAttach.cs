using System.Net;
using System.Net.Http.Headers;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai;

/// <summary>
/// Lets an assistant that starts a program on standard input and output work in an editor that is already open. It
/// forwards each line to the editor's live link and writes the answer back. The editor may open after this program
/// starts, so the link's record is read again for every line.
/// </summary>
internal static class McpAttach
{
    const int Unavailable = -32000;

    const string NotOpen = "No editor has this project open with its AI link on. Open the project in the editor, turn the AI link on, then call again.";

    public static int Run(string recordFile, TextReader input, TextWriter output)
    {
        // The client owns the timeout. A script check can take a whole build.
        using var client = new HttpClient { Timeout = Timeout.InfiniteTimeSpan };
        for (var line = input.ReadLine(); line is not null; line = input.ReadLine())
        {
            if (!string.IsNullOrWhiteSpace(line) && Answer(client, recordFile, line) is { } answer)
            {
                output.WriteLine(answer);
                output.Flush();
            }
        }
        return 0;
    }

    static string? Answer(HttpClient client, string recordFile, string line)
    {
        if (LinkRecord.Read(recordFile) is not { } link)
        {
            return Failure(line, NotOpen);
        }
        try
        {
            using var request = new HttpRequestMessage(HttpMethod.Post, $"http://localhost:{link.Port}/")
            {
                Content = new StringContent(line, Encoding.UTF8, "application/json"),
            };
            request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", link.Token);
            using var response = client.Send(request);
            return response.StatusCode switch
            {
                HttpStatusCode.OK => new StreamReader(response.Content.ReadAsStream(), Encoding.UTF8).ReadToEnd(),
                HttpStatusCode.Accepted => null,
                var status => Failure(line, $"The editor's link answered {(int)status}. Turn the AI link off and on again in the editor."),
            };
        }
        // A record left by an editor that has since closed points at a port nothing listens on.
        catch (Exception e) when (e is HttpRequestException or IOException)
        {
            return Failure(line, NotOpen);
        }
    }

    // A notification has no id and gets no answer, even a failure.
    static string? Failure(string line, string message) => Id(line) is { } id
        ? new JsonObject
        {
            ["jsonrpc"] = "2.0",
            ["id"] = id,
            ["error"] = new JsonObject { ["code"] = Unavailable, ["message"] = message },
        }.ToJsonString()
        : null;

    static JsonNode? Id(string line)
    {
        try
        {
            return JsonNode.Parse(line) is JsonObject request ? request["id"]?.DeepClone() : null;
        }
        catch (JsonException)
        {
            return null;
        }
    }
}
