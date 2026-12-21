/**************************************************************************/
/*  visual_shader_editor_graph_menu.cpp                                   */

#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_constants.h"
#include "visual_shader_editor_plugin.h"

#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/popup_menu.h"

// What the right click menu needs to know about the nodes that are selected in the graph.
struct VisualShaderEditor::GraphSelection {
	List<int> deletable_ids;
	List<GraphElement *> elements;
	Ref<VisualShaderNode> last_node;
	bool copy_buffer_empty = true;
};

void VisualShaderEditor::_graph_gui_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid() && motion->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		_highlight_drop_connection();
	}

	const Ref<InputEventMouseButton> click = in_event;
	if (click.is_null() || !click->is_pressed() || click->get_button_index() != MouseButton::RIGHT) {
		return;
	}

	GraphSelection selection;
	_collect_graph_selection(selection);

	menu_point = graph->get_local_mouse_position();
	const Point2 screen_position = get_screen_position() + get_local_mouse_position();

	const Ref<GraphEdit::Connection> closest = graph->get_closest_connection_at_point(menu_point);
	if (closest.is_valid()) {
		clicked_connection = closest;
		saved_node_pos = graph->get_local_mouse_position();
		saved_node_pos_dirty = true;
		const int group_item = connection_popup_menu->get_item_index(int(ConnectionMenuOptions::MAKE_GROUP));
		connection_popup_menu->set_item_disabled(group_item, selection.deletable_ids.is_empty());
		connection_popup_menu->set_position(screen_position);
		connection_popup_menu->reset_size();
		connection_popup_menu->popup();
	} else if (selection.elements.is_empty() && selection.copy_buffer_empty) {
		_show_members_dialog(true);
	} else {
		_popup_node_menu(selection, screen_position);
	}
}

// While a node is dragged, the connection it would be dropped on lights up.
void VisualShaderEditor::_highlight_drop_connection() {
	Ref<GraphEdit::Connection> closest_connection;
	graph->reset_all_connection_activity();
	if (_check_node_drop_on_connection(graph->get_local_mouse_position(), &closest_connection)) {
		graph->set_connection_activity(closest_connection->from_node, closest_connection->from_port, closest_connection->to_node, closest_connection->to_port, 1.0);
	}
}

// Also resets the member lists that the menu entries and their handlers read later.
void VisualShaderEditor::_collect_graph_selection(GraphSelection &out_selection) {
	selected_constants.clear();
	selected_parameters.clear();
	selected_frame = -1;
	selected_float_constant = -1;

	for (Entity *child : graph->iterate_children()) {
		GraphElement *element = Object::cast_to<GraphElement>(child);
		if (!element) {
			continue;
		}
		const int id = String(element->get_name()).to_int();
		const Ref<VisualShaderNode> vsnode = edited_shader_graph->get_node(id);
		if (!element->is_selected()) {
			continue;
		}

		out_selection.elements.push_back(element);
		if (!vsnode->is_deletable()) {
			continue;
		}
		out_selection.deletable_ids.push_back(id);
		out_selection.last_node = vsnode;

		if (Object::cast_to<VisualShaderNodeFrame>(vsnode.ptr())) {
			selected_frame = id;
		}
		if (Object::cast_to<VisualShaderNodeConstant>(vsnode.ptr())) {
			selected_constants.insert(id);
		}
		if (Object::cast_to<VisualShaderNodeFloatConstant>(vsnode.ptr())) {
			selected_float_constant = id;
		}
		const VisualShaderNodeParameter *parameter = Object::cast_to<VisualShaderNodeParameter>(vsnode.ptr());
		if (parameter && parameter->is_convertible_to_constant()) {
			selected_parameters.insert(id);
		}
	}

	// Frame and constant entries only make sense for a single node.
	if (out_selection.deletable_ids.size() > 1) {
		selected_frame = -1;
		selected_float_constant = -1;
	}

	for (const CopyItem &item : copy_items_buffer) {
		if (!item.disabled) {
			out_selection.copy_buffer_empty = false;
			break;
		}
	}
}

void VisualShaderEditor::_popup_node_menu(const GraphSelection &in_selection, const Point2 &in_screen_position) {
	const bool nothing_to_act_on = in_selection.deletable_ids.is_empty();
	const std::pair<NodeMenuOptions, bool> disabled_when[] = {
		{ NodeMenuOptions::MAKE_GROUP, nothing_to_act_on },
		{ NodeMenuOptions::CUT, nothing_to_act_on },
		{ NodeMenuOptions::COPY, nothing_to_act_on },
		{ NodeMenuOptions::PASTE, in_selection.copy_buffer_empty },
		{ NodeMenuOptions::DELETE_, nothing_to_act_on },
		{ NodeMenuOptions::DUPLICATE, nothing_to_act_on },
		{ NodeMenuOptions::CLEAR_COPY_BUFFER, in_selection.copy_buffer_empty },
	};
	for (const auto &[option, disabled] : disabled_when) {
		popup_menu->set_item_disabled(popup_menu->get_item_index(int(option)), disabled);
	}

	// The entries below depend on the selection, so they are rebuilt on every click.
	const NodeMenuOptions dynamic_items[] = {
		NodeMenuOptions::SEPARATOR2,
		NodeMenuOptions::FLOAT_CONSTANTS,
		NodeMenuOptions::CONVERT_CONSTANTS_TO_PARAMETERS,
		NodeMenuOptions::CONVERT_PARAMETERS_TO_CONSTANTS,
		NodeMenuOptions::SEPARATOR3,
		NodeMenuOptions::UNLINK_FROM_PARENT_FRAME,
		NodeMenuOptions::SET_FRAME_TITLE,
		NodeMenuOptions::ENABLE_FRAME_COLOR,
		NodeMenuOptions::SET_FRAME_COLOR,
		NodeMenuOptions::ENABLE_FRAME_AUTOSHRINK,
	};
	for (const NodeMenuOptions option : dynamic_items) {
		const int index = popup_menu->get_item_index(int(option));
		if (index != -1) {
			popup_menu->remove_item(index);
		}
	}

	_add_conversion_items();

	for (GraphElement *element : in_selection.elements) {
		if (graph->get_element_frame(element->get_name())) {
			popup_menu->add_item(TTR("Detach from Parent Frame"), int(NodeMenuOptions::UNLINK_FROM_PARENT_FRAME));
			break;
		}
	}

	if (selected_frame != -1) {
		_add_frame_items(in_selection.last_node);
	}

	popup_menu->set_position(in_screen_position);
	popup_menu->reset_size();
	popup_menu->popup();
}

void VisualShaderEditor::_add_conversion_items() {
	if (selected_constants.is_empty() && selected_parameters.is_empty()) {
		return;
	}
	popup_menu->add_separator("", int(NodeMenuOptions::SEPARATOR2));

	if (selected_float_constant != -1) {
		if (!constants_submenu) {
			constants_submenu = heap_new(PopupMenu);
			for (int i = 0; i < MAX_FLOAT_CONST_DEFS; i++) {
				constants_submenu->add_item(float_constant_defs[i].name, i);
			}
			constants_submenu->connect("index_pressed", member_callable(this, &VisualShaderEditor::_float_constant_selected));
		}
		popup_menu->add_submenu_entity_item(TTR("Float Constants"), constants_submenu, int(NodeMenuOptions::FLOAT_CONSTANTS));
	}
	if (!selected_constants.is_empty()) {
		popup_menu->add_item(TTR("Convert Constant(s) to Parameter(s)"), int(NodeMenuOptions::CONVERT_CONSTANTS_TO_PARAMETERS));
	}
	if (!selected_parameters.is_empty()) {
		popup_menu->add_item(TTR("Convert Parameter(s) to Constant(s)"), int(NodeMenuOptions::CONVERT_PARAMETERS_TO_CONSTANTS));
	}
}

void VisualShaderEditor::_add_frame_items(const Ref<VisualShaderNode> &in_frame_node) {
	popup_menu->add_separator("", int(NodeMenuOptions::SEPARATOR3));
	popup_menu->add_item(TTR("Set Frame Title"), int(NodeMenuOptions::SET_FRAME_TITLE));
	popup_menu->add_check_item(TTR("Enable Auto Shrink"), int(NodeMenuOptions::ENABLE_FRAME_AUTOSHRINK));
	popup_menu->add_check_item(TTR("Enable Tint Color"), int(NodeMenuOptions::ENABLE_FRAME_COLOR));

	const VisualShaderNodeFrame *frame = Object::cast_to<VisualShaderNodeFrame>(in_frame_node.ptr());
	if (!frame) {
		return;
	}
	popup_menu->set_item_checked(popup_menu->get_item_index(int(NodeMenuOptions::ENABLE_FRAME_COLOR)), frame->is_tint_color_enabled());
	if (frame->is_tint_color_enabled()) {
		popup_menu->add_item(TTR("Set Tint Color"), int(NodeMenuOptions::SET_FRAME_COLOR));
	}
	popup_menu->set_item_checked(popup_menu->get_item_index(int(NodeMenuOptions::ENABLE_FRAME_AUTOSHRINK)), frame->is_autoshrink_enabled());
}
