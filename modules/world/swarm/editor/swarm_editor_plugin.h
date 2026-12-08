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

	void _request_snapshot(int in_session_id);

public:
	virtual bool has_capture(const String &in_capture) const override;
	virtual bool capture(const String &in_message, const Array &in_data_arg, int in_session_arg) override;
	virtual void setup_session(int in_session_id) override;
};

class SwarmEditorPlugin final : public EditorPlugin {
	ORBLIT_CLASS(SwarmEditorPlugin, EditorPlugin);

private:
	Ref<SwarmEditorDebugger> debugger;

protected:
	void _notification(int in_what);

public:
	SwarmEditorPlugin();
};
