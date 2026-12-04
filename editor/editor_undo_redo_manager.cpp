/**************************************************************************/
/*  editor_undo_redo_manager.cpp                                          */

#include "editor_undo_redo_manager.h"

#include "core/io/resource.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "editor/debugger/editor_debugger_inspector.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/editor_log.h"
#include "editor/editor_node.h"
#include "scene/stage/entity.h"

EditorUndoRedoManager *EditorUndoRedoManager::singleton = nullptr;

EditorUndoRedoManager::History &EditorUndoRedoManager::get_or_create_history(int in_idx_arg) {
	if (!history_map.has(in_idx_arg)) {
		History history;
		history.undo_redo = heap_new(UndoRedo);
		history.id = in_idx_arg;
		history_map[in_idx_arg] = history;

		EditorNode::get_singleton()->get_log()->register_undo_redo(history.undo_redo);
		EditorDebuggerNode::get_singleton()->register_undo_redo(history.undo_redo);
	}
	return history_map[in_idx_arg];
}

UndoRedo *EditorUndoRedoManager::get_history_undo_redo(int in_idx_arg) const {
	RETURN_VALUE_IF(!history_map.has(in_idx_arg), nullptr);
	return history_map[in_idx_arg].undo_redo;
}

int EditorUndoRedoManager::get_history_id_for_object(Object *in_object) const {
	int history_id = INVALID_HISTORY;

	if (Object::cast_to<EditorDebuggerRemoteObjects>(in_object)) {
		return REMOTE_HISTORY;
	}

	if (Entity *node = Object::cast_to<Entity>(in_object)) {
		Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();

		if (edited_scene && (node == edited_scene || edited_scene->is_ancestor_of(node))) {
			int idx = EditorNode::get_editor_data().get_current_edited_scene_history_id();
			if (idx > 0) {
				history_id = idx;
			}
		}
	}

	if (Resource *res = Object::cast_to<Resource>(in_object)) {
		if (res->is_built_in()) {
			if (res->get_path().is_empty()) {
				int idx = EditorNode::get_editor_data().get_current_edited_scene_history_id();
				if (idx > 0) {
					history_id = idx;
				}
			} else {
				int idx = EditorNode::get_editor_data().get_scene_history_id_from_path(res->get_path().get_slice("::", 0));
				if (idx > 0) {
					history_id = idx;
				}
			}
		}
	}

	if (history_id == INVALID_HISTORY) {
		if (pending_action.history_id != INVALID_HISTORY) {
			history_id = pending_action.history_id;
		} else {
			history_id = GLOBAL_HISTORY;
		}
	}
	return history_id;
}

EditorUndoRedoManager::History &EditorUndoRedoManager::get_history_for_object(Object *in_object) {
	int history_id;
	if (!forced_history) {
		history_id = get_history_id_for_object(in_object);
		RETURN_VALUE_IF_MSG(pending_action.history_id != INVALID_HISTORY && history_id != pending_action.history_id, get_or_create_history(pending_action.history_id), vformat("UndoRedo history mismatch: expected %d, got %d.", pending_action.history_id, history_id));
	} else {
		history_id = pending_action.history_id;
	}

	History &history = get_or_create_history(history_id);
	if (pending_action.history_id == INVALID_HISTORY) {
		pending_action.history_id = history_id;
		history.undo_redo->create_action(pending_action.action_name, pending_action.merge_mode, pending_action.backward_undo_ops);
	}

	return history;
}

void EditorUndoRedoManager::force_fixed_history() {
	RETURN_IF_MSG(pending_action.history_id == INVALID_HISTORY, "The current action has no valid history assigned.");
	forced_history = true;
}

void EditorUndoRedoManager::create_action_for_history(const String &in_name_arg, int in_history_id, UndoRedo::MergeMode in_mode, bool in_backward_undo_ops, bool in_mark_unsaved) {
	if (pending_action.history_id != INVALID_HISTORY) {
		// Nested action.
		in_history_id = pending_action.history_id;
	} else {
		pending_action.action_name = in_name_arg;
		pending_action.timestamp = OS::get_singleton()->get_unix_time();
		pending_action.merge_mode = in_mode;
		pending_action.backward_undo_ops = in_backward_undo_ops;
		pending_action.mark_unsaved = in_mark_unsaved;
	}

	if (in_history_id != INVALID_HISTORY) {
		pending_action.history_id = in_history_id;
		History &history = get_or_create_history(in_history_id);
		history.undo_redo->create_action(pending_action.action_name, pending_action.merge_mode, pending_action.backward_undo_ops);
	}
}

void EditorUndoRedoManager::create_action(const String &in_name_arg, UndoRedo::MergeMode in_mode, Object *in_custom_context, bool in_backward_undo_ops, bool in_mark_unsaved) {
	create_action_for_history(in_name_arg, INVALID_HISTORY, in_mode, in_backward_undo_ops, in_mark_unsaved);

	if (in_custom_context) {
		// This assigns history to pending action.
		get_history_for_object(in_custom_context);
	}
}

void EditorUndoRedoManager::add_do_methodp(Object *in_object, const StringName &in_method, const Variant **in_args, int in_argcount) {
	UndoRedo *undo_redo = get_history_for_object(in_object).undo_redo;
	undo_redo->add_do_method(Callable(in_object, in_method).bindp(in_args, in_argcount));
}

void EditorUndoRedoManager::add_undo_methodp(Object *in_object, const StringName &in_method, const Variant **in_args, int in_argcount) {
	UndoRedo *undo_redo = get_history_for_object(in_object).undo_redo;
	undo_redo->add_undo_method(Callable(in_object, in_method).bindp(in_args, in_argcount));
}

void EditorUndoRedoManager::_add_do_method(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (in_argcount < 2) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = 2;
		return;
	}

	if (in_args[0]->get_type() != Variant::OBJECT) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 0;
		out_error_arg.expected = Variant::OBJECT;
		return;
	}

	if (!in_args[1]->is_string()) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 1;
		out_error_arg.expected = Variant::STRING_NAME;
		return;
	}

	out_error_arg.error = Callable::CallError::CALL_OK;

	Object *object = *in_args[0];
	StringName method = *in_args[1];

	add_do_methodp(object, method, in_args + 2, in_argcount - 2);
}

void EditorUndoRedoManager::_add_undo_method(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (in_argcount < 2) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = 2;
		return;
	}

	if (in_args[0]->get_type() != Variant::OBJECT) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 0;
		out_error_arg.expected = Variant::OBJECT;
		return;
	}

	if (!in_args[1]->is_string()) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 1;
		out_error_arg.expected = Variant::STRING_NAME;
		return;
	}

	out_error_arg.error = Callable::CallError::CALL_OK;

	Object *object = *in_args[0];
	StringName method = *in_args[1];

	add_undo_methodp(object, method, in_args + 2, in_argcount - 2);
}

void EditorUndoRedoManager::add_do_property(Object *in_object, const StringName &in_property, const Variant &in_value) {
	UndoRedo *undo_redo = get_history_for_object(in_object).undo_redo;
	undo_redo->add_do_property(in_object, in_property, in_value);
}

void EditorUndoRedoManager::add_undo_property(Object *in_object, const StringName &in_property, const Variant &in_value) {
	UndoRedo *undo_redo = get_history_for_object(in_object).undo_redo;
	undo_redo->add_undo_property(in_object, in_property, in_value);
}

void EditorUndoRedoManager::add_do_reference(Object *in_object) {
	UndoRedo *undo_redo = get_history_for_object(in_object).undo_redo;
	undo_redo->add_do_reference(in_object);
}

void EditorUndoRedoManager::add_undo_reference(Object *in_object) {
	UndoRedo *undo_redo = get_history_for_object(in_object).undo_redo;
	undo_redo->add_undo_reference(in_object);
}

void EditorUndoRedoManager::commit_action(bool in_execute) {
	if (pending_action.history_id == INVALID_HISTORY) {
		return; // Empty action, do nothing.
	}

	forced_history = false;
	is_committing = true;

	History &history = get_or_create_history(pending_action.history_id);
	bool merging = history.undo_redo->is_merging();
	history.undo_redo->commit_action(in_execute);

	if (history.undo_redo->get_action_level() > 0) {
		// Nested action.
		is_committing = false;
		return;
	}

	history.redo_stack.clear();
	// If you undo history beyond saved version and modify it, the saved version can no longer be restored.
	if (history.saved_version >= history.undo_redo->get_version()) {
		history.saved_version = UNSAVED_VERSION;
	}

	if (!merging) {
		history.undo_stack.push_back(pending_action);
	}

	if (history.id != GLOBAL_HISTORY) {
		// Clear global redo, to avoid unexpected actions when redoing.
		History &global = get_or_create_history(GLOBAL_HISTORY);
		global.redo_stack.clear();
		global.undo_redo->discard_redo();
		if (global.saved_version > global.undo_redo->get_version()) {
			global.saved_version = UNSAVED_VERSION;
		}
	} else {
		// On global actions, clear redo of all scenes instead.
		for (KeyValue<int, History> &E : history_map) {
			if (E.key == GLOBAL_HISTORY) {
				continue;
			}
			E.value.redo_stack.clear();
			E.value.undo_redo->discard_redo();
			if (E.value.saved_version > E.value.undo_redo->get_version()) {
				E.value.saved_version = UNSAVED_VERSION;
			}
		}
	}

	pending_action = Action();
	is_committing = false;
	emit_signal(CACHED_NAME("history_changed"));
}

bool EditorUndoRedoManager::is_committing_action() const {
	return is_committing;
}

bool EditorUndoRedoManager::undo() {
	if (!has_undo()) {
		return false;
	}

	History *selected_history = _get_newest_undo();
	if (selected_history) {
		return undo_history(selected_history->id);
	}
	return false;
}

bool EditorUndoRedoManager::undo_history(int in_id_arg) {
	RETURN_VALUE_IF(in_id_arg == INVALID_HISTORY, false);
	History &history = get_or_create_history(in_id_arg);

	Action action = history.undo_stack.back()->get();
	history.undo_stack.pop_back();
	history.redo_stack.push_back(action);

	bool success = history.undo_redo->undo();
	if (success) {
		emit_signal(CACHED_NAME("version_changed"));
	}
	return success;
}

bool EditorUndoRedoManager::redo() {
	if (!has_redo()) {
		return false;
	}

	int selected_history = INVALID_HISTORY;
	double global_timestamp = Math::INF;

	// Pick the history with lowest last action timestamp (either global or current scene).
	{
		History &history = get_or_create_history(GLOBAL_HISTORY);
		if (!history.redo_stack.is_empty()) {
			selected_history = history.id;
			global_timestamp = history.redo_stack.back()->get().timestamp;
		}
	}

	{
		History &history = get_or_create_history(REMOTE_HISTORY);
		if (!history.redo_stack.is_empty() && history.redo_stack.back()->get().timestamp < global_timestamp) {
			selected_history = history.id;
			global_timestamp = history.redo_stack.back()->get().timestamp;
		}
	}

	{
		History &history = get_or_create_history(EditorNode::get_editor_data().get_current_edited_scene_history_id());
		if (!history.redo_stack.is_empty() && history.redo_stack.back()->get().timestamp < global_timestamp) {
			selected_history = history.id;
		}
	}

	if (selected_history != INVALID_HISTORY) {
		return redo_history(selected_history);
	}
	return false;
}

bool EditorUndoRedoManager::redo_history(int in_id_arg) {
	RETURN_VALUE_IF(in_id_arg == INVALID_HISTORY, false);
	History &history = get_or_create_history(in_id_arg);

	Action action = history.redo_stack.back()->get();
	history.redo_stack.pop_back();
	history.undo_stack.push_back(action);

	bool success = history.undo_redo->redo();
	if (success) {
		emit_signal(CACHED_NAME("version_changed"));
	}
	return success;
}

void EditorUndoRedoManager::set_history_as_saved(int in_id_arg) {
	History &history = get_or_create_history(in_id_arg);
	history.saved_version = history.undo_redo->get_version();
}

void EditorUndoRedoManager::set_history_as_unsaved(int in_id_arg) {
	History &history = get_or_create_history(in_id_arg);
	history.saved_version = UNSAVED_VERSION;
	emit_signal(CACHED_NAME("history_changed"));
}

bool EditorUndoRedoManager::is_history_unsaved(int in_id_arg) {
	History &history = get_or_create_history(in_id_arg);
	if (history.saved_version == UNSAVED_VERSION) {
		return true;
	}

	int version_difference = history.undo_redo->get_version() - history.saved_version;
	if (version_difference > 0) {
		List<Action>::Element *E = history.undo_stack.back();
		for (int i = 0; i < version_difference; i++) {
			RETURN_VALUE_IF_NULL_MSG(E, false, "Inconsistent undo history.");
			if (E->get().mark_unsaved) {
				return true;
			}
			E = E->prev();
		}
	} else if (version_difference < 0) {
		List<Action>::Element *E = history.redo_stack.back();
		for (int i = 0; i > version_difference; i--) {
			RETURN_VALUE_IF_NULL_MSG(E, false, "Inconsistent redo history.");
			if (E->get().mark_unsaved) {
				return true;
			}
			E = E->prev();
		}
	}
	return false;
}

bool EditorUndoRedoManager::has_undo() {
	for (const KeyValue<int, History> &E : history_map) {
		if ((E.key == GLOBAL_HISTORY || E.key == REMOTE_HISTORY || E.key == EditorNode::get_editor_data().get_current_edited_scene_history_id()) && !E.value.undo_stack.is_empty()) {
			return true;
		}
	}
	return false;
}

bool EditorUndoRedoManager::has_redo() {
	for (const KeyValue<int, History> &E : history_map) {
		if ((E.key == GLOBAL_HISTORY || E.key == REMOTE_HISTORY || E.key == EditorNode::get_editor_data().get_current_edited_scene_history_id()) && !E.value.redo_stack.is_empty()) {
			return true;
		}
	}
	return false;
}

bool EditorUndoRedoManager::has_history(int in_idx_arg) const {
	return history_map.has(in_idx_arg);
}

void EditorUndoRedoManager::clear_history(int in_idx_arg, bool in_increase_version) {
	if (in_idx_arg != INVALID_HISTORY) {
		History &history = get_or_create_history(in_idx_arg);
		history.undo_redo->clear_history(in_increase_version);
		history.undo_stack.clear();
		history.redo_stack.clear();

		if (in_increase_version) {
			history.saved_version = UNSAVED_VERSION;
		} else {
			set_history_as_saved(in_idx_arg);
		}
		emit_signal(CACHED_NAME("history_changed"));
		return;
	}

	for (KeyValue<int, History> &E : history_map) {
		if (E.key == REMOTE_HISTORY) {
			continue;
		}
		E.value.undo_redo->clear_history(in_increase_version);
		E.value.undo_stack.clear();
		E.value.redo_stack.clear();
		set_history_as_saved(E.key);
	}
	emit_signal(CACHED_NAME("history_changed"));
}

String EditorUndoRedoManager::get_current_action_name() {
	if (has_undo()) {
		History *selected_history = _get_newest_undo();
		if (selected_history) {
			return selected_history->undo_redo->get_current_action_name();
		}
	}
	return "";
}

int EditorUndoRedoManager::get_current_action_history_id() {
	if (has_undo()) {
		History *selected_history = _get_newest_undo();
		if (selected_history) {
			return selected_history->id;
		}
	}
	return INVALID_HISTORY;
}

void EditorUndoRedoManager::discard_history(int in_idx_arg, bool in_erase_from_map) {
	RETURN_IF(!history_map.has(in_idx_arg));
	History &history = history_map[in_idx_arg];

	if (history.undo_redo) {
		heap_delete(history.undo_redo);
		history.undo_redo = nullptr;
	}

	if (in_erase_from_map) {
		history_map.erase(in_idx_arg);
	}
}

EditorUndoRedoManager::History *EditorUndoRedoManager::_get_newest_undo() {
	History *selected_history = nullptr;
	double global_timestamp = 0;

	// Pick the history with greatest last action timestamp (either global or current scene).
	{
		History &history = get_or_create_history(GLOBAL_HISTORY);
		if (!history.undo_stack.is_empty()) {
			selected_history = &history;
			global_timestamp = history.undo_stack.back()->get().timestamp;
		}
	}

	{
		History &history = get_or_create_history(REMOTE_HISTORY);
		if (!history.undo_stack.is_empty() && history.undo_stack.back()->get().timestamp > global_timestamp) {
			selected_history = &history;
			global_timestamp = history.undo_stack.back()->get().timestamp;
		}
	}

	{
		History &history = get_or_create_history(EditorNode::get_editor_data().get_current_edited_scene_history_id());
		if (!history.undo_stack.is_empty() && history.undo_stack.back()->get().timestamp > global_timestamp) {
			selected_history = &history;
		}
	}

	return selected_history;
}

void EditorUndoRedoManager::register_members() {
	ClassRegistry::bind_method(D_METHOD("create_action", "name", "merge_mode", "custom_context", "backward_undo_ops", "mark_unsaved"), &EditorUndoRedoManager::create_action, DEFVAL(UndoRedo::MERGE_DISABLE), DEFVAL((Object *)nullptr), DEFVAL(false), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("commit_action", "execute"), &EditorUndoRedoManager::commit_action, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("is_committing_action"), &EditorUndoRedoManager::is_committing_action);
	ClassRegistry::bind_method(D_METHOD("force_fixed_history"), &EditorUndoRedoManager::force_fixed_history);

	{
		MethodInfo mi;
		mi.name = "add_do_method";
		mi.arguments.push_back(PropertyInfo(Variant::OBJECT, "object"));
		mi.arguments.push_back(PropertyInfo(Variant::STRING_NAME, "method"));

		ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "add_do_method", &EditorUndoRedoManager::_add_do_method, mi, varray(), false);
	}

	{
		MethodInfo mi;
		mi.name = "add_undo_method";
		mi.arguments.push_back(PropertyInfo(Variant::OBJECT, "object"));
		mi.arguments.push_back(PropertyInfo(Variant::STRING_NAME, "method"));

		ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "add_undo_method", &EditorUndoRedoManager::_add_undo_method, mi, varray(), false);
	}

	ClassRegistry::bind_method(D_METHOD("add_do_property", "object", "property", "value"), &EditorUndoRedoManager::add_do_property);
	ClassRegistry::bind_method(D_METHOD("add_undo_property", "object", "property", "value"), &EditorUndoRedoManager::add_undo_property);
	ClassRegistry::bind_method(D_METHOD("add_do_reference", "object"), &EditorUndoRedoManager::add_do_reference);
	ClassRegistry::bind_method(D_METHOD("add_undo_reference", "object"), &EditorUndoRedoManager::add_undo_reference);

	ClassRegistry::bind_method(D_METHOD("get_object_history_id", "object"), &EditorUndoRedoManager::get_history_id_for_object);
	ClassRegistry::bind_method(D_METHOD("get_history_undo_redo", "id"), &EditorUndoRedoManager::get_history_undo_redo);
	ClassRegistry::bind_method(D_METHOD("clear_history", "id", "increase_version"), &EditorUndoRedoManager::clear_history, DEFVAL(INVALID_HISTORY), DEFVAL(true));

	ADD_SIGNAL(MethodInfo("history_changed"));
	ADD_SIGNAL(MethodInfo("version_changed"));

	BIND_ENUM_VALUE(GLOBAL_HISTORY);
	BIND_ENUM_VALUE(REMOTE_HISTORY);
	BIND_ENUM_VALUE(INVALID_HISTORY);
}

EditorUndoRedoManager *EditorUndoRedoManager::get_singleton() {
	return singleton;
}

EditorUndoRedoManager::EditorUndoRedoManager() {
	if (!singleton) {
		singleton = this;
	}
}

EditorUndoRedoManager::~EditorUndoRedoManager() {
	for (const KeyValue<int, History> &E : history_map) {
		discard_history(E.key, false);
	}
}
