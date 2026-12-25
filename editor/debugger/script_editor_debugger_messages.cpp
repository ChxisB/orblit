/**************************************************************************/
/*  script_editor_debugger_messages.cpp                                   */

#include "core/debugger/remote_debugger.h"
#include "core/input/input.h"
#include "core/io/resource.h"
#include "core/object/callable_mp.h"
#include "editor/debugger/editor_expression_evaluator.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/editor_log.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/settings/editor_settings.h"
#include "scene/debugger/scene_debugger_object.h"
#include "scene/ui/line_edit.h"

namespace {

// How the log shows a line the game printed. False for a kind it does not know,
// which is shown as plain output.
[[nodiscard]] bool log_kind(int in_type, EditorLog::MessageType &r_kind) {
	switch (in_type) {
		case RemoteDebugger::MESSAGE_TYPE_LOG:
			r_kind = EditorLog::MSG_TYPE_STD;
			return true;
		case RemoteDebugger::MESSAGE_TYPE_LOG_RICH:
			r_kind = EditorLog::MSG_TYPE_STD_RICH;
			return true;
		case RemoteDebugger::MESSAGE_TYPE_ERROR:
			r_kind = EditorLog::MSG_TYPE_ERROR;
			return true;
		case RemoteDebugger::MESSAGE_TYPE_EDITOR:
			r_kind = EditorLog::MSG_TYPE_EDITOR;
			return true;
		default:
			r_kind = EditorLog::MSG_TYPE_STD;
			return false;
	}
}

} // namespace

// Anything that is not listed here is offered to the editor's debugger plugins.
const HashMap<String, ScriptEditorDebugger::MessageHandler> &ScriptEditorDebugger::_message_handlers() {
	static const HashMap<String, MessageHandler> handlers = {
		{ "assistant:reply", &ScriptEditorDebugger::_msg_assistant_reply },
		{ "debug_enter", &ScriptEditorDebugger::_msg_debug_enter },
		{ "debug_exit", &ScriptEditorDebugger::_msg_debug_exit },
		{ "editor_shortcut_pressed", &ScriptEditorDebugger::_msg_editor_shortcut_pressed },
		{ "error", &ScriptEditorDebugger::_msg_error },
		{ "evaluation_return", &ScriptEditorDebugger::_msg_evaluation_return },
		{ "filesystem:update_file", &ScriptEditorDebugger::_msg_filesystem_update_file },
		{ "output", &ScriptEditorDebugger::_msg_output },
		{ "performance:profile_frame", &ScriptEditorDebugger::_msg_performance_profile_frame },
		{ "performance:profile_names", &ScriptEditorDebugger::_msg_performance_profile_names },
		{ "remote_nothing_selected", &ScriptEditorDebugger::_msg_remote_nothing_selected },
		{ "remote_objects_selected", &ScriptEditorDebugger::_msg_remote_objects_selected },
		{ "remote_selection_invalidated", &ScriptEditorDebugger::_msg_remote_selection_invalidated },
		{ "remote_undo_redo_action", &ScriptEditorDebugger::_msg_remote_undo_redo_action },
		{ "request_quit", &ScriptEditorDebugger::_msg_request_quit },
		{ "scene:click_ctrl", &ScriptEditorDebugger::_msg_scene_click_ctrl },
		{ "scene:debug_mute_audio", &ScriptEditorDebugger::_msg_scene_debug_mute_audio },
		{ "scene:inspect_objects", &ScriptEditorDebugger::_msg_scene_inspect_objects },
		{ "scene:scene_tree", &ScriptEditorDebugger::_msg_scene_scene_tree },
		{ "servers:drawn", &ScriptEditorDebugger::_msg_servers_drawn },
		{ "servers:function_signature", &ScriptEditorDebugger::_msg_servers_function_signature },
		{ "servers:memory_usage", &ScriptEditorDebugger::_msg_servers_memory_usage },
		{ "servers:profile_frame", &ScriptEditorDebugger::_msg_servers_profile_frame },
		{ "servers:profile_total", &ScriptEditorDebugger::_msg_servers_profile_total },
		{ "set_pid", &ScriptEditorDebugger::_msg_set_pid },
		{ "stack_dump", &ScriptEditorDebugger::_msg_stack_dump },
		{ "stack_frame_var", &ScriptEditorDebugger::_msg_stack_frame_var },
		{ "stack_frame_vars", &ScriptEditorDebugger::_msg_stack_frame_vars },
		{ "visual:hardware_info", &ScriptEditorDebugger::_msg_visual_hardware_info },
		{ "visual:profile_frame", &ScriptEditorDebugger::_msg_visual_profile_frame },
		{ "window:title", &ScriptEditorDebugger::_msg_window_title },
	};
	return handlers;
}

void ScriptEditorDebugger::_msg_assistant_reply(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() != 2 || in_data_arg[1].get_type() != Variant::DICTIONARY);
	assistant_answered = in_data_arg[0];
	assistant_answer = in_data_arg[1];
}

void ScriptEditorDebugger::_parse_message(const String &in_msg_arg, uint64_t in_thread_id, const Array &in_data_arg) {
	emit_signal(CACHED_NAME("debug_data"), in_msg_arg, in_data_arg);

	const MessageHandler *handler = _message_handlers().getptr(in_msg_arg);
	if (handler) {
		(this->**handler)(in_thread_id, in_data_arg);
		return;
	}

	// A plugin claims its messages by the prefix before the colon.
	int colon_index = in_msg_arg.find_char(':');
	RETURN_IF_MSG(colon_index < 1, "Invalid message received");
	if (!EditorDebuggerNode::get_singleton()->plugins_capture(this, in_msg_arg, in_data_arg)) {
		PRINT_WARNING("Unknown message: " + in_msg_arg);
	}
}

void ScriptEditorDebugger::_put_msg(const String &in_message, const Array &in_data_arg, uint64_t in_thread_id) {
	RETURN_IF(in_thread_id == Thread::UNASSIGNED_ID);
	if (!is_session_active()) {
		return;
	}
	const Array envelope = { in_message, in_thread_id, in_data_arg };
	const Error err = peer->put_message(envelope);
	RETURN_IF_MSG(err != OK, vformat("Failed to send message %d", err));
}

void ScriptEditorDebugger::_msg_set_pid(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.is_empty());
	remote_pid = in_data_arg[0];
	// Listeners ask for the PID, so the signal waits for it.
	emit_signal(CACHED_NAME("session_started"));
}

void ScriptEditorDebugger::_msg_scene_click_ctrl(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() < 2);
	misc.clicked_control->set_text(in_data_arg[0]);
	misc.clicked_control_type->set_text(in_data_arg[1]);
}

void ScriptEditorDebugger::_msg_scene_scene_tree(uint64_t in_thread_id, const Array &in_data_arg) {
	scene_tree->nodes.clear();
	scene_tree->deserialize(in_data_arg);
	emit_signal(CACHED_NAME("remote_tree_updated"));
	_update_buttons_state();
}

void ScriptEditorDebugger::_msg_scene_inspect_objects(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.is_empty());
	EditorDebuggerRemoteObjects *objects = inspector->set_objects(in_data_arg, get_current_debugger_tab());
	EditorDebuggerNode *node = EditorDebuggerNode::get_singleton();
	// A late answer for objects that are no longer selected is not shown.
	if (!objects || !node->match_remote_selection(objects->remote_object_ids)) {
		return;
	}
	node->stop_waiting_inspection();
	emit_signal(CACHED_NAME("remote_objects_updated"), objects);
}

void ScriptEditorDebugger::_msg_scene_debug_mute_audio(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.is_empty());
	// The game's SceneDebugger handles this one. Listing it here only stops
	// the unknown message warning.
}

void ScriptEditorDebugger::_msg_output(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() != 2);
	RETURN_IF(in_data_arg[0].get_type() != Variant::PACKED_STRING_ARRAY);
	RETURN_IF(in_data_arg[1].get_type() != Variant::PACKED_INT32_ARRAY);
	const Vector<String> output_strings = in_data_arg[0];
	const Vector<int> output_types = in_data_arg[1];
	RETURN_IF(output_strings.size() != output_types.size());

	EditorLog *log = EditorNode::get_log();
	for (int i = 0; i < output_strings.size(); i++) {
		EditorLog::MessageType kind;
		if (!log_kind(output_types[i], kind)) {
			PRINT_WARNING("Unhandled script debugger message type: " + itos(output_types[i]));
		}
		log->add_message(output_strings[i], kind);
		emit_signal(SCENE_NAME(output), output_strings[i], kind);
	}
}

void ScriptEditorDebugger::_msg_request_quit(uint64_t in_thread_id, const Array &in_data_arg) {
	emit_signal(CACHED_NAME("stop_requested"));
	_stop_and_notify();
}

void ScriptEditorDebugger::_msg_remote_objects_selected(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.is_empty());
	EditorDebuggerNode *node = EditorDebuggerNode::get_singleton();
	EditorDebuggerRemoteObjects *objects = inspector->set_objects(in_data_arg, node->get_debugger_id(this));
	if (!objects) {
		return;
	}
	node->stop_waiting_inspection();
	// The pick may come from a game whose tab is not the one on screen.
	if (node->get_current_debugger() != this) {
		node->set_current_debugger(objects->debugger_id);
	}
	emit_signal(CACHED_NAME("remote_objects_updated"), objects);
	emit_signal(CACHED_NAME("remote_tree_select_requested"), objects->remote_object_ids.duplicate());
}

void ScriptEditorDebugger::_msg_remote_nothing_selected(uint64_t in_thread_id, const Array &in_data_arg) {
	EditorDebuggerNode::get_singleton()->stop_waiting_inspection();
	emit_signal(CACHED_NAME("remote_tree_clear_selection_requested"));
}

void ScriptEditorDebugger::_msg_remote_selection_invalidated(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.is_empty());
	inspector->invalidate_selection_from_cache(in_data_arg[0]);
}

void ScriptEditorDebugger::_msg_remote_undo_redo_action(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() < 2);
	inspector->add_undo_redo_action(in_data_arg);
}

void ScriptEditorDebugger::_msg_filesystem_update_file(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.is_empty());
	EditorFileSystem *files = EditorFileSystem::get_singleton();
	if (files) {
		files->update_file(in_data_arg[0]);
	}
}

void ScriptEditorDebugger::_msg_evaluation_return(uint64_t in_thread_id, const Array &in_data_arg) {
	expression_evaluator->add_value(in_data_arg);
}

void ScriptEditorDebugger::_msg_window_title(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() != 1);
	emit_signal(CACHED_NAME("remote_window_title_changed"), in_data_arg[0]);
}

void ScriptEditorDebugger::_msg_editor_shortcut_pressed(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() != 1);
	const Ref<Shortcut> shortcut = EditorSettings::get_singleton()->get_shortcut(in_data_arg[0]);
	if (shortcut.is_null() || !shortcut->has_valid_event()) {
		return;
	}
	// The key was pressed in the game. Press the shortcut here as well.
	Ref<InputEventShortcut> event;
	event.instantiate();
	event->set_shortcut(shortcut);
	Input::get_singleton()->parse_input_event(event);
}

void ScriptEditorDebugger::request_remote_tree() {
	_put_msg("scene:request_scene_tree", Array());
}

const SceneDebuggerTree *ScriptEditorDebugger::get_remote_tree() const {
	return scene_tree;
}

void ScriptEditorDebugger::request_remote_evaluate(const String &in_expression, int in_stack_frame) {
	_put_msg("evaluate", Array{ in_expression, in_stack_frame });
}

void ScriptEditorDebugger::request_remote_objects(const TypedArray<uint64_t> &in_obj_ids, bool in_update_selection) {
	RETURN_IF(in_obj_ids.is_empty());
	_put_msg("scene:inspect_objects", Array{ in_obj_ids.duplicate(), in_update_selection });
}

void ScriptEditorDebugger::update_remote_object(ObjectID in_obj_id, const String &in_prop, const Variant &in_value, const String &in_field) {
	// A saved resource travels as its path, and the game loads its own copy.
	const Ref<Resource> resource = in_value;
	const bool by_path = resource.is_valid() && !resource->get_path().is_empty();
	Array change = { in_obj_id, in_prop, by_path ? Variant(resource->get_path()) : in_value };

	String command = "scene:set_object_property";
	if (!in_field.is_empty()) {
		change.push_back(in_field);
		command += "_field";
	}
	_put_msg(command, change);
}

void ScriptEditorDebugger::change_canvas_item_objects(const Dictionary &in_states) {
	RETURN_IF(in_states.is_empty());
	_put_msg("scene:change_canvas_item_states", Array{ in_states.duplicate() });
}

void ScriptEditorDebugger::clear_inspector(bool in_send_msg) {
	inspector->clear_remote_inspector();
	if (in_send_msg) {
		_put_msg("scene:clear_selection", Array());
	}
}

void ScriptEditorDebugger::save_node(ObjectID in_id_arg, const String &in_file) {
	_put_msg("scene:save_node", Array{ in_id_arg, in_file });
}

void ScriptEditorDebugger::_remote_object_selected(ObjectID in_object) {
	emit_signal(CACHED_NAME("remote_objects_requested"), Array{ in_object });
}

void ScriptEditorDebugger::_remote_objects_edited(const String &in_prop, const TypedDictionary<uint64_t, Variant> &in_values_arg, const String &in_field) {
	for (const KeyValue<Variant, Variant> &entry : in_values_arg) {
		const ObjectID object(static_cast<uint64_t>(entry.key));
		update_remote_object(object, in_prop, entry.value, in_field);
	}
	request_remote_objects(in_values_arg.keys(), false);
}

void ScriptEditorDebugger::_remote_object_property_updated(ObjectID in_id_arg, const String &in_property) {
	emit_signal(CACHED_NAME("remote_object_property_updated"), in_id_arg, in_property);
}

void ScriptEditorDebugger::_resources_reimported(const PackedStringArray &in_resources) {
	_put_msg("scene:reload_cached_files", Array{ in_resources });
}
