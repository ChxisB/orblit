/**************************************************************************/
/*  object_registry_profiler_plugin.cpp                                   */

#include "object_registry_profiler_plugin.h"

#include "object_registry_profiler_panel.h"

#include "core/object/callable_mp.h"

bool ObjectRegistryProfilerDebuggerPlugin::has_capture(const String &in_capture) const {
	return in_capture == "snapshot";
}

bool ObjectRegistryProfilerDebuggerPlugin::capture(const String &in_message, const Array &in_data_arg, int in_index) {
	RETURN_VALUE_IF_NULL(debugger_panel, false);
	return debugger_panel->handle_debug_message(in_message, in_data_arg, in_index);
}

void ObjectRegistryProfilerDebuggerPlugin::setup_session(int in_session_id) {
	Ref<EditorDebuggerSession> session = get_session(in_session_id);
	RETURN_IF(session.is_null());
	debugger_panel = heap_new(ObjectRegistryProfilerPanel);
	session->connect("started", member_callable(debugger_panel, &ObjectRegistryProfilerPanel::set_enabled).bind(true));
	session->connect("stopped", member_callable(debugger_panel, &ObjectRegistryProfilerPanel::set_enabled).bind(false));
	session->add_session_tab(debugger_panel);
}

ObjectRegistryProfilerPlugin::ObjectRegistryProfilerPlugin() {
	debugger.instantiate();
}

void ObjectRegistryProfilerPlugin::_notification(int in_what) {
	switch (in_what) {
		case Entity::NOTIFICATION_ENTER_STAGE: {
			add_debugger_plugin(debugger);
		} break;
		case Entity::NOTIFICATION_EXIT_STAGE: {
			remove_debugger_plugin(debugger);
		}
	}
}
