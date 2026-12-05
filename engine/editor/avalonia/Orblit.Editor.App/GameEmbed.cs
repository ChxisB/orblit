using Avalonia;
using Avalonia.Controls;
using Orblit.Ui;

namespace Orblit.Editor.App;

/// <summary>Where the picture of an embedded game goes in the editor's window.</summary>
internal interface IGameLayer
{
    /// <summary>Draws the game's layer over this area of the window, in the window's units from its top left.</summary>
    void Place(long contextId, Rect area);

    /// <summary>Takes the game's layer out of the window.</summary>
    void Clear();
}

/// <summary>A game that draws into the editor's window from a process of its own.</summary>
internal interface IEmbeddedGame
{
    /// <summary>The id of the layer the game draws into, or zero while it has none.</summary>
    long ContextId { get; }

    /// <summary>Tells the game how many pixels it has to draw into.</summary>
    void Resize(int width, int height);

    void Focus(bool focused);

    void Pointer(bool inside);

    /// <summary>Where the keys and the mouse go, which is the game and not the editor's own engine.</summary>
    ISceneInput Input { get; }
}

/// <summary>
/// Keeps an embedded game's picture over a control of the editor, and tells the game the control's size. The
/// picture shows only while the game has a layer and the control is on screen.
/// </summary>
internal sealed class GameEmbed
{
    readonly IGameLayer _layer;
    readonly Control _stage;
    readonly Window _window;
    IEmbeddedGame? _game;
    Rect _area;
    long _context;
    PixelSize _sent;

    /// <summary>The flags that make a game draw into this process's window, and tell it whose.</summary>
    internal static IReadOnlyList<string> Flags { get; } = ["--embedded", "--wid", "1", "--editor-pid", Environment.ProcessId.ToString(System.Globalization.CultureInfo.InvariantCulture)];

    internal GameEmbed(IGameLayer layer, Control stage, Window window)
    {
        _layer = layer;
        _stage = stage;
        _window = window;
        // The control moves when a column beside it resizes, so its size alone does not say where the picture goes.
        stage.LayoutUpdated += (_, _) => Apply();
    }

    /// <summary>The game whose picture shows now, or null while none does.</summary>
    internal IEmbeddedGame? Showing => _context == 0 ? null : _game;

    /// <summary>Follows this game, or none. Call again when the game's layer may have appeared or gone.</summary>
    internal void Follow(IEmbeddedGame? game)
    {
        _game = game;
        Apply();
    }

    void Apply()
    {
        if (_game is not { ContextId: not 0 } game || !_stage.IsEffectivelyVisible || _stage.TranslatePoint(default, _window) is not { } corner)
        {
            Hide();
            return;
        }

        var area = new Rect(corner, _stage.Bounds.Size);
        if (area == _area && game.ContextId == _context)
        {
            return;
        }

        _area = area;
        _context = game.ContextId;
        _layer.Place(_context, area);
        var size = new PixelSize((int)Math.Round(area.Width * _window.RenderScaling), (int)Math.Round(area.Height * _window.RenderScaling));
        if (size != _sent && size.Width > 0 && size.Height > 0)
        {
            _sent = size;
            game.Resize(size.Width, size.Height);
        }
    }

    void Hide()
    {
        if (_context == 0)
        {
            return;
        }

        _layer.Clear();
        _area = default;
        _context = 0;
        _sent = default;
    }
}
