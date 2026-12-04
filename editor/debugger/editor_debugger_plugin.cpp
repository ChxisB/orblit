/**************************************************************************/
/*  editor_debugger_plugin.cpp                                            */

#include "editor_debugger_plugin.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/debugger/script_editor_debugger.h"

void EditorDebuggerSession::_breaked(bool in_really_did, bool in_can_debug, const String &in_message, bool in_has_stackdump) {
	if (in_really_did) {
		emit_signal(CACHED_NAME("breaked"), in_can_debug);
	} else {
		emit_signal(CACHED_NAME("continued"));
	}
}

void EditorDebuggerSession::_started() {
	emit_signal(CACHED_NAME("started"));
}

void EditorDebuggerSession::_stopped() {
	emit_signal(CACHED_NAME("stopped"));
}

void EditorDebuggerSession::register_members() {
	ClassRegistry::bind_method(D_METHOD("send_message", "message", "data"), &EditorDebuggerSession::send_message, DEFVAL(Array()));
	ClassRegistry::bind_method(D_METHOD("toggle_profiler", "profiler", "enable", "data"), &EditorDebuggerSession::toggle_profiler, DEFVAL(Array()));
	ClassRegistry::bind_method(D_METHOD("is_breaked"), &EditorDebuggerSession::is_breaked);
	ClassRegistry::bind_method(D_METHOD("is_debuggable"), &EditorDebuggerSession::is_debuggable);
	ClassRegistry::bind_method(D_METHOD("is_active"), &EditorDebuggerSession::is_active);
	ClassRegistry::bind_method(D_METHOD("add_session_tab", "control"), &EditorDebuggerSession::add_session_tab);
	ClassRegistry::bind_method(D_METHOD("remove_session_tab", "control"), &EditorDebuggerSession::remove_session_tab);
	ClassRegistry::bind_method(D_METHOD("set_breakpoint", "path", "line", "enabled"), &EditorDebuggerSession::set_breakpoint);

	ADD_SIGNAL(MethodInfo("started"));
	ADD_SIGNAL(MethodInfo("stopped"));
	ADD_SIGNAL(MethodInfo("breaked", PropertyInfo(Variant::BOOL, "can_debug")));
	ADD_SIGNAL(MethodInfo("continued"));
}

void EditorDebuggerSession::add_session_tab(Control *in_tab) {
	RETURN_IF(!in_tab || !debugger);
	debugger->add_debugger_tab(in_tab);
	tabs.insert(in_tab);
}

void EditorDebuggerSession::remove_session_tab(Control *in_tab) {
	RETURN_IF(!in_tab || !debugger);
	debugger->remove_debugger_tab(in_tab);
	tabs.erase(in_tab);
}

void EditorDebuggerSession::send_message(const String &in_message, const Array &in_args) {
	RETURN_IF_NULL_MSG(debugger, "Plugin is not attached to debugger.");
	debugger->send_message(in_message, in_args);
}

void EditorDebuggerSession::toggle_profiler(const String &in_profiler, bool in_enable, const Array &in_data_arg) {
	RETURN_IF_NULL_MSG(debugger, "Plugin is not attached to debugger.");
	debugger->toggle_profiler(in_profiler, in_enable, in_data_arg);
}

bool EditorDebuggerSession::is_breaked() {
	RETURN_VALUE_IF_NULL_MSG(debugger, false, "Plugin is not attached to debugger.");
	return debugger->is_breaked();
}

bool EditorDebuggerSession::is_debuggable() {
	RETURN_VALUE_IF_NULL_MSG(debugger, false, "Plugin is not attached to debugger.");
	return debugger->is_debuggable();
}

bool EditorDebuggerSession::is_active() {
	RETURN_VALUE_IF_NULL_MSG(debugger, false, "Plugin is not attached to debugger.");
	return debugger->is_session_active();
}

void EditorDebuggerSession::set_breakpoint(const String &in_path, int in_line, bool in_enabled) {
	RETURN_IF_NULL_MSG(debugger, "Plugin is not attached to debugger.");
	debugger->set_breakpoint(in_path, in_line, in_enabled);
}

void EditorDebuggerSession::detach_debugger() {
	if (!debugger || !ObjectRegistry::get_instance(debugger_id)) {
		return;
	}
	debugger->disconnect("session_started", member_callable(this, &EditorDebuggerSession::_started));
	debugger->disconnect("stopped", member_callable(this, &EditorDebuggerSession::_stopped));
	debugger->disconnect("breaked", member_callable(this, &EditorDebuggerSession::_breaked));
	for (Control *tab : tabs) {
		debugger->remove_debugger_tab(tab);
	}
	tabs.clear();
	debugger = nullptr;
}

EditorDebuggerSession::EditorDebuggerSession(ScriptEditorDebugger *in_debugger) {
	RETURN_IF_NULL(in_debugger);
	debugger = in_debugger;
	debugger_id = in_debugger->get_instance_id();
	debugger->connect("session_started", member_callable(this, &EditorDebuggerSession::_started));
	debugger->connect("stopped", member_callable(this, &EditorDebuggerSession::_stopped));
	debugger->connect("breaked", member_callable(this, &EditorDebuggerSession::_breaked));
}

EditorDebuggerSession::~EditorDebuggerSession() {
	detach_debugger();
}

/// EditorDebuggerPlugin

EditorDebuggerPlugin::~EditorDebuggerPlugin() {
	clear();
}

void EditorDebuggerPlugin::clear() {
	for (Ref<EditorDebuggerSession> &session : sessions) {
		session->detach_debugger();
	}
	sessions.clear();
}

void EditorDebuggerPlugin::create_session(ScriptEditorDebugger *in_debugger) {
	sessions.push_back(Ref<EditorDebuggerSession>(heap_new(EditorDebuggerSession(in_debugger))));
	setup_session(sessions.size() - 1);
}

void EditorDebuggerPlugin::setup_session(int in_idx_arg) {
	ORBLIT_VIRTUAL_CALL(_setup_session, in_idx_arg);
}

Ref<EditorDebuggerSession> EditorDebuggerPlugin::get_session(int in_idx_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, sessions.size(), nullptr);
	return sessions.get(in_idx_arg);
}

Array EditorDebuggerPlugin::get_sessions() {
	Array ret;
	for (const Ref<EditorDebuggerSession> &session : sessions) {
		ret.push_back(session);
	}
	return ret;
}

bool EditorDebuggerPlugin::has_capture(const String &in_message) const {
	bool ret = false;
	if (ORBLIT_VIRTUAL_CALL(_has_capture, in_message, ret)) {
		return ret;
	}
	return false;
}

bool EditorDebuggerPlugin::capture(const String &in_message, const Array &in_data_arg, int in_session_id) {
	bool ret = false;
	if (ORBLIT_VIRTUAL_CALL(_capture, in_message, in_data_arg, in_session_id, ret)) {
		return ret;
	}
	return false;
}

void EditorDebuggerPlugin::goto_script_line(const Ref<Script> &in_script, int in_line) {
	ORBLIT_VIRTUAL_CALL(_goto_script_line, in_script, in_line);
}

void EditorDebuggerPlugin::breakpoints_cleared_in_tree() {
	ORBLIT_VIRTUAL_CALL(_breakpoints_cleared_in_tree);
}

void EditorDebuggerPlugin::breakpoint_set_in_tree(const Ref<Script> &in_script, int in_line, bool in_enabled) {
	ORBLIT_VIRTUAL_CALL(_breakpoint_set_in_tree, in_script, in_line, in_enabled);
}

void EditorDebuggerPlugin::register_members() {
	ORBLIT_VIRTUAL_BIND(_setup_session, "session_id");
	ORBLIT_VIRTUAL_BIND(_has_capture, "capture");
	ORBLIT_VIRTUAL_BIND(_capture, "message", "data", "session_id");
	ORBLIT_VIRTUAL_BIND(_goto_script_line, "script", "line");
	ORBLIT_VIRTUAL_BIND(_breakpoints_cleared_in_tree);
	ORBLIT_VIRTUAL_BIND(_breakpoint_set_in_tree, "script", "line", "enabled");
	ClassRegistry::bind_method(D_METHOD("get_session", "id"), &EditorDebuggerPlugin::get_session);
	ClassRegistry::bind_method(D_METHOD("get_sessions"), &EditorDebuggerPlugin::get_sessions);
}

EditorDebuggerPlugin::EditorDebuggerPlugin() {
	EditorDebuggerNode::get_singleton()->connect("goto_script_line", member_callable(this, &EditorDebuggerPlugin::goto_script_line));
	EditorDebuggerNode::get_singleton()->connect("breakpoints_cleared_in_tree", member_callable(this, &EditorDebuggerPlugin::breakpoints_cleared_in_tree));
	EditorDebuggerNode::get_singleton()->connect("breakpoint_set_in_tree", member_callable(this, &EditorDebuggerPlugin::breakpoint_set_in_tree));
}
