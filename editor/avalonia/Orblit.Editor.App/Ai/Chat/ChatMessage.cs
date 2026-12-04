using System.Text.Json.Nodes;

namespace Orblit.Editor.App.Ai.Chat;

internal enum ChatRole
{
    User,
    Assistant,
    Tool,
}

/// <summary>A tool the model asked for. Args is the object the model sent.</summary>
internal sealed record ToolRequest(string Id, string Name, JsonObject Args);

/// <summary>A picture a tool answered with, as base64 and its media type.</summary>
internal sealed record ChatImage(string MimeType, string Data);

/// <summary>What a tool answered, matched to the call by its id. An error holds the tool's code and message.</summary>
internal sealed record ToolAnswer(string CallId, string Name, string Text, bool IsError, ChatImage? Image = null);

/// <summary>
/// What the model said and asked for in one reply. Echo is the reply as the service sent it, which a provider that
/// must see its own thinking come back keeps and sends again. A provider that has no such need leaves it null.
/// </summary>
internal sealed record ChatTurn(string Text, IReadOnlyList<ToolRequest> Calls, JsonNode? Echo = null);

/// <summary>One message of the conversation. Which fields are set depends on the role.</summary>
internal sealed record ChatMessage(ChatRole Role, string Text = "", ChatTurn? Turn = null, IReadOnlyList<ToolAnswer>? Results = null)
{
    public static ChatMessage FromPerson(string text) => new(ChatRole.User, text);

    public static ChatMessage FromModel(ChatTurn turn) => new(ChatRole.Assistant, turn.Text, turn);

    public static ChatMessage FromTools(IReadOnlyList<ToolAnswer> results) => new(ChatRole.Tool, Results: results);
}
