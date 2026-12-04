/**************************************************************************/
/*  editor_debugger_plugin.h                                              */

#pragma once

#include "core/object/ref_counted.h"
#include "core/object/script_language.h"
#include "scene/ui/control.h"

class ScriptEditorDebugger;

class EditorDebuggerSession : public RefCounted {
	ORBLIT_CLASS(EditorDebuggerSession, RefCounted);

private:
	HashSet<Control *> tabs;

	ScriptEditorDebugger *debugger = nullptr;
	ObjectID debugger_id;

	void _breaked(bool in_really_did, bool in_can_debug, const String &in_message, bool in_has_stackdump);
	void _started();
	void _stopped();

protected:
	static void register_members();

public:
	void detach_debugger();

	void add_session_tab(Control *in_tab);
	void remove_session_tab(Control *in_tab);
	void send_message(const String &in_message, const Array &in_args = Array());
	void toggle_profiler(const String &in_profiler, bool in_enable, const Array &in_data_arg = Array());
	bool is_breaked();
	bool is_debuggable();
	bool is_active();

	void set_breakpoint(const String &in_path, int in_line, bool in_enabled);

	EditorDebuggerSession(ScriptEditorDebugger *in_debugger);
	~EditorDebuggerSession();
};

class EditorDebuggerPlugin : public RefCounted {
	ORBLIT_CLASS(EditorDebuggerPlugin, RefCounted);

private:
	List<Ref<EditorDebuggerSession>> sessions;

protected:
	static void register_members();

public:
	void create_session(ScriptEditorDebugger *in_debugger);
	void clear();

	virtual void setup_session(int in_idx_arg);
	virtual bool capture(const String &in_message, const Array &in_data_arg, int in_session_arg);
	virtual bool has_capture(const String &in_capture) const;

	Ref<EditorDebuggerSession> get_session(int in_session_id);
	Array get_sessions();

	ORBLIT_VIRTUAL3R(bool, _capture, const String &, const Array &, int);
	ORBLIT_VIRTUAL1RC(bool, _has_capture, const String &);
	ORBLIT_VIRTUAL1(_setup_session, int);

	virtual void goto_script_line(const Ref<Script> &in_script, int in_line);
	virtual void breakpoints_cleared_in_tree();
	virtual void breakpoint_set_in_tree(const Ref<Script> &in_script, int in_line, bool in_enabled);

	ORBLIT_VIRTUAL2(_goto_script_line, const Ref<Script> &, int);
	ORBLIT_VIRTUAL0(_breakpoints_cleared_in_tree);
	ORBLIT_VIRTUAL3(_breakpoint_set_in_tree, const Ref<Script> &, int, bool);

	EditorDebuggerPlugin();
	~EditorDebuggerPlugin();
};
