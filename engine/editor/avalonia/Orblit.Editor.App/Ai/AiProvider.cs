namespace Orblit.Editor.App.Ai;

/// <summary>
/// An AI service the chat can talk to: the id the project file holds, its name, the variable that may hold its key
/// and the model the chat starts on.
/// </summary>
internal sealed record AiProvider(string Id, string Name, string KeyVariable, string DefaultModel)
{
    // shortcut: the default models are not checked against each service's own list. Replace one when its service retires it.
    public static IReadOnlyList<AiProvider> All { get; } =
    [
        new("claude", "Claude", "ANTHROPIC_API_KEY", "claude-sonnet-5-5"),
        new("gemini", "Gemini", "GEMINI_API_KEY", "gemini-2.5-pro"),
        new("openai", "OpenAI", "OPENAI_API_KEY", "gpt-5"),
    ];

    /// <summary>The provider with this id. An id the editor does not know gives the first provider.</summary>
    public static AiProvider Find(string id) => All.FirstOrDefault(provider => provider.Id == id) ?? All[0];
}
