/**************************************************************************/
/*  multiplayer_editor_plugin.cpp                                         */

#include "multiplayer_editor_plugin.h"

#include "../multiplayer_synchronizer.h"
#include "editor_network_profiler.h"
#include "replication_editor.h"

#include "core/object/callable_mp.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "scene/stage/stage.h"

void MultiplayerEditorDebugger::register_members() {
	ADD_SIGNAL(MethodInfo("open_request", PropertyInfo(Variant::STRING, "path")));
}

bool MultiplayerEditorDebugger::has_capture(const String &in_capture) const {
	return in_capture == "multiplayer";
}

void MultiplayerEditorDebugger::_open_request(const String &in_path) {
	emit_signal("open_request", in_path);
}

bool MultiplayerEditorDebugger::capture(const String &in_message, const Array &in_data_arg, int in_session_arg) {
	RETURN_VALUE_IF(!profilers.has(in_session_arg), false);
	EditorNetworkProfiler *profiler = profilers[in_session_arg];
	if (in_message == "multiplayer:rpc") {
		MultiplayerDebugger::RPCFrame frame;
		frame.deserialize(in_data_arg);
		for (int i = 0; i < frame.infos.size(); i++) {
			profiler->add_rpc_frame_data(frame.infos[i]);
		}
		return true;
	} else if (in_message == "multiplayer:syncs") {
		MultiplayerDebugger::ReplicationFrame frame;
		frame.deserialize(in_data_arg);
		for (const KeyValue<ObjectID, MultiplayerDebugger::SyncInfo> &E : frame.infos) {
			profiler->add_sync_frame_data(E.value);
		}
		Array missing = profiler->pop_missing_node_data();
		if (missing.size()) {
			// Asks for the object information.
			get_session(in_session_arg)->send_message("multiplayer:cache", missing);
		}
		return true;
	} else if (in_message == "multiplayer:cache") {
		RETURN_VALUE_IF(in_data_arg.size() % 3, false);
		for (int i = 0; i < in_data_arg.size(); i += 3) {
			EditorNetworkProfiler::NodeInfo info;
			info.id = in_data_arg[i].operator ObjectID();
			info.type = in_data_arg[i + 1].operator String();
			info.path = in_data_arg[i + 2].operator String();
			profiler->add_node_data(info);
		}
		return true;
	} else if (in_message == "multiplayer:bandwidth") {
		RETURN_VALUE_IF(in_data_arg.size() < 2, false);
		profiler->set_bandwidth(in_data_arg[0], in_data_arg[1]);
		return true;
	}
	return false;
}

void MultiplayerEditorDebugger::_profiler_activate(bool in_enable, int in_session_id) {
	Ref<EditorDebuggerSession> session = get_session(in_session_id);
	RETURN_IF(session.is_null());
	session->toggle_profiler("multiplayer:bandwidth", in_enable);
	session->toggle_profiler("multiplayer:rpc", in_enable);
	session->toggle_profiler("multiplayer:replication", in_enable);
}

void MultiplayerEditorDebugger::setup_session(int in_session_id) {
	Ref<EditorDebuggerSession> session = get_session(in_session_id);
	RETURN_IF(session.is_null());
	EditorNetworkProfiler *profiler = heap_new(EditorNetworkProfiler);
	profiler->connect("enable_profiling", member_callable(this, &MultiplayerEditorDebugger::_profiler_activate).bind(in_session_id));
	profiler->connect("open_request", member_callable(this, &MultiplayerEditorDebugger::_open_request));
	profiler->set_name(TTRC("Network Profiler"));
	session->connect("started", member_callable(profiler, &EditorNetworkProfiler::started));
	session->connect("stopped", member_callable(profiler, &EditorNetworkProfiler::stopped));
	session->add_session_tab(profiler);
	profilers[in_session_id] = profiler;
}

/// MultiplayerEditorPlugin

MultiplayerEditorPlugin::MultiplayerEditorPlugin() {
	repl_editor = heap_new(ReplicationEditor);
	EditorDockManager::get_singleton()->add_dock(repl_editor);
	repl_editor->close();
	repl_editor->get_pin()->connect(SCENE_NAME(pressed), member_callable(this, &MultiplayerEditorPlugin::_pinned));
	debugger.instantiate();
	debugger->connect("open_request", member_callable(this, &MultiplayerEditorPlugin::_open_request));
}

void MultiplayerEditorPlugin::_open_request(const String &in_path) {
	EditorInterface::get_singleton()->open_scene_from_path(in_path);
}

void MultiplayerEditorPlugin::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			get_stage()->connect("entity_removed", member_callable(this, &MultiplayerEditorPlugin::_node_removed));
			add_debugger_plugin(debugger);
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			remove_debugger_plugin(debugger);
		}
	}
}

void MultiplayerEditorPlugin::_node_removed(Entity *in_node_arg) {
	if (in_node_arg && in_node_arg == repl_editor->get_current()) {
		repl_editor->edit(nullptr);
		repl_editor->close();
		repl_editor->get_pin()->set_pressed(false);
	}
}

void MultiplayerEditorPlugin::_pinned() {
	if (!repl_editor->get_pin()->is_pressed() && repl_editor->get_current() == nullptr) {
		repl_editor->close();
	}
}

void MultiplayerEditorPlugin::edit(Object *in_object) {
	repl_editor->edit(Object::cast_to<MultiplayerSynchronizer>(in_object));
}

bool MultiplayerEditorPlugin::handles(Object *in_object) const {
	return in_object->is_class("MultiplayerSynchronizer");
}

void MultiplayerEditorPlugin::make_visible(bool in_visible) {
	if (in_visible) {
		repl_editor->make_visible();
	} else if (!repl_editor->get_pin()->is_pressed()) {
		repl_editor->close();
	}
}
