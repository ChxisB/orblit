/**************************************************************************/
/*  visual_shader_editor_node_choices.cpp                                 */

#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_constants.h"
#include "visual_shader_editor_plugin.h"
#include "visual_shader_editor_rules.h"
#include "visual_shader_editor_undo.h"

#include "core/math/math_funcs.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/ui/check_box.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/option_button.h"

using VisualShaderEditorUndo::GraphTarget;

void VisualShaderEditor::_type_selected(int in_id_arg) {
	int first_type = _get_default_shader_type();
	if (mode & MODE_FLAGS_PARTICLES) {
		// Only the first two particle stages have a custom variant.
		const bool beyond_custom_stages = in_id_arg + first_type > VisualShader::TYPE_PROCESS;
		custom_mode_box->set_visible(!beyond_custom_stages);
		if (beyond_custom_stages) {
			custom_mode_enabled = false;
		} else if (custom_mode_box->is_pressed()) {
			custom_mode_enabled = true;
			first_type += 3;
		}
	}

	set_current_shader_type(VisualShader::Type(in_id_arg + first_type));
	_update_available_nodes();
	_update_graph();

	graph->grab_focus(true);
}

void VisualShaderEditor::_custom_mode_toggled(bool in_enabled) {
	if (!(mode & MODE_FLAGS_PARTICLES)) {
		return;
	}
	custom_mode_enabled = in_enabled;

	const int plain_type = edit_type->get_selected() + 3;
	set_current_shader_type(VisualShader::Type(in_enabled ? plain_type + 3 : plain_type));
	_update_options_menu();
	_update_graph();
}

void VisualShaderEditor::_input_select_item(Ref<VisualShaderNodeInput> in_input, const String &in_name_arg) {
	const String previous_name = in_input->get_input_name();
	if (in_name_arg == previous_name) {
		return;
	}

	const VisualShaderNode::PortType next_type = in_input->get_input_type_by_name(in_name_arg);
	const bool type_changed = next_type != in_input->get_input_type_by_name(previous_name);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Visual Shader Input Type Changed"));
	history->add_do_method(in_input.ptr(), "set_input_name", in_name_arg);
	history->add_undo_method(in_input.ptr(), "set_input_name", previous_name);

	for (int type_id = 0; type_changed && type_id < VisualShader::TYPE_MAX; type_id++) {
		const int node_id = edited_shader_graph->find_node_id(in_input);
		if (node_id == ShaderGraph::NODE_ID_INVALID) {
			continue;
		}

		// An expanded vector output has one extra port per component. Those ports stay linkable.
		const bool is_expanded = in_input->is_output_port_expandable(0) && in_input->_is_output_port_expanded(0);
		const int component_count = is_expanded ? VisualShaderEditorRules::expanded_component_count(next_type) : 0;

		const GraphTarget links{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), VisualShader::Type(type_id) };
		List<ShaderGraph::Connection> every_link;
		edited_shader_graph->get_node_connections(&every_link);
		for (const ShaderGraph::Connection &link : every_link) {
			if (link.from_node != node_id) {
				continue;
			}
			const VisualShaderNode::PortType target_type = edited_shader_graph->get_node(link.to_node)->get_input_port_type(link.to_port);
			const bool incompatible = !edited_shader_graph->is_port_types_compatible(next_type, target_type);
			if (incompatible || link.from_port > component_count) {
				links.unlink(link, "connect_nodes");
			}
		}
		links.refresh_view(node_id);
	}

	history->commit_action();
}

void VisualShaderEditor::_parameter_ref_select_item(Ref<VisualShaderNodeParameterRef> in_parameter_ref, const String &in_name_arg) {
	const String previous_name = in_parameter_ref->get_parameter_name();
	if (in_name_arg == previous_name) {
		return;
	}

	const VisualShaderNodeParameterRef::ParameterType next_type = in_parameter_ref->get_parameter_type_by_name(in_name_arg);
	const bool type_changed = next_type != in_parameter_ref->get_parameter_type_by_name(previous_name);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("ParameterRef Name Changed"));
	history->add_do_method(in_parameter_ref.ptr(), "set_parameter_name", in_name_arg);
	history->add_undo_method(in_parameter_ref.ptr(), "set_parameter_name", previous_name);

	// The reference sits in one shader type only. The first one that holds it is updated.
	for (int type_id = 0; type_id < VisualShader::TYPE_MAX; type_id++) {
		const VisualShader::Type type = VisualShader::Type(type_id);
		const int node_id = visual_shader->find_node_id(type, in_parameter_ref);
		if (node_id == ShaderGraph::NODE_ID_INVALID) {
			continue;
		}

		const GraphTarget links{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), type };
		List<ShaderGraph::Connection> every_link;
		if (type_changed) {
			visual_shader->get_node_connections(type, &every_link);
		}
		for (const ShaderGraph::Connection &link : every_link) {
			if (link.from_node != node_id) {
				continue;
			}
			const VisualShaderNode::PortType target_type = visual_shader->get_node(type, link.to_node)->get_input_port_type(link.to_port);
			if (!visual_shader->is_port_types_compatible(next_type, target_type)) {
				links.unlink(link, "connect_nodes");
			}
		}
		links.refresh_view(node_id);
		break;
	}

	history->commit_action();
}

void VisualShaderEditor::_varying_select_item(Ref<VisualShaderNodeVarying> in_varying, const String &in_name_arg) {
	const String previous_name = in_varying->get_varying_name();
	if (in_name_arg == previous_name) {
		return;
	}

	const bool is_getter = Object::cast_to<VisualShaderNodeVaryingGetter>(in_varying.ptr()) != nullptr;

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Varying Name Changed"));
	history->add_do_method(in_varying.ptr(), "set_varying_name", in_name_arg);
	history->add_undo_method(in_varying.ptr(), "set_varying_name", previous_name);

	const VisualShader::VaryingType next_type = in_varying->get_varying_type_by_name(in_name_arg);
	const VisualShader::VaryingType previous_type = in_varying->get_varying_type_by_name(previous_name);
	const bool type_changed = next_type != previous_type;
	if (type_changed) {
		history->add_do_method(in_varying.ptr(), "set_varying_type", next_type);
		history->add_undo_method(in_varying.ptr(), "set_varying_type", previous_type);
	}

	for (int type_id = 0; type_id < VisualShader::TYPE_MAX; type_id++) {
		const VisualShader::Type type = VisualShader::Type(type_id);
		const int node_id = visual_shader->find_node_id(type, in_varying);
		if (node_id == ShaderGraph::NODE_ID_INVALID) {
			continue;
		}

		const GraphTarget links{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), type };
		List<ShaderGraph::Connection> every_link;
		if (type_changed) {
			visual_shader->get_node_connections(type, &every_link);
		}
		for (const ShaderGraph::Connection &link : every_link) {
			// A getter feeds other nodes. A setter is fed by them.
			const bool relevant = is_getter ? link.from_node == node_id : link.to_node == node_id;
			if (!relevant) {
				continue;
			}
			const VisualShaderNode::PortType other_type = is_getter ? visual_shader->get_node(type, link.to_node)->get_input_port_type(link.to_port) : visual_shader->get_node(type, link.from_node)->get_output_port_type(link.from_port);
			if (!visual_shader->is_port_types_compatible(next_type, other_type)) {
				links.unlink(link, "connect_nodes");
			}
		}
		links.refresh_view(node_id);
		break;
	}

	history->commit_action();
}

void VisualShaderEditor::_float_constant_selected(int in_which) {
	RETURN_IF_BAD_INDEX(in_which, MAX_FLOAT_CONST_DEFS);

	const Ref<VisualShaderNodeFloatConstant> node = edited_shader_graph->get_node(selected_float_constant);
	RETURN_IF(node.is_null());

	const FloatConstantDef &chosen = float_constant_defs[in_which];
	if (Math::is_equal_approx(node->get_constant(), chosen.value)) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(vformat(TTR("Set Constant: %s"), chosen.name));
	history->add_do_method(node.ptr(), "set_constant", chosen.value);
	history->add_undo_method(node.ptr(), "set_constant", node->get_constant());
	history->commit_action();
}
