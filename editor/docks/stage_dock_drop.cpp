/**************************************************************************/
/*  stage_dock_drop.cpp                                                   */

#include "core/input/input.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/docks/inspector_dock.h"
#include "editor/docks/stage_dock.h"
#include "editor/docks/stage_dock_drop_rules.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_file_system.h"
#include "scene/property_utils.h"
#include "scene/resources/prefab.h"

void StageDock::_normalize_drop(Entity *&io_node, int &out_position, int in_type_arg) {
	const StageDropRules::Placement placement = StageDropRules::place_drop(io_node, in_type_arg, EditorNode::get_singleton()->get_edited_scene());
	io_node = placement.parent;
	out_position = placement.position;
	if (placement.refused) {
		RETURN_AFTER_ERROR_MSG("Cannot perform drop above the root node!");
	}
}

List<String> StageDock::_find_drop_properties(const Entity *in_target, const StringName &in_type) const {
	List<String> found;
	List<PropertyInfo> infos;
	in_target->get_property_list(&infos);

	for (const PropertyInfo &info : infos) {
		const bool is_stored_resource = (info.usage & PROPERTY_USAGE_EDITOR) && (info.usage & PROPERTY_USAGE_STORAGE) && info.hint == PROPERTY_HINT_RESOURCE_TYPE;
		if (!is_stored_resource) {
			continue;
		}
		for (const String &accepted : info.hint_string.split(",")) {
			if (in_type == accepted || ClassRegistry::is_parent_class(in_type, accepted) || EditorNode::get_editor_data().script_class_is_parent(in_type, accepted)) {
				found.push_back(info.name);
				break;
			}
		}
	}
	return found;
}

void StageDock::_popup_drop_properties(Entity *in_target, const String &in_path, const List<String> &in_properties) {
	property_drop_node = in_target;
	resource_drop_path = in_path;

	const EditorPropertyNameProcessor::Style style = InspectorDock::get_singleton()->get_property_name_style();
	menu_properties->clear();
	for (const String &property : in_properties) {
		menu_properties->add_item(EditorPropertyNameProcessor::get_singleton()->process_name(property, style, property, in_target->get_class_name()));
		menu_properties->set_item_metadata(-1, property);
	}

	menu_properties->reset_size();
	menu_properties->set_position(get_screen_position() + get_local_mouse_position());
	menu_properties->popup();
}

void StageDock::_files_dropped(const Vector<String> &in_files_arg, Entity *in_to_node, int in_type_arg) {
	RETURN_IF_NULL(in_to_node);
	RETURN_IF(in_files_arg.is_empty());

	const String &res_path = in_files_arg[0];
	const StringName res_type = EditorFileSystem::get_singleton()->get_file_type(res_path);
	const bool is_dropping_scene = ClassRegistry::is_parent_class(res_type, "Prefab");

	if (in_type_arg == 0 && in_files_arg.size() == 1 && !is_dropping_scene) {
		const List<String> valid_properties = _find_drop_properties(in_to_node, res_type);
		if (valid_properties.size() > 1) {
			_popup_drop_properties(in_to_node, res_path, valid_properties);
			return;
		}
		if (!valid_properties.is_empty()) {
			_perform_property_drop(in_to_node, valid_properties.front()->get(), ResourceLoader::load(res_path));
			return;
		}
	}

	// Scenes become instances and audio streams get a player. Other files do nothing.
	int position = -1;
	_normalize_drop(in_to_node, position, in_type_arg);
	if (is_dropping_scene) {
		_perform_instantiate_scenes(in_files_arg, in_to_node, position);
	} else if (ClassRegistry::is_parent_class(res_type, "AudioStream")) {
		_perform_create_audio_stream_players(in_files_arg, in_to_node, position);
	}
}

String StageDock::_custom_type_name(const Ref<Script> &in_type_script) {
	const String global_name = in_type_script->get_global_name();
	if (!global_name.is_empty()) {
		return global_name;
	}

	// Types registered by path have no global class name.
	const EditorData::CustomType *custom_type = get_editor_data()->get_custom_type_by_path(in_type_script->get_path());
	return custom_type ? custom_type->name : TTR("<unknown>");
}

void StageDock::_instantiate_dropped_script(const String &in_file, const Ref<Script> &in_script, Entity *in_parent) {
	Object *obj = ClassRegistry::instantiate(in_script->get_instance_base_type());
	RETURN_IF_NULL(obj);

	Entity *created = Object::cast_to<Entity>(obj);
	if (!created) {
		if (!obj->is_ref_counted()) {
			heap_delete(obj);
		}
		RETURN_AFTER_ERROR_MSG("Script does not extend Entity-derived type.");
	}
	created->set_name(Entity::adjust_name_casing(in_file.get_file().get_basename()));
	created->set_script(in_script);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Instantiate Script"));
	history->add_do_method(in_parent, "add_child", created, true);
	history->add_do_method(created, "set_owner", edited_scene);
	history->add_do_method(editor_selection, "clear");
	history->add_do_method(editor_selection, "add_entity", created);
	history->add_do_reference(created);
	history->add_undo_method(in_parent, "remove_child", created);

	EditorDebuggerNode *debugger = EditorDebuggerNode::get_singleton();
	history->add_do_method(debugger, "live_debug_create_node", edited_scene->get_path_to(in_parent), created->get_class(), created->get_name());
	history->add_undo_method(debugger, "live_debug_remove_node", EntityPath(String(edited_scene->get_path_to(in_parent)).path_join(created->get_name())));
	history->commit_action();
}

void StageDock::_attach_dropped_script(const Ref<Script> &in_script, Entity *in_target) {
	if (in_target->has_meta(SCENE_NAME(_custom_type_script))) {
		const Ref<Script> type_script = PropertyUtils::get_custom_type_script(in_target);
		if (!in_script->inherits_script(type_script)) {
			PRINT_EDITOR_WARNING(vformat("Script does not extend type: '%s'.", _custom_type_name(type_script)));
			return;
		}
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Attach Script"), UndoRedo::MERGE_DISABLE, in_target);
	_queue_script_swap(in_target, in_script);
	history->commit_action();
}

void StageDock::_script_dropped(const String &in_file, Entity *in_to_node) {
	RETURN_IF_NULL(in_to_node);

	Ref<Script> dropped = ResourceLoader::load(in_file);
	RETURN_IF(dropped.is_null());

	if (Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL)) {
		_instantiate_dropped_script(in_file, dropped, in_to_node);
	} else {
		_attach_dropped_script(dropped, in_to_node);
	}
}

void StageDock::_nodes_dragged(const Array &in_nodes, Entity *in_to_node, int in_type_arg) {
	if (!in_to_node) {
		return;
	}

	const List<Entity *> selection = editor_selection->get_top_selected_node_list();
	if (!_validate_no_foreign_selected(selection) || selection.is_empty()) {
		return;
	}

	Vector<Entity *> dragged;
	for (Entity *entity : selection) {
		dragged.push_back(entity);
	}

	int position = -1;
	_normalize_drop(in_to_node, position, in_type_arg);
	_do_reparent(in_to_node, position, dragged, !Input::get_singleton()->is_key_pressed(Key::SHIFT));
}

void StageDock::_add_subresource_item(Object *in_resource, const PropertyInfo &in_info, int in_depth) {
	if (menu->get_item_count() == 0) {
		menu->add_submenu_entity_item(TTRC("Sub-Resources"), menu_subresources);
	}
	menu_subresources->add_icon_item(EditorNode::get_singleton()->get_object_icon(in_resource), in_info.name.capitalize(), EDIT_SUBRESOURCE_BASE + subresources.size());
	menu_subresources->set_item_indent(-1, in_depth);
	subresources.push_back(in_resource->get_instance_id());
}

void StageDock::_add_children_to_popup(Object *in_obj, int in_depth) {
	// Resources can hold each other in a loop, so the walk stops at a fixed depth.
	if (in_depth > 8) {
		return;
	}

	List<PropertyInfo> infos;
	in_obj->get_property_list(&infos);
	for (const PropertyInfo &info : infos) {
		if (!(info.usage & PROPERTY_USAGE_EDITOR) || info.hint != PROPERTY_HINT_RESOURCE_TYPE) {
			continue;
		}

		Variant value = in_obj->get(info.name);
		Object *held = value.get_type() == Variant::OBJECT ? static_cast<Object *>(value) : nullptr;
		if (!held) {
			continue;
		}

		_add_subresource_item(held, info, in_depth);
		_add_children_to_popup(held, in_depth + 1);
	}
}
