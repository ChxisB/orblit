/**************************************************************************/
/*  visual_shader_editor_node_edits.cpp                                   */

#include "../visual_shader_group.h"
#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_plugin.h"
#include "visual_shader_editor_rules.h"
#include "visual_shader_editor_undo.h"

#include "core/object/callable_mp.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/code_edit.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup.h"

using VisualShaderEditorUndo::GraphTarget;
using VisualShaderEditorUndo::queue_view_refresh;

namespace {

// Links on the side of a removed port close the gap: the ones at the port go away and the
// ones behind it move one port down.
void close_gap_after_port(const GraphTarget &in_links, const List<ShaderGraph::Connection> &in_all_links, int in_node, int in_port, bool in_input_side) {
	for (const ShaderGraph::Connection &link : in_all_links) {
		const int link_node = in_input_side ? link.to_node : link.from_node;
		const int link_port = in_input_side ? link.to_port : link.from_port;
		if (link_node != in_node || link_port < in_port) {
			continue;
		}

		in_links.unlink(link, "connect_nodes_forced");
		if (link_port == in_port) {
			continue;
		}
		if (in_input_side) {
			in_links.link({ link.from_node, link.from_port, link.to_node, link.to_port - 1 }, "connect_nodes_forced");
		} else {
			in_links.link({ link.from_node, link.from_port - 1, link.to_node, link.to_port }, "connect_nodes_forced");
		}
	}
}

// Vector editors need more room than a single number. The inspector uses other layouts, so the width is set here.
float default_value_popup_width(Variant::Type in_type) {
	switch (in_type) {
		case Variant::VECTOR3:
		case Variant::BASIS:
			return 320;
		case Variant::VECTOR4:
		case Variant::PLANE:
		case Variant::TRANSFORM2D:
		case Variant::TRANSFORM3D:
		case Variant::PROJECTION:
			return 480;
		default:
			return 180;
	}
}

} // namespace

void VisualShaderEditor::_add_input_port(int in_node_arg, int in_port_arg, int in_port_type, const String &in_name_arg) {
	const Ref<VisualShaderNodeExpression> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Add Input Port"));
	history->add_do_method(node.ptr(), "add_input_port", in_port_arg, in_port_type, in_name_arg);
	history->add_undo_method(node.ptr(), "remove_input_port", in_port_arg);
	queue_view_refresh(history, graph_plugin.ptr(), get_current_shader_type(), in_node_arg);
	history->commit_action();
}

void VisualShaderEditor::_add_output_port(int in_node_arg, int in_port_arg, int in_port_type, const String &in_name_arg) {
	const Ref<VisualShaderNodeGroupBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Add Output Port"));
	history->add_do_method(node.ptr(), "add_output_port", in_port_arg, in_port_type, in_name_arg);
	history->add_undo_method(node.ptr(), "remove_output_port", in_port_arg);
	queue_view_refresh(history, graph_plugin.ptr(), get_current_shader_type(), in_node_arg);
	history->commit_action();
}

void VisualShaderEditor::_change_input_port_type(int in_type_arg, int in_node_arg, int in_port_arg) {
	const Ref<VisualShaderNodeGroupBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Change Input Port Type"));
	history->add_do_method(node.ptr(), "set_input_port_type", in_port_arg, in_type_arg);
	history->add_undo_method(node.ptr(), "set_input_port_type", in_port_arg, node->get_input_port_type(in_port_arg));
	queue_view_refresh(history, graph_plugin.ptr(), get_current_shader_type(), in_node_arg);
	history->commit_action();
}

void VisualShaderEditor::_change_output_port_type(int in_type_arg, int in_node_arg, int in_port_arg) {
	const Ref<VisualShaderNodeGroupBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Change Output Port Type"));
	history->add_do_method(node.ptr(), "set_output_port_type", in_port_arg, in_type_arg);
	history->add_undo_method(node.ptr(), "set_output_port_type", in_port_arg, node->get_output_port_type(in_port_arg));
	queue_view_refresh(history, graph_plugin.ptr(), get_current_shader_type(), in_node_arg);
	history->commit_action();
}

void VisualShaderEditor::_rename_group_base_port(const String &in_text, Object *in_line_edit, int in_node_id, int in_port_id, bool in_output) {
	const Ref<VisualShaderNodeGroupBase> node = edited_shader_graph->get_node(in_node_id);
	RETURN_IF(node.is_null());

	const String previous = in_output ? node->get_output_port_name(in_port_id) : node->get_input_port_name(in_port_id);
	if (previous == in_text) {
		return;
	}

	LineEdit *field = Object::cast_to<LineEdit>(in_line_edit);
	RETURN_IF_NULL(field);

	// The graph may reject the text or change it, for example to keep the port names unique.
	const String accepted = edited_shader_graph->validate_port_name(in_text, node.ptr(), in_port_id, in_output);
	if (accepted.is_empty() || previous == accepted) {
		field->set_text(previous);
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(in_output ? TTR("Change Output Port Name") : TTR("Change Input Port Name"));
	const char *setter = in_output ? "set_output_port_name" : "set_input_port_name";
	history->add_do_method(node.ptr(), setter, in_port_id, accepted);
	history->add_undo_method(node.ptr(), setter, in_port_id, previous);
	history->commit_action();
}

void VisualShaderEditor::_change_input_port_name(const String &in_text, Object *in_line_edit, int in_node_id, int in_port_id) {
	_rename_group_base_port(in_text, in_line_edit, in_node_id, in_port_id, false);
}

void VisualShaderEditor::_change_output_port_name(const String &in_text, Object *in_line_edit, int in_node_id, int in_port_id) {
	_rename_group_base_port(in_text, in_line_edit, in_node_id, in_port_id, true);
}

void VisualShaderEditor::_expand_output_port(int in_node_arg, int in_port_arg, bool in_expand) {
	const VisualShader::Type type = get_current_shader_type();
	const Ref<VisualShaderNode> node = edited_shader_graph->get_node(in_node_arg);
	RETURN_IF(node.is_null());

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(in_expand ? TTR("Expand Output Port") : TTR("Shrink Output Port"));
	history->add_do_method(node.ptr(), "_set_output_port_expanded", in_port_arg, in_expand);
	history->add_undo_method(node.ptr(), "_set_output_port_expanded", in_port_arg, !in_expand);

	// A vector port is shown as one port per component. Ports behind it shift by that many places.
	const int component_count = VisualShaderEditorRules::expanded_component_count(node->get_output_port_type(in_port_arg));

	const GraphTarget links{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), type };
	List<ShaderGraph::Connection> every_link;
	edited_shader_graph->get_node_connections(&every_link);
	for (const ShaderGraph::Connection &link : every_link) {
		if (link.from_node != in_node_arg) {
			continue;
		}
		if (in_expand) {
			if (link.from_port > in_port_arg) {
				links.unlink(link, "connect_nodes_forced");
				links.link({ link.from_node, link.from_port + component_count, link.to_node, link.to_port }, "connect_nodes_forced");
			}
		} else if (link.from_port > in_port_arg + component_count) {
			links.unlink(link, "connect_nodes_forced");
			links.link({ link.from_node, link.from_port - component_count, link.to_node, link.to_port }, "connect_nodes");
		} else if (link.from_port > in_port_arg) {
			// A component port disappears with its link.
			links.unlink(link, "connect_nodes_forced");
		}
	}

	const int preview_port = node->get_output_port_for_preview();
	const bool preview_shifts = in_expand ? preview_port > in_port_arg : preview_port > in_port_arg + component_count;
	if (preview_shifts) {
		const int shifted = in_expand ? preview_port + component_count : preview_port - component_count;
		history->add_do_method(node.ptr(), "set_output_port_for_preview", shifted);
		history->add_undo_method(node.ptr(), "set_output_port_for_preview", preview_port);
	}

	queue_view_refresh(history, graph_plugin.ptr(), type, in_node_arg);
	history->commit_action();
}

void VisualShaderEditor::_remove_input_port(int in_node_arg, int in_port_arg) {
	const VisualShader::Type type = get_current_shader_type();
	const Ref<VisualShaderNodeGroupBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Remove Input Port"));

	List<ShaderGraph::Connection> every_link;
	edited_shader_graph->get_node_connections(&every_link);
	close_gap_after_port(GraphTarget{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), type }, every_link, in_node_arg, in_port_arg, true);

	history->add_do_method(node.ptr(), "remove_input_port", in_port_arg);
	history->add_undo_method(node.ptr(), "add_input_port", in_port_arg, (int)node->get_input_port_type(in_port_arg), node->get_input_port_name(in_port_arg));
	queue_view_refresh(history, graph_plugin.ptr(), type, in_node_arg);
	history->commit_action();
}

void VisualShaderEditor::_remove_output_port(int in_node_arg, int in_port_arg) {
	const VisualShader::Type type = get_current_shader_type();
	const Ref<VisualShaderNodeGroupBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Remove Output Port"));

	List<ShaderGraph::Connection> every_link;
	edited_shader_graph->get_node_connections(&every_link);
	close_gap_after_port(GraphTarget{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), type }, every_link, in_node_arg, in_port_arg, false);

	// The preview follows its port. It is switched off when that port is the one that goes.
	const int preview_port = node->get_output_port_for_preview();
	if (preview_port == in_port_arg) {
		history->add_do_method(node.ptr(), "set_output_port_for_preview", -1);
		history->add_undo_method(node.ptr(), "set_output_port_for_preview", preview_port);
	} else if (preview_port > in_port_arg) {
		history->add_do_method(node.ptr(), "set_output_port_for_preview", preview_port - 1);
		history->add_undo_method(node.ptr(), "set_output_port_for_preview", preview_port);
	}

	history->add_do_method(node.ptr(), "remove_output_port", in_port_arg);
	history->add_undo_method(node.ptr(), "add_output_port", in_port_arg, (int)node->get_output_port_type(in_port_arg), node->get_output_port_name(in_port_arg));
	queue_view_refresh(history, graph_plugin.ptr(), type, in_node_arg);
	history->commit_action();
}

void VisualShaderEditor::_expression_focus_out(Object *in_code_edit, int in_node_arg) {
	const Ref<VisualShaderNodeExpression> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	const String typed_code = Object::cast_to<CodeEdit>(in_code_edit)->get_text();
	const String stored_code = node->get_expression();
	if (stored_code == typed_code) {
		return;
	}

	const VisualShader::Type type = get_current_shader_type();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Set VisualShader Expression"));
	history->add_do_method(node.ptr(), "set_expression", typed_code);
	history->add_undo_method(node.ptr(), "set_expression", stored_code);
	history->add_do_method(graph_plugin.ptr(), "set_expression", type, in_node_arg, typed_code);
	history->add_undo_method(graph_plugin.ptr(), "set_expression", type, in_node_arg, stored_code);
	history->commit_action();
}

void VisualShaderEditor::_set_node_size(int in_type_arg, int in_node_arg, const Vector2 &in_size_arg) {
	const VisualShader::Type type = VisualShader::Type(in_type_arg);
	const Ref<VisualShaderNodeResizableBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	Size2 new_size = in_size_arg;
	if (!node->is_allow_v_resize()) {
		new_size.y = 0;
	}
	node->set_size(new_size);

	if (get_current_shader_type() == type) {
		// The code box of an expression node would keep the node from getting smaller.
		VisualShaderNodeExpression *expression = Object::cast_to<VisualShaderNodeExpression>(node.ptr());
		Control *code_box = expression ? expression->is_ctrl_pressed(0) : nullptr;
		if (code_box) {
			code_box->set_custom_minimum_size(Size2(0, 0));
		}

		GraphElement *element = Object::cast_to<GraphElement>(graph->get_entity(itos(in_node_arg)));
		if (!element) {
			return;
		}
		element->set_size(new_size);
	}

	graph_plugin->update_frames(type, in_node_arg);
}

// The graph view reports the resize once, after the user lets go of the handle.
void VisualShaderEditor::_node_resized(const Vector2 &in_new_size, int in_type_arg, int in_node_arg) {
	const Ref<VisualShaderNodeResizableBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}
	const GraphElement *element = Object::cast_to<GraphElement>(graph->get_entity(itos(in_node_arg)));
	if (!element) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Resize VisualShader Node"));
	history->add_do_method(this, "_set_node_size", in_type_arg, in_node_arg, element->get_size());
	history->add_undo_method(this, "_set_node_size", in_type_arg, in_node_arg, node->get_size());
	history->commit_action();
}

void VisualShaderEditor::_preview_select_port(int in_node_arg, int in_port_arg) {
	const Ref<VisualShaderNode> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	// Choosing the port that already shows its preview turns the preview off.
	const int shown_before = node->get_output_port_for_preview();
	const int shown_after = shown_before == in_port_arg ? -1 : in_port_arg;

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(shown_after == -1 ? TTR("Hide Port Preview") : TTR("Show Port Preview"));
	history->add_do_method(node.ptr(), "set_output_port_for_preview", shown_after);
	history->add_undo_method(node.ptr(), "set_output_port_for_preview", shown_before);
	queue_view_refresh(history, graph_plugin.ptr(), get_current_shader_type(), in_node_arg);
	history->commit_action();
}

void VisualShaderEditor::_parameter_line_edit_changed(const String &in_text, int in_node_id) {
	const VisualShader::Type type = get_current_shader_type();
	const Ref<VisualShaderNodeParameter> node = visual_shader->get_node(type, in_node_id);
	RETURN_IF(node.is_null());

	const String accepted = visual_shader->validate_parameter_name(in_text, node);
	const String previous = node->get_parameter_name();
	if (accepted == previous) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Set Parameter Name"));
	history->add_do_method(node.ptr(), "set_parameter_name", accepted);
	history->add_undo_method(node.ptr(), "set_parameter_name", previous);
	history->add_do_method(graph_plugin.ptr(), "set_parameter_name", type, in_node_id, accepted);
	history->add_undo_method(graph_plugin.ptr(), "set_parameter_name", type, in_node_id, previous);
	history->add_do_method(graph_plugin.ptr(), "update_node_deferred", type, in_node_id);
	history->add_undo_method(graph_plugin.ptr(), "update_node_deferred", type, in_node_id);
	history->add_do_method(this, "_update_parameters", true);
	history->add_undo_method(this, "_update_parameters", true);

	// References to the old name are pointed at nothing, and that step is part of this action.
	HashSet<String> renamed_from;
	renamed_from.insert(previous);
	_update_parameter_refs(renamed_from);

	history->commit_action();
}

void VisualShaderEditor::_parameter_line_edit_focus_out(Object *line_edit, int in_node_id) {
	_parameter_line_edit_changed(Object::cast_to<LineEdit>(line_edit)->get_text(), in_node_id);
}

void VisualShaderEditor::_port_name_focus_out(Object *line_edit, int in_node_id, int in_port_id, bool in_output) {
	const String typed = Object::cast_to<LineEdit>(line_edit)->get_text();
	if (in_output) {
		_change_output_port_name(typed, line_edit, in_node_id, in_port_id);
	} else {
		_change_input_port_name(typed, line_edit, in_node_id, in_port_id);
	}
}

void VisualShaderEditor::_port_edited(const StringName &in_property, const Variant &in_value, const String &in_field, bool in_changing) {
	const VisualShader::Type type = get_current_shader_type();
	const Ref<VisualShaderNode> node = edited_shader_graph->get_node(editing_node);
	RETURN_IF(node.is_null());

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Set Input Default Port"));

	// Custom nodes keep their defaults behind a setter of their own.
	const bool is_custom = Object::cast_to<VisualShaderNodeCustom>(node.ptr()) != nullptr;
	const char *setter = is_custom ? "_set_input_port_default_value" : "set_input_port_default_value";
	const Variant previous = node->get_input_port_default_value(editing_port);

	history->add_do_method(node.ptr(), setter, editing_port, in_value);
	history->add_undo_method(node.ptr(), setter, editing_port, previous);
	history->add_do_method(graph_plugin.ptr(), "set_input_port_default_value", type, editing_node, editing_port, in_value);
	history->add_undo_method(graph_plugin.ptr(), "set_input_port_default_value", type, editing_node, editing_port, previous);
	history->commit_action();
}

void VisualShaderEditor::_edit_port_default_input(Object *in_button, int in_node_arg, int in_port_arg) {
	const Ref<VisualShaderNode> node = edited_shader_graph->get_node(in_node_arg);
	const Variant current_value = node->get_input_port_default_value(in_port_arg);

	edited_property_holder->set_edited_property(current_value);
	editing_node = in_node_arg;
	editing_port = in_port_arg;

	if (property_editor) {
		property_editor->disconnect("property_changed", member_callable(this, &VisualShaderEditor::_port_edited));
		property_editor_popup->remove_child(property_editor);
	}

	// The editor is built from the value type alone. A full PropertyInfo for it does not exist yet.
	property_editor = EditorInspector::instantiate_property_editor(edited_property_holder.ptr(), current_value.get_type(), "edited_property", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE, true);
	RETURN_IF_NULL_MSG(property_editor, "Failed to create property editor for type: " + Variant::get_type_name(current_value.get_type()));
	property_editor->set_deferred_drag_mode_enabled();

	Size2 popup_size;
	popup_size.width = default_value_popup_width(current_value.get_type());
	property_editor_popup->set_min_size(popup_size * EDSCALE);

	property_editor->set_object_and_property(edited_property_holder.ptr(), "edited_property");
	property_editor->update_property();
	property_editor->set_name_split_ratio(0);
	property_editor_popup->add_child(property_editor);
	property_editor->connect("property_changed", member_callable(this, &VisualShaderEditor::_port_edited));

	const Button *anchor = Object::cast_to<Button>(in_button);
	if (anchor) {
		// The popup opens right under the button that was pressed.
		property_editor_popup->set_position(anchor->get_screen_position() + Vector2(0, anchor->get_size().height) * graph->get_zoom());
	}
	property_editor_popup->reset_size();
	if (anchor) {
		property_editor_popup->popup();
	} else {
		property_editor_popup->popup_centered_ratio();
	}
	property_editor->select(0);
}

void VisualShaderEditor::_set_custom_node_option(int in_index, int in_node_arg, int in_op) {
	const Ref<VisualShaderNodeCustom> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Set Custom Node Option"));
	history->add_do_method(node.ptr(), "_set_option_index", in_op, in_index);
	history->add_undo_method(node.ptr(), "_set_option_index", in_op, node->get_option_index(in_op));
	queue_view_refresh(history, graph_plugin.ptr(), get_current_shader_type(), in_node_arg);
	history->commit_action();
}
