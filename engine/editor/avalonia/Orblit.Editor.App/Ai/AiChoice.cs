namespace Orblit.Editor.App.Ai;

/// <summary>
/// Which service and model this project's chat uses, kept in the project's [ai] section. No key goes here, so a
/// project can be shared with the choice and without anything secret.
/// </summary>
internal sealed class AiChoice(string project)
{
    const string Section = "ai";
    const string ProviderKey = "chat_provider=";
    const string ModelKey = "chat_model_";

    /// <summary>The service the project chose, or the first one when it has not chosen.</summary>
    public AiProvider Provider() => AiProvider.Find(ProjectSettings.StringOf(project, ProviderKey));

    /// <summary>The model the project chose for the service, or the service's own default.</summary>
    public string Model(AiProvider provider) =>
        ProjectSettings.StringOf(project, $"{ModelKey}{provider.Id}=") is { Length: > 0 } model ? model : provider.DefaultModel;

    /// <summary>Writes the choice. Throws <see cref="IOException"/> when project.orblit cannot be written.</summary>
    public void SetProvider(AiProvider provider) =>
        ProjectSettings.SetValue(project, Section, ProviderKey + ProjectSettings.Quote(provider.Id));

    /// <summary>
    /// Writes the model for a service. A model id has no spaces, so a paste with a line break cannot add a line to the
    /// project file. Throws <see cref="IOException"/> when project.orblit cannot be written.
    /// </summary>
    public void SetModel(AiProvider provider, string model) =>
        ProjectSettings.SetValue(project, Section, $"{ModelKey}{provider.Id}={ProjectSettings.Quote(AiSettings.Clean(model))}");
}
