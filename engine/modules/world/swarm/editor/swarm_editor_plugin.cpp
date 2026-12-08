/**************************************************************************/
/*  swarm_editor_plugin.cpp                                               */

#include "swarm_editor_plugin.h"

#include "swarm_debugger_panel.h"

#include "core/object/callable_mp.h"

bool SwarmEditorDebugger::has_capture(const String &p_capture) const {
	return p_capture == "swarm";
}

bool SwarmEditorDebugger::capture(const String &p_message, const Array &p_data, int p_session) {
	if (p_message != "swarm:snapshot" || !panels.has(p_session)) {
		return false;
	}
	panels[p_session]->set_snapshot(p_data);
	return true;
}

void SwarmEditorDebugger::_request_snapshot(int p_session_id) {
	Ref<EditorDebuggerSession> session = get_session(p_session_id);
	ERR_FAIL_COND(session.is_null());
	if (session->is_active()) {
		session->send_message("swarm:snapshot");
	}
}

void SwarmEditorDebugger::setup_session(int p_session_id) {
	Ref<EditorDebuggerSession> session = get_session(p_session_id);
	ERR_FAIL_COND(session.is_null());
	SwarmDebuggerPanel *panel = memnew(SwarmDebuggerPanel(callable_mp(this, &SwarmEditorDebugger::_request_snapshot).bind(p_session_id)));
	panel->set_name(TTRC("Swarm"));
	session->connect("started", callable_mp(panel, &SwarmDebuggerPanel::started));
	session->connect("stopped", callable_mp(panel, &SwarmDebuggerPanel::stopped));
	session->add_session_tab(panel);
	panels[p_session_id] = panel;
}

void SwarmEditorPlugin::_notification(int p_what) {
	switch (p_what) {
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
