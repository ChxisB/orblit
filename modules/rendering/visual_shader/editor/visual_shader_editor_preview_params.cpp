/**************************************************************************/
/*  visual_shader_editor_preview_params.cpp                               */

#include "../visual_shader_group.h"
#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/material_editor_plugin.h"
#include "editor/widgets/editor_icon_manager.h"
#include "scene/resources/material.h"
#include "scene/ui/box_container.h"
#include "scene/ui/tree.h"
#include "systems/rendering/rendering_system.h"

namespace {

// Looks through the selection history, newest first, for a material that renders with the shader.
// Meshes and canvas items keep their material behind a getter, so the getters are tried first.
ShaderMaterial *find_selected_material_using(const Ref<VisualShader> &in_shader) {
	EditorSelectionHistory *selection = EditorNode::get_singleton()->get_editor_selection_history();
	for (int i = selection->get_path_size() - 1; i >= 0; i--) {
		Object *selected = ObjectRegistry::get_instance(selection->get_path_object(i));
		if (!selected) {
			continue;
		}

		ShaderMaterial *candidate = nullptr;
		if (selected->has_method("get_material_override")) {
			candidate = Object::cast_to<ShaderMaterial>(selected->call("get_material_override"));
		} else if (selected->has_method("get_material")) {
			candidate = Object::cast_to<ShaderMaterial>(selected->call("get_material"));
		} else {
			candidate = Object::cast_to<ShaderMaterial>(selected);
		}

		if (candidate && candidate->get_shader().is_valid() && candidate->get_shader() == in_shader) {
			return candidate;
		}
	}
	return nullptr;
}

} // namespace

bool VisualShaderEditor::_update_preview_parameter_tree() {
	const bool filtered = !param_filter_name.is_empty();
	bool kept_selection = false;

	parameters->clear();
	TreeItem *root = parameters->create_item();

	for (const KeyValue<String, PropertyInfo> &entry : parameter_props) {
		const String &label = entry.value.name;
		if (filtered && !label.containsn(param_filter_name)) {
			continue;
		}

		TreeItem *row = parameters->create_item(root);
		row->set_text(0, label);
		row->set_meta("id", label);
		if (label == selected_param_id) {
			parameters->set_selected(row);
			kept_selection = true;
		}

		// Resource parameters are all shown with the texture icon.
		const bool is_resource = entry.value.type == Variant::OBJECT;
		row->set_icon(0, is_resource ? EditorIconManager::get_icon(CACHED_NAME("ImageTexture")) : EditorIconManager::get_icon(Variant::get_type_name(entry.value.type)));
	}

	return kept_selection;
}

void VisualShaderEditor::_preview_tools_menu_option(int in_idx_arg) {
	const bool copy_from_material = in_idx_arg == COPY_PARAMS_FROM_MATERIAL;
	if (!copy_from_material && in_idx_arg != PASTE_PARAMS_TO_MATERIAL) {
		return;
	}
	ShaderMaterial *other_material = find_selected_material_using(visual_shader);
	if (!other_material) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(copy_from_material ? TTR("Copy Preview Shader Parameters From Material") : TTR("Paste Preview Shader Parameters To Material"));

	// Copying writes into the preview values the shader keeps. Pasting writes into the other material.
	Object *receiver = copy_from_material ? static_cast<Object *>(visual_shader.ptr()) : static_cast<Object *>(other_material);
	const StringName setter = copy_from_material ? StringName("_set_preview_shader_parameter") : StringName("set_shader_parameter");

	List<PropertyInfo> uniforms;
	preview_material->get_shader()->get_shader_uniform_list(&uniforms);
	for (const PropertyInfo &uniform : uniforms) {
		const Variant other_value = other_material->get_shader_parameter(uniform.name);
		const Variant preview_value = preview_material->get_shader_parameter(uniform.name);
		history->add_do_method(receiver, setter, uniform.name, copy_from_material ? other_value : preview_value);
		history->add_undo_method(receiver, setter, uniform.name, copy_from_material ? preview_value : other_value);
	}
	history->commit_action();
}

void VisualShaderEditor::_clear_preview_param() {
	selected_param_id = String();
	current_prop = nullptr;

	if (param_vbox2->get_child_count() > 0) {
		param_vbox2->remove_child(param_vbox2->get_child(0));
	}
	param_vbox->hide();
}

void VisualShaderEditor::_update_preview_parameter_list() {
	material_editor->edit(preview_material.ptr(), preview_environment);

	List<PropertyInfo> current_uniforms;
	RenderingSystem::get_singleton()->get_shader_parameter_list(visual_shader->get_rid(), &current_uniforms);

	// Whatever is still in this set after the loop no longer exists in the shader.
	HashSet<String> vanished;
	for (const KeyValue<String, PropertyInfo> &known : parameter_props) {
		vanished.insert(known.key);
	}
	parameter_props.clear();

	for (const PropertyInfo &uniform : current_uniforms) {
		const String &name = uniform.name;

		const Variant start_value = visual_shader->_has_preview_shader_parameter(name) ? visual_shader->_get_preview_shader_parameter(name) : RenderingSystem::get_singleton()->shader_get_parameter_default(visual_shader->get_rid(), name);
		preview_material->set_shader_parameter(name, start_value);

		parameter_props.insert(name, uniform);
		vanished.erase(name);

		if (name == selected_param_id) {
			current_prop->update_property();
			current_prop->update_editor_property_status();
			current_prop->update_cache();
		}
	}

	_update_preview_parameter_tree();

	for (const String &name : vanished) {
		preview_material->set_shader_parameter(name, Variant());
		if (visual_shader->_has_preview_shader_parameter(name)) {
			visual_shader->_set_preview_shader_parameter(name, Variant());
		}
		if (name == selected_param_id) {
			_clear_preview_param();
		}
	}
}

void VisualShaderEditor::_param_filter_changed(const String &in_text) {
	param_filter_name = in_text;
	if (!_update_preview_parameter_tree()) {
		_clear_preview_param();
	}
}

void VisualShaderEditor::_param_property_changed(const String &in_property, const Variant &in_value, const String &in_field, bool in_changing) {
	if (in_changing) {
		return;
	}
	const String param_name = in_property.trim_prefix("shader_parameter/");

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(vformat(TTR("Edit Preview Parameter: %s"), in_property));
	history->add_do_method(visual_shader.ptr(), "_set_preview_shader_parameter", param_name, in_value);
	history->add_undo_method(visual_shader.ptr(), "_set_preview_shader_parameter", param_name, preview_material->get(in_property));
	history->add_do_method(this, "_update_current_param");
	history->add_undo_method(this, "_update_current_param");
	history->commit_action();
}

void VisualShaderEditor::_update_current_param() {
	if (current_prop == nullptr) {
		return;
	}
	const String param_name = current_prop->get_meta("id");
	const Variant shown = visual_shader->_has_preview_shader_parameter(param_name) ? visual_shader->_get_preview_shader_parameter(param_name) : Variant();
	preview_material->set("shader_parameter/" + param_name, shown);
	current_prop->update_property();
	current_prop->update_editor_property_status();
	current_prop->update_cache();
}

void VisualShaderEditor::_param_selected() {
	_clear_preview_param();

	selected_param_id = parameters->get_selected()->get_meta("id");
	const PropertyInfo info = parameter_props.get(selected_param_id);
	EditorProperty *editor = EditorInspector::instantiate_property_editor(preview_material.ptr(), info.type, info.name, info.hint, info.hint_string, info.usage);
	if (!editor) {
		return;
	}
	editor->connect("property_changed", member_callable(this, &VisualShaderEditor::_param_property_changed));
	editor->set_h_size_flags(SIZE_EXPAND_FILL);
	editor->set_object_and_property(preview_material.ptr(), "shader_parameter/" + info.name);
	editor->set_label(TTR("Value:"));
	editor->update_property();
	editor->update_editor_property_status();
	editor->update_cache();

	current_prop = editor;
	current_prop->set_meta("id", selected_param_id);
	param_vbox2->add_child(editor);
	param_vbox->show();
}

void VisualShaderEditor::_param_unselected() {
	parameters->deselect_all();
	_clear_preview_param();
}
