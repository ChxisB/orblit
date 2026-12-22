/**************************************************************************/
/*  visual_shader_editor_frames.cpp                                       */

#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_plugin.h"

#include "editor/editor_undo_redo_manager.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup.h"
#include "scene/ui/popup_menu.h"

void VisualShaderEditor::_frame_title_popup_show(const Point2 &in_position, int in_node_id) {
	const Ref<VisualShaderNodeFrame> frame = edited_shader_graph->get_node(in_node_id);
	if (frame.is_null()) {
		return;
	}

	frame_title_change_edit->set_text(frame->get_title());
	frame_title_change_popup->set_meta("id", in_node_id);
	frame_title_change_popup->set_position(in_position);
	frame_title_change_popup->popup();
	frame_title_change_edit->grab_focus();
}

void VisualShaderEditor::_frame_title_text_changed(const String &in_new_text) {
	frame_title_change_edit->reset_size();
	frame_title_change_popup->reset_size();
}

void VisualShaderEditor::_frame_title_text_submitted(const String &in_new_text) {
	frame_title_change_popup->hide();
}

void VisualShaderEditor::_frame_title_popup_focus_out() {
	frame_title_change_popup->hide();
}

// The title is committed when the popup closes, however it was closed.
void VisualShaderEditor::_frame_title_popup_hide() {
	const int node_id = (int)frame_title_change_popup->get_meta("id", -1);
	RETURN_IF(node_id == -1);

	const Ref<VisualShaderNodeFrame> frame = edited_shader_graph->get_node(node_id);
	if (frame.is_null()) {
		return;
	}

	const String new_title = frame_title_change_edit->get_text();
	if (frame->get_title() == new_title) {
		return;
	}

	const VisualShader::Type type = get_current_shader_type();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Set Frame Title"));
	history->add_do_method(frame.ptr(), "set_title", new_title);
	history->add_undo_method(frame.ptr(), "set_title", frame->get_title());
	history->add_do_method(graph_plugin.ptr(), "update_node", (int)type, node_id);
	history->add_undo_method(graph_plugin.ptr(), "update_node", (int)type, node_id);
	history->commit_action();
}

void VisualShaderEditor::_frame_color_enabled_changed(int in_node_id) {
	const int toggle_item = popup_menu->get_item_index(int(NodeMenuOptions::ENABLE_FRAME_COLOR));
	const bool becomes_enabled = !popup_menu->is_item_checked(toggle_item);
	popup_menu->set_item_checked(toggle_item, becomes_enabled);

	// The color picker entry is only offered while the tint is on.
	const int color_item = popup_menu->get_item_index(int(NodeMenuOptions::SET_FRAME_COLOR));
	if (becomes_enabled && color_item == -1) {
		popup_menu->add_item(TTR("Set Tint Color"), int(NodeMenuOptions::SET_FRAME_COLOR));
	} else if (!becomes_enabled && color_item != -1) {
		popup_menu->remove_item(color_item);
	}

	const Ref<VisualShaderNodeFrame> frame = edited_shader_graph->get_node(in_node_id);
	if (frame.is_null()) {
		return;
	}

	const VisualShader::Type type = get_current_shader_type();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Toggle Frame Color"));
	history->add_do_method(frame.ptr(), "set_tint_color_enabled", becomes_enabled);
	history->add_undo_method(frame.ptr(), "set_tint_color_enabled", frame->is_tint_color_enabled());
	history->add_do_method(graph_plugin.ptr(), "set_frame_color_enabled", (int)type, in_node_id, becomes_enabled);
	history->add_undo_method(graph_plugin.ptr(), "set_frame_color_enabled", (int)type, in_node_id, frame->is_tint_color_enabled());
	history->commit_action();
}

void VisualShaderEditor::_frame_color_popup_show(const Point2 &in_position, int in_node_id) {
	const Ref<VisualShaderNodeFrame> frame = edited_shader_graph->get_node(in_node_id);
	if (frame.is_null()) {
		return;
	}

	frame_tint_color_picker->set_pick_color(frame->get_tint_color());
	frame_tint_color_pick_popup->set_meta("id", in_node_id);
	frame_tint_color_pick_popup->set_position(in_position);
	frame_tint_color_pick_popup->popup();
}

void VisualShaderEditor::_frame_color_confirm() {
	frame_tint_color_pick_popup->hide();
}

// Dragging in the picker previews the color. The undo step is made when the popup closes.
void VisualShaderEditor::_frame_color_changed(const Color &in_color) {
	RETURN_IF(!frame_tint_color_pick_popup->has_meta("id"));
	const int node_id = (int)frame_tint_color_pick_popup->get_meta("id");

	const Ref<VisualShaderNodeFrame> frame = edited_shader_graph->get_node(node_id);
	if (frame.is_null()) {
		return;
	}

	frame->set_tint_color(in_color);
	graph_plugin->set_frame_color(get_current_shader_type(), node_id, in_color);
}

void VisualShaderEditor::_frame_color_popup_hide() {
	RETURN_IF(!frame_tint_color_pick_popup->has_meta("id"));
	const int node_id = (int)frame_tint_color_pick_popup->get_meta("id");

	const Ref<VisualShaderNodeFrame> frame = edited_shader_graph->get_node(node_id);
	if (frame.is_null()) {
		return;
	}

	const Color picked = frame_tint_color_picker->get_pick_color();
	if (frame->get_tint_color() == picked) {
		return;
	}

	const VisualShader::Type type = get_current_shader_type();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Set Frame Color"));
	history->add_do_method(frame.ptr(), "set_tint_color", picked);
	history->add_undo_method(frame.ptr(), "set_tint_color", frame->get_tint_color());
	history->add_do_method(graph_plugin.ptr(), "set_frame_color", (int)type, node_id, picked);
	history->add_undo_method(graph_plugin.ptr(), "set_frame_color", (int)type, node_id, frame->get_tint_color());
	history->commit_action();
}

void VisualShaderEditor::_frame_autoshrink_enabled_changed(int in_node_id) {
	const int toggle_item = popup_menu->get_item_index(int(NodeMenuOptions::ENABLE_FRAME_AUTOSHRINK));
	const bool was_enabled = popup_menu->is_item_checked(toggle_item);
	popup_menu->set_item_checked(toggle_item, !was_enabled);

	const Ref<VisualShaderNodeFrame> frame = edited_shader_graph->get_node(in_node_id);
	if (frame.is_null()) {
		return;
	}

	const VisualShader::Type type = get_current_shader_type();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Toggle Auto Shrink"));
	history->add_do_method(frame.ptr(), "set_autoshrink_enabled", !was_enabled);
	history->add_undo_method(frame.ptr(), "set_autoshrink_enabled", was_enabled);
	history->add_do_method(graph_plugin.ptr(), "set_frame_autoshrink_enabled", (int)type, in_node_id, !was_enabled);
	history->add_undo_method(graph_plugin.ptr(), "set_frame_autoshrink_enabled", (int)type, in_node_id, was_enabled);
	history->commit_action();

	popup_menu->hide();
}
