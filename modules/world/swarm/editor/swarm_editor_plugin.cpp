/**************************************************************************/
/*  swarm_editor_plugin.cpp                                               */

#include "swarm_editor_plugin.h"

#include "swarm_debugger_panel.h"

#include "core/object/callable_mp.h"

bool SwarmEditorDebugger::has_capture(const String &in_capture) const {
	return in_capture == "swarm";
}

bool SwarmEditorDebugger::capture(const String &in_message, const Array &in_data_arg, int in_session_arg) {
	if (in_message != "swarm:snapshot" || !panels.has(in_session_arg)) {
		return false;
	}
	panels[in_session_arg]->set_snapshot(in_data_arg);
	return true;
}

void SwarmEditorDebugger::_request_snapshot(int in_session_id) {
	Ref<EditorDebuggerSession> session = get_session(in_session_id);
	RETURN_IF(session.is_null());
	if (session->is_active()) {
		session->send_message("swarm:snapshot");
	}
}

void SwarmEditorDebugger::setup_session(int in_session_id) {
	Ref<EditorDebuggerSession> session = get_session(in_session_id);
	RETURN_IF(session.is_null());
	SwarmDebuggerPanel *panel = heap_new(SwarmDebuggerPanel(member_callable(this, &SwarmEditorDebugger::_request_snapshot).bind(in_session_id)));
	panel->set_name(TTRC("Swarm"));
	session->connect("started", member_callable(panel, &SwarmDebuggerPanel::started));
	session->connect("stopped", member_callable(panel, &SwarmDebuggerPanel::stopped));
	session->add_session_tab(panel);
	panels[in_session_id] = panel;
}

void SwarmEditorPlugin::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			add_debugger_plugin(debugger);
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			remove_debugger_plugin(debugger);
		} break;
	}
}

SwarmEditorPlugin::SwarmEditorPlugin() {
	debugger.instantiate();
}
