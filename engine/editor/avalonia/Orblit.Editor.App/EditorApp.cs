using System.ComponentModel;
using System.Diagnostics;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Rendering.Composition;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Ai.Chat;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App;

/// <summary>
/// The editor app. With a project list it opens on the launcher and edits the project chosen there. Without one
/// it edits the project the options name. Given settings, the editor keeps its layout in them.
/// </summary>
internal sealed class EditorApp(EditorOptions options, Action<EditorWindow, EditorEngine>? loaded = null, ProjectList? projects = null, EditorSettings? settings = null) : Application
{
    // A model may think for minutes over a long scene. A request that outlasts this is shown as a fault in the chat.
    static readonly TimeSpan ChatTimeout = TimeSpan.FromMinutes(5);

    EditorEngine? _engine;
    AiSession? _ai;
    HttpClient? _http;
    Lazy<AiCatalogue>? _chatTools;

    // macOS titles the app menu with Name, and says Avalonia Application when there is none.
    public override void Initialize()
    {
        Name = "Orblit Engine";
        Palette.Use(Palette.Named((settings ?? projects?.Settings())?.PaletteName()));
        EditorTheme.Apply(this);
    }

    public override void OnFrameworkInitializationCompleted()
    {
        if (ApplicationLifetime is IClassicDesktopStyleApplicationLifetime desktop)
        {
            desktop.MainWindow = projects is null ? Edit(desktop, options) : Launch(desktop, projects);
            if (OperatingSystem.IsMacOS())
            {
                ShowAppMenu(desktop);
            }
        }
        base.OnFrameworkInitializationCompleted();
    }

    // The app menu of macOS outlives each window, so it acts on the one in front. It takes the place of the
    // About Avalonia item the system menu shows when the app sets none.
    void ShowAppMenu(IClassicDesktopStyleApplicationLifetime desktop) => NativeMenu.SetMenu(this, EditorMenu.AppMenu(new Dictionary<string, MenuAction>
    {
        ["About Orblit Engine"] = new(() => (desktop.MainWindow as IAppMenuTarget)?.CopyVersion()),
        ["Editor Settings…"] = new(() => (desktop.MainWindow as IAppMenuTarget)?.OpenSettings()),
    }));

    LauncherWindow Launch(IClassicDesktopStyleApplicationLifetime desktop, ProjectList list)
    {
        var launcher = new LauncherWindow(list, InitGit);
        launcher.Opening += folder =>
        {
            var window = Edit(desktop, options with { Project = folder, Scene = ProjectSettings.MainSceneOf(folder) });
            desktop.MainWindow = window;
            window.Show();
            launcher.Close();
        };
        return launcher;
    }

    // The engine pumps the app's events inside a frame. A quit in a frame lets the engine take the one event that
    // wakes the main loop to stop, and the app then idles for ever. So a quit closes the window, and the app stops
    // once the engine is destroyed, which is after any frame.
    EditorWindow Edit(IClassicDesktopStyleApplicationLifetime desktop, EditorOptions chosen)
    {
        var window = new EditorWindow(settings: settings ?? projects?.Settings());
        ShowFromDisk(window, chosen);
        // The engine start holds the UI thread for about a second, so the first frame is drawn before it.
        window.Opened += async (_, _) =>
        {
            await ElementComposition.GetElementVisual(window)!.Compositor.RequestCompositionBatchCommitAsync().Rendered;
            StartEngine(window, chosen);
        };
        desktop.ShutdownMode = ShutdownMode.OnExplicitShutdown;
        desktop.ShutdownRequested += (_, e) =>
        {
            e.Cancel = true;
            window.Close();
        };
        window.Closed += (_, _) =>
        {
            // The link calls into the engine, so it closes first.
            _ai?.Dispose();
            if (_chatTools is { IsValueCreated: true })
            {
                _chatTools.Value.Dispose();
            }

            _http?.Dispose();
            if (_engine is null)
            {
                desktop.Shutdown();
                return;
            }
            _engine.Destroyed += () => desktop.Shutdown();
            _engine.Dispose();
        };
        return window;
    }

    // The engine reports a folder it cannot read too, so the window only says why and carries on.
    static void ShowFromDisk(EditorWindow window, EditorOptions chosen)
    {
        try
        {
            window.ShowProject(new DiskProject(chosen));
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            window.Fail(error.Message);
        }
    }

    // Git is the user's own install. Its message says why it failed, so it is passed on as it is.
    static void InitGit(string folder)
    {
        var start = new ProcessStartInfo("git", "init --quiet") { WorkingDirectory = folder, RedirectStandardError = true };
        try
        {
            using var git = Process.Start(start) ?? throw new IOException("Git did not start.");
            var error = git.StandardError.ReadToEnd();
            git.WaitForExit();
            if (git.ExitCode != 0)
            {
                throw new IOException(error.Trim());
            }
        }
        catch (Win32Exception error)
        {
            throw new IOException("Git is not installed. Untick Start a Git repository, or install Git.", error);
        }
    }

    // The session always exists, so the AI link panel can switch the link on. It starts on its own only when the person
    // left it on, and a new install has it off.
    void StartAssistantLink(EditorWindow window, EditorOptions chosen)
    {
        if ((settings ?? projects?.Settings()) is not { } store)
        {
            return;
        }

        _ai = new AiSession(window.AssistantTools, LinkRecord.PathFor(ProjectList.DataFolder(), chosen.Project), BottomBar.Version, TimeProvider.System);
        var keys = new AiSettings(store);
        var choice = new AiChoice(chosen.Project);
        // The chat has its own tools, so it works whether or not the link is on. They are made when the first message needs them.
        var http = _http = new HttpClient { Timeout = ChatTimeout };
        var tools = _chatTools = new Lazy<AiCatalogue>(window.AssistantTools);
        var chat = new ChatSession(() => ChatProviders.For(keys, choice, http), () => tools.Value);
        window.AttachAssistant(new AssistantParts(_ai, keys, choice, ClientConfig.ForUser(chosen.Project), chat));
    }

    void StartEngine(EditorWindow window, EditorOptions chosen)
    {
        try
        {
            _engine = chosen.Viewport ? EditorEngine.StartViewport(chosen) : EditorEngine.Start(chosen);
            window.Load(_engine);
            StartAssistantLink(window, chosen);
            if (_engine.CreateViewport() is { } viewport)
            {
                window.ShowViewport(viewport, _engine.OpenSide, _engine.CloseSide);
            }
            loaded?.Invoke(window, _engine);
        }
        // The window is the only place an error can be shown, so it reports every start failure.
        catch (Exception error) when (error is IOException or InvalidOperationException or TimeoutException or DllNotFoundException)
        {
            window.FailToStart(error.Message);
        }
    }
}

/// <summary>What the app menu of macOS asks of the window in front.</summary>
internal interface IAppMenuTarget
{
    void CopyVersion();

    void OpenSettings();
}
