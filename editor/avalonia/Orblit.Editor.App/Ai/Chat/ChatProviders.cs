namespace Orblit.Editor.App.Ai.Chat;

/// <summary>Makes the chat's provider for a service. It is the one place that knows which class talks to which.</summary>
internal static class ChatProviders
{
    /// <summary>The provider the project chose, with the key the person typed or the variable holds.</summary>
    public static IChatProvider For(AiSettings settings, AiChoice choice, HttpClient http)
    {
        var provider = choice.Provider();
        return settings.KeyOf(provider).Length == 0
            ? throw new ChatException($"Add a {provider.Name} key in Project settings, AI.")
            : Create(provider, choice.Model(provider), () => settings.KeyOf(provider), http);
    }

    public static IChatProvider Create(AiProvider provider, string model, Func<string> key, HttpClient http)
    {
        var channel = new ChatChannel(http, provider.Name, key);
        return provider.Id switch
        {
            "claude" => new AnthropicProvider(channel, model),
            "gemini" => new GeminiProvider(channel, model),
            "openai" => new OpenAiProvider(channel, model),
            _ => throw new ArgumentException($"There is no chat for {provider.Id}.", nameof(provider)),
        };
    }
}
