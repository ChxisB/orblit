/**************************************************************************/
/*  visual_shader_group_ports_dialog.cpp                                  */

#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/item_list.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"

namespace {

// Input and output ports are edited the same way. Only the group method names differ.
struct GroupPortMethods {
	const char *insert;
	const char *remove;
	const char *move;
	const char *set_name;
	const char *set_type;
};

constexpr GroupPortMethods INPUT_PORT_METHODS = { "insert_input_port", "remove_input_port", "move_input_port", "set_input_port_name", "set_input_port_type" };
constexpr GroupPortMethods OUTPUT_PORT_METHODS = { "insert_output_port", "remove_output_port", "move_output_port", "set_output_port_name", "set_output_port_type" };

const GroupPortMethods &methods_for(bool in_inputs) {
	return in_inputs ? INPUT_PORT_METHODS : OUTPUT_PORT_METHODS;
}

// Links that end at the port, so that undo can bring them back after the port is gone.
List<ShaderGraph::Connection> links_of_port(VisualShaderGroup *in_group, bool in_inputs, int in_index) {
	List<ShaderGraph::Connection> every_link;
	in_group->get_node_connections(&every_link);
	const Ref<ShaderGraph> inner_graph = in_group->get_graph();

	List<ShaderGraph::Connection> hits;
	for (const ShaderGraph::Connection &link : every_link) {
		bool touches = false;
		if (in_inputs) {
			const Ref<VisualShaderNodeGroupInput> boundary = inner_graph->get_node(link.from_node);
			touches = boundary.is_valid() && link.from_port == in_index;
		} else {
			const Ref<VisualShaderNodeGroupOutput> boundary = inner_graph->get_node(link.to_node);
			touches = boundary.is_valid() && link.to_port == in_index;
		}
		if (touches) {
			hits.push_back(link);
		}
	}
	return hits;
}

Button *new_tool_button(HBoxContainer *in_row, const char *in_tooltip) {
	Button *button = heap_new(Button);
	button->set_tooltip_text(in_tooltip);
	in_row->add_child(button);
	return button;
}

} // namespace

int VisualShaderGroupPortsDialog::_get_port_count() const {
	RETURN_VALUE_IF_NULL(group, 0);
	return edit_inputs ? group->get_input_port_count() : group->get_output_port_count();
}

String VisualShaderGroupPortsDialog::_get_port_name(int in_idx_arg) const {
	RETURN_VALUE_IF_NULL(group, String());
	return edit_inputs ? group->get_input_port_name(in_idx_arg) : group->get_output_port_name(in_idx_arg);
}

VisualShaderNode::PortType VisualShaderGroupPortsDialog::_get_port_type(int in_idx_arg) const {
	RETURN_VALUE_IF_NULL(group, VisualShaderNode::PORT_TYPE_SCALAR);
	return edit_inputs ? group->get_input_port_type(in_idx_arg) : group->get_output_port_type(in_idx_arg);
}

int VisualShaderGroupPortsDialog::_get_selected_port() const {
	const Vector<int> picked = port_item_list->get_selected_items();
	return picked.size() == 1 ? picked[0] : -1;
}

void VisualShaderGroupPortsDialog::_add_port() {
	RETURN_IF_NULL(group);
	RETURN_IF_NULL(vs_editor);

	const GroupPortMethods &ops = methods_for(edit_inputs);
	const VisualShaderNode::PortType new_type = VisualShaderNode::PORT_TYPE_SCALAR;
	const int slot = _get_port_count();
	const String wanted_name = edit_inputs ? "new_in_port" : "new_out_port";

	// The group makes the name unique, so the port must exist before the undo record is written.
	const String stored_name = edit_inputs ? group->insert_input_port(slot, new_type, wanted_name) : group->insert_output_port(slot, new_type, wanted_name);
	if (stored_name.is_empty()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	vs_editor->_vs_create_action(TTR("Add Group Port"));
	history->add_do_method(group, ops.insert, slot, (int)new_type, stored_name);
	history->add_undo_method(group, ops.remove, slot);
	history->commit_action(false);

	_update_port_list(slot);
}

void VisualShaderGroupPortsDialog::_update_port_list(int in_selected_idx) {
	RETURN_IF_NULL(group);

	port_item_list->clear();
	const int count = _get_port_count();
	for (int slot = 0; slot < count; slot++) {
		const Ref<Texture2D> type_icon = get_editor_theme_icon(VisualShaderNode::get_port_type_icon_name(_get_port_type(slot)));
		port_item_list->add_item(_get_port_name(slot), type_icon);
	}

	// Ports may have been removed since the last call, so the old index can be too large.
	const int shown = MIN(in_selected_idx, count - 1);
	if (shown >= 0) {
		port_item_list->select(shown);
	}
	_update_dialog_for_port(shown);
}

void VisualShaderGroupPortsDialog::_update_dialog_for_port(int in_idx_arg) {
	const int count = _get_port_count();
	const bool valid_slot = in_idx_arg >= 0 && in_idx_arg < count;

	name_edit->set_visible(valid_slot);
	port_type_optbtn->set_visible(valid_slot);
	remove_port_btn->set_disabled(!valid_slot);
	move_up_btn->set_disabled(!valid_slot || in_idx_arg <= 0);
	move_down_btn->set_disabled(!valid_slot || in_idx_arg >= count - 1);
	if (!valid_slot) {
		return;
	}

	// Writing the same text back would move the caret while the user is typing a new name.
	const String current_name = _get_port_name(in_idx_arg);
	if (name_edit->get_text() != current_name) {
		name_edit->set_text(current_name);
	}
	port_type_optbtn->select(_get_port_type(in_idx_arg));
}

void VisualShaderGroupPortsDialog::_remove_port() {
	RETURN_IF_NULL(group);
	RETURN_IF_NULL(vs_editor);

	const int slot = _get_selected_port();
	if (slot < 0) {
		return;
	}

	const GroupPortMethods &ops = methods_for(edit_inputs);
	const VisualShaderNode::PortType old_type = _get_port_type(slot);
	const String old_name = _get_port_name(slot);
	const List<ShaderGraph::Connection> lost_links = links_of_port(group, edit_inputs, slot);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	vs_editor->_vs_create_action(TTR("Remove Group Port"));
	history->add_do_method(group, ops.remove, slot);
	history->add_undo_method(group, ops.insert, slot, (int)old_type, old_name);
	for (const ShaderGraph::Connection &link : lost_links) {
		history->add_undo_method(group, "connect_nodes_forced", link.from_node, link.from_port, link.to_node, link.to_port);
	}
	history->commit_action();

	// The next port slides into the freed slot. After the last one the list selects the new last port.
	_update_port_list(slot);
}

void VisualShaderGroupPortsDialog::_move_selected_port(int in_offset_arg) {
	const int source = _get_selected_port();
	const int target = source + in_offset_arg;
	if (source < 0 || target < 0 || target >= _get_port_count()) {
		return;
	}
	_move_port(source, target);
}

void VisualShaderGroupPortsDialog::_move_port(int in_from, int in_to) {
	RETURN_IF_NULL(group);
	RETURN_IF_NULL(vs_editor);
	RETURN_IF_BAD_INDEX(in_from, _get_port_count());
	RETURN_IF_BAD_INDEX(in_to, _get_port_count());
	if (in_from == in_to) {
		return;
	}

	const GroupPortMethods &ops = methods_for(edit_inputs);
	if (edit_inputs) {
		group->move_input_port(in_from, in_to);
	} else {
		group->move_output_port(in_from, in_to);
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	vs_editor->_vs_create_action(TTR("Move Group Port"));
	history->add_do_method(group, ops.move, in_from, in_to);
	history->add_undo_method(group, ops.move, in_to, in_from);
	history->commit_action(false);

	_update_port_list(in_to);
}

void VisualShaderGroupPortsDialog::_commit_port_name() {
	RETURN_IF_NULL(group);
	RETURN_IF_NULL(vs_editor);

	const int slot = _get_selected_port();
	if (slot < 0) {
		return;
	}
	const String before = _get_port_name(slot);
	const String typed = name_edit->get_text();
	if (before == typed) {
		return;
	}

	if (edit_inputs) {
		group->set_input_port_name(slot, typed);
	} else {
		group->set_output_port_name(slot, typed);
	}
	// The group may have changed the text to keep names valid and unique.
	const String after = _get_port_name(slot);

	const GroupPortMethods &ops = methods_for(edit_inputs);
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	vs_editor->_vs_create_action(TTR("Change Group Port Name"));
	history->add_do_method(group, ops.set_name, slot, after);
	history->add_undo_method(group, ops.set_name, slot, before);
	history->commit_action(false);

	_update_port_list(slot);
}

void VisualShaderGroupPortsDialog::_on_port_type_changed(int in_idx_arg) {
	RETURN_IF_NULL(group);
	RETURN_IF_NULL(vs_editor);

	const int slot = _get_selected_port();
	if (slot < 0) {
		return;
	}

	const VisualShaderNode::PortType before = _get_port_type(slot);
	const VisualShaderNode::PortType after = VisualShaderNode::PortType(in_idx_arg);
	if (edit_inputs) {
		group->set_input_port_type(slot, after);
	} else {
		group->set_output_port_type(slot, after);
	}

	const GroupPortMethods &ops = methods_for(edit_inputs);
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	vs_editor->_vs_create_action(TTR("Change Group Port Type"));
	history->add_do_method(group, ops.set_type, slot, (int)after);
	history->add_undo_method(group, ops.set_type, slot, (int)before);
	history->commit_action(false);

	_update_port_list(slot);
}

void VisualShaderGroupPortsDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			// Every time the dialog opens the first port is the one on show.
			connect("about_to_popup", member_callable(this, &VisualShaderGroupPortsDialog::_update_port_list).bind(0));
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			add_port_btn->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
			remove_port_btn->set_button_icon(get_editor_theme_icon(CACHED_NAME("Remove")));
			move_up_btn->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveUp")));
			move_down_btn->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveDown")));
		} break;
	}
}

// This dialog has its own window, so undo and redo have to be relayed to the main editor.
void VisualShaderGroupPortsDialog::shortcut_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_pressed() || key->is_echo() || !is_visible()) {
		return;
	}

	if (ED_IS_SHORTCUT("ui_undo", in_event)) {
		EditorNode::get_singleton()->undo();
	} else if (ED_IS_SHORTCUT("ui_redo", in_event)) {
		EditorNode::get_singleton()->redo();
	} else {
		return;
	}
	_update_port_list(_get_selected_port());
	set_input_as_handled();
}

void VisualShaderGroupPortsDialog::set_editor(VisualShaderEditor *in_editor_arg) {
	vs_editor = in_editor_arg;
}

void VisualShaderGroupPortsDialog::set_dialog_mode(bool in_edit_inputs) {
	edit_inputs = in_edit_inputs;
}

void VisualShaderGroupPortsDialog::set_group(VisualShaderGroup *in_group_arg) {
	RETURN_IF_NULL(in_group_arg);
	group = in_group_arg;
	_update_port_list(-1);
}

VisualShaderGroupPortsDialog::VisualShaderGroupPortsDialog() {
	set_title(TTRC("Edit Group Ports"));
	set_shortcut_input_enabled(true);

	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);

	HBoxContainer *buttons = heap_new(HBoxContainer);
	column->add_child(buttons);

	add_port_btn = new_tool_button(buttons, TTRC("Add Port"));
	add_port_btn->connect(SCENE_NAME(pressed), member_callable(this, &VisualShaderGroupPortsDialog::_add_port));
	remove_port_btn = new_tool_button(buttons, TTRC("Remove Port"));
	remove_port_btn->connect(SCENE_NAME(pressed), member_callable(this, &VisualShaderGroupPortsDialog::_remove_port));
	move_up_btn = new_tool_button(buttons, TTRC("Move Port Up"));
	move_up_btn->connect(SCENE_NAME(pressed), member_callable(this, &VisualShaderGroupPortsDialog::_move_selected_port).bind(-1));
	move_down_btn = new_tool_button(buttons, TTRC("Move Port Down"));
	move_down_btn->connect(SCENE_NAME(pressed), member_callable(this, &VisualShaderGroupPortsDialog::_move_selected_port).bind(1));

	port_item_list = heap_new(ItemList);
	port_item_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	port_item_list->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_BOTH);
	port_item_list->connect(SCENE_NAME(item_selected), member_callable(this, &VisualShaderGroupPortsDialog::_update_dialog_for_port));
	column->add_child(port_item_list);

	name_edit = heap_new(LineEdit);
	name_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	name_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &VisualShaderGroupPortsDialog::_commit_port_name).unbind(1));
	name_edit->connect(SCENE_NAME(focus_exited), member_callable(this, &VisualShaderGroupPortsDialog::_commit_port_name));
	column->add_child(name_edit);

	// The order matches VisualShaderNode::PortType.
	static const char *const port_type_labels[] = {
		TTRC("Float"), TTRC("Int"), TTRC("UInt"), TTRC("Vector2"), TTRC("Vector3"),
		TTRC("Vector4"), TTRC("Boolean"), TTRC("Transform"), TTRC("Sampler")
	};
	port_type_optbtn = heap_new(OptionButton);
	for (const char *label : port_type_labels) {
		port_type_optbtn->add_item(label);
	}
	port_type_optbtn->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	port_type_optbtn->connect(SCENE_NAME(item_selected), member_callable(this, &VisualShaderGroupPortsDialog::_on_port_type_changed));
	column->add_child(port_type_optbtn);
}
