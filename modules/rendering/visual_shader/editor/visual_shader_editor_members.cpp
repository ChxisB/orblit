/**************************************************************************/
/*  visual_shader_editor_members.cpp                                      */

#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_dialogs.h"
#include "visual_shader_editor_plugin.h"
#include "visual_shader_editor_undo.h"

#include "editor/themes/editor_scale.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/tree.h"

// The members tree has categories with sub categories. Both levels follow the same switch.
void VisualShaderEditor::_set_member_categories_collapsed(bool in_collapsed) {
	for (TreeItem *category = members->get_root()->get_first_child(); category; category = category->get_next()) {
		category->set_collapsed(in_collapsed);
		for (TreeItem *sub_category = category->get_first_child(); sub_category; sub_category = sub_category->get_next()) {
			sub_category->set_collapsed(in_collapsed);
		}
	}
}

void VisualShaderEditor::_tools_menu_option(int in_idx_arg) {
	if (in_idx_arg == EXPAND_ALL || in_idx_arg == COLLAPSE_ALL) {
		_set_member_categories_collapsed(in_idx_arg == COLLAPSE_ALL);
	}
}

void VisualShaderEditor::_show_members_dialog(bool at_mouse_pos, VisualShaderNode::PortType in_input_port_type, VisualShaderNode::PortType in_output_port_type) {
	// The list only shows nodes that fit the port the link was dragged from, so it is rebuilt when that changes.
	if (members_input_port_type != in_input_port_type || members_output_port_type != in_output_port_type) {
		members_input_port_type = in_input_port_type;
		members_output_port_type = in_output_port_type;
		_update_options_menu();
	}

	// Opened from a menu, the dialog sits at the pointer. Opened from the toolbar, it sits at the top left of the graph.
	const Point2 anchor = at_mouse_pos ? get_screen_position() + get_local_mouse_position() : graph->get_screen_position() + Point2(5 * EDSCALE, 65 * EDSCALE);
	saved_node_pos_dirty = at_mouse_pos;
	if (at_mouse_pos) {
		saved_node_pos = graph->get_local_mouse_position();
	}
	members_dialog->set_position(anchor);

	if (members_dialog->is_visible()) {
		// Already open, so only the focus moves.
		members_dialog->grab_focus();
		return;
	}
	members_dialog->popup();

	const Window *host_window = get_window();
	VisualShaderEditorDialogs::keep_inside(members_dialog, Rect2(host_window->get_position(), host_window->get_size()));

	node_filter->grab_focus();
	node_filter->select_all();
}

void VisualShaderEditor::_member_filter_changed(const String &in_text) {
	_update_options_menu();
}

void VisualShaderEditor::_member_selected() {
	const TreeItem *chosen = members->get_selected();
	const bool has_node = chosen != nullptr && chosen->has_meta("id");

	members_dialog->get_ok_button()->set_disabled(!has_node);
	highend_label->set_visible(has_node && add_options[chosen->get_meta("id")].highend);
	node_desc->set_text(has_node ? _get_description(chosen->get_meta("id")) : String());
}

void VisualShaderEditor::_member_create() {
	const TreeItem *chosen = members->get_selected();
	if (chosen == nullptr || !chosen->has_meta("id")) {
		return;
	}
	const int option_index = chosen->get_meta("id");

	if (connection_node_insert_requested) {
		const ShaderGraph::Connection ends = VisualShaderEditorUndo::link_of(**clicked_connection);
		from_node = ends.from_node;
		from_slot = ends.from_port;
		to_node = ends.to_node;
		to_slot = ends.to_port;

		saved_node_pos_dirty = true;
		connection_node_insert_requested = false;

		GraphNode *source_element = Object::cast_to<GraphNode>(graph->get_entity(itos(from_node)));
		GraphNode *target_element = Object::cast_to<GraphNode>(graph->get_entity(itos(to_node)));
		RETURN_IF_NULL(source_element);
		RETURN_IF_NULL(target_element);

		// The new node is placed halfway between the two ports. Its size is not known yet, so it cannot be centered exactly.
		const float zoom = graph->get_zoom();
		const Vector2 source_port_position = source_element->get_position() + zoom * source_element->get_output_port_position(from_slot);
		const Vector2 target_port_position = target_element->get_position() + zoom * target_element->get_input_port_position(to_slot);
		saved_node_pos = 0.5 * (source_port_position + target_port_position);
	}

	_add_node(option_index, add_options[option_index].ops);
	members_dialog->hide();
}

void VisualShaderEditor::_member_cancel() {
	// Forget the link that a new node was going to be inserted into.
	connection_node_insert_requested = false;
	from_node = from_slot = to_node = to_slot = -1;
}
