namespace Orblit.Editor.Bridge;

/// <summary>
/// The 2D view drawn beside the 3D one. A SubViewport that shares the stage root's 2D world, so it draws the
/// scene's canvas items without a second copy of them. It has a camera and a backdrop of its own and no 3D. It sits
/// under the stage root, beside the scene and not in it, so the outline never lists it and a save never packs it.
/// Dispose it before the host.
/// </summary>
public sealed class PlanarSide : IDisposable
{
    // SubViewport.UpdateMode. The default draws only while something shows the texture, and a readback does not count.
    const long UpdateAlways = 4;

    readonly EngineHost _host;
    readonly nint _viewport;

    public PlanarSide(EngineHost host)
    {
        _host = host;
        var root = EditorWorld.StageRoot(host);
        _viewport = EditorWorld.Add(host, root, "SubViewport", "EditorPlanarViewport");
        host.ObjectSet(_viewport, "disable_3d", true);
        host.ObjectSet(_viewport, "render_target_update_mode", UpdateAlways);
        // The call hands back a counted reference. The viewport keeps its own.
        var world = host.ViewportGetWorld2D(root);
        host.ViewportSetWorld2D(_viewport, world);
        host.Release(world);
        Camera = new PlanarCamera(host, _viewport);
        Camera.SetOn(true);
        Readback = new ViewportReadback(host, _viewport);
    }

    public PlanarCamera Camera { get; }

    public ViewportReadback Readback { get; }

    public void Dispose()
    {
        Readback.Dispose();
        // The camera and the backdrop are children, so they go with it.
        _host.EntityQueueDestroy(_viewport);
    }
}
