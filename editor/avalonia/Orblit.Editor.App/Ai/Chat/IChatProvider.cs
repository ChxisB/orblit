namespace Orblit.Editor.App.Ai.Chat;

/// <summary>What the chat needs of a language model service: one reply to the conversation so far.</summary>
internal interface IChatProvider
{
    /// <summary>The service's name, as the person sees it. A conversation belongs to one service.</summary>
    string Service { get; }

    Task<ChatTurn> Send(IReadOnlyList<ChatMessage> messages, IReadOnlyCollection<AiTool> tools, CancellationToken token);
}

/// <summary>
/// A request to a service failed in a way the person can act on. The message is plain words and never holds the key.
/// </summary>
internal sealed class ChatException(string message, Exception? inner = null) : Exception(message, inner);
