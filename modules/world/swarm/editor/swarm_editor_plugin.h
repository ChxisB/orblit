/**************************************************************************/
/*  swarm_editor_plugin.h                                                 */

#pragma once

#include "editor/debugger/editor_debugger_plugin.h"
#include "editor/plugins/editor_plugin.h"

class SwarmDebuggerPanel;

// Adds a Swarm tab to the debugger of every session. The tab asks a running game for a snapshot once a
// second while it is on screen.
class SwarmEditorDebugger final : public EditorDebuggerPlugin {
	ORBLIT_CLASS(SwarmEditorDebugger, EditorDebuggerPlugin);

private:
	HashMap<int, SwarmDebuggerPanel *> panels;

	void _request_snapshot(int p_session_id);

public:
	virtual bool has_capture(const String &p_capture) const override;
	virtual bool capture(const String &p_message, const Array &p_data, int p_session) override;
	virtual void setup_session(int p_session_id) override;
};

class SwarmEditorPlugin final : public EditorPlugin {
	ORBLIT_CLASS(SwarmEditorPlugin, EditorPlugin);

private:
	Ref<SwarmEditorDebugger> debugger;

protected:
	void _notification(int p_what);

public:
	SwarmEditorPlugin();
};
