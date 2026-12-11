/**************************************************************************/
/*  visual_shader_mode_property.cpp                                       */

#include "visual_shader_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/shader/shader_editor_plugin.h"
#include "scene/ui/option_button.h"

namespace {
// Changing the mode drops or rewrites parts of the graph. The undo side has to
// put every one of them back, so each helper below queues one kind of repair.
void queue_output_links_restore(EditorUndoRedoManager *in_history, VisualShader *in_shader) {
	for (int i = 0; i < VisualShader::TYPE_MAX; i++) {
		const VisualShader::Type type = VisualShader::Type(i);
		List<ShaderGraph::Connection> links;
		in_shader->get_node_connections(type, &links);
		for (const ShaderGraph::Connection &link : links) {
			if (link.to_node == ShaderGraph::NODE_ID_OUTPUT) {
				in_history->add_undo_method(in_shader, "connect_nodes", type, link.from_node, link.from_port, link.to_node, link.to_port);
			}
		}
	}
}

void queue_input_names_restore(EditorUndoRedoManager *in_history, VisualShader *in_shader) {
	for (int i = 0; i < VisualShader::TYPE_MAX; i++) {
		const VisualShader::Type type = VisualShader::Type(i);
		for (const int node_id : in_shader->get_node_list(type)) {
			const Ref<VisualShaderNodeInput> input = in_shader->get_node(type, node_id);
			if (input.is_valid()) {
				in_history->add_undo_method(input.ptr(), "set_input_name", input->get_input_name());
			}
		}
	}
}

void queue_mode_options_restore(EditorUndoRedoManager *in_history, VisualShader *in_shader) {
	List<PropertyInfo> properties;
	in_shader->get_property_list(&properties);
	for (const PropertyInfo &info : properties) {
		if (info.name.begins_with("flags/") || info.name.begins_with("modes/")) {
			in_history->add_undo_property(in_shader, info.name, in_shader->get(info.name));
		}
	}
}

bool mode_has_no_varyings(int in_mode) {
	return in_mode == VisualShader::MODE_PARTICLES || in_mode == VisualShader::MODE_SKY || in_mode == VisualShader::MODE_FOG || in_mode == VisualShader::MODE_TEXTURE_BLIT;
}

void queue_varying_removal(EditorUndoRedoManager *in_history, VisualShader *in_shader, Object *in_editor) {
	const int count = in_shader->get_varyings_count();
	if (count <= 0) {
		return;
	}
	for (int i = 0; i < count; i++) {
		const VisualShader::Varying *varying = in_shader->get_varying_by_index(i);
		in_history->add_do_method(in_shader, "remove_varying", varying->name);
		in_history->add_undo_method(in_shader, "add_varying", varying->name, varying->mode, varying->type);
	}
	in_history->add_do_method(in_editor, "_update_varyings");
	in_history->add_undo_method(in_editor, "_update_varyings");
}
} //namespace

void EditorPropertyVisualShaderMode::_option_selected(int in_which) {
	Ref<VisualShader> shader(Object::cast_to<VisualShader>(get_edited_object()));
	if (shader->get_mode() == in_which) {
		return;
	}
	VisualShaderEditor *editor = Object::cast_to<VisualShaderEditor>(ShaderEditorPlugin::get_singleton()->get_shader_container()->get_resource_editor(shader));
	if (!editor) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	editor->_vs_create_action(TTR("Visual Shader Mode Changed"));
	history->add_do_method(shader.ptr(), "set_mode", in_which);
	history->add_undo_method(shader.ptr(), "set_mode", shader->get_mode());
	history->add_do_method(editor, "_set_mode", in_which);
	history->add_undo_method(editor, "_set_mode", shader->get_mode());

	queue_output_links_restore(history, shader.ptr());
	queue_input_names_restore(history, shader.ptr());
	queue_mode_options_restore(history, shader.ptr());
	if (mode_has_no_varyings(in_which)) {
		queue_varying_removal(history, shader.ptr(), editor);
	}

	history->add_do_method(editor, "_update_available_nodes");
	history->add_undo_method(editor, "_update_available_nodes");
	history->add_do_method(editor, "_update_graph");
	history->add_undo_method(editor, "_update_graph");
	history->commit_action();
}

void EditorPropertyVisualShaderMode::update_property() {
	const int mode = get_edited_property_value();
	options->select(mode);
}

void EditorPropertyVisualShaderMode::setup(const Vector<String> &in_options) {
	for (int i = 0; i < in_options.size(); i++) {
		options->add_item(in_options[i], i);
	}
}

void EditorPropertyVisualShaderMode::set_option_button_clip(bool in_enable) {
	options->set_clip_text(in_enable);
}

EditorPropertyVisualShaderMode::EditorPropertyVisualShaderMode() {
	options = heap_new(OptionButton);
	options->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	options->set_clip_text(true);
	options->set_fit_to_longest_item(false);
	add_child(options);
	add_focusable(options);
	options->connect(SCENE_NAME(item_selected), member_callable(this, &EditorPropertyVisualShaderMode::_option_selected));
}

bool EditorInspectorVisualShaderModePlugin::can_handle(Object *in_object) {
	return true; // Every object is offered. parse_property picks the one property it edits.
}

bool EditorInspectorVisualShaderModePlugin::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	const bool is_mode_property = in_path == "mode" && in_object->is_class("VisualShader") && in_type_arg == Variant::INT;
	if (!is_mode_property) {
		return false;
	}
	EditorPropertyVisualShaderMode *mode_editor = heap_new(EditorPropertyVisualShaderMode);
	mode_editor->setup(in_hint_text.split(","));
	add_property_editor(in_path, mode_editor);
	return true;
}
