/**************************************************************************/
/*  visual_shader_editor_menu_actions.cpp                                 */

#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_plugin.h"
#include "visual_shader_editor_undo.h"

#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/graph_edit.h"

using VisualShaderEditorUndo::GraphTarget;

using VisualShaderEditorUndo::link_of;

void VisualShaderEditor::_node_menu_id_pressed(int in_idx_arg) {
	const Point2 popup_position = get_screen_position() + get_local_mouse_position();

	switch (NodeMenuOptions(in_idx_arg)) {
		// Clipboard.
		case NodeMenuOptions::PASTE:
			_paste_nodes(true, menu_point);
			break;
		case NodeMenuOptions::COPY:
			_copy_nodes(false);
			break;
		case NodeMenuOptions::CUT:
			_copy_nodes(true);
			break;
		case NodeMenuOptions::DUPLICATE:
			_duplicate_nodes();
			break;
		case NodeMenuOptions::CLEAR_COPY_BUFFER:
			_clear_copy_buffer();
			break;

		// Nodes and groups.
		case NodeMenuOptions::ADD:
			_show_members_dialog(true);
			break;
		case NodeMenuOptions::DELETE_:
			_delete_nodes_request(TypedArray<StringName>());
			break;
		case NodeMenuOptions::MAKE_GROUP:
			_make_group_from_selection();
			break;

		// Constants and parameters.
		case NodeMenuOptions::CONVERT_PARAMETERS_TO_CONSTANTS:
			_convert_constants_to_parameters(true);
			break;
		case NodeMenuOptions::CONVERT_CONSTANTS_TO_PARAMETERS:
			_convert_constants_to_parameters(false);
			break;

		// Frames.
		case NodeMenuOptions::UNLINK_FROM_PARENT_FRAME:
			_detach_nodes_from_frame_request();
			break;
		case NodeMenuOptions::SET_FRAME_TITLE:
			_frame_title_popup_show(popup_position, selected_frame);
			break;
		case NodeMenuOptions::SET_FRAME_COLOR:
			_frame_color_popup_show(popup_position, selected_frame);
			break;
		case NodeMenuOptions::ENABLE_FRAME_COLOR:
			_frame_color_enabled_changed(selected_frame);
			break;
		case NodeMenuOptions::ENABLE_FRAME_AUTOSHRINK:
			_frame_autoshrink_enabled_changed(selected_frame);
			break;
		default:
			break;
	}
}

void VisualShaderEditor::_connection_menu_id_pressed(int in_idx_arg) {
	switch (ConnectionMenuOptions(in_idx_arg)) {
		case ConnectionMenuOptions::DISCONNECT: {
			EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
			_vs_create_action(TTR("Disconnect"));
			const GraphTarget target{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), get_current_shader_type() };
			target.unlink(link_of(**clicked_connection), "connect_nodes");
			history->commit_action();
		} break;
		case ConnectionMenuOptions::INSERT_NEW_NODE: {
			// The list of new nodes is narrowed to the ones that fit both ends of the link.
			const ShaderGraph::Connection ends = link_of(**clicked_connection);
			VisualShaderNode::PortType needed_input = VisualShaderNode::PORT_TYPE_MAX;
			VisualShaderNode::PortType needed_output = VisualShaderNode::PORT_TYPE_MAX;
			const Ref<VisualShaderNode> upstream = edited_shader_graph->get_node(ends.from_node);
			if (upstream.is_valid()) {
				needed_output = upstream->get_output_port_type(from_slot);
			}
			const Ref<VisualShaderNode> downstream = edited_shader_graph->get_node(ends.to_node);
			if (downstream.is_valid()) {
				needed_input = downstream->get_input_port_type(to_slot);
			}

			connection_node_insert_requested = true;
			_show_members_dialog(true, needed_input, needed_output);
		} break;
		case ConnectionMenuOptions::INSERT_NEW_REROUTE: {
			const ShaderGraph::Connection ends = link_of(**clicked_connection);
			from_node = ends.from_node;
			from_slot = ends.from_port;
			to_node = ends.to_node;
			to_slot = ends.to_port;

			// The reroute port is placed under the pointer by shifting the saved position by its own offset.
			saved_node_pos -= Vector2(11 * EDSCALE * graph->get_zoom(), 50 * EDSCALE * graph->get_zoom());

			int reroute_option = -1;
			for (int i = 0; i < add_options.size() && reroute_option == -1; i++) {
				if (add_options[i].name == "Reroute") {
					reroute_option = i;
				}
			}
			RETURN_IF_BAD_INDEX(reroute_option, add_options.size());
			_add_node(reroute_option, add_options[reroute_option].ops);
		} break;
		case ConnectionMenuOptions::MAKE_GROUP: {
			_make_group_from_selection();
		} break;
		default:
			break;
	}
}
