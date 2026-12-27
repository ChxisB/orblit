/**************************************************************************/
/*  editor_inspector_edit.cpp                                             */

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/debugger/editor_debugger_inspector.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/add_metadata_dialog.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/multi_entity_edit.h"

namespace {

bool is_reference_type(Variant::Type in_type) {
	return in_type == Variant::OBJECT || in_type == Variant::ARRAY || in_type == Variant::DICTIONARY;
}

bool reference_changed(const Variant &in_old, const Variant &in_new) {
	return (is_reference_type(in_new.get_type()) || is_reference_type(in_old.get_type())) && in_old != in_new;
}

// Keeps the editor's resource counts for a node in step with the value change.
void add_reference_updates(EditorUndoRedoManager *in_undo_redo, const Variant &in_old, const Variant &in_new, Entity *in_node) {
	Object *editor = EditorNode::get_singleton();
	in_undo_redo->add_do_method(editor, "update_node_reference", in_old, in_node, true);
	in_undo_redo->add_do_method(editor, "update_node_reference", in_new, in_node, false);
	// This may be an inefficient way of updating the resource count. It does not check which resources really changed.
	in_undo_redo->add_undo_method(editor, "update_node_reference", in_new, in_node, true);
	in_undo_redo->add_undo_method(editor, "update_node_reference", in_old, in_node, false);
}

void add_undo_if_valid(EditorUndoRedoManager *in_undo_redo, Object *in_object, const StringName &in_property) {
	bool valid = false;
	const Variant value = in_object->get(in_property, &valid);
	if (valid) {
		in_undo_redo->add_undo_property(in_object, in_property, value);
	}
}

void add_undo_for_old_value(EditorUndoRedoManager *in_undo_redo, Object *in_object, const String &in_name, const Variant &in_old, const Variant &in_new) {
	Control *control = Object::cast_to<Control>(in_object);
	if (control && (in_name == "anchors_preset" || in_name == "layout_mode")) {
		in_undo_redo->add_undo_method(in_object, "_edit_set_state", control->_edit_get_state());
	} else {
		in_undo_redo->add_undo_property(in_object, in_name, in_old);
	}

	Entity *entity = Object::cast_to<Entity>(in_object);
	const bool double_counting = Object::cast_to<Entity>(in_new) == entity || Object::cast_to<Entity>(in_old) == entity;
	if (entity && !double_counting && reference_changed(in_old, in_new)) {
		add_reference_updates(in_undo_redo, in_old, in_new, entity);
	}
}

// Properties that must be restored together with the edited one.
void add_linked_undo_properties(EditorUndoRedoManager *in_undo_redo, Object *in_object, const String &in_name, const Variant &in_new) {
	List<StringName> linked;
	ClassRegistry::get_linked_properties_info(in_object->get_class_name(), in_name, &linked);
	for (const StringName &property : linked) {
		add_undo_if_valid(in_undo_redo, in_object, property);
	}

	const PackedStringArray dynamic = in_object->call(CACHED_NAME("_get_linked_undo_properties"), in_name, in_new);
	for (const String &property : dynamic) {
		add_undo_if_valid(in_undo_redo, in_object, property);
	}
}

void run_undo_redo_hooks(EditorUndoRedoManager *in_undo_redo, Object *in_object, const String &in_name, const Variant &in_new) {
	const Variant undo_redo_arg = in_undo_redo;
	const Variant object_arg = in_object;
	const Variant name_arg = in_name;
	for (const Callable &hook : EditorNode::get_editor_data().get_undo_redo_inspector_hook_callback()) {
		const Variant *hook_args[] = { &undo_redo_arg, &object_arg, &name_arg, &in_new };
		Variant result;
		Callable::CallError error;

		hook.callp(hook_args, 4, result, error);
		if (error.error != Callable::CallError::CALL_OK) {
			PRINT_ERROR("Invalid UndoRedo callback.");
		}
	}
}

// A built-in resource from another scene is copied into the edited scene first.
Variant import_foreign_resource(const Variant &in_value) {
	Resource *resource = Object::cast_to<Resource>(in_value.get_validated_object());
	if (!resource || !resource->is_built_in()) {
		return in_value;
	}

	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	const String scene_path = edited_scene ? edited_scene->get_scene_file_path() : "";
	if (resource->get_path().get_slice("::", 0) == scene_path) {
		return in_value;
	}

	Ref<Resource> copy = resource->duplicate();
	EditorNode::setup_built_in_resource(copy, scene_path);
	return copy;
}

Variant make_checked_value(Object *in_object, const String &in_path) {
	Control *control = Object::cast_to<Control>(in_object);
	if (control && in_path.begins_with("theme_override_")) {
		return control->get_used_theme_item(in_path);
	}

	Variant created;
	List<PropertyInfo> properties;
	in_object->get_property_list(&properties);
	for (const PropertyInfo &info : properties) {
		if (info.name == in_path) {
			Callable::CallError error;
			Variant::construct(info.type, created, nullptr, 0, error);
			break;
		}
	}
	return created;
}

} // namespace

void EditorInspector::_notify_if_restart_required(const String &in_path) {
	if (restart_request_props.has(in_path)) {
		emit_signal(CACHED_NAME("restart_requested"));
	}
}

void EditorInspector::_finish_edit(Object *in_object, const String &in_name, bool in_refresh_all) {
	_edit_request_change(in_object, in_refresh_all ? String() : in_name);
	emit_signal(_prop_edited, in_name);
}

void EditorInspector::_edit_set_undoable(Object *in_object, const String &in_name, const Variant &in_new, bool in_refresh_all) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Set %s"), in_name), UndoRedo::MERGE_ENDS, nullptr, false, mark_unsaved);
	undo_redo->add_do_property(in_object, in_name, in_new);

	bool valid = false;
	const Variant old_value = in_object->get(in_name, &valid);
	if (valid) {
		add_undo_for_old_value(undo_redo, in_object, in_name, old_value, in_new);
	}
	add_linked_undo_properties(undo_redo, in_object, in_name, in_new);
	run_undo_redo_hooks(undo_redo, in_object, in_name, in_new);

	const String request_name = in_refresh_all ? String() : in_name;
	undo_redo->add_do_method(this, "_edit_request_change", in_object, request_name);
	undo_redo->add_undo_method(this, "_edit_request_change", in_object, request_name);

	Resource *resource = Object::cast_to<Resource>(in_object);
	if (resource) {
		// Several nodes can reference the same subresource, so each one is linked to it.
		for (Entity *node : EditorNode::get_singleton()->get_resource_node_list(resource)) {
			if (reference_changed(old_value, in_new)) {
				add_reference_updates(undo_redo, old_value, in_new, node);
			}
		}
		if (in_name == "resource_local_to_scene") {
			if (bool(in_new)) {
				undo_redo->add_do_method(resource, "setup_local_to_scene");
			}
			if (bool(in_object->get(in_name))) {
				undo_redo->add_undo_method(resource, "setup_local_to_scene");
			}
		}
	}
	undo_redo->add_do_method(this, "emit_signal", _prop_edited, in_name);
	undo_redo->add_undo_method(this, "emit_signal", _prop_edited, in_name);
	undo_redo->commit_action();
}

void EditorInspector::_edit_set(const String &in_name_arg, const Variant &in_value, bool in_refresh_all, const String &in_changed_field) {
	Object *object = ObjectRegistry::get_instance(edited_object_id);
	if (!object) {
		return;
	}

	if (autoclear && editor_property_map.has(in_name_arg)) {
		for (EditorProperty *editor : editor_property_map[in_name_arg]) {
			if (editor->is_checkable()) {
				editor->set_checked(true);
			}
		}
	}

	const Variant new_value = import_foreign_resource(in_value);
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	MultiEntityEdit *multi_edit = Object::cast_to<MultiEntityEdit>(object);
	EditorDebuggerRemoteObjects *remote = Object::cast_to<EditorDebuggerRemoteObjects>(object);

	if (!undo_redo || bool(object->call(CACHED_NAME("_dont_undo_redo")))) {
		object->set(in_name_arg, new_value);
		_finish_edit(object, in_name_arg, in_refresh_all);
	} else if (multi_edit) {
		multi_edit->set_property_field(in_name_arg, new_value, in_changed_field);
		_finish_edit(object, in_name_arg, false);
	} else if (remote) {
		remote->set_property_field(in_name_arg, new_value, in_changed_field);
		_finish_edit(object, in_name_arg, false);
	} else {
		_edit_set_undoable(object, in_name_arg, new_value, in_refresh_all);
	}

	if (editor_property_map.has(in_name_arg)) {
		for (EditorProperty *editor : editor_property_map[in_name_arg]) {
			editor->update_editor_property_status();
		}
	}
}

void EditorInspector::_property_changed(const String &in_path, const Variant &in_value, const String &in_name_arg, bool in_changing, bool in_update_all) {
	// The "changing" counter must be raised for properties that trigger events as typing occurs,
	// like the "text_changed" signal of Label, Button or RichTextLabel.
	const int bump = in_changing ? 1 : 0;
	changing += bump;
	_edit_set(in_path, in_value, in_update_all, in_name_arg);
	changing -= bump;

	_notify_if_restart_required(in_path);
	emit_signal(CACHED_NAME("property_user_edited"), in_path);
}

void EditorInspector::_multiple_properties_changed(const Vector<String> &in_paths, const Array &in_values_arg, bool in_changing) {
	RETURN_IF(in_paths.is_empty() || in_values_arg.is_empty());
	RETURN_IF(in_paths.size() != in_values_arg.size());

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	// TRANSLATORS: This is describing a change to multiple properties at once. The parameter is a list of property names.
	undo_redo->create_action(vformat(TTR("Set Multiple: %s"), String(",").join(in_paths)), UndoRedo::MERGE_ENDS);
	for (int i = 0; i < in_paths.size(); i++) {
		_edit_set(in_paths[i], in_values_arg[i], false, "");
		_notify_if_restart_required(in_paths[i]);
	}

	const int bump = in_changing ? 1 : 0;
	changing += bump;
	undo_redo->commit_action();
	changing -= bump;

	for (const String &path : in_paths) {
		emit_signal(CACHED_NAME("property_user_edited"), path);
	}
}

void EditorInspector::_property_keyed(const String &in_path, bool in_advance) {
	Object *object = ObjectRegistry::get_instance(edited_object_id);
	if (object) {
		_property_keyed_with_value(in_path, object->get(in_path), in_advance);
	}
}

void EditorInspector::_property_keyed_with_value(const String &in_path, const Variant &in_value, bool in_advance) {
	if (!ObjectRegistry::get_instance(edited_object_id)) {
		return;
	}

	// The value could be null, which would drop an argument from the signal, so call with a pointer array that keeps it.
	const Variant args[3] = { in_path, in_value, in_advance };
	const Variant *argp[3] = { &args[0], &args[1], &args[2] };
	emit_signalp(CACHED_NAME("property_keyed"), argp, 3);
}

void EditorInspector::_property_deleted(const String &in_path) {
	Object *object = ObjectRegistry::get_instance(edited_object_id);
	if (!object) {
		return;
	}

	if (in_path.begins_with("metadata/")) {
		const String key = in_path.trim_prefix("metadata/");
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		undo_redo->create_action(vformat(TTR("Remove metadata %s"), key));
		undo_redo->add_do_method(object, "remove_meta", key);
		undo_redo->add_undo_method(object, "set_meta", key, object->get_meta(key));
		undo_redo->commit_action();
	}

	_notify_if_restart_required(in_path);
	emit_signal(CACHED_NAME("property_deleted"), in_path);
}

void EditorInspector::_property_checked(const String &in_path, bool in_checked) {
	Object *object = ObjectRegistry::get_instance(edited_object_id);
	if (!object) {
		return;
	}

	if (!autoclear) {
		emit_signal(CACHED_NAME("property_toggled"), in_path, in_checked);
		return;
	}

	_edit_set(in_path, in_checked ? make_checked_value(object, in_path) : Variant(), false, "");

	HashMap<StringName, List<EditorProperty *>>::Iterator found = editor_property_map.find(in_path);
	if (!found) {
		return;
	}
	for (EditorProperty *editor : found->value) {
		editor->set_checked(in_checked);
		editor->update_property();
		editor->update_editor_property_status();
		editor->update_cache();
	}
}

void EditorInspector::_property_pinned(const String &in_path, bool in_pinned) {
	Object *object = ObjectRegistry::get_instance(edited_object_id);
	if (!object) {
		return;
	}

	Entity *node = Object::cast_to<Entity>(object);
	RETURN_IF_NULL(node);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(in_pinned ? TTR("Pinned %s") : TTR("Unpinned %s"), in_path));
	undo_redo->add_do_method(node, "_set_property_pinned", in_path, in_pinned);
	undo_redo->add_undo_method(node, "_set_property_pinned", in_path, !in_pinned);

	HashMap<StringName, List<EditorProperty *>>::Iterator found = editor_property_map.find(in_path);
	if (found) {
		for (EditorProperty *editor : found->value) {
			undo_redo->add_do_method(editor, "_update_editor_property_status");
			undo_redo->add_undo_method(editor, "_update_editor_property_status");
		}
	}
	undo_redo->commit_action();
}

void EditorInspector::_show_add_meta_dialog() {
	Object *object = ObjectRegistry::get_instance(edited_object_id);
	if (!object) {
		return;
	}

	if (!add_meta_dialog) {
		add_meta_dialog = heap_new(AddMetadataDialog());
		add_meta_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &EditorInspector::_add_meta_confirm));
		add_child(add_meta_dialog);
	}

	// Entities are titled by name, resources by class name.
	Entity *node = Object::cast_to<Entity>(object);
	const StringName title = node ? node->get_name() : StringName(object->get_class());

	List<StringName> existing_keys;
	object->get_meta_list(&existing_keys);
	add_meta_dialog->open(title, existing_keys);
}

void EditorInspector::_add_meta_confirm() {
	Object *object = ObjectRegistry::get_instance(edited_object_id);
	if (!object) {
		return;
	}

	const String key = add_meta_dialog->get_meta_name();
	// The metadata section must be open before the new key appears.
	object->editor_set_section_unfold("metadata", true);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Add metadata %s"), key));
	undo_redo->add_do_method(object, "set_meta", key, add_meta_dialog->get_meta_defval());
	undo_redo->add_undo_method(object, "remove_meta", key);
	undo_redo->commit_action();
}
