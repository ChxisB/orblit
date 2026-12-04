/**************************************************************************/
/*  multiplayer_editor_plugin.h                                           */

#pragma once

#include "editor/debugger/editor_debugger_plugin.h"
#include "editor/plugins/editor_plugin.h"

class EditorNetworkProfiler;
class MultiplayerEditorDebugger : public EditorDebuggerPlugin {
	ORBLIT_CLASS(MultiplayerEditorDebugger, EditorDebuggerPlugin);

private:
	HashMap<int, EditorNetworkProfiler *> profilers;

	void _open_request(const String &in_path);
	void _profiler_activate(bool in_enable, int in_session_id);

protected:
	static void register_members();

public:
	virtual bool has_capture(const String &in_capture) const override;
	virtual bool capture(const String &in_message, const Array &in_data_arg, int in_index) override;
	virtual void setup_session(int in_session_id) override;
};

class ReplicationEditor;

class MultiplayerEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(MultiplayerEditorPlugin, EditorPlugin);

private:
	ReplicationEditor *repl_editor = nullptr;
	Ref<MultiplayerEditorDebugger> debugger;

	void _open_request(const String &in_path);
	void _node_removed(Entity *in_node_arg);

	void _pinned();

protected:
	void _notification(int in_what);

public:
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;

	MultiplayerEditorPlugin();
};
