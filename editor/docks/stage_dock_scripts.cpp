/**************************************************************************/
/*  stage_dock_scripts.cpp                                                */

#include "core/object/callable_mp.h"
#include "editor/docks/inspector_dock.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/shader/shader_create_dialog.h"
#include "scene/resources/material.h"

void StageDock::_queue_script_swap(Entity *in_target, const Ref<Script> &in_script) {
	InspectorDock *inspector = InspectorDock::get_singleton();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	// Exported values are stored first and applied again, so that they survive the change of script.
	history->add_do_method(inspector, "store_script_properties", in_target);
	history->add_undo_method(inspector, "store_script_properties", in_target);
	history->add_do_method(in_target, "set_script", in_script);
	history->add_undo_method(in_target, "set_script", in_target->get_script());
	history->add_do_method(inspector, "apply_script_properties", in_target);
	history->add_undo_method(inspector, "apply_script_properties", in_target);
	history->add_do_method(this, "_queue_update_script_button");
	history->add_undo_method(this, "_queue_update_script_button");
}

void StageDock::_script_created(Ref<Script> in_script) {
	const List<Entity *> &selection = editor_selection->get_top_selected_node_list();
	if (selection.is_empty()) {
		return;
	}

	if (in_script->is_built_in()) {
		EditorNode::setup_built_in_resource(in_script, edited_scene->get_scene_file_path());
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Attach Script"), UndoRedo::MERGE_DISABLE, selection.front()->get());
	for (Entity *target : selection) {
		_queue_script_swap(target, in_script);
	}
	history->commit_action();

	// Showing the new script must not change the object that the inspector edits.
	Object *edited_object = InspectorDock::get_inspector_singleton()->get_edited_object();
	EditorNode::get_singleton()->push_item_no_inspector(in_script.ptr());
	_queue_update_script_button();
	InspectorDock::get_inspector_singleton()->edit(edited_object);
}

void StageDock::_shader_created(Ref<Shader> in_shader) {
	if (selected_shader_material.is_null()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Set Shader"));
	history->add_do_method(selected_shader_material.ptr(), "set_shader", in_shader);
	history->add_undo_method(selected_shader_material.ptr(), "set_shader", selected_shader_material->get_shader());
	history->commit_action();

	EditorNode::get_singleton()->edit_item(in_shader.ptr(), this);
}

void StageDock::_script_creation_closed() {
	script_create_dialog->disconnect("script_created", member_callable(this, &StageDock::_script_created));
	script_create_dialog->disconnect(SCENE_NAME(confirmed), member_callable(this, &StageDock::_script_creation_closed));
	script_create_dialog->disconnect("canceled", member_callable(this, &StageDock::_script_creation_closed));
}

void StageDock::_shader_creation_closed() {
	shader_create_dialog->disconnect("shader_created", member_callable(this, &StageDock::_shader_created));
	shader_create_dialog->disconnect(SCENE_NAME(confirmed), member_callable(this, &StageDock::_shader_creation_closed));
	shader_create_dialog->disconnect("canceled", member_callable(this, &StageDock::_shader_creation_closed));
}

String StageDock::_default_script_path(const Entity *in_entity) const {
	if (!in_entity->get_scene_file_path().is_empty()) {
		return in_entity->get_scene_file_path();
	}

	const String root_path = editor_data->get_edited_scene_root()->get_scene_file_path();
	if (root_path.is_empty()) {
		return String("res://").path_join(in_entity->get_name());
	}
	return root_path.get_base_dir().path_join(in_entity->get_name());
}

String StageDock::_script_base_name(const Entity *in_entity, const Ref<Script> &in_existing) const {
	// A new script extends what the old one is called, so that the chain of scripts stays readable.
	for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
		ScriptLanguage *language = ScriptSystem::get_language(i);
		if (language->get_type() != in_existing->get_class()) {
			continue;
		}

		const String global_name = language->get_global_class_name(in_existing->get_path());
		if (ScriptSystem::is_global_class(global_name) && GET_EDITOR_SETTING("docks/scene_tree/derive_script_globals_by_name").operator bool()) {
			return global_name;
		}
		if (language->can_inherit_from_file()) {
			return "\"" + in_existing->get_path() + "\"";
		}
		break;
	}
	return in_entity->get_class();
}

void StageDock::attach_script_to_selected(bool in_extend) {
	if (ScriptSystem::get_language_count() == 0) {
		EditorNode::get_singleton()->show_warning(TTR("Cannot attach a script: there are no languages registered.\nThis is probably because this editor was built with all language modules disabled."));
		return;
	}
	if (!profile_allow_script_editing) {
		return;
	}

	const List<Entity *> selection = editor_selection->get_top_selected_node_list();
	if (selection.is_empty()) {
		return;
	}

	Entity *target = scene_tree->get_selected();
	if (!target) {
		target = selection.front()->get();
	}

	const Ref<Script> existing = target->get_script();
	const bool can_extend = existing.is_valid() && !existing->is_built_in();
	if (in_extend && !can_extend) {
		return;
	}

	script_create_dialog->connect("script_created", member_callable(this, &StageDock::_script_created));
	script_create_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &StageDock::_script_creation_closed));
	script_create_dialog->connect("canceled", member_callable(this, &StageDock::_script_creation_closed));
	script_create_dialog->set_inheritance_base_type("Entity");
	script_create_dialog->config(in_extend ? _script_base_name(target, existing) : target->get_class(), _default_script_path(target));
	script_create_dialog->popup_centered();
}

void StageDock::open_script_dialog(Entity *in_for_node, bool in_extend) {
	scene_tree->set_selected(in_for_node, false);
	_tool_selected(in_extend ? TOOL_EXTEND_SCRIPT : TOOL_ATTACH_SCRIPT);
}

String StageDock::_default_shader_path() const {
	const String path = selected_shader_material->get_path();
	if (!path.get_base_dir().is_empty()) {
		return path;
	}

	Entity *root = editor_data->get_edited_scene_root();
	const String root_path = root ? root->get_scene_file_path() : String();
	String shader_name = selected_shader_material->get_name().is_empty() ? root_path.get_file() : String(selected_shader_material->get_name());
	if (shader_name.is_empty()) {
		shader_name = "new_shader";
	}
	if (root_path.is_empty()) {
		return String("res://").path_join(shader_name);
	}
	return root_path.get_base_dir().path_join(shader_name);
}

void StageDock::attach_shader_to_selected(int in_preferred_mode) {
	if (selected_shader_material.is_null()) {
		return;
	}

	shader_create_dialog->connect("shader_created", member_callable(this, &StageDock::_shader_created));
	shader_create_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &StageDock::_shader_creation_closed));
	shader_create_dialog->connect("canceled", member_callable(this, &StageDock::_shader_creation_closed));
	shader_create_dialog->config(_default_shader_path(), true, true, "", in_preferred_mode);
	shader_create_dialog->popup_centered();
}

void StageDock::open_shader_dialog(const Ref<ShaderMaterial> &in_for_material, int in_preferred_mode) {
	selected_shader_material = in_for_material;
	attach_shader_to_selected(in_preferred_mode);
}
