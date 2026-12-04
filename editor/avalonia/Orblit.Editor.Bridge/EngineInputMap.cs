namespace Orblit.Editor.Bridge;

/// <summary>What the engine says about the actions it holds before a project adds its own.</summary>
public sealed class EngineInputMap(EngineHost host)
{
    /// <summary>The built-in actions, such as ui_accept, as project.orblit would hold them, in name order.</summary>
    public string BuiltInActionsText() => host.InputMapGetBuiltinActionsText(host.Singleton("InputMap"));
}
