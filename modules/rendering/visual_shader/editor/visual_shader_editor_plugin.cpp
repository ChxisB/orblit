/**************************************************************************/
/*  visual_shader_editor_plugin.cpp                                       */

#include "visual_shader_editor_plugin.h"

#include "../visual_shader_group.h"
#include "../vs_nodes/visual_shader_nodes.h"
#include "../vs_nodes/visual_shader_particle_nodes.h"
#include "visual_shader_editor_constants.h"
#include "visual_shader_editor_rules.h"

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/io/config_file.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/math/math_defs.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_paths.h"
#include "editor/inspector/editor_properties_vector.h"
#include "editor/scene/curve_editor_plugin.h"
#include "editor/scene/material_editor_plugin.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/shader/shader_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/editor_icon_manager.h"
#include "editor/widgets/editor_toaster.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/animation/tween.h"
#include "scene/resources/curve_texture.h"
#include "scene/resources/environment.h"
#include "scene/resources/material.h"
#include "scene/resources/sky.h"
#include "scene/resources/style_box_flat.h"
#include "scene/resources/syntax_highlighter.h"
#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/code_edit.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/item_list.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/popup.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"
#include "scene/ui/texture_button.h"
#include "scene/ui/texture_rect.h"
#include "scene/ui/tree.h"
#include "scene/ui/view_panner.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/shader_preprocessor.h"
#include "systems/rendering/shader_types.h"

///////////////////

void VisualShaderNodePlugin::set_editor(VisualShaderEditor *in_editor_arg) {
	vseditor = in_editor_arg;
}

Control *VisualShaderNodePlugin::create_editor(const Ref<Resource> &in_parent_resource, const Ref<VisualShaderNode> &in_node_arg) {
	Object *ret = nullptr;
	ORBLIT_VIRTUAL_CALL(_create_editor, in_parent_resource, in_node_arg, ret);
	return Object::cast_to<Control>(ret);
}

void VisualShaderNodePlugin::register_members() {
	ORBLIT_VIRTUAL_BIND(_create_editor, "parent_resource", "visual_shader_node");
}

///////////////////

void VSGraphNode::_draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color, const Color &in_rim_color) {
	Ref<Texture2D> port_icon = in_left_arg ? get_slot_custom_icon_left(in_slot_index) : get_slot_custom_icon_right(in_slot_index);

	Point2 icon_offset;
	if (port_icon.is_null()) {
		port_icon = get_theme_icon(CACHED_NAME("port"), CACHED_NAME("GraphNode"));
	}

	icon_offset = -port_icon->get_size() * 0.5;

	// Draw "shadow"/outline in the connection rim color.
	draw_texture_rect(port_icon, Rect2(in_pos_arg + (icon_offset - Size2(2, 2)) * EDSCALE, (port_icon->get_size() + Size2(4, 4)) * EDSCALE), false, in_rim_color);
	draw_texture_rect(port_icon, Rect2(in_pos_arg + icon_offset * EDSCALE, port_icon->get_size() * EDSCALE), false, in_color);
}

void VSGraphNode::draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color) {
	Color rim_color = get_theme_color(CACHED_NAME("connection_rim_color"), CACHED_NAME("GraphEdit"));
	_draw_port(in_slot_index, in_pos_arg, in_left_arg, in_color, rim_color);
}

///////////////////

void VSRerouteNode::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			connect(SCENE_NAME(mouse_entered), member_callable(this, &VSRerouteNode::_on_mouse_entered));
			connect(SCENE_NAME(mouse_exited), member_callable(this, &VSRerouteNode::_on_mouse_exited));
		} break;
		case NOTIFICATION_DRAW: {
			Vector2 offset = Vector2(0, -16 * EDSCALE);
			Color drag_bg_color = get_theme_color(CACHED_NAME("drag_background"), CACHED_NAME("VSRerouteNode"));
			draw_circle(get_size() * 0.5 + offset, 16 * EDSCALE, Color(drag_bg_color, selected ? 1 : icon_opacity), true, -1, true);

			Ref<Texture2D> icon = get_editor_theme_icon(CACHED_NAME("ToolMove"));
			Point2 icon_offset = -icon->get_size() * 0.5 + get_size() * 0.5 + offset;
			draw_texture(icon, icon_offset, Color(1, 1, 1, selected ? 1 : icon_opacity));
		} break;
	}
}

void VSRerouteNode::draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color) {
	Color rim_color = selected ? get_theme_color("selected_rim_color", "VSRerouteNode") : get_theme_color("connection_rim_color", "GraphEdit");
	_draw_port(in_slot_index, in_pos_arg, in_left_arg, in_color, rim_color);
}

VSRerouteNode::VSRerouteNode() {
	Label *title_lbl = Object::cast_to<Label>(get_titlebar_hbox()->get_child(0));
	title_lbl->hide();

	const Size2 size = Size2(32, 32) * EDSCALE;

	Control *slot_area = heap_new(Control);
	slot_area->set_custom_minimum_size(size);
	slot_area->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	add_child(slot_area);

	// Lay the input and output ports on top of each other to create the illusion of a single port.
	add_theme_constant_override("port_h_offset", size.width / 2);
}

void VSRerouteNode::set_icon_opacity(float in_opacity) {
	icon_opacity = in_opacity;
	queue_redraw();
}

void VSRerouteNode::_on_mouse_entered() {
	Ref<Tween> tween = create_tween();
	tween->tween_method(member_callable(this, &VSRerouteNode::set_icon_opacity), 0.0, 1.0, FADE_ANIMATION_LENGTH_SEC);
}

void VSRerouteNode::_on_mouse_exited() {
	Ref<Tween> tween = create_tween();
	tween->tween_method(member_callable(this, &VSRerouteNode::set_icon_opacity), 1.0, 0.0, FADE_ANIMATION_LENGTH_SEC);
}

///////////////////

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
	const Vector<int> selected_items = port_item_list->get_selected_items();
	return selected_items.size() == 1 ? selected_items[0] : -1;
}

void VisualShaderGroupPortsDialog::_add_port() {
	RETURN_IF_NULL(group);
	RETURN_IF_NULL(vs_editor);

	// Add a new port to the group.
	const VisualShaderNode::PortType port_type = VisualShaderNode::PORT_TYPE_SCALAR;
	const String default_name = edit_inputs ? "new_in_port" : "new_out_port";
	const int port_idx = _get_port_count();

	String port_name;
	if (edit_inputs) {
		port_name = group->insert_input_port(port_idx, port_type, default_name);
	} else {
		port_name = group->insert_output_port(port_idx, port_type, default_name);
	}

	if (port_name.is_empty()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	vs_editor->_vs_create_action(TTR("Add Group Port"));
	if (edit_inputs) {
		undo_redo->add_do_method(group, "insert_input_port", port_idx, (int)port_type, port_name);
		undo_redo->add_undo_method(group, "remove_input_port", port_idx);
	} else {
		undo_redo->add_do_method(group, "insert_output_port", port_idx, (int)port_type, port_name);
		undo_redo->add_undo_method(group, "remove_output_port", port_idx);
	}
	undo_redo->commit_action(false);

	_update_port_list(port_idx);
}

void VisualShaderGroupPortsDialog::_update_port_list(int in_selected_idx) {
	RETURN_IF_NULL(group);

	port_item_list->clear();
	const int port_count = _get_port_count();
	for (int i = 0; i < port_count; i++) {
		port_item_list->add_item(_get_port_name(i), get_editor_theme_icon(VisualShaderNode::get_port_type_icon_name(_get_port_type(i))));
	}

	// Clamp the selection, since the port count may have changed.
	const int selected_idx = MIN(in_selected_idx, port_count - 1);
	if (selected_idx >= 0) {
		port_item_list->select(selected_idx);
	}
	_update_dialog_for_port(selected_idx);
}

void VisualShaderGroupPortsDialog::_update_dialog_for_port(int in_idx_arg) {
	const int port_count = _get_port_count();
	const bool has_port = in_idx_arg >= 0 && in_idx_arg < port_count;

	name_edit->set_visible(has_port);
	port_type_optbtn->set_visible(has_port);
	remove_port_btn->set_disabled(!has_port);
	move_up_btn->set_disabled(!has_port || in_idx_arg <= 0);
	move_down_btn->set_disabled(!has_port || in_idx_arg >= port_count - 1);

	if (!has_port) {
		return;
	}

	// Update the controls in the editor area of the dialog.
	// The name is only assigned if it changed, to not reset the caret while the port is being renamed.
	const String port_name = _get_port_name(in_idx_arg);
	if (name_edit->get_text() != port_name) {
		name_edit->set_text(port_name);
	}
	port_type_optbtn->select(_get_port_type(in_idx_arg));
}

void VisualShaderGroupPortsDialog::_remove_port() {
	RETURN_IF_NULL(group);
	RETURN_IF_NULL(vs_editor);

	const int selected_idx = _get_selected_port();
	RETURN_IF(selected_idx < 0);

	const VisualShaderNode::PortType port_type = _get_port_type(selected_idx);
	const String port_name = _get_port_name(selected_idx);

	// Gather connections that will be removed, so they can be restored on undo.
	List<ShaderGraph::Connection> removed_connections;
	{
		List<ShaderGraph::Connection> conns;
		group->get_node_connections(&conns);
		const Ref<ShaderGraph> graph = group->get_graph();
		for (const ShaderGraph::Connection &c : conns) {
			if (edit_inputs) {
				const Ref<VisualShaderNodeGroupInput> group_input = graph->get_node(c.from_node);
				if (group_input.is_valid() && c.from_port == selected_idx) {
					removed_connections.push_back(c);
				}
			} else {
				const Ref<VisualShaderNodeGroupOutput> group_output = graph->get_node(c.to_node);
				if (group_output.is_valid() && c.to_port == selected_idx) {
					removed_connections.push_back(c);
				}
			}
		}
	}

	// Remove the port from the group.
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	vs_editor->_vs_create_action(TTR("Remove Group Port"));
	if (edit_inputs) {
		undo_redo->add_do_method(group, "remove_input_port", selected_idx);
		undo_redo->add_undo_method(group, "insert_input_port", selected_idx, (int)port_type, port_name);
	} else {
		undo_redo->add_do_method(group, "remove_output_port", selected_idx);
		undo_redo->add_undo_method(group, "insert_output_port", selected_idx, (int)port_type, port_name);
	}

	// Restore removed connections on undo.
	for (const ShaderGraph::Connection &c : removed_connections) {
		undo_redo->add_undo_method(group, "connect_nodes_forced", c.from_node, c.from_port, c.to_node, c.to_port);
	}
	undo_redo->commit_action();

	// Select the port that took the removed one's place (or the new last one if it was the last).
	_update_port_list(selected_idx);
}

void VisualShaderGroupPortsDialog::_move_selected_port(int in_offset_arg) {
	const int from_idx = _get_selected_port();
	const int to_idx = from_idx + in_offset_arg;
	if (from_idx < 0 || to_idx < 0 || to_idx >= _get_port_count()) {
		return;
	}

	_move_port(from_idx, to_idx);
}

void VisualShaderGroupPortsDialog::_move_port(int in_from, int in_to) {
	RETURN_IF_NULL(group);
	RETURN_IF_NULL(vs_editor);
	RETURN_IF_BAD_INDEX(in_from, _get_port_count());
	RETURN_IF_BAD_INDEX(in_to, _get_port_count());

	if (in_from == in_to) {
		return;
	}

	if (edit_inputs) {
		group->move_input_port(in_from, in_to);
	} else {
		group->move_output_port(in_from, in_to);
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	vs_editor->_vs_create_action(TTR("Move Group Port"));
	if (edit_inputs) {
		undo_redo->add_do_method(group, "move_input_port", in_from, in_to);
		undo_redo->add_undo_method(group, "move_input_port", in_to, in_from);
	} else {
		undo_redo->add_do_method(group, "move_output_port", in_from, in_to);
		undo_redo->add_undo_method(group, "move_output_port", in_to, in_from);
	}
	undo_redo->commit_action(false);

	_update_port_list(in_to);
}

void VisualShaderGroupPortsDialog::_commit_port_name() {
	RETURN_IF_NULL(group);
	RETURN_IF_NULL(vs_editor);

	const int port_idx = _get_selected_port();
	if (port_idx < 0) {
		return;
	}

	const String old_name = _get_port_name(port_idx);
	const String entered_name = name_edit->get_text();

	if (old_name == entered_name) {
		return;
	}

	if (edit_inputs) {
		group->set_input_port_name(port_idx, entered_name);
	} else {
		group->set_output_port_name(port_idx, entered_name);
	}

	// Get the validated name that was actually set.
	const String new_name = _get_port_name(port_idx);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	vs_editor->_vs_create_action(TTR("Change Group Port Name"));
	if (edit_inputs) {
		undo_redo->add_do_method(group, "set_input_port_name", port_idx, new_name);
		undo_redo->add_undo_method(group, "set_input_port_name", port_idx, old_name);
	} else {
		undo_redo->add_do_method(group, "set_output_port_name", port_idx, new_name);
		undo_redo->add_undo_method(group, "set_output_port_name", port_idx, old_name);
	}
	undo_redo->commit_action(false);

	_update_port_list(port_idx);
}

void VisualShaderGroupPortsDialog::_on_port_type_changed(int in_idx_arg) {
	RETURN_IF_NULL(group);
	RETURN_IF_NULL(vs_editor);

	const int port_idx = _get_selected_port();
	RETURN_IF(port_idx < 0);

	// Save old type for undo.
	const VisualShaderNode::PortType old_type = _get_port_type(port_idx);
	const VisualShaderNode::PortType new_type = VisualShaderNode::PortType(in_idx_arg);

	// Update the port type in the group.
	if (edit_inputs) {
		group->set_input_port_type(port_idx, new_type);
	} else {
		group->set_output_port_type(port_idx, new_type);
	}

	// Register undo/redo.
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	vs_editor->_vs_create_action(TTR("Change Group Port Type"));
	if (edit_inputs) {
		undo_redo->add_do_method(group, "set_input_port_type", port_idx, (int)new_type);
		undo_redo->add_undo_method(group, "set_input_port_type", port_idx, (int)old_type);
	} else {
		undo_redo->add_do_method(group, "set_output_port_type", port_idx, (int)new_type);
		undo_redo->add_undo_method(group, "set_output_port_type", port_idx, (int)old_type);
	}
	undo_redo->commit_action(false);

	_update_port_list(port_idx);
}

void VisualShaderGroupPortsDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			// Select the first port whenever the dialog is opened.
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

// Forward undo/redo to the main editor window.
void VisualShaderGroupPortsDialog::shortcut_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> k = in_event;
	if (k.is_null() || !k->is_pressed() || k->is_echo() || !is_visible()) {
		return;
	}

	bool handled = false;
	if (ED_IS_SHORTCUT("ui_undo", in_event)) {
		EditorNode::get_singleton()->undo();
		handled = true;
	} else if (ED_IS_SHORTCUT("ui_redo", in_event)) {
		EditorNode::get_singleton()->redo();
		handled = true;
	}

	if (handled) {
		_update_port_list(_get_selected_port());
		set_input_as_handled();
	}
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

	VBoxContainer *vbc = heap_new(VBoxContainer);
	add_child(vbc);

	HBoxContainer *hbc = heap_new(HBoxContainer);
	vbc->add_child(hbc);

	add_port_btn = heap_new(Button);
	add_port_btn->set_tooltip_text(TTRC("Add Port"));
	add_port_btn->connect(SCENE_NAME(pressed), member_callable(this, &VisualShaderGroupPortsDialog::_add_port));
	hbc->add_child(add_port_btn);

	remove_port_btn = heap_new(Button);
	remove_port_btn->set_tooltip_text(TTRC("Remove Port"));
	remove_port_btn->connect(SCENE_NAME(pressed), member_callable(this, &VisualShaderGroupPortsDialog::_remove_port));
	hbc->add_child(remove_port_btn);

	move_up_btn = heap_new(Button);
	move_up_btn->set_tooltip_text(TTRC("Move Port Up"));
	move_up_btn->connect(SCENE_NAME(pressed), member_callable(this, &VisualShaderGroupPortsDialog::_move_selected_port).bind(-1));
	hbc->add_child(move_up_btn);

	move_down_btn = heap_new(Button);
	move_down_btn->set_tooltip_text(TTRC("Move Port Down"));
	move_down_btn->connect(SCENE_NAME(pressed), member_callable(this, &VisualShaderGroupPortsDialog::_move_selected_port).bind(1));
	hbc->add_child(move_down_btn);

	port_item_list = heap_new(ItemList);
	port_item_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	port_item_list->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_BOTH);
	port_item_list->connect(SCENE_NAME(item_selected), member_callable(this, &VisualShaderGroupPortsDialog::_update_dialog_for_port));
	vbc->add_child(port_item_list);

	name_edit = heap_new(LineEdit);
	name_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	name_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &VisualShaderGroupPortsDialog::_commit_port_name).unbind(1));
	name_edit->connect(SCENE_NAME(focus_exited), member_callable(this, &VisualShaderGroupPortsDialog::_commit_port_name));
	vbc->add_child(name_edit);

	port_type_optbtn = heap_new(OptionButton);
	// TODO: Refactor this to use a global get_port_types() function.
	port_type_optbtn->add_item(TTRC("Float"));
	port_type_optbtn->add_item(TTRC("Int"));
	port_type_optbtn->add_item(TTRC("UInt"));
	port_type_optbtn->add_item(TTRC("Vector2"));
	port_type_optbtn->add_item(TTRC("Vector3"));
	port_type_optbtn->add_item(TTRC("Vector4"));
	port_type_optbtn->add_item(TTRC("Boolean"));
	port_type_optbtn->add_item(TTRC("Transform"));
	port_type_optbtn->add_item(TTRC("Sampler"));
	port_type_optbtn->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	port_type_optbtn->connect(SCENE_NAME(item_selected), member_callable(this, &VisualShaderGroupPortsDialog::_on_port_type_changed));
	vbc->add_child(port_type_optbtn);
}

///////////////////

/////////////////

void VisualShaderEditedProperty::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_edited_property", "value"), &VisualShaderEditedProperty::set_edited_property);
	ClassRegistry::bind_method(D_METHOD("get_edited_property"), &VisualShaderEditedProperty::get_edited_property);

	ADD_PROPERTY(PropertyInfo(Variant::NIL, "edited_property", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT), "set_edited_property", "get_edited_property");
}

void VisualShaderEditedProperty::set_edited_property(const Variant &in_variant) {
	edited_property = in_variant;
}

Variant VisualShaderEditedProperty::get_edited_property() const {
	return edited_property;
}

/////////////////

Vector2 VisualShaderEditor::selection_center;
List<VisualShaderEditor::CopyItem> VisualShaderEditor::copy_items_buffer;
List<ShaderGraph::Connection> VisualShaderEditor::copy_connections_buffer;

int VisualShaderEditor::_get_default_shader_type() const {
	if (mode & MODE_FLAGS_PARTICLES) {
		return VisualShader::TYPE_START;
	} else if (mode & MODE_FLAGS_SKY) {
		return VisualShader::TYPE_SKY;
	} else if (mode & MODE_FLAGS_FOG) {
		return VisualShader::TYPE_FOG;
	} else if (mode & MODE_FLAGS_TEXTURE_BLIT) {
		return VisualShader::TYPE_TEXTURE_BLIT;
	}
	return VisualShader::TYPE_VERTEX;
}

void VisualShaderEditor::_select_shader_type(VisualShader::Type in_type_arg) {
	int type_diff = in_type_arg - _get_default_shader_type();
	if (mode & MODE_FLAGS_PARTICLES && type_diff >= 3) {
		edit_type->select(type_diff - 3);
		custom_mode_box->set_pressed(true);
	} else {
		edit_type->select(type_diff);
		if (mode & MODE_FLAGS_PARTICLES) {
			custom_mode_box->set_pressed(false);
		}
	}
}

// This is called before every other do/undo method in each action in the visual shader editor.
void VisualShaderEditor::_restore_graph_context(int in_shader_type, TypedArray<VisualShaderGroup> in_group_stack) {
	bool context_changed = false;

	// Restore shader type.
	if (visual_shader.is_valid()) {
		VisualShader::Type target_type = (VisualShader::Type)in_shader_type;
		if (current_type != target_type) {
			current_type = target_type;
			_select_shader_type(target_type);
			context_changed = true;
		}
	}

	// Check if group edit stack changed.
	bool stack_changed = (int)group_edit_stack.size() != in_group_stack.size();
	if (!stack_changed) {
		int idx = 0;
		for (const Ref<VisualShaderGroup> &g : group_edit_stack) {
			if (g != Ref<VisualShaderGroup>(in_group_stack[idx])) {
				stack_changed = true;
				break;
			}
			idx++;
		}
	}

	if (stack_changed) {
		context_changed = true;
		// Restore group edit stack.
		group_edit_stack.clear();
		for (int i = 0; i < in_group_stack.size(); i++) {
			Ref<VisualShaderGroup> g = in_group_stack[i];
			if (g.is_valid()) {
				group_edit_stack.push_back(g);
			}
		}
	}

	// Set edited_shader_graph based on restored context.
	if (!group_edit_stack.is_empty()) {
		Ref<VisualShaderGroup> group = group_edit_stack.back()->get();
		edited_shader_graph = group->get_graph();
	} else if (visual_shader.is_valid()) {
		edited_shader_graph = visual_shader->get_graph(current_type);
	} else if (visual_shader_group.is_valid()) {
		edited_shader_graph = visual_shader_group->get_graph();
	}

	// Only rebuild the graph if the context actually changed.
	// This is important to prevent deleting objects while they emit signals.
	if (context_changed) {
		_update_available_nodes();
		_update_graph();
		_restore_editor_state();
	}
}

void VisualShaderEditor::_vs_create_action(const String &in_name_arg, UndoRedo::MergeMode in_merge_mode) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action_for_history(in_name_arg, EditorUndoRedoManager::GLOBAL_HISTORY, in_merge_mode);
	undo_redo->force_fixed_history();

	// Capture current context so undo/redo restores the correct graph before applying.
	TypedArray<VisualShaderGroup> group_stack_snapshot;
	for (const Ref<VisualShaderGroup> &g : group_edit_stack) {
		group_stack_snapshot.push_back(g);
	}
	undo_redo->add_do_method(this, "_restore_graph_context", (int)current_type, group_stack_snapshot);
	undo_redo->add_undo_method(this, "_restore_graph_context", (int)current_type, group_stack_snapshot);
}

void VisualShaderEditor::set_edited_resource(const Ref<Resource> &in_shader) {
	// TODO: Adapt to handle both VSs and VSGs.
	shader_fully_loaded = false;
	bool changed = false;
	Ref<VisualShader> new_visual_shader = in_shader;
	if (new_visual_shader.is_valid()) {
		if (visual_shader.is_null()) {
			changed = true;
		} else {
			if (visual_shader != new_visual_shader) {
				changed = true;
			}
		}
		visual_shader = new_visual_shader;
		edited_res = in_shader;
		edited_shader_graph = visual_shader->get_graph(current_type);
		visual_shader_group = nullptr;

		graph_plugin->register_shader(visual_shader.ptr());

		visual_shader->connect_changed(member_callable(this, &VisualShaderEditor::_update_preview));
		_set_mode(visual_shader->get_mode());

		preview_material->set_shader(visual_shader);
		_update_available_nodes();
	} else {
		if (visual_shader.is_valid()) {
			visual_shader->disconnect_changed(member_callable(this, &VisualShaderEditor::_update_preview));
		}
		visual_shader.unref();
		edited_res.unref();
	}

	// TODO: Allow editing just groups (rename this this whole method maybe to reflect that).
	if (visual_shader.is_null()) {
		hide();
	} else {
		if (changed) { // to avoid tree collapse
			_update_varying_tree();
			_update_options_menu();
			_update_preview();
			_update_graph();
			member_callable(this, &VisualShaderEditor::_restore_editor_state).call_deferred();
		}
	}
}

void VisualShaderEditor::apply_code() {
	// Stub. TODO: Implement apply_code in visual shaders for parity with text shaders.
}

bool VisualShaderEditor::is_unsaved() {
	// Stub. TODO: Implement is_unsaved in visual shaders for parity with text shaders.
	return false;
}

// The edited shader itself is saved by the script editor, but the groups it uses are
// separate resources, so save them here too.
void VisualShaderEditor::_save_nested_groups() {
	if (visual_shader_group.is_valid()) {
		ResourceSaver::save(visual_shader_group, visual_shader_group->get_path());
	}

	// Recursively save all groups contained in the shader.
	HashSet<Ref<VisualShaderGroup>> saved_groups;
	List<Ref<ShaderGraph>> graphs_to_process;

	// Start with all top-level shader graphs and with visual_shader_group if a group is edited directly.
	if (visual_shader.is_valid()) {
		for (int i = 0; i < VisualShader::TYPE_MAX; i++) {
			Ref<ShaderGraph> shader_graph = visual_shader->get_graph(i);
			if (shader_graph.is_valid()) {
				graphs_to_process.push_back(shader_graph);
			}
		}
	}
	if (visual_shader_group.is_valid()) {
		saved_groups.insert(visual_shader_group);
		const Ref<ShaderGraph> shader_graph = visual_shader_group->get_graph();
		if (shader_graph.is_valid()) {
			graphs_to_process.push_back(shader_graph);
		}
	}

	// BFS through the shader graphs to find all (nested) groups and save them.
	while (!graphs_to_process.is_empty()) {
		const Ref<ShaderGraph> shader_graph = graphs_to_process.front()->get();
		graphs_to_process.pop_front();

		for (const int id : shader_graph->get_node_ids()) {
			const Ref<VisualShaderNodeGroup> group_node = shader_graph->get_node(id);
			if (group_node.is_null()) {
				continue;
			}

			const Ref<VisualShaderGroup> group = group_node->get_group();
			if (group.is_valid() && !saved_groups.has(group)) {
				saved_groups.insert(group);
				ResourceSaver::save(group, group->get_path());
				Ref<ShaderGraph> group_graph = group->get_graph();
				if (group_graph.is_valid()) {
					graphs_to_process.push_back(group_graph);
				}
			}
		}
	}
}

void VisualShaderEditor::validate_script() {
	if (visual_shader.is_valid()) {
		_update_available_nodes();
	}
}

void VisualShaderEditor::save_editor_layout() {
	const String id_string = _get_cache_id_string();

	const String offset_cache_key = _get_cache_key("offset");
	const String zoom_cache_key = _get_cache_key("zoom");
	vs_editor_cache->set_value(id_string, offset_cache_key, graph->get_scroll_offset() / EDSCALE);
	vs_editor_cache->set_value(id_string, zoom_cache_key, graph->get_zoom());
	vs_editor_cache->save(EditorPaths::get_singleton()->get_project_settings_dir().path_join("vs_editor_cache.cfg"));
}

void VisualShaderEditor::set_current_shader_type(VisualShader::Type in_type_arg) {
	current_type = in_type_arg;
	edited_shader_graph = visual_shader->get_graph(in_type_arg);

	const String id_string = _get_cache_id_string();

	vs_editor_cache->set_value(id_string, "edited_type", in_type_arg);
	vs_editor_cache->save(EditorPaths::get_singleton()->get_project_settings_dir().path_join("vs_editor_cache.cfg"));

	const String offset_cache_key = _get_cache_key("offset");
	const String zoom_cache_key = _get_cache_key("zoom");
	const Vector2 saved_scroll_offset = vs_editor_cache->get_value(id_string, offset_cache_key, Vector2());
	const real_t saved_zoom = vs_editor_cache->get_value(id_string, zoom_cache_key, 1.0);

	graph->set_scroll_offset(saved_scroll_offset);
	graph->set_zoom(saved_zoom);
}

VisualShader::Type VisualShaderEditor::get_current_shader_type() const {
	return current_type;
}

void VisualShaderEditor::add_plugin(const Ref<VisualShaderNodePlugin> &in_plugin) {
	if (plugins.has(in_plugin)) {
		return;
	}
	plugins.push_back(in_plugin);
}

void VisualShaderEditor::remove_plugin(const Ref<VisualShaderNodePlugin> &in_plugin) {
	plugins.erase(in_plugin);
}

void VisualShaderEditor::clear_custom_types() {
	for (int i = 0; i < add_options.size(); i++) {
		if (add_options[i].is_custom) {
			add_options.remove_at(i);
			i--;
		}
	}
}

void VisualShaderEditor::add_custom_type(const String &in_name_arg, const String &in_type_arg, const Ref<Script> &in_script, const String &in_description, int in_return_icon_type, const String &in_category, bool in_highend) {
	RETURN_IF_MSG(!in_name_arg.is_valid_ascii_identifier(), "Custom Visual Shader Entity name '" + in_name_arg + "' is not a valid identifier. It must start with a letter or underscore and can only contain letters, digits, and underscores.");
	RETURN_IF(in_type_arg.is_empty() && in_script.is_null());

	for (int i = 0; i < add_options.size(); i++) {
		const AddOption &op = add_options[i];

		if (op.is_custom) {
			if (!in_type_arg.is_empty()) {
				if (op.type == in_type_arg) {
					return;
				}
			} else if (op.script == in_script) {
				return;
			}
		}
	}

	AddOption ao;
	ao.name = in_name_arg;
	ao.type = in_type_arg;
	ao.script = in_script;
	ao.return_type = in_return_icon_type;
	ao.description = in_description;
	ao.category = in_category;
	ao.highend = in_highend;
	ao.is_custom = true;
	ao.is_native = !in_type_arg.is_empty();

	bool begin = false;
	String root = in_category.get_slicec('/', 0);

	for (int i = 0; i < add_options.size(); i++) {
		if (add_options[i].is_custom) {
			if (add_options[i].category == root) {
				if (!begin) {
					begin = true;
				}
			} else {
				if (begin) {
					add_options.insert(i, ao);
					return;
				}
			}
		}
	}
	add_options.push_back(ao);
}

Dictionary VisualShaderEditor::get_custom_node_data(Ref<VisualShaderNodeCustom> &in_custom_node) {
	Dictionary dict;
	dict["script"] = in_custom_node->get_script();
	dict["name"] = in_custom_node->_get_name();
	dict["description"] = in_custom_node->_get_description();
	dict["return_icon_type"] = in_custom_node->_get_return_icon_type();
	dict["highend"] = in_custom_node->_is_highend();

	String category = in_custom_node->_get_category();
	category = category.rstrip("/");
	category = category.lstrip("/");
	category = "Addons/" + category;
	{
		Callable::CallError err;
		const String subcategory = in_custom_node->callp("_get_subcategory", nullptr, 0, err);
		if (err.error == Callable::CallError::CALL_OK && !subcategory.is_empty()) {
			category += "/" + subcategory;
		}
	}
	dict["category"] = category;

	return dict;
}

void VisualShaderEditor::_get_current_mode_limits(int &out_begin_type, int &out_end_type) const {
	switch (visual_shader->get_mode()) {
		case Shader::MODE_CANVAS_ITEM:
		case Shader::MODE_SPATIAL: {
			out_begin_type = VisualShader::TYPE_VERTEX;
			out_end_type = VisualShader::TYPE_START;
		} break;
		case Shader::MODE_PARTICLES: {
			out_begin_type = VisualShader::TYPE_START;
			out_end_type = VisualShader::TYPE_SKY;
		} break;
		case Shader::MODE_SKY: {
			out_begin_type = VisualShader::TYPE_SKY;
			out_end_type = VisualShader::TYPE_FOG;
		} break;
		case Shader::MODE_FOG: {
			out_begin_type = VisualShader::TYPE_FOG;
			out_end_type = VisualShader::TYPE_TEXTURE_BLIT;
		} break;
		case Shader::MODE_TEXTURE_BLIT: {
			out_begin_type = VisualShader::TYPE_TEXTURE_BLIT;
			out_end_type = VisualShader::TYPE_MAX;
		} break;
		default: {
		} break;
	}
}

void VisualShaderEditor::_script_created(const Ref<Script> &in_script) {
	if (in_script.is_null() || in_script->get_instance_base_type() != "VisualShaderNodeCustom") {
		return;
	}
	Ref<VisualShaderNodeCustom> ref;
	ref.instantiate();
	ref->set_script(in_script);

	Dictionary dict = get_custom_node_data(ref);
	add_custom_type(dict["name"], String(), dict["script"], dict["description"], dict["return_icon_type"], dict["category"], dict["highend"]);

	_update_options_menu();
}

void VisualShaderEditor::_update_custom_script(const Ref<Script> &in_script) {
	if (in_script.is_null() || in_script->get_instance_base_type() != "VisualShaderNodeCustom") {
		return;
	}

	Ref<VisualShaderNodeCustom> ref;
	ref.instantiate();
	ref->set_script(in_script);
	if (!ref->is_available(visual_shader->get_mode(), get_current_shader_type())) {
		for (int i = 0; i < add_options.size(); i++) {
			if (add_options[i].is_custom && add_options[i].script == in_script) {
				add_options.remove_at(i);
				_update_options_menu();
				// TODO: Make indication for the existed custom nodes with that script on graph to be disabled.
				break;
			}
		}
		return;
	}
	Dictionary dict = get_custom_node_data(ref);

	bool found_type = false;
	bool need_rebuild = false;

	for (int i = custom_node_option_idx; i < add_options.size(); i++) {
		if (add_options[i].script == in_script) {
			found_type = true;

			add_options.write[i].name = dict["name"];
			add_options.write[i].return_type = dict["return_icon_type"];
			add_options.write[i].description = dict["description"];
			add_options.write[i].category = dict["category"];
			add_options.write[i].highend = dict["highend"];

			int begin_type = 0;
			int end_type = 0;
			_get_current_mode_limits(begin_type, end_type);

			for (int t = begin_type; t < end_type; t++) {
				VisualShader::Type type = (VisualShader::Type)t;
				Vector<int> nodes = edited_shader_graph->get_node_ids();

				List<ShaderGraph::Connection> node_connections;
				edited_shader_graph->get_node_connections(&node_connections);

				List<ShaderGraph::Connection> custom_node_input_connections;
				List<ShaderGraph::Connection> custom_node_output_connections;

				for (const ShaderGraph::Connection &E : node_connections) {
					int from = E.from_node;
					int from_port = E.from_port;
					int to = E.to_node;
					int to_port = E.to_port;

					if (graph_plugin->get_node_script(from) == in_script) {
						custom_node_output_connections.push_back({ from, from_port, to, to_port });
					} else if (graph_plugin->get_node_script(to) == in_script) {
						custom_node_input_connections.push_back({ from, from_port, to, to_port });
					}
				}

				for (int node_id : nodes) {
					Ref<VisualShaderNode> vsnode = edited_shader_graph->get_node(node_id);
					if (vsnode.is_null()) {
						continue;
					}
					Ref<VisualShaderNodeCustom> custom_node = vsnode;
					if (custom_node.is_null() || custom_node->get_script() != in_script) {
						continue;
					}
					need_rebuild = true;

					// Removes invalid connections.
					{
						int prev_input_port_count = custom_node->get_input_port_count();
						int prev_output_port_count = custom_node->get_output_port_count();

						custom_node->update_ports();

						int input_port_count = custom_node->get_input_port_count();
						int output_port_count = custom_node->get_output_port_count();

						if (output_port_count != prev_output_port_count) {
							for (const ShaderGraph::Connection &E : custom_node_output_connections) {
								int from = E.from_node;
								int from_idx = E.from_port;
								int to = E.to_node;
								int to_idx = E.to_port;

								if (from_idx >= output_port_count) {
									edited_shader_graph->disconnect_nodes(from, from_idx, to, to_idx);
									graph_plugin->disconnect_nodes(type, from, from_idx, to, to_idx);
								}
							}
						}
						if (input_port_count != prev_input_port_count) {
							for (const ShaderGraph::Connection &E : custom_node_input_connections) {
								int from = E.from_node;
								int from_idx = E.from_port;
								int to = E.to_node;
								int to_idx = E.to_port;

								if (to_idx >= input_port_count) {
									edited_shader_graph->disconnect_nodes(from, from_idx, to, to_idx);
									graph_plugin->disconnect_nodes(type, from, from_idx, to, to_idx);
								}
							}
						}
					}

					graph_plugin->update_node(type, node_id);
				}
			}
			break;
		}
	}

	if (!found_type) {
		add_custom_type(dict["name"], String(), dict["script"], dict["description"], dict["return_icon_type"], dict["category"], dict["highend"]);
	}

	// To prevent updating options multiple times when multiple scripts are saved.
	if (!_block_update_options_menu) {
		_block_update_options_menu = true;

		member_callable(this, &VisualShaderEditor::_update_options_menu_deferred);
	}

	// To prevent rebuilding the shader multiple times when multiple scripts are saved.
	if (need_rebuild && !_block_rebuild_shader) {
		_block_rebuild_shader = true;

		member_callable(this, &VisualShaderEditor::_rebuild_shader_deferred);
	}
}

void VisualShaderEditor::_resource_saved(const Ref<Resource> &in_resource) {
	_update_custom_script(Ref<Script>(in_resource.ptr()));

	if (in_resource == visual_shader || in_resource == visual_shader_group) {
		_save_nested_groups();
	}
}

void VisualShaderEditor::_resources_removed() {
	bool has_any_instance = false;

	for (const Ref<Script> &scr : custom_scripts_to_delete) {
		for (int i = custom_node_option_idx; i < add_options.size(); i++) {
			if (add_options[i].script == scr) {
				add_options.remove_at(i);

				// Removes all node instances using that script from the graph.
				{
					int begin_type = 0;
					int end_type = 0;
					_get_current_mode_limits(begin_type, end_type);

					for (int t = begin_type; t < end_type; t++) {
						VisualShader::Type type = (VisualShader::Type)t;

						List<ShaderGraph::Connection> node_connections;
						edited_shader_graph->get_node_connections(&node_connections);

						for (const ShaderGraph::Connection &E : node_connections) {
							int from = E.from_node;
							int from_port = E.from_port;
							int to = E.to_node;
							int to_port = E.to_port;

							if (graph_plugin->get_node_script(from) == scr || graph_plugin->get_node_script(to) == scr) {
								edited_shader_graph->disconnect_nodes(from, from_port, to, to_port);
								graph_plugin->disconnect_nodes(type, from, from_port, to, to_port);
							}
						}

						Vector<int> nodes = edited_shader_graph->get_node_ids();
						for (int node_id : nodes) {
							Ref<VisualShaderNode> vsnode = edited_shader_graph->get_node(node_id);
							if (vsnode.is_null()) {
								continue;
							}
							Ref<VisualShaderNodeCustom> custom_node = vsnode;
							if (custom_node.is_null() || custom_node->get_script() != scr) {
								continue;
							}
							visual_shader->remove_node(type, node_id);
							graph_plugin->remove_node(type, node_id, false);

							has_any_instance = true;
						}
					}
				}

				break;
			}
		}
	}
	if (has_any_instance) {
		EditorUndoRedoManager::get_singleton()->clear_history(); // Need to clear undo history, otherwise it may lead to hard-detected errors and crashes (since the script was removed).
		if (visual_shader.is_valid()) {
			ResourceSaver::save(visual_shader, visual_shader->get_path());
		}
		if (visual_shader_group.is_valid()) {
			ResourceSaver::save(visual_shader_group, visual_shader_group->get_path());
		}
		for (Ref<VisualShaderGroup> edited_group : group_edit_stack) {
			if (edited_group.is_valid()) {
				ResourceSaver::save(edited_group, edited_group->get_path());
			}
		}
	}
	_update_options_menu();

	custom_scripts_to_delete.clear();
	pending_custom_scripts_to_delete = false;
}

void VisualShaderEditor::_resource_removed(const Ref<Resource> &in_resource) {
	Ref<Script> scr = Ref<Script>(in_resource.ptr());
	if (scr.is_null() || scr->get_instance_base_type() != "VisualShaderNodeCustom") {
		return;
	}

	custom_scripts_to_delete.push_back(scr);

	if (!pending_custom_scripts_to_delete) {
		pending_custom_scripts_to_delete = true;
		member_callable(this, &VisualShaderEditor::_resources_removed).call_deferred();
	}
}

void VisualShaderEditor::_update_options_menu_deferred() {
	_update_options_menu();

	_block_update_options_menu = false;
}

void VisualShaderEditor::_rebuild_shader_deferred() {
	if (visual_shader.is_valid()) {
		visual_shader->rebuild();
	}

	_block_rebuild_shader = false;
}

bool VisualShaderEditor::_is_available(int in_mode) const {
	int current_mode = edit_type->get_selected();

	if (in_mode != -1) {
		switch (current_mode) {
			case 0: // Vertex / Emit
				current_mode = 1;
				break;
			case 1: // Fragment / Process
				current_mode = 2;
				break;
			case 2: // Light / Collide
				current_mode = 4;
				break;
			default:
				break;
		}
	}

	return (in_mode == -1 || (in_mode & current_mode) != 0);
}

bool VisualShaderEditor::_is_editing_group() const {
	return !group_edit_stack.is_empty() || visual_shader_group.is_valid();
}

Shader::Mode VisualShaderEditor::_get_validation_shader_mode() const {
	return visual_shader.is_valid() ? visual_shader->get_mode() : Shader::MODE_MAX;
}

VisualShader::Type VisualShaderEditor::_get_validation_shader_type() const {
	return _is_editing_group() ? VisualShader::TYPE_MAX : get_current_shader_type();
}

bool VisualShaderEditor::_is_node_available_in_context(const Ref<VisualShaderNode> &in_node_arg) const {
	RETURN_VALUE_IF(in_node_arg.is_null(), false);

	const Shader::Mode shader_mode = _get_validation_shader_mode();
	if (shader_mode == Shader::MODE_MAX) {
		return true;
	}

	return in_node_arg->is_available(shader_mode, _get_validation_shader_type());
}

bool VisualShaderEditor::_is_add_option_available_in_context(const AddOption &in_option) const {
	const Shader::Mode shader_mode = _get_validation_shader_mode();
	if (shader_mode == Shader::MODE_MAX) {
		return true;
	}

	// AddOption::func is the shader mode the option should be available in.
	if (in_option.func != -1 && in_option.func != shader_mode) {
		return false;
	}

	if (_is_editing_group()) {
		return true;
	}

	return _is_available(in_option.mode);
}

bool VisualShaderEditor::_update_preview_parameter_tree() {
	bool found = false;
	bool use_filter = !param_filter_name.is_empty();

	parameters->clear();
	TreeItem *root = parameters->create_item();

	for (const KeyValue<String, PropertyInfo> &prop : parameter_props) {
		String param_name = prop.value.name;
		if (use_filter && !param_name.containsn(param_filter_name)) {
			continue;
		}

		TreeItem *item = parameters->create_item(root);
		item->set_text(0, param_name);
		item->set_meta("id", param_name);

		if (param_name == selected_param_id) {
			parameters->set_selected(item);
			found = true;
		}

		if (prop.value.type == Variant::OBJECT) {
			item->set_icon(0, EditorIconManager::get_icon(CACHED_NAME("ImageTexture")));
		} else {
			item->set_icon(0, EditorIconManager::get_icon(Variant::get_type_name(prop.value.type)));
		}
	}

	return found;
}

void VisualShaderEditor::_preview_tools_menu_option(int in_idx_arg) {
	ShaderMaterial *src_mat = nullptr;

	if (in_idx_arg == COPY_PARAMS_FROM_MATERIAL || in_idx_arg == PASTE_PARAMS_TO_MATERIAL) {
		for (int i = EditorNode::get_singleton()->get_editor_selection_history()->get_path_size() - 1; i >= 0; i--) {
			Object *object = ObjectRegistry::get_instance(EditorNode::get_singleton()->get_editor_selection_history()->get_path_object(i));
			ShaderMaterial *src_mat2;
			if (!object) {
				continue;
			}
			if (object->has_method("get_material_override")) { // Trying to get material from MeshInstance.
				src_mat2 = Object::cast_to<ShaderMaterial>(object->call("get_material_override"));
			} else if (object->has_method("get_material")) { // From CanvasItem/Entity2D.
				src_mat2 = Object::cast_to<ShaderMaterial>(object->call("get_material"));
			} else {
				src_mat2 = Object::cast_to<ShaderMaterial>(object);
			}

			if (src_mat2 && src_mat2->get_shader().is_valid() && src_mat2->get_shader() == visual_shader) {
				src_mat = src_mat2;
				break;
			}
		}
	}

	switch (in_idx_arg) {
		case COPY_PARAMS_FROM_MATERIAL:
			if (src_mat) {
				EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
				_vs_create_action(TTR("Copy Preview Shader Parameters From Material"));

				List<PropertyInfo> params;
				preview_material->get_shader()->get_shader_uniform_list(&params);
				for (const PropertyInfo &E : params) {
					undo_redo->add_do_method(visual_shader.ptr(), "_set_preview_shader_parameter", E.name, src_mat->get_shader_parameter(E.name));
					undo_redo->add_undo_method(visual_shader.ptr(), "_set_preview_shader_parameter", E.name, preview_material->get_shader_parameter(E.name));
				}

				undo_redo->commit_action();
			}
			break;
		case PASTE_PARAMS_TO_MATERIAL:
			if (src_mat) {
				EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
				_vs_create_action(TTR("Paste Preview Shader Parameters To Material"));

				List<PropertyInfo> params;
				preview_material->get_shader()->get_shader_uniform_list(&params);
				for (const PropertyInfo &E : params) {
					undo_redo->add_do_method(src_mat, "set_shader_parameter", E.name, preview_material->get_shader_parameter(E.name));
					undo_redo->add_undo_method(src_mat, "set_shader_parameter", E.name, src_mat->get_shader_parameter(E.name));
				}

				undo_redo->commit_action();
			}
			break;
		default:
			break;
	}
}

void VisualShaderEditor::_clear_preview_param() {
	selected_param_id = "";
	current_prop = nullptr;

	if (param_vbox2->get_child_count() > 0) {
		param_vbox2->remove_child(param_vbox2->get_child(0));
	}

	param_vbox->hide();
}

void VisualShaderEditor::_update_preview_parameter_list() {
	material_editor->edit(preview_material.ptr(), preview_environment);

	List<PropertyInfo> properties;
	RenderingSystem::get_singleton()->get_shader_parameter_list(visual_shader->get_rid(), &properties);

	HashSet<String> params_to_remove;
	for (const KeyValue<String, PropertyInfo> &E : parameter_props) {
		params_to_remove.insert(E.key);
	}
	parameter_props.clear();

	for (const PropertyInfo &prop : properties) {
		String param_name = prop.name;

		if (visual_shader->_has_preview_shader_parameter(param_name)) {
			preview_material->set_shader_parameter(param_name, visual_shader->_get_preview_shader_parameter(param_name));
		} else {
			preview_material->set_shader_parameter(param_name, RenderingSystem::get_singleton()->shader_get_parameter_default(visual_shader->get_rid(), param_name));
		}

		parameter_props.insert(param_name, prop);
		params_to_remove.erase(param_name);

		if (param_name == selected_param_id) {
			current_prop->update_property();
			current_prop->update_editor_property_status();
			current_prop->update_cache();
		}
	}

	_update_preview_parameter_tree();

	// Removes invalid parameters.
	for (const String &param_name : params_to_remove) {
		preview_material->set_shader_parameter(param_name, Variant());

		if (visual_shader->_has_preview_shader_parameter(param_name)) {
			visual_shader->_set_preview_shader_parameter(param_name, Variant());
		}

		if (param_name == selected_param_id) {
			_clear_preview_param();
		}
	}
}

void VisualShaderEditor::_update_available_nodes() {
	clear_custom_types();
	Dictionary added;

	// Add script classes.
	{
		LocalVector<StringName> class_list;
		ScriptSystem::get_global_class_list(class_list);

		for (const StringName &class_name : class_list) {
			if (ScriptSystem::get_global_class_native_base(class_name) == "VisualShaderNodeCustom") {
				String script_path = ScriptSystem::get_global_class_path(class_name);
				Ref<Resource> res = ResourceLoader::load(script_path);
				CONTINUE_IF(res.is_null());
				CONTINUE_IF(!res->is_class("Script"));
				Ref<Script> scr = Ref<Script>(res);

				Ref<VisualShaderNodeCustom> ref;
				ref.instantiate();
				ref->set_script(scr);
				if (!_is_node_available_in_context(ref)) {
					continue;
				}
				Dictionary dict = get_custom_node_data(ref);
				dict["type"] = String();

				String key;
				key = String(dict["category"]) + "/" + String(dict["name"]);

				added[key] = dict;
			}
		}
	}

	// Add NativeExtension classes.
	{
		LocalVector<StringName> class_list;
		ClassRegistry::get_class_list(class_list);

		for (const StringName &class_name : class_list) {
			if (ClassRegistry::get_parent_class(class_name) == "VisualShaderNodeCustom") {
				Object *instance = ClassRegistry::instantiate(class_name);
				Ref<VisualShaderNodeCustom> ref = Object::cast_to<VisualShaderNodeCustom>(instance);
				CONTINUE_IF(ref.is_null());
				if (!_is_node_available_in_context(ref)) {
					continue;
				}
				Dictionary dict = get_custom_node_data(ref);
				dict["type"] = class_name;
				dict["script"] = Ref<Script>();

				String key;
				key = String(dict["category"]) + "/" + String(dict["name"]);

				added[key] = dict;
			}
		}
	}

	// Disables not-supported copied items.
	{
		for (CopyItem &item : copy_items_buffer) {
			if (_is_node_disallowed_in_context(item.node)) {
				item.disabled = true;
				continue;
			}

			Ref<VisualShaderNodeCustom> custom = Object::cast_to<VisualShaderNodeCustom>(item.node.ptr());

			if (custom.is_valid()) {
				item.disabled = !_is_node_available_in_context(custom);
			} else {
				for (int i = 0; i < add_options.size(); i++) {
					if (add_options[i].type == item.node->get_class_name()) {
						item.disabled = !_is_add_option_available_in_context(add_options[i]);
						break;
					}
				}
			}
		}
	}

	LocalVector<Variant> keys = added.get_key_list();
	keys.sort_custom<StringLikeVariantOrder>();

	for (const Variant &key : keys) {
		const Dictionary &value = (Dictionary)added[key];

		add_custom_type(value["name"], value["type"], value["script"], value["description"], value["return_icon_type"], value["category"], value["highend"]);
	}

	_update_options_menu();
}

String VisualShaderEditor::_get_description(int in_idx_arg) {
	return add_options[in_idx_arg].description;
}

void VisualShaderEditor::_set_mode(int in_which) {
	using VisualShaderEditorRules::TypeSelector;
	// One entry per TypeSelector value, in the same order.
	OptionButton *const selectors[] = { edit_type_standard, edit_type_particles, edit_type_sky, edit_type_fog, edit_type_texture_blit };
	const int flags_for_selector[] = { MODE_FLAGS_SPATIAL_CANVASITEM, MODE_FLAGS_PARTICLES, MODE_FLAGS_SKY, MODE_FLAGS_FOG, MODE_FLAGS_TEXTURE_BLIT };

	const TypeSelector kind = VisualShaderEditorRules::selector_for_mode(in_which);
	const int kind_index = int(kind);
	for (int i = 0; i < 5; i++) {
		selectors[i]->set_visible(i == kind_index);
	}
	edit_type = selectors[kind_index];
	mode = flags_for_selector[kind_index];
	varying_button->set_visible(kind == TypeSelector::STANDARD);

	// The custom toggle only applies to the first two particle stages.
	const bool in_first_particle_stages = (edit_type->get_selected() + 3) <= VisualShader::TYPE_PROCESS;
	custom_mode_box->set_visible(kind == TypeSelector::PARTICLES && in_first_particle_stages);

	const String id_string = _get_cache_id_string();
	const int default_type = _get_default_shader_type();
	const int upper_type = VisualShaderEditorRules::type_range_end(in_which, default_type);

	int saved_type = vs_editor_cache->get_value(id_string, "edited_type", default_type);
	if (saved_type >= upper_type || saved_type < default_type) {
		saved_type = default_type;
	}

	_select_shader_type((VisualShader::Type)saved_type);
	set_current_shader_type((VisualShader::Type)saved_type);
}

void VisualShaderEditor::_edit_group_in_graph(int in_idx_arg) {
	Ref<VisualShaderNodeGroup> group_node = edited_shader_graph->get_node(in_idx_arg);
	RETURN_IF(group_node.is_null());

	Ref<VisualShaderGroup> group = group_node->get_group();
	if (group.is_null()) {
		return;
	}

	edited_shader_graph = group->get_graph().ptr();
	group_edit_stack.push_back(group_node->get_group());

	_update_available_nodes();
	_update_graph();

	_restore_editor_state();
}

void VisualShaderEditor::_exit_group() {
	RETURN_IF_MSG(group_edit_stack.is_empty(), "Cannot exit group: group edit stack is empty.");

	group_edit_stack.pop_back();
	if (group_edit_stack.is_empty()) {
		edited_shader_graph = visual_shader->get_graph(get_current_shader_type());
	} else {
		Ref<VisualShaderGroup> group = group_edit_stack.back()->get();
		RETURN_IF(group.is_null());
		edited_shader_graph = group->get_graph().ptr();
	}

	// Remove stale connections which reference non-existent ports on group nodes.
	// Port additions/removals inside a group don't update external connections,
	// so we need to clean up the invalid ones before updating the visual graph.
	List<ShaderGraph::Connection> conns;
	edited_shader_graph->get_node_connections(&conns);
	for (const ShaderGraph::Connection &c : conns) {
		Ref<VisualShaderNodeGroup> from_group = edited_shader_graph->get_node(c.from_node);
		if (from_group.is_valid() && from_group->get_group().is_valid()) {
			if (c.from_port >= from_group->get_output_port_count()) {
				edited_shader_graph->disconnect_nodes(c.from_node, c.from_port, c.to_node, c.to_port);
				continue;
			}
		}
		Ref<VisualShaderNodeGroup> to_group = edited_shader_graph->get_node(c.to_node);
		if (to_group.is_valid() && to_group->get_group().is_valid()) {
			if (c.to_port >= to_group->get_input_port_count()) {
				edited_shader_graph->disconnect_nodes(c.from_node, c.from_port, c.to_node, c.to_port);
			}
		}
	}

	_update_available_nodes();
	_update_graph();
	_restore_editor_state();
}

// Updates all group-related nodes (group instances, group inputs/outputs) in the edited graph.
void VisualShaderEditor::_update_group_related_nodes() {
	List<int> nodes_to_update;
	for (const int idx : edited_shader_graph->get_node_ids()) {
		Ref<VisualShaderNodeGroup> group_node = edited_shader_graph->get_node(idx);
		if (group_node.is_valid()) {
			nodes_to_update.push_back(idx);
			continue;
		}
		Ref<VisualShaderNodeGroupInput> group_input = edited_shader_graph->get_node(idx);
		if (group_input.is_valid()) {
			nodes_to_update.push_back(idx);
			continue;
		}
		Ref<VisualShaderNodeGroupOutput> group_output = edited_shader_graph->get_node(idx);
		if (group_output.is_valid()) {
			nodes_to_update.push_back(idx);
		}
	}

	// Rebuild connections in case of port count/order changes.
	// GraphEdit does not automatically remove connections when nodes are replaced.
	const Vector<Ref<GraphEdit::Connection>> ge_conns = graph->get_connections(); // We need to copy the array here!
	for (const Ref<GraphEdit::Connection> &gc : ge_conns) {
		for (const int node_id : nodes_to_update) {
			const StringName node_name = itos(node_id);
			if (gc->from_node == node_name || gc->to_node == node_name) {
				graph->disconnect_node(gc->from_node, gc->from_port, gc->to_node, gc->to_port);
				break;
			}
		}
	}

	for (const int node_to_update : nodes_to_update) {
		graph_plugin->update_node(get_current_shader_type(), node_to_update);
	}

	List<ShaderGraph::Connection> conns;
	edited_shader_graph->get_node_connections(&conns);
	for (const ShaderGraph::Connection &c : conns) {
		for (const int node_id : nodes_to_update) {
			if (c.from_node == node_id || c.to_node == node_id) {
				graph->connect_node(itos(c.from_node), c.from_port, itos(c.to_node), c.to_port);
				break;
			}
		}
	}
}

void VisualShaderEditor::_edit_group_ports_pressed(int in_group_input_node_id, Button *in_button) {
	RETURN_IF_NULL(in_button);
	Ref<VisualShaderNodeGroupInput> group_input = edited_shader_graph->get_node(in_group_input_node_id);
	Ref<VisualShaderNodeGroupOutput> group_output = edited_shader_graph->get_node(in_group_input_node_id);
	RETURN_IF(group_input.is_null() && group_output.is_null());
	bool is_input = group_input.is_valid();
	VisualShaderGroup *group = is_input ? group_input->get_group() : group_output->get_group();
	RETURN_IF_NULL(group);

	group_ports_dialog->set_dialog_mode(is_input);
	group_ports_dialog->set_group(group);

	Point2 mouse_position_on_screen = get_screen_position() + get_local_mouse_position();
	group_ports_dialog->set_position(mouse_position_on_screen);
	group_ports_dialog->popup();
}

void VisualShaderEditor::_draw_color_over_button(Object *in_obj, Color in_color) {
	Button *button = Object::cast_to<Button>(in_obj);
	if (!button) {
		return;
	}

	Ref<StyleBox> normal = get_theme_stylebox(CoreStringName(normal), CACHED_NAME("Button"));
	button->draw_rect(Rect2(normal->get_offset(), button->get_size() - normal->get_minimum_size()), in_color);
}

void VisualShaderEditor::_update_parameters(bool in_update_refs) {
	VisualShaderNodeParameterRef::clear_parameters(visual_shader->get_rid());

	for (int t = 0; t < VisualShader::TYPE_MAX; t++) {
		Vector<int> tnodes = visual_shader->get_node_list((VisualShader::Type)t);
		for (int i = 0; i < tnodes.size(); i++) {
			Ref<VisualShaderNode> vsnode = visual_shader->get_node((VisualShader::Type)t, tnodes[i]);
			Ref<VisualShaderNodeParameter> parameter = vsnode;

			if (parameter.is_valid()) {
				Ref<VisualShaderNodeFloatParameter> float_parameter = vsnode;
				Ref<VisualShaderNodeIntParameter> int_parameter = vsnode;
				Ref<VisualShaderNodeUIntParameter> uint_parameter = vsnode;
				Ref<VisualShaderNodeVec2Parameter> vec2_parameter = vsnode;
				Ref<VisualShaderNodeVec3Parameter> vec3_parameter = vsnode;
				Ref<VisualShaderNodeVec4Parameter> vec4_parameter = vsnode;
				Ref<VisualShaderNodeColorParameter> color_parameter = vsnode;
				Ref<VisualShaderNodeBooleanParameter> boolean_parameter = vsnode;
				Ref<VisualShaderNodeTransformParameter> transform_parameter = vsnode;

				VisualShaderNodeParameterRef::ParameterType parameter_type;
				if (float_parameter.is_valid()) {
					parameter_type = VisualShaderNodeParameterRef::PARAMETER_TYPE_FLOAT;
				} else if (int_parameter.is_valid()) {
					parameter_type = VisualShaderNodeParameterRef::PARAMETER_TYPE_INT;
				} else if (uint_parameter.is_valid()) {
					parameter_type = VisualShaderNodeParameterRef::PARAMETER_TYPE_UINT;
				} else if (boolean_parameter.is_valid()) {
					parameter_type = VisualShaderNodeParameterRef::PARAMETER_TYPE_BOOLEAN;
				} else if (vec2_parameter.is_valid()) {
					parameter_type = VisualShaderNodeParameterRef::PARAMETER_TYPE_VECTOR2;
				} else if (vec3_parameter.is_valid()) {
					parameter_type = VisualShaderNodeParameterRef::PARAMETER_TYPE_VECTOR3;
				} else if (vec4_parameter.is_valid()) {
					parameter_type = VisualShaderNodeParameterRef::PARAMETER_TYPE_VECTOR4;
				} else if (transform_parameter.is_valid()) {
					parameter_type = VisualShaderNodeParameterRef::PARAMETER_TYPE_TRANSFORM;
				} else if (color_parameter.is_valid()) {
					parameter_type = VisualShaderNodeParameterRef::PARAMETER_TYPE_COLOR;
				} else {
					parameter_type = VisualShaderNodeParameterRef::UNIFORM_TYPE_SAMPLER;
				}
				VisualShaderNodeParameterRef::add_parameter(visual_shader->get_rid(), parameter->get_parameter_name(), parameter_type);
			}
		}
	}
	if (in_update_refs) {
		graph_plugin->update_parameter_refs();
	}
}

void VisualShaderEditor::_update_parameter_refs(HashSet<String> &in_deleted_names) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	for (int i = 0; i < VisualShader::TYPE_MAX; i++) {
		VisualShader::Type type = VisualShader::Type(i);

		Vector<int> nodes = visual_shader->get_node_list(type);
		for (int j = 0; j < nodes.size(); j++) {
			if (j > 0) {
				Ref<VisualShaderNodeParameterRef> ref = visual_shader->get_node(type, nodes[j]);
				if (ref.is_valid()) {
					if (in_deleted_names.has(ref->get_parameter_name())) {
						undo_redo->add_do_method(ref.ptr(), "set_parameter_name", "[None]");
						undo_redo->add_undo_method(ref.ptr(), "set_parameter_name", ref->get_parameter_name());
						undo_redo->add_do_method(graph_plugin.ptr(), "update_node", VisualShader::Type(i), nodes[j]);
						undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", VisualShader::Type(i), nodes[j]);
					}
				}
			}
		}
	}
}

void VisualShaderEditor::_update_graph() {
	if (edited_shader_graph.is_null()) {
		return;
	}

	if (!is_inside_stage()) {
		return;
	}

	VisualShader::Type type = get_current_shader_type();

	graph->clear_connections();

	// Remove all nodes.
	for (int i = 0; i < graph->get_child_count(); i++) {
		if (Object::cast_to<GraphElement>(graph->get_child(i))) {
			Entity *node = graph->get_child(i);
			graph->remove_child(node);
			heap_delete(node);
			i--;
		}
	}

	List<ShaderGraph::Connection> node_connections;
	edited_shader_graph->get_node_connections(&node_connections);
	graph_plugin->set_connections(node_connections);

	Vector<int> nodes = edited_shader_graph->get_node_ids();

	// Set shader context on Input nodes inside groups.
	if (_is_editing_group()) {
		const Shader::Mode current_mode = _get_validation_shader_mode();
		for (int node_idx = 0; node_idx < nodes.size(); node_idx++) {
			Ref<VisualShaderNodeInput> input = edited_shader_graph->get_node(nodes[node_idx]);
			if (input.is_valid()) {
				input->set_shader_mode(current_mode);
				input->set_shader_type(VisualShader::TYPE_MAX);
			}
		}
	}

	_update_parameters(false);
	_update_varyings();

	graph_plugin->clear_links();
	graph_plugin->update_theme();

	for (int n_i = 0; n_i < nodes.size(); n_i++) {
		// Update frame related stuff later since we need to have all nodes in the graph.
		graph_plugin->add_node(type, nodes[n_i], false, false);
	}

	for (const ShaderGraph::Connection &E : node_connections) {
		int from = E.from_node;
		int from_idx = E.from_port;
		int to = E.to_node;
		int to_idx = E.to_port;

		graph->connect_node(itos(from), from_idx, itos(to), to_idx);
	}

	// Attach nodes to frames.
	for (int node_id : nodes) {
		Ref<VisualShaderNode> vsnode = edited_shader_graph->get_node(node_id);
		CONTINUE_IF_MSG(vsnode.is_null(), "Entity is null.");

		if (vsnode->get_frame() != -1) {
			int frame_name = vsnode->get_frame();
			graph->attach_graph_element_to_frame(itos(node_id), itos(frame_name));
		}
	}

	float graph_minimap_opacity = GET_EDITOR_SETTING("editors/visual_editors/minimap_opacity");
	graph->set_minimap_opacity(graph_minimap_opacity);
	float graph_lines_curvature = GET_EDITOR_SETTING("editors/visual_editors/lines_curvature");
	graph->set_connection_lines_curvature(graph_lines_curvature);

	exit_group_button->set_visible(!group_edit_stack.is_empty());
}

void VisualShaderEditor::_restore_editor_state() {
	const String id_string = _get_cache_id_string();

	const String offset_cache_key = _get_cache_key("offset");
	const String zoom_cache_key = _get_cache_key("zoom");
	const Vector2 saved_scroll_offset = vs_editor_cache->get_value(id_string, offset_cache_key, Vector2());
	const real_t saved_zoom = vs_editor_cache->get_value(id_string, zoom_cache_key, 1.0);

	// Setting the scroll offset needs to be further deferred because it requires min/max scroll offset to be final (as it gets clamped).
	member_callable(graph, &GraphEdit::set_zoom).call_deferred(saved_zoom);
	member_callable(graph, &GraphEdit::set_scroll_offset).call_deferred(saved_scroll_offset);

	shader_fully_loaded = true;
}

String VisualShaderEditor::_get_cache_id_string() const {
	// If a group is edited, try to use its UID.
	if (!group_edit_stack.is_empty()) {
		const Ref<VisualShaderGroup> &group = group_edit_stack.back()->get();
		const ResourceUID::ID group_uid = EditorFileSystem::get_singleton()->get_file_uid(group->get_path());
		if (group_uid != ResourceUID::INVALID_ID) {
			return ResourceUID::get_singleton()->id_to_text(group_uid);
		}
		// Group resource is probably embedded, fall through to VisualShader UID plus group scene unique id.
	}

	String id_string = visual_shader->get_path();
	const ResourceUID::ID vs_uid = EditorFileSystem::get_singleton()->get_file_uid(id_string);
	if (vs_uid != ResourceUID::INVALID_ID) {
		id_string = ResourceUID::get_singleton()->id_to_text(vs_uid);
	}

	if (!group_edit_stack.is_empty()) {
		id_string += ":" + group_edit_stack.back()->get()->get_scene_unique_id();
	}

	return id_string;
}

String VisualShaderEditor::_get_cache_key(const String &in_prop_name) const {
	if (!group_edit_stack.is_empty()) {
		return in_prop_name;
	}
	const int type = get_current_shader_type();
	return "type" + itos(type) + ":" + in_prop_name;
}

void VisualShaderEditor::_add_input_port(int in_node_arg, int in_port_arg, int in_port_type, const String &in_name_arg) {
	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNodeExpression> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Add Input Port"));
	undo_redo->add_do_method(node.ptr(), "add_input_port", in_port_arg, in_port_type, in_name_arg);
	undo_redo->add_undo_method(node.ptr(), "remove_input_port", in_port_arg);
	undo_redo->add_do_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->commit_action();
}

void VisualShaderEditor::_add_output_port(int in_node_arg, int in_port_arg, int in_port_type, const String &in_name_arg) {
	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNodeGroupBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Add Output Port"));
	undo_redo->add_do_method(node.ptr(), "add_output_port", in_port_arg, in_port_type, in_name_arg);
	undo_redo->add_undo_method(node.ptr(), "remove_output_port", in_port_arg);
	undo_redo->add_do_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->commit_action();
}

void VisualShaderEditor::_change_input_port_type(int in_type_arg, int in_node_arg, int in_port_arg) {
	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNodeGroupBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Change Input Port Type"));
	undo_redo->add_do_method(node.ptr(), "set_input_port_type", in_port_arg, in_type_arg);
	undo_redo->add_undo_method(node.ptr(), "set_input_port_type", in_port_arg, node->get_input_port_type(in_port_arg));
	undo_redo->add_do_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->commit_action();
}

void VisualShaderEditor::_change_output_port_type(int in_type_arg, int in_node_arg, int in_port_arg) {
	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNodeGroupBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Change Output Port Type"));
	undo_redo->add_do_method(node.ptr(), "set_output_port_type", in_port_arg, in_type_arg);
	undo_redo->add_undo_method(node.ptr(), "set_output_port_type", in_port_arg, node->get_output_port_type(in_port_arg));
	undo_redo->add_do_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->commit_action();
}

void VisualShaderEditor::_change_input_port_name(const String &in_text, Object *in_line_edit, int in_node_id, int in_port_id) {
	Ref<VisualShaderNodeGroupBase> node = edited_shader_graph->get_node(in_node_id);
	RETURN_IF(node.is_null());

	String prev_name = node->get_input_port_name(in_port_id);
	if (prev_name == in_text) {
		return;
	}

	LineEdit *line_edit = Object::cast_to<LineEdit>(in_line_edit);
	RETURN_IF_NULL(line_edit);

	String validated_name = edited_shader_graph->validate_port_name(in_text, node.ptr(), in_port_id, false);
	if (validated_name.is_empty() || prev_name == validated_name) {
		line_edit->set_text(node->get_input_port_name(in_port_id));
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Change Input Port Name"));
	undo_redo->add_do_method(node.ptr(), "set_input_port_name", in_port_id, validated_name);
	undo_redo->add_undo_method(node.ptr(), "set_input_port_name", in_port_id, node->get_input_port_name(in_port_id));
	undo_redo->commit_action();
}

void VisualShaderEditor::_change_output_port_name(const String &in_text, Object *in_line_edit, int in_node_id, int in_port_id) {
	Ref<VisualShaderNodeGroupBase> node = edited_shader_graph->get_node(in_node_id);
	RETURN_IF(node.is_null());

	String prev_name = node->get_output_port_name(in_port_id);
	if (prev_name == in_text) {
		return;
	}

	LineEdit *line_edit = Object::cast_to<LineEdit>(in_line_edit);
	RETURN_IF_NULL(line_edit);

	String validated_name = edited_shader_graph->validate_port_name(in_text, node.ptr(), in_port_id, true);
	if (validated_name.is_empty() || prev_name == validated_name) {
		line_edit->set_text(node->get_output_port_name(in_port_id));
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Change Output Port Name"));
	undo_redo->add_do_method(node.ptr(), "set_output_port_name", in_port_id, validated_name);
	undo_redo->add_undo_method(node.ptr(), "set_output_port_name", in_port_id, prev_name);
	undo_redo->commit_action();
}

void VisualShaderEditor::_expand_output_port(int in_node_arg, int in_port_arg, bool in_expand) {
	VisualShader::Type type = get_current_shader_type();

	Ref<VisualShaderNode> node = edited_shader_graph->get_node(in_node_arg);
	RETURN_IF(node.is_null());

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (in_expand) {
		_vs_create_action(TTR("Expand Output Port"));
	} else {
		_vs_create_action(TTR("Shrink Output Port"));
	}

	undo_redo->add_do_method(node.ptr(), "_set_output_port_expanded", in_port_arg, in_expand);
	undo_redo->add_undo_method(node.ptr(), "_set_output_port_expanded", in_port_arg, !in_expand);

	int type_size = 0;
	switch (node->get_output_port_type(in_port_arg)) {
		case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
			type_size = 2;
		} break;
		case VisualShaderNode::PORT_TYPE_VECTOR_3D: {
			type_size = 3;
		} break;
		case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
			type_size = 4;
		} break;
		default:
			break;
	}

	List<ShaderGraph::Connection> conns;
	edited_shader_graph->get_node_connections(&conns);

	for (const ShaderGraph::Connection &E : conns) {
		int cn_from_node = E.from_node;
		int cn_from_port = E.from_port;
		int cn_to_node = E.to_node;
		int cn_to_port = E.to_port;

		if (cn_from_node == in_node_arg) {
			if (in_expand) {
				if (cn_from_port > in_port_arg) { // reconnect ports after expanded ports
					undo_redo->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", cn_from_node, cn_from_port, cn_to_node, cn_to_port);
					undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes_forced", cn_from_node, cn_from_port, cn_to_node, cn_to_port);

					undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);
					undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);

					undo_redo->add_do_method(edited_shader_graph.ptr(), "connect_nodes_forced", cn_from_node, cn_from_port + type_size, cn_to_node, cn_to_port);
					undo_redo->add_undo_method(edited_shader_graph.ptr(), "disconnect_nodes", cn_from_node, cn_from_port + type_size, cn_to_node, cn_to_port);

					undo_redo->add_do_method(graph_plugin.ptr(), "connect_nodes", type, cn_from_node, cn_from_port + type_size, cn_to_node, cn_to_port);
					undo_redo->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", type, cn_from_node, cn_from_port + type_size, cn_to_node, cn_to_port);
				}
			} else {
				if (cn_from_port > in_port_arg + type_size) { // reconnect ports after expanded ports
					undo_redo->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", cn_from_node, cn_from_port, cn_to_node, cn_to_port);
					undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes_forced", cn_from_node, cn_from_port, cn_to_node, cn_to_port);

					undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);
					undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);

					undo_redo->add_do_method(edited_shader_graph.ptr(), "connect_nodes", cn_from_node, cn_from_port - type_size, cn_to_node, cn_to_port);
					undo_redo->add_undo_method(edited_shader_graph.ptr(), "disconnect_nodes", cn_from_node, cn_from_port - type_size, cn_to_node, cn_to_port);

					undo_redo->add_do_method(graph_plugin.ptr(), "connect_nodes", type, cn_from_node, cn_from_port - type_size, cn_to_node, cn_to_port);
					undo_redo->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", type, cn_from_node, cn_from_port - type_size, cn_to_node, cn_to_port);
				} else if (cn_from_port > in_port_arg) { // disconnect component ports
					undo_redo->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", cn_from_node, cn_from_port, cn_to_node, cn_to_port);
					undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes_forced", cn_from_node, cn_from_port, cn_to_node, cn_to_port);

					undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);
					undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);
				}
			}
		}
	}

	int preview_port = node->get_output_port_for_preview();
	if (in_expand) {
		if (preview_port > in_port_arg) {
			undo_redo->add_do_method(node.ptr(), "set_output_port_for_preview", preview_port + type_size);
			undo_redo->add_undo_method(node.ptr(), "set_output_port_for_preview", preview_port);
		}
	} else {
		if (preview_port > in_port_arg + type_size) {
			undo_redo->add_do_method(node.ptr(), "set_output_port_for_preview", preview_port - type_size);
			undo_redo->add_undo_method(node.ptr(), "set_output_port_for_preview", preview_port);
		}
	}

	undo_redo->add_do_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->commit_action();
}

void VisualShaderEditor::_remove_input_port(int in_node_arg, int in_port_arg) {
	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNodeGroupBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Remove Input Port"));

	List<ShaderGraph::Connection> conns;
	edited_shader_graph->get_node_connections(&conns);
	for (const ShaderGraph::Connection &E : conns) {
		int cn_from_node = E.from_node;
		int cn_from_port = E.from_port;
		int cn_to_node = E.to_node;
		int cn_to_port = E.to_port;

		if (cn_to_node == in_node_arg) {
			if (cn_to_port == in_port_arg) {
				undo_redo->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", cn_from_node, cn_from_port, cn_to_node, cn_to_port);
				undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes_forced", cn_from_node, cn_from_port, cn_to_node, cn_to_port);

				undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);
				undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);
			} else if (cn_to_port > in_port_arg) {
				undo_redo->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", cn_from_node, cn_from_port, cn_to_node, cn_to_port);
				undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes_forced", cn_from_node, cn_from_port, cn_to_node, cn_to_port);

				undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);
				undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);

				undo_redo->add_do_method(edited_shader_graph.ptr(), "connect_nodes_forced", cn_from_node, cn_from_port, cn_to_node, cn_to_port - 1);
				undo_redo->add_undo_method(edited_shader_graph.ptr(), "disconnect_nodes", cn_from_node, cn_from_port, cn_to_node, cn_to_port - 1);

				undo_redo->add_do_method(graph_plugin.ptr(), "connect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port - 1);
				undo_redo->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port - 1);
			}
		}
	}

	undo_redo->add_do_method(node.ptr(), "remove_input_port", in_port_arg);
	undo_redo->add_undo_method(node.ptr(), "add_input_port", in_port_arg, (int)node->get_input_port_type(in_port_arg), node->get_input_port_name(in_port_arg));

	undo_redo->add_do_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", type, in_node_arg);

	undo_redo->commit_action();
}

void VisualShaderEditor::_remove_output_port(int in_node_arg, int in_port_arg) {
	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNodeGroupBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Remove Output Port"));

	List<ShaderGraph::Connection> conns;
	edited_shader_graph->get_node_connections(&conns);
	for (const ShaderGraph::Connection &E : conns) {
		int cn_from_node = E.from_node;
		int cn_from_port = E.from_port;
		int cn_to_node = E.to_node;
		int cn_to_port = E.to_port;

		if (cn_from_node == in_node_arg) {
			if (cn_from_port == in_port_arg) {
				undo_redo->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", cn_from_node, cn_from_port, cn_to_node, cn_to_port);
				undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes_forced", cn_from_node, cn_from_port, cn_to_node, cn_to_port);

				undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);
				undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);
			} else if (cn_from_port > in_port_arg) {
				undo_redo->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", cn_from_node, cn_from_port, cn_to_node, cn_to_port);
				undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes_forced", cn_from_node, cn_from_port, cn_to_node, cn_to_port);

				undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);
				undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);

				undo_redo->add_do_method(edited_shader_graph.ptr(), "connect_nodes_forced", cn_from_node, cn_from_port - 1, cn_to_node, cn_to_port);
				undo_redo->add_undo_method(edited_shader_graph.ptr(), "disconnect_nodes", cn_from_node, cn_from_port - 1, cn_to_node, cn_to_port);

				undo_redo->add_do_method(graph_plugin.ptr(), "connect_nodes", type, cn_from_node, cn_from_port - 1, cn_to_node, cn_to_port);
				undo_redo->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", type, cn_from_node, cn_from_port - 1, cn_to_node, cn_to_port);
			}
		}
	}

	int preview_port = node->get_output_port_for_preview();
	if (preview_port != -1) {
		if (preview_port == in_port_arg) {
			undo_redo->add_do_method(node.ptr(), "set_output_port_for_preview", -1);
			undo_redo->add_undo_method(node.ptr(), "set_output_port_for_preview", preview_port);
		} else if (preview_port > in_port_arg) {
			undo_redo->add_do_method(node.ptr(), "set_output_port_for_preview", preview_port - 1);
			undo_redo->add_undo_method(node.ptr(), "set_output_port_for_preview", preview_port);
		}
	}

	undo_redo->add_do_method(node.ptr(), "remove_output_port", in_port_arg);
	undo_redo->add_undo_method(node.ptr(), "add_output_port", in_port_arg, (int)node->get_output_port_type(in_port_arg), node->get_output_port_name(in_port_arg));

	undo_redo->add_do_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", type, in_node_arg);

	undo_redo->commit_action();
}

void VisualShaderEditor::_expression_focus_out(Object *in_code_edit, int in_node_arg) {
	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNodeExpression> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	CodeEdit *expression_box = Object::cast_to<CodeEdit>(in_code_edit);

	if (node->get_expression() == expression_box->get_text()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Set VisualShader Expression"));
	undo_redo->add_do_method(node.ptr(), "set_expression", expression_box->get_text());
	undo_redo->add_undo_method(node.ptr(), "set_expression", node->get_expression());
	undo_redo->add_do_method(graph_plugin.ptr(), "set_expression", type, in_node_arg, expression_box->get_text());
	undo_redo->add_undo_method(graph_plugin.ptr(), "set_expression", type, in_node_arg, node->get_expression());
	undo_redo->commit_action();
}

void VisualShaderEditor::_set_node_size(int in_type_arg, int in_node_arg, const Vector2 &in_size_arg) {
	VisualShader::Type type = VisualShader::Type(in_type_arg);
	Ref<VisualShaderNodeResizableBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	Size2 size = in_size_arg;
	if (!node->is_allow_v_resize()) {
		size.y = 0;
	}

	node->set_size(size);

	if (get_current_shader_type() == type) {
		Ref<VisualShaderNodeExpression> expression_node = Object::cast_to<VisualShaderNodeExpression>(node.ptr());
		Control *text_box = nullptr;
		if (expression_node.is_valid()) {
			text_box = expression_node->is_ctrl_pressed(0);
			if (text_box) {
				text_box->set_custom_minimum_size(Size2(0, 0));
			}
		}

		GraphElement *graph_element = nullptr;
		Entity *node2 = graph->get_entity(itos(in_node_arg));
		graph_element = Object::cast_to<GraphElement>(node2);
		if (!graph_element) {
			return;
		}

		graph_element->set_size(size);
	}

	// Update all parent frames.
	graph_plugin->update_frames(type, in_node_arg);
}

// Called once after the node was resized.
void VisualShaderEditor::_node_resized(const Vector2 &in_new_size, int in_type_arg, int in_node_arg) {
	Ref<VisualShaderNodeResizableBase> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	GraphElement *graph_element = Object::cast_to<GraphElement>(graph->get_entity(itos(in_node_arg)));
	if (!graph_element) {
		return;
	}

	Size2 size = graph_element->get_size();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Resize VisualShader Node"));
	undo_redo->add_do_method(this, "_set_node_size", in_type_arg, in_node_arg, size);
	undo_redo->add_undo_method(this, "_set_node_size", in_type_arg, in_node_arg, node->get_size());
	undo_redo->commit_action();
}

void VisualShaderEditor::_preview_select_port(int in_node_arg, int in_port_arg) {
	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNode> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}
	int prev_port = node->get_output_port_for_preview();
	if (node->get_output_port_for_preview() == in_port_arg) {
		in_port_arg = -1; //toggle it
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(in_port_arg == -1 ? TTR("Hide Port Preview") : TTR("Show Port Preview"));
	undo_redo->add_do_method(node.ptr(), "set_output_port_for_preview", in_port_arg);
	undo_redo->add_undo_method(node.ptr(), "set_output_port_for_preview", prev_port);
	undo_redo->add_do_method(graph_plugin.ptr(), "update_node", (int)type, in_node_arg);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", (int)type, in_node_arg);
	undo_redo->commit_action();
}

void VisualShaderEditor::_frame_title_popup_show(const Point2 &in_position, int in_node_id) {
	Ref<VisualShaderNodeFrame> node = edited_shader_graph->get_node(in_node_id);
	if (node.is_null()) {
		return;
	}
	frame_title_change_edit->set_text(node->get_title());
	frame_title_change_popup->set_meta("id", in_node_id);
	frame_title_change_popup->set_position(in_position);
	frame_title_change_popup->popup();

	// Select current text.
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

void VisualShaderEditor::_frame_title_popup_hide() {
	int node_id = (int)frame_title_change_popup->get_meta("id", -1);
	RETURN_IF(node_id == -1);

	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNodeFrame> node = edited_shader_graph->get_node(node_id);

	RETURN_IF(node.is_null());

	if (node->get_title() == frame_title_change_edit->get_text()) {
		return; // nothing changed - ignored
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Set Frame Title"));
	undo_redo->add_do_method(node.ptr(), "set_title", frame_title_change_edit->get_text());
	undo_redo->add_undo_method(node.ptr(), "set_title", node->get_title());
	undo_redo->add_do_method(graph_plugin.ptr(), "update_node", (int)type, node_id);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", (int)type, node_id);
	undo_redo->commit_action();
}

void VisualShaderEditor::_frame_color_enabled_changed(int in_node_id) {
	int item_index = popup_menu->get_item_index(int(NodeMenuOptions::ENABLE_FRAME_COLOR));

	// The new state.
	bool tint_color_enabled = !popup_menu->is_item_checked(item_index);

	popup_menu->set_item_checked(item_index, tint_color_enabled);
	int frame_color_item_idx = popup_menu->get_item_index(int(NodeMenuOptions::SET_FRAME_COLOR));
	if (tint_color_enabled && frame_color_item_idx == -1) {
		popup_menu->add_item(TTR("Set Tint Color"), int(NodeMenuOptions::SET_FRAME_COLOR));
	} else if (!tint_color_enabled && frame_color_item_idx != -1) {
		popup_menu->remove_item(frame_color_item_idx);
	}

	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNodeFrame> node = edited_shader_graph->get_node(in_node_id);

	RETURN_IF(node.is_null());

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Toggle Frame Color"));
	undo_redo->add_do_method(node.ptr(), "set_tint_color_enabled", tint_color_enabled);
	undo_redo->add_undo_method(node.ptr(), "set_tint_color_enabled", node->is_tint_color_enabled());
	undo_redo->add_do_method(graph_plugin.ptr(), "set_frame_color_enabled", (int)type, in_node_id, tint_color_enabled);
	undo_redo->add_undo_method(graph_plugin.ptr(), "set_frame_color_enabled", (int)type, in_node_id, node->is_tint_color_enabled());
	undo_redo->commit_action();
}

void VisualShaderEditor::_frame_color_popup_show(const Point2 &in_position, int in_node_id) {
	Ref<VisualShaderNodeFrame> node = edited_shader_graph->get_node(in_node_id);
	if (node.is_null()) {
		return;
	}
	frame_tint_color_picker->set_pick_color(node->get_tint_color());
	frame_tint_color_pick_popup->set_meta("id", in_node_id);
	frame_tint_color_pick_popup->set_position(in_position);
	frame_tint_color_pick_popup->popup();
}

void VisualShaderEditor::_frame_color_confirm() {
	frame_tint_color_pick_popup->hide();
}

void VisualShaderEditor::_frame_color_changed(const Color &in_color) {
	RETURN_IF(!frame_tint_color_pick_popup->has_meta("id"));
	int node_id = (int)frame_tint_color_pick_popup->get_meta("id");

	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNodeFrame> node = edited_shader_graph->get_node(node_id);
	RETURN_IF(node.is_null());
	node->set_tint_color(in_color);
	graph_plugin->set_frame_color(type, node_id, in_color);
}

void VisualShaderEditor::_frame_color_popup_hide() {
	RETURN_IF(!frame_tint_color_pick_popup->has_meta("id"));
	int node_id = (int)frame_tint_color_pick_popup->get_meta("id");

	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNodeFrame> node = edited_shader_graph->get_node(node_id);
	RETURN_IF(node.is_null());

	if (node->get_tint_color() == frame_tint_color_picker->get_pick_color()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Set Frame Color"));
	undo_redo->add_do_method(node.ptr(), "set_tint_color", frame_tint_color_picker->get_pick_color());
	undo_redo->add_undo_method(node.ptr(), "set_tint_color", node->get_tint_color());
	undo_redo->add_do_method(graph_plugin.ptr(), "set_frame_color", (int)type, node_id, frame_tint_color_picker->get_pick_color());
	undo_redo->add_undo_method(graph_plugin.ptr(), "set_frame_color", (int)type, node_id, node->get_tint_color());
	undo_redo->commit_action();
}

void VisualShaderEditor::_frame_autoshrink_enabled_changed(int in_node_id) {
	int item_index = popup_menu->get_item_index(int(NodeMenuOptions::ENABLE_FRAME_AUTOSHRINK));

	bool autoshrink_enabled = popup_menu->is_item_checked(item_index);

	popup_menu->set_item_checked(item_index, !autoshrink_enabled);

	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNodeFrame> node = edited_shader_graph->get_node(in_node_id);

	RETURN_IF(node.is_null());

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Toggle Auto Shrink"));
	undo_redo->add_do_method(node.ptr(), "set_autoshrink_enabled", !autoshrink_enabled);
	undo_redo->add_undo_method(node.ptr(), "set_autoshrink_enabled", autoshrink_enabled);
	undo_redo->add_do_method(graph_plugin.ptr(), "set_frame_autoshrink_enabled", (int)type, in_node_id, !autoshrink_enabled);
	undo_redo->add_undo_method(graph_plugin.ptr(), "set_frame_autoshrink_enabled", (int)type, in_node_id, autoshrink_enabled);
	undo_redo->commit_action();

	popup_menu->hide();
}

void VisualShaderEditor::_parameter_line_edit_changed(const String &in_text, int in_node_id) {
	VisualShader::Type type = get_current_shader_type();

	Ref<VisualShaderNodeParameter> node = visual_shader->get_node(type, in_node_id);
	RETURN_IF(node.is_null());

	String validated_name = visual_shader->validate_parameter_name(in_text, node);

	if (validated_name == node->get_parameter_name()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Set Parameter Name"));
	undo_redo->add_do_method(node.ptr(), "set_parameter_name", validated_name);
	undo_redo->add_undo_method(node.ptr(), "set_parameter_name", node->get_parameter_name());
	undo_redo->add_do_method(graph_plugin.ptr(), "set_parameter_name", type, in_node_id, validated_name);
	undo_redo->add_undo_method(graph_plugin.ptr(), "set_parameter_name", type, in_node_id, node->get_parameter_name());
	undo_redo->add_do_method(graph_plugin.ptr(), "update_node_deferred", type, in_node_id);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node_deferred", type, in_node_id);

	undo_redo->add_do_method(this, "_update_parameters", true);
	undo_redo->add_undo_method(this, "_update_parameters", true);

	HashSet<String> changed_names;
	changed_names.insert(node->get_parameter_name());
	_update_parameter_refs(changed_names);

	undo_redo->commit_action();
}

void VisualShaderEditor::_parameter_line_edit_focus_out(Object *line_edit, int in_node_id) {
	_parameter_line_edit_changed(Object::cast_to<LineEdit>(line_edit)->get_text(), in_node_id);
}

void VisualShaderEditor::_port_name_focus_out(Object *line_edit, int in_node_id, int in_port_id, bool in_output) {
	if (!in_output) {
		_change_input_port_name(Object::cast_to<LineEdit>(line_edit)->get_text(), line_edit, in_node_id, in_port_id);
	} else {
		_change_output_port_name(Object::cast_to<LineEdit>(line_edit)->get_text(), line_edit, in_node_id, in_port_id);
	}
}

void VisualShaderEditor::_port_edited(const StringName &in_property, const Variant &in_value, const String &in_field, bool in_changing) {
	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNode> vsn = edited_shader_graph->get_node(editing_node);
	RETURN_IF(vsn.is_null());

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Set Input Default Port"));

	Ref<VisualShaderNodeCustom> custom = Object::cast_to<VisualShaderNodeCustom>(vsn.ptr());
	if (custom.is_valid()) {
		undo_redo->add_do_method(custom.ptr(), "_set_input_port_default_value", editing_port, in_value);
		undo_redo->add_undo_method(custom.ptr(), "_set_input_port_default_value", editing_port, vsn->get_input_port_default_value(editing_port));
	} else {
		undo_redo->add_do_method(vsn.ptr(), "set_input_port_default_value", editing_port, in_value);
		undo_redo->add_undo_method(vsn.ptr(), "set_input_port_default_value", editing_port, vsn->get_input_port_default_value(editing_port));
	}
	undo_redo->add_do_method(graph_plugin.ptr(), "set_input_port_default_value", type, editing_node, editing_port, in_value);
	undo_redo->add_undo_method(graph_plugin.ptr(), "set_input_port_default_value", type, editing_node, editing_port, vsn->get_input_port_default_value(editing_port));
	undo_redo->commit_action();
}

void VisualShaderEditor::_edit_port_default_input(Object *in_button, int in_node_arg, int in_port_arg) {
	Ref<VisualShaderNode> vs_node = edited_shader_graph->get_node(in_node_arg);
	Variant value = vs_node->get_input_port_default_value(in_port_arg);

	edited_property_holder->set_edited_property(value);
	editing_node = in_node_arg;
	editing_port = in_port_arg;

	if (property_editor) {
		property_editor->disconnect("property_changed", member_callable(this, &VisualShaderEditor::_port_edited));
		property_editor_popup->remove_child(property_editor);
	}

	// TODO: Define these properties with actual PropertyInfo and feed it to the property editor widget.
	property_editor = EditorInspector::instantiate_property_editor(edited_property_holder.ptr(), value.get_type(), "edited_property", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE, true);
	RETURN_IF_NULL_MSG(property_editor, "Failed to create property editor for type: " + Variant::get_type_name(value.get_type()));
	property_editor->set_deferred_drag_mode_enabled();

	// Determine the best size for the popup based on the property type.
	// This is done here, since the property editors are also used in the inspector where they have different layout requirements, so we can't just change their default minimum size.
	Size2 popup_pref_size;
	switch (value.get_type()) {
		case Variant::VECTOR3:
		case Variant::BASIS:
			popup_pref_size.width = 320;
			break;
		case Variant::VECTOR4:
		case Variant::PLANE:
		case Variant::TRANSFORM2D:
		case Variant::TRANSFORM3D:
		case Variant::PROJECTION:
			popup_pref_size.width = 480;
			break;
		default:
			popup_pref_size.width = 180;
			break;
	}
	property_editor_popup->set_min_size(popup_pref_size * EDSCALE);

	property_editor->set_object_and_property(edited_property_holder.ptr(), "edited_property");
	property_editor->update_property();
	property_editor->set_name_split_ratio(0);
	property_editor_popup->add_child(property_editor);

	property_editor->connect("property_changed", member_callable(this, &VisualShaderEditor::_port_edited));

	Button *button = Object::cast_to<Button>(in_button);
	if (button) {
		property_editor_popup->set_position(button->get_screen_position() + Vector2(0, button->get_size().height) * graph->get_zoom());
	}
	property_editor_popup->reset_size();
	if (button) {
		property_editor_popup->popup();
	} else {
		property_editor_popup->popup_centered_ratio();
	}
	property_editor->select(0); // Focus the first focusable control.
}

void VisualShaderEditor::_set_custom_node_option(int in_index, int in_node_arg, int in_op) {
	VisualShader::Type type = get_current_shader_type();
	Ref<VisualShaderNodeCustom> node = edited_shader_graph->get_node(in_node_arg);
	if (node.is_null()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Set Custom Node Option"));
	undo_redo->add_do_method(node.ptr(), "_set_option_index", in_op, in_index);
	undo_redo->add_undo_method(node.ptr(), "_set_option_index", in_op, node->get_option_index(in_op));
	undo_redo->add_do_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", type, in_node_arg);
	undo_redo->commit_action();
}

void VisualShaderEditor::_setup_node(VisualShaderNode *in_node_arg, const Vector<Variant> &in_ops) {
	// INPUT
	{
		VisualShaderNodeInput *input = Object::cast_to<VisualShaderNodeInput>(in_node_arg);

		if (input) {
			RETURN_IF(!in_ops[0].is_string());
			input->set_input_name((String)in_ops[0]);
			return;
		}
	}

	// FLOAT_CONST
	{
		VisualShaderNodeFloatConstant *float_const = Object::cast_to<VisualShaderNodeFloatConstant>(in_node_arg);

		if (float_const) {
			RETURN_IF(in_ops[0].get_type() != Variant::FLOAT);
			float_const->set_constant((float)in_ops[0]);
			return;
		}
	}

	// FLOAT_OP
	{
		VisualShaderNodeFloatOp *float_op = Object::cast_to<VisualShaderNodeFloatOp>(in_node_arg);

		if (float_op) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			float_op->set_operator((VisualShaderNodeFloatOp::Operator)(int)in_ops[0]);
			return;
		}
	}

	// FLOAT_FUNC
	{
		VisualShaderNodeFloatFunc *float_func = Object::cast_to<VisualShaderNodeFloatFunc>(in_node_arg);

		if (float_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			float_func->set_function((VisualShaderNodeFloatFunc::Function)(int)in_ops[0]);
			return;
		}
	}

	// VECTOR_OP
	{
		VisualShaderNodeVectorOp *vec_op = Object::cast_to<VisualShaderNodeVectorOp>(in_node_arg);

		if (vec_op) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			RETURN_IF(in_ops[1].get_type() != Variant::INT);
			vec_op->set_operator((VisualShaderNodeVectorOp::Operator)(int)in_ops[0]);
			vec_op->set_op_type((VisualShaderNodeVectorOp::OpType)(int)in_ops[1]);
			return;
		}
	}

	// VECTOR_FUNC
	{
		VisualShaderNodeVectorFunc *vec_func = Object::cast_to<VisualShaderNodeVectorFunc>(in_node_arg);

		if (vec_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			RETURN_IF(in_ops[1].get_type() != Variant::INT);
			vec_func->set_function((VisualShaderNodeVectorFunc::Function)(int)in_ops[0]);
			vec_func->set_op_type((VisualShaderNodeVectorFunc::OpType)(int)in_ops[1]);
			return;
		}
	}

	// COLOR_OP
	{
		VisualShaderNodeColorOp *color_op = Object::cast_to<VisualShaderNodeColorOp>(in_node_arg);

		if (color_op) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			color_op->set_operator((VisualShaderNodeColorOp::Operator)(int)in_ops[0]);
			return;
		}
	}

	// COLOR_FUNC
	{
		VisualShaderNodeColorFunc *color_func = Object::cast_to<VisualShaderNodeColorFunc>(in_node_arg);

		if (color_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			color_func->set_function((VisualShaderNodeColorFunc::Function)(int)in_ops[0]);
			return;
		}
	}

	// INT_OP
	{
		VisualShaderNodeIntOp *int_op = Object::cast_to<VisualShaderNodeIntOp>(in_node_arg);

		if (int_op) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			int_op->set_operator((VisualShaderNodeIntOp::Operator)(int)in_ops[0]);
			return;
		}
	}

	// INT_FUNC
	{
		VisualShaderNodeIntFunc *int_func = Object::cast_to<VisualShaderNodeIntFunc>(in_node_arg);

		if (int_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			int_func->set_function((VisualShaderNodeIntFunc::Function)(int)in_ops[0]);
			return;
		}
	}

	// UINT_OP
	{
		VisualShaderNodeUIntOp *uint_op = Object::cast_to<VisualShaderNodeUIntOp>(in_node_arg);

		if (uint_op) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			uint_op->set_operator((VisualShaderNodeUIntOp::Operator)(int)in_ops[0]);
			return;
		}
	}

	// UINT_FUNC
	{
		VisualShaderNodeUIntFunc *uint_func = Object::cast_to<VisualShaderNodeUIntFunc>(in_node_arg);

		if (uint_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			uint_func->set_function((VisualShaderNodeUIntFunc::Function)(int)in_ops[0]);
			return;
		}
	}

	// TRANSFORM_OP
	{
		VisualShaderNodeTransformOp *mat_op = Object::cast_to<VisualShaderNodeTransformOp>(in_node_arg);

		if (mat_op) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			mat_op->set_operator((VisualShaderNodeTransformOp::Operator)(int)in_ops[0]);
			return;
		}
	}

	// TRANSFORM_FUNC
	{
		VisualShaderNodeTransformFunc *mat_func = Object::cast_to<VisualShaderNodeTransformFunc>(in_node_arg);

		if (mat_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			mat_func->set_function((VisualShaderNodeTransformFunc::Function)(int)in_ops[0]);
			return;
		}
	}

	// VECTOR_COMPOSE
	{
		VisualShaderNodeVectorCompose *vec_compose = Object::cast_to<VisualShaderNodeVectorCompose>(in_node_arg);

		if (vec_compose) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			vec_compose->set_op_type((VisualShaderNodeVectorCompose::OpType)(int)in_ops[0]);
			return;
		}
	}

	// VECTOR_DECOMPOSE
	{
		VisualShaderNodeVectorDecompose *vec_decompose = Object::cast_to<VisualShaderNodeVectorDecompose>(in_node_arg);

		if (vec_decompose) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			vec_decompose->set_op_type((VisualShaderNodeVectorDecompose::OpType)(int)in_ops[0]);
			return;
		}
	}

	// UV_FUNC
	{
		VisualShaderNodeUVFunc *uv_func = Object::cast_to<VisualShaderNodeUVFunc>(in_node_arg);

		if (uv_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			uv_func->set_function((VisualShaderNodeUVFunc::Function)(int)in_ops[0]);
			return;
		}
	}

	// IS
	{
		VisualShaderNodeIs *is = Object::cast_to<VisualShaderNodeIs>(in_node_arg);

		if (is) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			is->set_function((VisualShaderNodeIs::Function)(int)in_ops[0]);
			return;
		}
	}

	// COMPARE
	{
		VisualShaderNodeCompare *cmp = Object::cast_to<VisualShaderNodeCompare>(in_node_arg);

		if (cmp) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			cmp->set_function((VisualShaderNodeCompare::Function)(int)in_ops[0]);
			return;
		}
	}

	// DISTANCE
	{
		VisualShaderNodeVectorDistance *dist = Object::cast_to<VisualShaderNodeVectorDistance>(in_node_arg);

		if (dist) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			dist->set_op_type((VisualShaderNodeVectorDistance::OpType)(int)in_ops[0]);
			return;
		}
	}

	// DERIVATIVE
	{
		VisualShaderNodeDerivativeFunc *der_func = Object::cast_to<VisualShaderNodeDerivativeFunc>(in_node_arg);

		if (der_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			RETURN_IF(in_ops[1].get_type() != Variant::INT);
			der_func->set_function((VisualShaderNodeDerivativeFunc::Function)(int)in_ops[0]);
			der_func->set_op_type((VisualShaderNodeDerivativeFunc::OpType)(int)in_ops[1]);
			return;
		}
	}

	// MIX
	{
		VisualShaderNodeMix *mix = Object::cast_to<VisualShaderNodeMix>(in_node_arg);

		if (mix) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			mix->set_op_type((VisualShaderNodeMix::OpType)(int)in_ops[0]);
			return;
		}
	}

	// CLAMP
	{
		VisualShaderNodeClamp *clamp_func = Object::cast_to<VisualShaderNodeClamp>(in_node_arg);

		if (clamp_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			clamp_func->set_op_type((VisualShaderNodeClamp::OpType)(int)in_ops[0]);
			return;
		}
	}

	// SWITCH
	{
		VisualShaderNodeSwitch *switch_func = Object::cast_to<VisualShaderNodeSwitch>(in_node_arg);

		if (switch_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			switch_func->set_op_type((VisualShaderNodeSwitch::OpType)(int)in_ops[0]);
			return;
		}
	}

	// FACEFORWARD
	{
		VisualShaderNodeFaceForward *face_forward = Object::cast_to<VisualShaderNodeFaceForward>(in_node_arg);
		if (face_forward) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			face_forward->set_op_type((VisualShaderNodeFaceForward::OpType)(int)in_ops[0]);
			return;
		}
	}

	// LENGTH
	{
		VisualShaderNodeVectorLen *length = Object::cast_to<VisualShaderNodeVectorLen>(in_node_arg);
		if (length) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			length->set_op_type((VisualShaderNodeVectorLen::OpType)(int)in_ops[0]);
			return;
		}
	}

	// SMOOTHSTEP
	{
		VisualShaderNodeSmoothStep *smooth_step_func = Object::cast_to<VisualShaderNodeSmoothStep>(in_node_arg);

		if (smooth_step_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			smooth_step_func->set_op_type((VisualShaderNodeSmoothStep::OpType)(int)in_ops[0]);
			return;
		}
	}

	// STEP
	{
		VisualShaderNodeStep *step_func = Object::cast_to<VisualShaderNodeStep>(in_node_arg);

		if (step_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			step_func->set_op_type((VisualShaderNodeStep::OpType)(int)in_ops[0]);
			return;
		}
	}

	// MULTIPLY_ADD
	{
		VisualShaderNodeMultiplyAdd *fma_func = Object::cast_to<VisualShaderNodeMultiplyAdd>(in_node_arg);

		if (fma_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			fma_func->set_op_type((VisualShaderNodeMultiplyAdd::OpType)(int)in_ops[0]);
		}
	}

	// REMAP
	{
		VisualShaderNodeRemap *remap_func = Object::cast_to<VisualShaderNodeRemap>(in_node_arg);

		if (remap_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			remap_func->set_op_type((VisualShaderNodeRemap::OpType)(int)in_ops[0]);
		}
	}

	// REFRACT
	{
		VisualShaderNodeVectorRefract *refract = Object::cast_to<VisualShaderNodeVectorRefract>(in_node_arg);

		if (refract) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			refract->set_op_type((VisualShaderNodeVectorRefract::OpType)(int)in_ops[0]);
			return;
		}
	}
}

void VisualShaderEditor::_add_varying(const String &in_name_arg, VisualShader::VaryingMode in_mode, VisualShader::VaryingType in_type_arg) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(vformat(TTR("Add Varying to Visual Shader: %s"), in_name_arg));

	undo_redo->add_do_method(visual_shader.ptr(), "add_varying", in_name_arg, in_mode, in_type_arg);
	undo_redo->add_undo_method(visual_shader.ptr(), "remove_varying", in_name_arg);

	undo_redo->add_do_method(this, "_update_varyings");
	undo_redo->add_undo_method(this, "_update_varyings");

	for (int i = 0; i <= VisualShader::TYPE_LIGHT; i++) {
		if (in_mode == VisualShader::VARYING_MODE_FRAG_TO_LIGHT && i == 0) {
			continue;
		}

		VisualShader::Type type = VisualShader::Type(i);
		Vector<int> nodes = edited_shader_graph->get_node_ids();

		for (int j = 0; j < nodes.size(); j++) {
			int node_id = nodes[j];
			Ref<VisualShaderNode> vsnode = visual_shader->get_node(type, node_id);
			Ref<VisualShaderNodeVarying> var = vsnode;

			if (var.is_valid()) {
				undo_redo->add_do_method(graph_plugin.ptr(), "update_node", type, node_id);
				undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", type, node_id);
			}
		}
	}

	undo_redo->add_do_method(this, "_update_varying_tree");
	undo_redo->add_undo_method(this, "_update_varying_tree");
	undo_redo->commit_action();
}

void VisualShaderEditor::_remove_varying(const String &in_name_arg) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(vformat(TTR("Remove Varying from Visual Shader: %s"), in_name_arg));

	VisualShader::VaryingMode var_mode = visual_shader->get_varying_mode(in_name_arg);

	undo_redo->add_do_method(visual_shader.ptr(), "remove_varying", in_name_arg);
	undo_redo->add_undo_method(visual_shader.ptr(), "add_varying", in_name_arg, var_mode, visual_shader->get_varying_type(in_name_arg));

	undo_redo->add_do_method(this, "_update_varyings");
	undo_redo->add_undo_method(this, "_update_varyings");

	for (int i = 0; i <= VisualShader::TYPE_LIGHT; i++) {
		if (var_mode == VisualShader::VARYING_MODE_FRAG_TO_LIGHT && i == 0) {
			continue;
		}

		VisualShader::Type type = VisualShader::Type(i);
		Vector<int> nodes = visual_shader->get_node_list(type);

		for (int j = 0; j < nodes.size(); j++) {
			int node_id = nodes[j];
			Ref<VisualShaderNode> vsnode = visual_shader->get_node(type, node_id);
			Ref<VisualShaderNodeVarying> var = vsnode;

			if (var.is_valid()) {
				String var_name = var->get_varying_name();

				if (var_name == in_name_arg) {
					undo_redo->add_do_method(var.ptr(), "set_varying_name", "[None]");
					undo_redo->add_undo_method(var.ptr(), "set_varying_name", var_name);
					undo_redo->add_do_method(var.ptr(), "set_varying_type", VisualShader::VARYING_TYPE_FLOAT);
					undo_redo->add_undo_method(var.ptr(), "set_varying_type", var->get_varying_type());
				}
				undo_redo->add_do_method(graph_plugin.ptr(), "update_node", type, node_id);
				undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", type, node_id);
			}
		}

		List<ShaderGraph::Connection> node_connections;
		visual_shader->get_node_connections(type, &node_connections);

		for (ShaderGraph::Connection &E : node_connections) {
			Ref<VisualShaderNodeVaryingGetter> var_getter = Object::cast_to<VisualShaderNodeVaryingGetter>(visual_shader->get_node(type, E.from_node).ptr());
			if (var_getter.is_valid() && E.from_port > 0) {
				undo_redo->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", E.from_node, E.from_port, E.to_node, E.to_port);
				undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes", E.from_node, E.from_port, E.to_node, E.to_port);
				undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
				undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
			}
			Ref<VisualShaderNodeVaryingSetter> var_setter = Object::cast_to<VisualShaderNodeVaryingSetter>(visual_shader->get_node(type, E.to_node).ptr());
			if (var_setter.is_valid() && E.to_port > 0) {
				undo_redo->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", E.from_node, E.from_port, E.to_node, E.to_port);
				undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes", E.from_node, E.from_port, E.to_node, E.to_port);
				undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
				undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
			}
		}
	}

	undo_redo->add_do_method(this, "_update_varying_tree");
	undo_redo->add_undo_method(this, "_update_varying_tree");
	undo_redo->commit_action();
}

void VisualShaderEditor::_update_varyings() {
	VisualShaderNodeVarying::clear_varyings(visual_shader->get_rid());

	for (int i = 0; i < visual_shader->get_varyings_count(); i++) {
		const VisualShader::Varying *var = visual_shader->get_varying_by_index(i);

		if (var != nullptr) {
			VisualShaderNodeVarying::add_varying(visual_shader->get_rid(), var->name, var->mode, var->type);
		}
	}
}

void VisualShaderEditor::_node_dragged(const Vector2 &in_from, const Vector2 &in_to, int in_node_arg) {
	// TODO: Adapt to node groups.
	VisualShader::Type type = get_current_shader_type();
	drag_buffer.push_back({ type, in_node_arg, in_from / cached_theme_base_scale, in_to / cached_theme_base_scale });
	if (!drag_dirty) {
		member_callable(this, &VisualShaderEditor::_nodes_dragged).call_deferred();
	}
	drag_dirty = true;
}

void VisualShaderEditor::_nodes_dragged() {
	drag_dirty = false;

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (frame_node_id_to_link_to == -1) {
		_vs_create_action(TTR("Move VisualShader Node(s)"));
	} else {
		_vs_create_action(TTR("Move and Attach VisualShader Node(s) to parent frame"));
	}

	for (const DragOp &E : drag_buffer) {
		undo_redo->add_do_method(edited_shader_graph.ptr(), "set_node_position", E.node, E.to);
		undo_redo->add_undo_method(edited_shader_graph.ptr(), "set_node_position", E.node, E.from);
		undo_redo->add_do_method(graph_plugin.ptr(), "set_node_position", E.type, E.node, E.to);
		undo_redo->add_undo_method(graph_plugin.ptr(), "set_node_position", E.type, E.node, E.from);
	}

	for (const int node_id : nodes_link_to_frame_buffer) {
		VisualShader::Type type = get_current_shader_type();
		Ref<VisualShaderNode> vs_node = edited_shader_graph->get_node(node_id);

		undo_redo->add_do_method(edited_shader_graph.ptr(), "attach_node_to_frame", node_id, frame_node_id_to_link_to);
		undo_redo->add_do_method(graph_plugin.ptr(), "attach_node_to_frame", type, node_id, frame_node_id_to_link_to);
		undo_redo->add_undo_method(graph_plugin.ptr(), "detach_node_from_frame", type, node_id);
		undo_redo->add_undo_method(edited_shader_graph.ptr(), "detach_node_from_frame", node_id);
	}

	undo_redo->commit_action();

	_handle_node_drop_on_connection();

	drag_buffer.clear();
	nodes_link_to_frame_buffer.clear();
	frame_node_id_to_link_to = -1;
}

void VisualShaderEditor::_connection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index) {
	VisualShader::Type type = get_current_shader_type();

	int from = in_from.to_int();
	int to = in_to.to_int();
	bool swap = last_to_node != -1 && Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL);

	if (!edited_shader_graph->can_connect_nodes(from, in_from_index, to, in_to_index)) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Nodes Connected"));

	List<ShaderGraph::Connection> conns;
	edited_shader_graph->get_node_connections(&conns);

	for (const ShaderGraph::Connection &E : conns) {
		if (E.to_node == to && E.to_port == in_to_index) {
			undo_redo->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", E.from_node, E.from_port, E.to_node, E.to_port);
			undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes", E.from_node, E.from_port, E.to_node, E.to_port);
			undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
			undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);

			if (swap) {
				undo_redo->add_do_method(visual_shader.ptr(), "connect_nodes", type, E.from_node, E.from_port, last_to_node, last_to_port);
				undo_redo->add_undo_method(visual_shader.ptr(), "disconnect_nodes", type, E.from_node, E.from_port, last_to_node, last_to_port);
				undo_redo->add_do_method(graph_plugin.ptr(), "connect_nodes", type, E.from_node, E.from_port, last_to_node, last_to_port);
				undo_redo->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", type, E.from_node, E.from_port, last_to_node, last_to_port);
			}
			break;
		}
	}

	undo_redo->add_do_method(edited_shader_graph.ptr(), "connect_nodes", from, in_from_index, to, in_to_index);
	undo_redo->add_undo_method(edited_shader_graph.ptr(), "disconnect_nodes", from, in_from_index, to, in_to_index);
	undo_redo->add_do_method(graph_plugin.ptr(), "connect_nodes", type, from, in_from_index, to, in_to_index);
	undo_redo->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", type, from, in_from_index, to, in_to_index);

	undo_redo->add_do_method(graph_plugin.ptr(), "update_node", (int)type, from);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", (int)type, from);
	undo_redo->add_do_method(graph_plugin.ptr(), "update_node", (int)type, to);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", (int)type, to);
	undo_redo->commit_action();

	last_to_node = -1;
	last_to_port = -1;
}

void VisualShaderEditor::_disconnection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index) {
	graph->disconnect_node(in_from, in_from_index, in_to, in_to_index);

	VisualShader::Type type = get_current_shader_type();

	int from = in_from.to_int();
	int to = in_to.to_int();

	last_to_node = to;
	last_to_port = in_to_index;

	info_label->show();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Nodes Disconnected"));
	undo_redo->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", from, in_from_index, to, in_to_index);
	undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes", from, in_from_index, to, in_to_index);
	undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, from, in_from_index, to, in_to_index);
	undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, from, in_from_index, to, in_to_index);
	undo_redo->add_do_method(graph_plugin.ptr(), "update_node", (int)type, to);
	undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", (int)type, to);
	undo_redo->commit_action();
}

void VisualShaderEditor::_connection_drag_ended() {
	info_label->hide();
}

void VisualShaderEditor::_connection_to_empty(const String &in_from, int in_from_slot, const Vector2 &in_release_position) {
	from_node = in_from.to_int();
	from_slot = in_from_slot;
	VisualShaderNode::PortType input_port_type = VisualShaderNode::PORT_TYPE_MAX;
	VisualShaderNode::PortType output_port_type = VisualShaderNode::PORT_TYPE_MAX;
	Ref<VisualShaderNode> node = edited_shader_graph->get_node(from_node);
	if (node.is_valid()) {
		output_port_type = node->get_output_port_type(from_slot);
	}
	_show_members_dialog(true, input_port_type, output_port_type);
}

void VisualShaderEditor::_connection_from_empty(const String &in_to, int in_to_slot, const Vector2 &in_release_position) {
	to_node = in_to.to_int();
	to_slot = in_to_slot;
	VisualShaderNode::PortType input_port_type = VisualShaderNode::PORT_TYPE_MAX;
	VisualShaderNode::PortType output_port_type = VisualShaderNode::PORT_TYPE_MAX;
	Ref<VisualShaderNode> node = edited_shader_graph->get_node(to_node);
	if (node.is_valid()) {
		input_port_type = node->get_input_port_type(to_slot);
	}
	_show_members_dialog(true, input_port_type, output_port_type);
}

bool VisualShaderEditor::_check_node_drop_on_connection(const Vector2 &in_position, Ref<GraphEdit::Connection> *out_closest_connection, int *out_from_port, int *out_to_port) {
	// Get selected graph node.
	Ref<VisualShaderNode> selected_vsnode;
	int selected_node_id = -1;
	int selected_node_count = 0;
	Rect2 selected_node_rect;

	for (Entity *child : graph->iterate_children()) {
		GraphNode *graph_node = Object::cast_to<GraphNode>(child);
		if (graph_node && graph_node->is_selected()) {
			selected_node_id = String(graph_node->get_name()).to_int();
			Ref<VisualShaderNode> vsnode = edited_shader_graph->get_node(selected_node_id);
			if (!vsnode->is_deletable()) {
				continue;
			}

			selected_node_count += 1;

			Ref<VisualShaderNode> node = edited_shader_graph->get_node(selected_node_id);
			selected_vsnode = node;
			selected_node_rect = graph_node->get_rect();
		}
	}

	// Only a single node - which has both input and output ports but is not connected yet - can be inserted.
	if (selected_node_count != 1 || selected_vsnode.is_null()) {
		return false;
	}

	// Check whether the dragged node was dropped over a connection.
	List<Ref<GraphEdit::Connection>> intersecting_connections = graph->get_connections_intersecting_with_rect(selected_node_rect);

	if (intersecting_connections.is_empty()) {
		return false;
	}

	Ref<GraphEdit::Connection> intersecting_connection = intersecting_connections.front()->get();

	if (selected_vsnode->is_any_port_connected() || selected_vsnode->get_input_port_count() == 0 || selected_vsnode->get_output_port_count() == 0) {
		return false;
	}

	VisualShaderNode::PortType original_port_type_from = edited_shader_graph->get_node(String(intersecting_connection->from_node).to_int())->get_output_port_type(intersecting_connection->from_port);
	VisualShaderNode::PortType original_port_type_to = edited_shader_graph->get_node(String(intersecting_connection->to_node).to_int())->get_input_port_type(intersecting_connection->to_port);

	Ref<VisualShaderNodeReroute> reroute_node = selected_vsnode;

	// Searching for the default port or the first compatible input port of the node to insert.
	int _to_port = -1;
	for (int i = 0; i < selected_vsnode->get_input_port_count(); i++) {
		if (edited_shader_graph->is_port_types_compatible(original_port_type_from, selected_vsnode->get_input_port_type(i)) || reroute_node.is_valid()) {
			if (i == selected_vsnode->get_default_input_port(original_port_type_from)) {
				_to_port = i;
				break;
			} else if (_to_port == -1) {
				_to_port = i;
			}
		}
	}

	// Searching for the first compatible output port of the node to insert.
	int _from_port = -1;
	for (int i = 0; i < selected_vsnode->get_output_port_count(); i++) {
		if (edited_shader_graph->is_port_types_compatible(selected_vsnode->get_output_port_type(i), original_port_type_to) || reroute_node.is_valid()) {
			_from_port = i;
			break;
		}
	}

	if (_to_port == -1 || _from_port == -1) {
		return false;
	}

	if (out_closest_connection != nullptr) {
		*out_closest_connection = intersecting_connection;
	}
	if (out_from_port != nullptr) {
		*out_from_port = _from_port;
	}
	if (out_to_port != nullptr) {
		*out_to_port = _to_port;
	}

	return true;
}

void VisualShaderEditor::_handle_node_drop_on_connection() {
	// Check whether the dragged node was dropped over a connection.
	Ref<GraphEdit::Connection> closest_connection;
	int _from_port = -1;
	int _to_port = -1;

	if (!_check_node_drop_on_connection(graph->get_local_mouse_position(), &closest_connection, &_from_port, &_to_port)) {
		return;
	}

	int selected_node_id = drag_buffer.front()->get().node;
	Ref<VisualShaderNode> selected_vsnode = edited_shader_graph->get_node(selected_node_id);

	_vs_create_action(TTR("Insert node"));
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	VisualShader::Type shader_type = get_current_shader_type();

	// Delete the old connection.
	undo_redo->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", String(closest_connection->from_node).to_int(), closest_connection->from_port, String(closest_connection->to_node).to_int(), closest_connection->to_port);
	undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes", String(closest_connection->from_node).to_int(), closest_connection->from_port, String(closest_connection->to_node).to_int(), closest_connection->to_port);
	undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", shader_type, String(closest_connection->from_node).to_int(), closest_connection->from_port, String(closest_connection->to_node).to_int(), closest_connection->to_port);
	undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", shader_type, String(closest_connection->from_node).to_int(), closest_connection->from_port, String(closest_connection->to_node).to_int(), closest_connection->to_port);

	// Add the connection to the dropped node.
	undo_redo->add_do_method(edited_shader_graph.ptr(), "connect_nodes", String(closest_connection->from_node).to_int(), closest_connection->from_port, selected_node_id, _to_port);
	undo_redo->add_undo_method(edited_shader_graph.ptr(), "disconnect_nodes", String(closest_connection->from_node).to_int(), closest_connection->from_port, selected_node_id, _to_port);
	undo_redo->add_do_method(graph_plugin.ptr(), "connect_nodes", shader_type, String(closest_connection->from_node).to_int(), closest_connection->from_port, selected_node_id, _to_port);
	undo_redo->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", shader_type, String(closest_connection->from_node).to_int(), closest_connection->from_port, selected_node_id, _to_port);

	// Add the connection from the dropped node.
	undo_redo->add_do_method(edited_shader_graph.ptr(), "connect_nodes", selected_node_id, _from_port, String(closest_connection->to_node).to_int(), closest_connection->to_port);
	undo_redo->add_undo_method(edited_shader_graph.ptr(), "disconnect_nodes", selected_node_id, _from_port, String(closest_connection->to_node).to_int(), closest_connection->to_port);
	undo_redo->add_do_method(graph_plugin.ptr(), "connect_nodes", shader_type, selected_node_id, _from_port, String(closest_connection->to_node).to_int(), closest_connection->to_port);
	undo_redo->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", shader_type, selected_node_id, _from_port, String(closest_connection->to_node).to_int(), closest_connection->to_port);

	undo_redo->commit_action();

	call_deferred(CACHED_NAME("_update_graph"));
}

void VisualShaderEditor::_delete_nodes(int in_type_arg, const LocalVector<int> &in_nodes) {
	VisualShader::Type type = VisualShader::Type(in_type_arg);
	List<ShaderGraph::Connection> conns;
	edited_shader_graph->get_node_connections(&conns);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	for (const int &F : in_nodes) {
		for (const ShaderGraph::Connection &E : conns) {
			if (E.from_node == F || E.to_node == F) {
				undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
			}
		}
	}

	// The VS nodes need to be added before attaching them to frames.
	for (const int &F : in_nodes) {
		Ref<VisualShaderNode> node = edited_shader_graph->get_node(F);
		if (visual_shader.is_valid() && group_edit_stack.is_empty()) {
			undo_redo->add_undo_method(visual_shader.ptr(), "add_node", type, node, edited_shader_graph->get_node_position(F), F);
		} else {
			undo_redo->add_undo_method(edited_shader_graph.ptr(), "add_node", node, edited_shader_graph->get_node_position(F), F);
		}
		undo_redo->add_undo_method(graph_plugin.ptr(), "add_node", type, F, false, false);
	}

	// Update frame references.
	for (const int &node_id : in_nodes) {
		Ref<VisualShaderNodeFrame> frame = edited_shader_graph->get_node(node_id);
		if (frame.is_valid()) {
			for (const int &attached_node_id : frame->get_attached_nodes()) {
				undo_redo->add_do_method(edited_shader_graph.ptr(), "detach_node_from_frame", attached_node_id);
				undo_redo->add_do_method(graph_plugin.ptr(), "detach_node_from_frame", type, attached_node_id);
				undo_redo->add_undo_method(edited_shader_graph.ptr(), "attach_node_to_frame", attached_node_id, node_id);
				undo_redo->add_undo_method(graph_plugin.ptr(), "attach_node_to_frame", type, attached_node_id, node_id);
			}
		}

		Ref<VisualShaderNode> node = edited_shader_graph->get_node(node_id);
		if (node->get_frame() == -1) {
			continue;
		}

		undo_redo->add_do_method(edited_shader_graph.ptr(), "detach_node_from_frame", node_id);
		undo_redo->add_do_method(graph_plugin.ptr(), "detach_node_from_frame", type, node_id);
		undo_redo->add_undo_method(edited_shader_graph.ptr(), "attach_node_to_frame", node_id, node->get_frame());
		undo_redo->add_undo_method(graph_plugin.ptr(), "attach_node_to_frame", type, node_id, node->get_frame());
	}

	// Restore size of the frame nodes.
	for (const int &F : in_nodes) {
		Ref<VisualShaderNodeFrame> frame = edited_shader_graph->get_node(F);
		if (frame.is_valid()) {
			undo_redo->add_undo_method(this, "_set_node_size", type, F, frame->get_size());
		}
	}

	HashSet<String> parameter_names;

	for (const int &F : in_nodes) {
		Ref<VisualShaderNode> node = edited_shader_graph->get_node(F);

		undo_redo->add_do_method(edited_shader_graph.ptr(), "remove_node", F);

		VisualShaderNodeParameter *parameter = Object::cast_to<VisualShaderNodeParameter>(node.ptr());
		if (parameter) {
			parameter_names.insert(parameter->get_parameter_name());
		}
	}

	List<ShaderGraph::Connection> used_conns;
	for (const int &F : in_nodes) {
		for (const ShaderGraph::Connection &E : conns) {
			if (E.from_node == F || E.to_node == F) {
				bool cancel = false;
				for (List<ShaderGraph::Connection>::Element *R = used_conns.front(); R; R = R->next()) {
					if (R->get().from_node == E.from_node && R->get().from_port == E.from_port && R->get().to_node == E.to_node && R->get().to_port == E.to_port) {
						cancel = true; // to avoid ERR_ALREADY_EXISTS warning
						break;
					}
				}
				if (!cancel) {
					undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes", E.from_node, E.from_port, E.to_node, E.to_port);
					undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
					used_conns.push_back(E);
				}
			}
		}
	}

	// Delete nodes from the graph.
	for (const int &F : in_nodes) {
		undo_redo->add_do_method(graph_plugin.ptr(), "remove_node", type, F, false);
	}

	// Update parameter refs if any parameter has been deleted.
	if (parameter_names.size() > 0) {
		undo_redo->add_do_method(this, "_update_parameters", true);
		undo_redo->add_undo_method(this, "_update_parameters", true);

		_update_parameter_refs(parameter_names);
	}
}

void VisualShaderEditor::_replace_node(VisualShader::Type in_type_id, int in_node_id, const StringName &in_from, const StringName &in_to) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_method(edited_shader_graph.ptr(), "replace_node", in_node_id, in_to);
	undo_redo->add_undo_method(edited_shader_graph.ptr(), "replace_node", in_node_id, in_from);
}

void VisualShaderEditor::_update_constant(VisualShader::Type in_type_id, int in_node_id, const Variant &in_var_arg, int in_preview_port) {
	Ref<VisualShaderNode> node = edited_shader_graph->get_node(in_node_id);
	RETURN_IF(node.is_null());
	RETURN_IF(!node->has_method("set_constant"));
	node->call("set_constant", in_var_arg);
	if (in_preview_port != -1) {
		node->set_output_port_for_preview(in_preview_port);
	}
}

void VisualShaderEditor::_update_parameter(VisualShader::Type in_type_id, int in_node_id, const Variant &in_var_arg, int in_preview_port) {
	Ref<VisualShaderNodeParameter> parameter = visual_shader->get_node(in_type_id, in_node_id);
	RETURN_IF(parameter.is_null());

	String valid_name = visual_shader->validate_parameter_name(parameter->get_parameter_name(), parameter);
	parameter->set_parameter_name(valid_name);
	graph_plugin->set_parameter_name(in_type_id, in_node_id, valid_name);

	if (parameter->has_method("set_default_value_enabled")) {
		parameter->call("set_default_value_enabled", true);
		parameter->call("set_default_value", in_var_arg);
	}
	if (in_preview_port != -1) {
		parameter->set_output_port_for_preview(in_preview_port);
	}
}

void VisualShaderEditor::_detach_nodes_from_frame(int in_type_arg, const List<int> &in_nodes) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	for (int node_id : in_nodes) {
		Ref<VisualShaderNode> node = edited_shader_graph->get_node(node_id);
		if (node.is_null()) {
			continue;
		}
		int frame_id = node->get_frame();
		if (frame_id != -1) {
			undo_redo->add_do_method(graph_plugin.ptr(), "detach_node_from_frame", in_type_arg, node_id);
			undo_redo->add_do_method(edited_shader_graph.ptr(), "detach_node_from_frame", node_id);
			undo_redo->add_undo_method(edited_shader_graph.ptr(), "attach_node_to_frame", node_id, frame_id);
			undo_redo->add_undo_method(graph_plugin.ptr(), "attach_node_to_frame", in_type_arg, node_id, frame_id);
		}
	}
}

void VisualShaderEditor::_detach_nodes_from_frame_request() {
	// Called from context menu.
	List<int> to_detach_node_ids;
	for (Entity *child : graph->iterate_children()) {
		GraphElement *gn = Object::cast_to<GraphElement>(child);
		if (gn) {
			int id = String(gn->get_name()).to_int();
			if (gn->is_selected()) {
				to_detach_node_ids.push_back(id);
			}
		}
	}
	if (to_detach_node_ids.is_empty()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Detach VisualShader Node(s) from Frame"));
	_detach_nodes_from_frame(get_current_shader_type(), to_detach_node_ids);
	undo_redo->commit_action();
}

void VisualShaderEditor::_delete_node_request(int in_type_arg, int in_node_arg) {
	Ref<VisualShaderNode> node = edited_shader_graph->get_node(in_node_arg);
	if (!node->is_deletable()) {
		return;
	}

	LocalVector<int> to_erase;
	to_erase.push_back(in_node_arg);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Delete VisualShader Node"));
	_delete_nodes(in_type_arg, to_erase);
	undo_redo->commit_action();
}

void VisualShaderEditor::_delete_nodes_request(const TypedArray<StringName> &in_nodes) {
	LocalVector<int> to_erase;

	if (in_nodes.is_empty()) {
		// Called from context menu.
		for (Entity *child : graph->iterate_children()) {
			GraphElement *graph_element = Object::cast_to<GraphElement>(child);
			if (!graph_element) {
				continue;
			}

			int id = String(graph_element->get_name()).to_int();
			Ref<VisualShaderNode> vsnode = edited_shader_graph->get_node(id);
			if (vsnode->is_deletable() && graph_element->is_selected()) {
				to_erase.push_back(graph_element->get_name().string().to_int());
			}
		}
	} else {
		for (int i = 0; i < in_nodes.size(); i++) {
			int id = in_nodes[i].operator String().to_int();
			Ref<VisualShaderNode> vsnode = edited_shader_graph->get_node(id);
			if (vsnode->is_deletable()) {
				to_erase.push_back(id);
			}
		}
	}

	if (to_erase.is_empty()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Delete VisualShader Node(s)"));
	_delete_nodes(get_current_shader_type(), to_erase);
	undo_redo->commit_action();
}

void VisualShaderEditor::_node_selected(Object *in_node_arg) {
	GraphElement *graph_element = Object::cast_to<GraphElement>(in_node_arg);
	RETURN_IF_NULL(graph_element);

	int id = String(graph_element->get_name()).to_int();

	Ref<VisualShaderNode> vsnode = edited_shader_graph->get_node(id);
	RETURN_IF(vsnode.is_null());
}

void VisualShaderEditor::_show_members_dialog(bool at_mouse_pos, VisualShaderNode::PortType in_input_port_type, VisualShaderNode::PortType in_output_port_type) {
	if (members_input_port_type != in_input_port_type || members_output_port_type != in_output_port_type) {
		members_input_port_type = in_input_port_type;
		members_output_port_type = in_output_port_type;
		_update_options_menu();
	}

	if (at_mouse_pos) {
		saved_node_pos_dirty = true;
		saved_node_pos = graph->get_local_mouse_position();

		Point2 gpos = get_screen_position() + get_local_mouse_position();
		members_dialog->set_position(gpos);
	} else {
		saved_node_pos_dirty = false;
		members_dialog->set_position(graph->get_screen_position() + Point2(5 * EDSCALE, 65 * EDSCALE));
	}

	if (members_dialog->is_visible()) {
		members_dialog->grab_focus();
		return;
	}

	members_dialog->popup();

	// Keep dialog within window bounds.
	Rect2 window_rect = Rect2(get_window()->get_position(), get_window()->get_size());
	Rect2 dialog_rect = Rect2(members_dialog->get_position(), members_dialog->get_size());
	Vector2 difference = (dialog_rect.get_end() - window_rect.get_end()).maxf(0);
	members_dialog->set_position(members_dialog->get_position() - difference);

	node_filter->grab_focus();
	node_filter->select_all();
}

void VisualShaderEditor::_varying_menu_id_pressed(int in_idx_arg) {
	switch (VaryingMenuOptions(in_idx_arg)) {
		case VaryingMenuOptions::ADD: {
			_show_add_varying_dialog();
		} break;
		case VaryingMenuOptions::REMOVE: {
			_show_remove_varying_dialog();
		} break;
		default:
			break;
	}
}

void VisualShaderEditor::_show_add_varying_dialog() {
	_varying_name_changed(varying_name->get_text());

	add_varying_dialog->set_position(graph->get_screen_position() + varying_button->get_position() + Point2(5 * EDSCALE, 65 * EDSCALE));
	add_varying_dialog->popup();

	varying_name->grab_focus();

	// Keep dialog within window bounds.
	Rect2 window_rect = Rect2(DisplaySystem::get_singleton()->window_get_position(), DisplaySystem::get_singleton()->window_get_size());
	Rect2 dialog_rect = Rect2(add_varying_dialog->get_position(), add_varying_dialog->get_size());
	Vector2 difference = (dialog_rect.get_end() - window_rect.get_end()).maxf(0);
	add_varying_dialog->set_position(add_varying_dialog->get_position() - difference);
}

void VisualShaderEditor::_show_remove_varying_dialog() {
	remove_varying_dialog->set_position(graph->get_screen_position() + varying_button->get_position() + Point2(5 * EDSCALE, 65 * EDSCALE));
	remove_varying_dialog->popup();

	varyings->grab_focus();

	// Keep dialog within window bounds.
	Rect2 window_rect = Rect2(DisplaySystem::get_singleton()->window_get_position(), DisplaySystem::get_singleton()->window_get_size());
	Rect2 dialog_rect = Rect2(remove_varying_dialog->get_position(), remove_varying_dialog->get_size());
	Vector2 difference = (dialog_rect.get_end() - window_rect.get_end()).maxf(0);
	remove_varying_dialog->set_position(remove_varying_dialog->get_position() - difference);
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
	String raw_prop_name = in_property.trim_prefix("shader_parameter/");

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();

	_vs_create_action(vformat(TTR("Edit Preview Parameter: %s"), in_property));
	undo_redo->add_do_method(visual_shader.ptr(), "_set_preview_shader_parameter", raw_prop_name, in_value);
	undo_redo->add_undo_method(visual_shader.ptr(), "_set_preview_shader_parameter", raw_prop_name, preview_material->get(in_property));
	undo_redo->add_do_method(this, "_update_current_param");
	undo_redo->add_undo_method(this, "_update_current_param");
	undo_redo->commit_action();
}

void VisualShaderEditor::_update_current_param() {
	if (current_prop != nullptr) {
		String name = current_prop->get_meta("id");
		if (visual_shader->_has_preview_shader_parameter(name)) {
			preview_material->set("shader_parameter/" + name, visual_shader->_get_preview_shader_parameter(name));
		} else {
			preview_material->set("shader_parameter/" + name, Variant());
		}
		current_prop->update_property();
		current_prop->update_editor_property_status();
		current_prop->update_cache();
	}
}

void VisualShaderEditor::_param_selected() {
	_clear_preview_param();

	TreeItem *item = parameters->get_selected();
	selected_param_id = item->get_meta("id");

	PropertyInfo pi = parameter_props.get(selected_param_id);
	EditorProperty *prop = EditorInspector::instantiate_property_editor(preview_material.ptr(), pi.type, pi.name, pi.hint, pi.hint_string, pi.usage);
	if (!prop) {
		return;
	}
	prop->connect("property_changed", member_callable(this, &VisualShaderEditor::_param_property_changed));
	prop->set_h_size_flags(SIZE_EXPAND_FILL);
	prop->set_object_and_property(preview_material.ptr(), "shader_parameter/" + pi.name);

	prop->set_label(TTR("Value:"));
	prop->update_property();
	prop->update_editor_property_status();
	prop->update_cache();

	current_prop = prop;
	current_prop->set_meta("id", selected_param_id);

	param_vbox2->add_child(prop);
	param_vbox->show();
}

void VisualShaderEditor::_param_unselected() {
	parameters->deselect_all();

	_clear_preview_param();
}

void VisualShaderEditor::_notification(int in_what) {
	switch (in_what) {
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("editors/panning")) {
				graph->get_panner()->setup((ViewPanner::ControlScheme)GET_EDITOR_SETTING("editors/panning/sub_editors_panning_scheme").operator int(), ED_GET_SHORTCUT("canvas_item_editor/pan_view"), bool(GET_EDITOR_SETTING("editors/panning/simple_panning")));
				graph->set_warped_panning(GET_EDITOR_SETTING("editors/panning/warped_mouse_panning"));
			}
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("editors/visual_editors")) {
				graph->set_minimap_opacity(GET_EDITOR_SETTING("editors/visual_editors/minimap_opacity"));
				graph->set_grid_pattern((GraphEdit::GridPattern) int(GET_EDITOR_SETTING("editors/visual_editors/grid_pattern")));
				graph->set_connection_lines_curvature(GET_EDITOR_SETTING("editors/visual_editors/lines_curvature"));

				_update_graph();
			}
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			// collapse tree by default

			TreeItem *category = members->get_root()->get_first_child();
			while (category) {
				category->set_collapsed(true);
				TreeItem *sub_category = category->get_first_child();
				while (sub_category) {
					sub_category->set_collapsed(true);
					sub_category = sub_category->get_next();
				}
				category = category->get_next();
			}

			graph->get_panner()->setup((ViewPanner::ControlScheme)GET_EDITOR_SETTING("editors/panning/sub_editors_panning_scheme").operator int(), ED_GET_SHORTCUT("canvas_item_editor/pan_view"), bool(GET_EDITOR_SETTING("editors/panning/simple_panning")));
			graph->set_warped_panning(GET_EDITOR_SETTING("editors/panning/warped_mouse_panning"));
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			highend_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));

			param_filter->set_right_icon(Control::get_editor_theme_icon(CACHED_NAME("Search")));

			code_preview_button->set_button_icon(Control::get_editor_theme_icon(CACHED_NAME("Shader")));
			shader_preview_button->set_button_icon(Control::get_editor_theme_icon(CACHED_NAME("SubViewport")));
			exit_group_button->set_button_icon(Control::get_editor_theme_icon(CACHED_NAME("MoveUp")));

			{
				Color text_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/text_color");
				Color keyword_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/keyword_color");
				Color control_flow_keyword_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/control_flow_keyword_color");
				Color comment_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/comment_color");
				Color symbol_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/symbol_color");
				Color function_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/function_color");
				Color number_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/number_color");
				Color members_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/member_variable_color");
				Color error_color = get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor));

				varying_error_label->add_theme_color_override(SCENE_NAME(font_color), error_color);

				for (const String &E : keyword_list) {
					if (ShaderLanguage::is_control_flow_keyword(E)) {
						syntax_highlighter->add_keyword_color(E, control_flow_keyword_color);
					} else {
						syntax_highlighter->add_keyword_color(E, keyword_color);
					}
				}

				preview_text->begin_bulk_theme_override();
				preview_text->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("expression"), EditorStringName(EditorFonts)));
				preview_text->add_theme_font_size_override(SCENE_NAME(font_size), get_theme_font_size(CACHED_NAME("expression_size"), EditorStringName(EditorFonts)));
				preview_text->add_theme_color_override(SCENE_NAME(font_color), text_color);
				preview_text->end_bulk_theme_override();

				syntax_highlighter->set_number_color(number_color);
				syntax_highlighter->set_symbol_color(symbol_color);
				syntax_highlighter->set_function_color(function_color);
				syntax_highlighter->set_member_variable_color(members_color);
				syntax_highlighter->clear_color_regions();
				syntax_highlighter->add_color_region("/*", "*/", comment_color, false);
				syntax_highlighter->add_color_region("//", "", comment_color, true);

				preview_text->clear_comment_delimiters();
				preview_text->add_comment_delimiter("/*", "*/", false);
				preview_text->add_comment_delimiter("//", "", true);

				error_panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("Panel")));
				error_label->begin_bulk_theme_override();
				error_label->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("status_source"), EditorStringName(EditorFonts)));
				error_label->add_theme_font_size_override(SCENE_NAME(font_size), get_theme_font_size(CACHED_NAME("status_source_size"), EditorStringName(EditorFonts)));
				error_label->add_theme_color_override(SCENE_NAME(font_color), error_color);
				error_label->end_bulk_theme_override();
			}

			tools->set_button_icon(get_editor_theme_icon(CACHED_NAME("Tools")));
			preview_tools->set_button_icon(get_editor_theme_icon(CACHED_NAME("Tools")));

			cached_theme_base_scale = get_theme_default_base_scale();

			if (is_visible_in_stage()) {
				_update_graph();
			} else {
				theme_dirty = true;
			}
			_update_options_menu();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (theme_dirty && is_visible_in_stage()) {
				theme_dirty = false;
				_update_graph();
			}
		} break;

		case NOTIFICATION_DRAG_BEGIN: {
			Dictionary dd = get_viewport()->gui_get_drag_data();
			if (members->is_visible_in_stage() && dd.has("id")) {
				members->set_drop_mode_flags(Tree::DROP_MODE_ON_ITEM);
			}
		} break;

		case NOTIFICATION_DRAG_END: {
			members->set_drop_mode_flags(0);
		} break;
	}
}

void VisualShaderEditor::_scroll_offset_changed(const Vector2 &in_scroll) {
	if (!shader_fully_loaded) {
		return;
	}

	panning_debounce_timer->start();
}

void VisualShaderEditor::_node_changed(int in_id_arg) {
	if (is_visible_in_stage()) {
		_update_graph();
	}
}

void VisualShaderEditor::_nodes_linked_to_frame_request(const TypedArray<StringName> &in_nodes, const StringName &in_frame_arg) {
	Vector<int> node_ids;
	for (int i = 0; i < in_nodes.size(); i++) {
		node_ids.push_back(in_nodes[i].operator String().to_int());
	}
	frame_node_id_to_link_to = in_frame_arg.string().to_int();
	nodes_link_to_frame_buffer = node_ids;
}

void VisualShaderEditor::_frame_rect_changed(const GraphFrame *in_frame_arg, const Rect2 &in_new_rect) {
	if (in_frame_arg == nullptr) {
		return;
	}

	int node_id = String(in_frame_arg->get_name()).to_int();
	Ref<VisualShaderNodeResizableBase> vsnode = edited_shader_graph->get_node(node_id);
	if (vsnode.is_null()) {
		return;
	}
	vsnode->set_size(in_new_rect.size / graph->get_zoom());
}

bool VisualShaderEditor::_is_type_disallowed_in_group_context(const StringName &in_type_name, bool in_is_inside_group) {
	if (in_is_inside_group) {
		// Varying, Parameter and global expression nodes are not allowed inside groups.
		if (ClassRegistry::is_parent_class(in_type_name, VisualShaderNodeParameter::get_static_class_name()) ||
				in_type_name == VisualShaderNodeParameterRef::get_static_class_name() ||
				in_type_name == VisualShaderNodeVaryingGetter::get_static_class_name() ||
				in_type_name == VisualShaderNodeVaryingSetter::get_static_class_name() ||
				in_type_name == VisualShaderNodeGlobalExpression::get_static_class_name()) {
			return true;
		}
	} else {
		// GroupInput and GroupOutput nodes are only allowed inside groups.
		if (in_type_name == VisualShaderNodeGroupInput::get_static_class_name() ||
				in_type_name == VisualShaderNodeGroupOutput::get_static_class_name()) {
			return true;
		}
	}

	return false;
}

bool VisualShaderEditor::_group_would_create_cycle(const Ref<VisualShaderGroup> &in_pasted_group, const Ref<VisualShaderGroup> &in_target_group) {
	if (in_pasted_group.is_null() || in_target_group.is_null()) {
		return false;
	}

	if (in_pasted_group == in_target_group) {
		return true;
	}

	// BFS to check whether in_target_group is reachable from in_pasted_group's graph.
	HashSet<Ref<VisualShaderGroup>> visited;
	List<Ref<VisualShaderGroup>> queue;

	visited.insert(in_pasted_group);
	queue.push_back(in_pasted_group);

	while (!queue.is_empty()) {
		Ref<VisualShaderGroup> current = queue.front()->get();
		queue.pop_front();

		Ref<ShaderGraph> graph = current->get_graph();

		for (const int id : graph->get_node_ids()) {
			Ref<VisualShaderNodeGroup> nested = graph->get_node(id);
			if (nested.is_null() || nested->get_group().is_null()) {
				continue;
			}

			const Ref<VisualShaderGroup> &nested_group = nested->get_group();
			if (nested_group == in_target_group) {
				return true;
			}
			if (!visited.has(nested_group)) {
				visited.insert(nested_group);
				queue.push_back(nested_group);
			}
		}
	}

	return false;
}

bool VisualShaderEditor::_is_node_disallowed_in_context(const Ref<VisualShaderNode> &in_node_arg) const {
	bool is_inside_group = _is_editing_group();

	if (_is_type_disallowed_in_group_context(in_node_arg->get_class_name(), is_inside_group)) {
		return true;
	}

	// Check for cyclic group references (only relevant inside groups).
	if (is_inside_group) {
		Ref<VisualShaderNodeGroup> group_node = in_node_arg;
		if (group_node.is_valid() && group_node->get_group().is_valid()) {
			Ref<VisualShaderGroup> target_group;
			if (!group_edit_stack.is_empty()) {
				target_group = group_edit_stack.back()->get();
			} else if (visual_shader_group.is_valid()) {
				target_group = visual_shader_group;
			}
			if (target_group.is_valid()) {
				if (_group_would_create_cycle(group_node->get_group(), target_group)) {
					return true;
				}
			}
		}
	}

	return false;
}
void VisualShaderEditor::_dup_copy_nodes(int in_type_arg, List<CopyItem> &out_items, List<ShaderGraph::Connection> &out_connections) {
	selection_center.x = 0.0f;
	selection_center.y = 0.0f;

	HashSet<int> nodes;

	for (Entity *child : graph->iterate_children()) {
		GraphElement *graph_element = Object::cast_to<GraphElement>(child);
		if (graph_element) {
			int id = String(graph_element->get_name()).to_int();

			Ref<VisualShaderNode> node = edited_shader_graph->get_node(id);
			Ref<VisualShaderNodeOutput> output = node;
			if (output.is_valid()) { // can't duplicate output
				continue;
			}

			if (node.is_valid() && graph_element->is_selected()) {
				Vector2 pos = edited_shader_graph->get_node_position(id);
				selection_center += pos;

				CopyItem item;
				item.id = id;
				item.node = edited_shader_graph->get_node(id)->duplicate();
				item.position = edited_shader_graph->get_node_position(id);

				Ref<VisualShaderNodeResizableBase> resizable_base = node;
				if (resizable_base.is_valid()) {
					item.size = resizable_base->get_size();
				}

				Ref<VisualShaderNodeGroupBase> group = node;
				if (group.is_valid()) {
					item.group_inputs = group->get_inputs();
					item.group_outputs = group->get_outputs();
				}

				Ref<VisualShaderNodeExpression> expression = node;
				if (expression.is_valid()) {
					item.expression = expression->get_expression();
				}

				out_items.push_back(item);

				nodes.insert(id);
			}
		}
	}

	List<ShaderGraph::Connection> node_connections;
	edited_shader_graph->get_node_connections(&node_connections);

	for (const ShaderGraph::Connection &E : node_connections) {
		if (nodes.has(E.from_node) && nodes.has(E.to_node)) {
			out_connections.push_back(E);
		}
	}

	selection_center /= (float)out_items.size();
}

void VisualShaderEditor::_dup_paste_nodes(int in_type_arg, List<CopyItem> &out_items, const List<ShaderGraph::Connection> &in_connections, const Vector2 &in_offset_arg, bool in_duplicate) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (in_duplicate) {
		_vs_create_action(TTR("Duplicate VisualShader Node(s)"));
	} else {
		bool copy_buffer_empty = true;
		for (const CopyItem &item : copy_items_buffer) {
			if (!item.disabled) {
				copy_buffer_empty = false;
				break;
			}
		}
		if (copy_buffer_empty) {
			return;
		}

		_vs_create_action(TTR("Paste VisualShader Node(s)"));
	}

	VisualShader::Type type = (VisualShader::Type)in_type_arg;

	int base_id = edited_shader_graph->get_valid_node_id();
	int id_from = base_id;
	HashMap<int, int> connection_remap; // Used for connections and frame attachments.
	HashSet<int> unsupported_set;
	HashSet<int> added_set;

	for (CopyItem &item : out_items) {
		if (item.disabled || _is_node_disallowed_in_context(item.node)) {
			unsupported_set.insert(item.id);
			continue;
		}
		connection_remap[item.id] = id_from;
		Ref<VisualShaderNode> node = item.node->duplicate();
		node->set_frame(-1); // Do not reattach nodes to frame (for now).

		Ref<VisualShaderNodeResizableBase> resizable_base = Object::cast_to<VisualShaderNodeResizableBase>(node.ptr());
		if (resizable_base.is_valid()) {
			undo_redo->add_do_method(node.ptr(), "set_size", item.size);
		}

		Ref<VisualShaderNodeFrame> frame = Object::cast_to<VisualShaderNodeFrame>(node.ptr());
		if (frame.is_valid()) {
			// Do not reattach nodes to frame (for now).
			undo_redo->add_do_method(node.ptr(), "set_attached_nodes", PackedInt32Array());
		}

		Ref<VisualShaderNodeGroupBase> group = Object::cast_to<VisualShaderNodeGroupBase>(node.ptr());
		if (group.is_valid()) {
			undo_redo->add_do_method(node.ptr(), "set_inputs", item.group_inputs);
			undo_redo->add_do_method(node.ptr(), "set_outputs", item.group_outputs);
		}

		Ref<VisualShaderNodeExpression> expression = Object::cast_to<VisualShaderNodeExpression>(node.ptr());
		if (expression.is_valid()) {
			undo_redo->add_do_method(node.ptr(), "set_expression", item.expression);
		}

		// Set the group pointer for duplicated group input/output nodes.
		if (!group_edit_stack.is_empty()) {
			VisualShaderGroup *current_group = group_edit_stack.back()->get().ptr();
			Ref<VisualShaderNodeGroupInput> group_input = node;
			if (group_input.is_valid()) {
				group_input->set_group(current_group);
			}
			Ref<VisualShaderNodeGroupOutput> group_output = node;
			if (group_output.is_valid()) {
				group_output->set_group(current_group);
			}
		}

		// Set shader context on Input nodes inside groups.
		if (_is_editing_group()) {
			Ref<VisualShaderNodeInput> input_node = node;
			if (input_node.is_valid()) {
				input_node->set_shader_mode(_get_validation_shader_mode());
				input_node->set_shader_type(VisualShader::TYPE_MAX);
			}
		}

		if (visual_shader.is_valid() && group_edit_stack.is_empty()) {
			undo_redo->add_do_method(visual_shader.ptr(), "add_node", type, node, item.position + in_offset_arg, id_from);
		} else {
			undo_redo->add_do_method(edited_shader_graph.ptr(), "add_node", node, item.position + in_offset_arg, id_from);
		}
		undo_redo->add_do_method(graph_plugin.ptr(), "add_node", type, id_from, false, false);

		added_set.insert(id_from);
		id_from++;
	}

	// Attach nodes to frame.
	for (const CopyItem &item : out_items) {
		Ref<VisualShaderNode> node = item.node;
		if (node->get_frame() == -1) {
			continue;
		}

		int new_node_id = connection_remap[item.id];
		int new_frame_id = node->get_frame();

		if (connection_remap.has(new_frame_id)) {
			new_frame_id = connection_remap[new_frame_id];
		}

		undo_redo->add_do_method(edited_shader_graph.ptr(), "attach_node_to_frame", new_node_id, new_frame_id);
		undo_redo->add_do_method(graph_plugin.ptr(), "attach_node_to_frame", type, new_node_id, new_frame_id);
	}

	// Connect nodes.
	for (const ShaderGraph::Connection &E : in_connections) {
		if (unsupported_set.has(E.from_node) || unsupported_set.has(E.to_node)) {
			continue;
		}

		undo_redo->add_do_method(edited_shader_graph.ptr(), "connect_nodes", connection_remap[E.from_node], E.from_port, connection_remap[E.to_node], E.to_port);
		undo_redo->add_do_method(graph_plugin.ptr(), "connect_nodes", type, connection_remap[E.from_node], E.from_port, connection_remap[E.to_node], E.to_port);
		undo_redo->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", type, connection_remap[E.from_node], E.from_port, connection_remap[E.to_node], E.to_port);
	}

	id_from = base_id;
	for (const CopyItem &item : out_items) {
		if (item.disabled) {
			continue;
		}
		undo_redo->add_undo_method(edited_shader_graph.ptr(), "remove_node", id_from);
		undo_redo->add_undo_method(graph_plugin.ptr(), "remove_node", type, id_from, false);
		id_from++;
	}

	undo_redo->commit_action();

	// Reselect nodes by excluding the other ones.
	for (Entity *child : graph->iterate_children()) {
		GraphElement *graph_element = Object::cast_to<GraphElement>(child);
		if (graph_element) {
			int id = String(graph_element->get_name()).to_int();
			if (added_set.has(id)) {
				graph_element->set_selected(true);
			} else {
				graph_element->set_selected(false);
			}
		}
	}
}

void VisualShaderEditor::_clear_copy_buffer() {
	copy_items_buffer.clear();
	copy_connections_buffer.clear();
}

void VisualShaderEditor::_duplicate_nodes() {
	int type = get_current_shader_type();

	List<CopyItem> items;
	List<ShaderGraph::Connection> node_connections;

	_dup_copy_nodes(type, items, node_connections);

	if (items.is_empty()) {
		return;
	}

	_dup_paste_nodes(type, items, node_connections, Vector2(10, 10) * EDSCALE, true);
}

// Returns the index of the group port whose source is the given output port, or -1.
int VisualShaderEditor::_find_group_port(const LocalVector<GroupPort> &in_ports, int in_source_node, int in_source_port) {
	for (uint32_t i = 0; i < in_ports.size(); i++) {
		if (in_ports[i].source_node == in_source_node && in_ports[i].source_port == in_source_port) {
			return int(i);
		}
	}
	return -1;
}

bool VisualShaderEditor::_is_type_groupable(const StringName &in_type_name) {
	if (_is_type_disallowed_in_group_context(in_type_name, true)) {
		return false;
	}

	return in_type_name != VisualShaderNodeGroupInput::get_static_class_name() &&
			in_type_name != VisualShaderNodeGroupOutput::get_static_class_name();
}

// Returns true if a path leaves the selection and comes back, which would be a cycle once grouped.
bool VisualShaderEditor::_creates_group_cycle(const HashSet<int> &in_selection) const {
	HashSet<int> visited;
	List<int> to_visit;

	for (const int id : in_selection) {
		for (const int next : edited_shader_graph->get_next_connected_node_ids(id)) {
			if (!in_selection.has(next) && !visited.has(next)) {
				visited.insert(next);
				to_visit.push_back(next);
			}
		}
	}

	while (!to_visit.is_empty()) {
		const int current = to_visit.front()->get();
		to_visit.pop_front();

		for (const int next : edited_shader_graph->get_next_connected_node_ids(current)) {
			if (in_selection.has(next)) {
				return true;
			}
			if (!visited.has(next)) {
				visited.insert(next);
				to_visit.push_back(next);
			}
		}
	}

	return false;
}

// Returns an empty string when successful or an error message on fail.
String VisualShaderEditor::_gather_group_build_data(GroupBuildData &out_build_data) {
	HashSet<int> selected_nodes;
	Vector<String> unsupported_nodes_captions;

	for (Entity *child : graph->iterate_children()) {
		GraphElement *graph_element = Object::cast_to<GraphElement>(child);
		if (!graph_element || !graph_element->is_selected()) {
			continue;
		}

		const int node_id = graph_element->get_name().string().to_int();
		Ref<VisualShaderNode> vsnode = edited_shader_graph->get_node(node_id);
		if (vsnode.is_null() || !vsnode->is_deletable()) {
			continue;
		}

		if (!_is_type_groupable(vsnode->get_class_name())) {
			const String caption = vsnode->get_caption();
			if (!unsupported_nodes_captions.has(caption)) {
				unsupported_nodes_captions.push_back(caption);
			}
			continue;
		}

		selected_nodes.insert(node_id);
		out_build_data.node_ids.push_back(node_id);
	}

	if (!unsupported_nodes_captions.is_empty()) {
		return vformat(TTR("Cannot create a node group: %s can't be used inside a node group."), String(", ").join(unsupported_nodes_captions));
	}

	if (_creates_group_cycle(selected_nodes)) {
		return TTR("Cannot create a node group: grouping these nodes would create a cycle.");
	}

	// Split the connections into the ones which should move into the group and the ones crossing its boundary.
	List<ShaderGraph::Connection> conns;
	edited_shader_graph->get_node_connections(&conns);

	for (const ShaderGraph::Connection &connection : conns) {
		const bool from_inside = selected_nodes.has(connection.from_node);
		const bool to_inside = selected_nodes.has(connection.to_node);

		if (from_inside && to_inside) {
			out_build_data.inner_connections.push_back(connection);
			continue;
		}
		if (!from_inside && !to_inside) {
			continue;
		}

		LocalVector<GroupPort> &ports = to_inside ? out_build_data.input_ports : out_build_data.output_ports;
		if (to_inside) {
			out_build_data.incoming_connections.push_back(connection);
		} else {
			out_build_data.outgoing_connections.push_back(connection);
		}

		// Connections from the same output port share one group port.
		if (_find_group_port(ports, connection.from_node, connection.from_port) != -1) {
			continue;
		}

		const Ref<VisualShaderNode> source = edited_shader_graph->get_node(connection.from_node);

		GroupPort port;
		port.source_node = connection.from_node;
		port.source_port = connection.from_port;
		port.source_position = edited_shader_graph->get_node_position(connection.from_node);
		port.type = source->get_output_port_type(connection.from_port);

		// Some nodes, like Input, constants, and reroute, return empty port names, so we use the caption as a fallback.
		if (to_inside) {
			// Named after the first inner port it feeds into.
			const Ref<VisualShaderNode> dest_node = edited_shader_graph->get_node(connection.to_node);
			port.name = dest_node->get_input_port_name(connection.to_port);
			if (port.name.is_empty()) {
				port.name = dest_node->get_caption();
			}
		} else {
			// Currently only the port of a node with a single output can be expanded, so any port after that has to be one of it's components.
			const bool is_component = connection.from_port > 0 &&
					connection.from_port <= int(std_size(vector_expanded_name)) &&
					source->get_output_port_count() == 1;

			port.name = source->get_output_port_name(is_component ? 0 : connection.from_port);
			if (port.name.is_empty()) {
				port.name = source->get_caption();
			}
			if (is_component) {
				port.name += "_" + vector_expanded_name[connection.from_port - 1];
			}
		}

		ports.push_back(port);
	}

	// Sort the ports by the position of their source nodes to minimize "entanglement".
	// There might be better heuristics, but this works fine in most cases.
	struct GroupPortSorter {
		bool operator()(const GroupPort &in_a_arg, const GroupPort &in_b_arg) const {
			// Top to bottom.
			if (in_a_arg.source_position.y != in_b_arg.source_position.y) {
				return in_a_arg.source_position.y < in_b_arg.source_position.y;
			}

			// When they are on the same height, left to right.
			if (in_a_arg.source_position.x != in_b_arg.source_position.x) {
				return in_a_arg.source_position.x < in_b_arg.source_position.x;
			}

			// Several ports from the same source node share its position, so fall back to that node's output port order.
			return in_a_arg.source_port < in_b_arg.source_port;
		}
	};
	out_build_data.input_ports.sort_custom<GroupPortSorter>();
	out_build_data.output_ports.sort_custom<GroupPortSorter>();

	return String();
}

Rect2 VisualShaderEditor::_get_node_rect(int in_node_id) const {
	Rect2 rect(edited_shader_graph->get_node_position(in_node_id), Size2());
	const Ref<VisualShaderNodeResizableBase> resizable = edited_shader_graph->get_node(in_node_id);
	if (resizable.is_valid()) {
		rect.size = resizable->get_size() / cached_theme_base_scale;
	}
	return rect;
}

Ref<VisualShaderGroup> VisualShaderEditor::_build_group(const GroupBuildData &in_data_arg) const {
	RETURN_VALUE_IF(in_data_arg.node_ids.is_empty(), Ref<VisualShaderGroup>());

	Ref<VisualShaderGroup> group;
	group.instantiate();

	// We keep the layout of the selection, but shift it to the right to leave some space for the group input node.
	const real_t io_nodes_margin = 300.0;
	Rect2 bounds = _get_node_rect(in_data_arg.node_ids[0]);
	for (const int id : in_data_arg.node_ids) {
		bounds = bounds.merge(_get_node_rect(id));
	}
	const Vector2 offset = -bounds.position + Vector2(io_nodes_margin, 0);
	const real_t io_y = bounds.size.y * 0.5;

	Ref<VisualShaderNodeGroupInput> group_input_node;
	group_input_node.instantiate();
	group_input_node->set_group(group.ptr());
	const int group_input_id = group->get_valid_node_id();
	group->add_node(group_input_node, Vector2(0, io_y), group_input_id);

	Ref<VisualShaderNodeGroupOutput> group_output_node;
	group_output_node.instantiate();
	group_output_node->set_group(group.ptr());
	const int group_output_id = group->get_valid_node_id();
	group->add_node(group_output_node, Vector2(bounds.size.x + io_nodes_margin * 2, io_y), group_output_id);

	for (const GroupPort &port : in_data_arg.input_ports) {
		const String port_name = group->insert_input_port(group->get_input_port_count(), port.type, port.name);
		RETURN_VALUE_IF_MSG(port_name.is_empty(), Ref<VisualShaderGroup>(), vformat("Could not create the group input port '%s'.", port.name));
	}
	for (const GroupPort &port : in_data_arg.output_ports) {
		const String port_name = group->insert_output_port(group->get_output_port_count(), port.type, port.name);
		RETURN_VALUE_IF_MSG(port_name.is_empty(), Ref<VisualShaderGroup>(), vformat("Could not create the group output port '%s'.", port.name));
	}

	// Duplicate the nodes since undo puts these back into the graph they came from.
	HashMap<int, int> id_map; // Entity ids of outer graph -> inner graph.
	for (const int id : in_data_arg.node_ids) {
		const Ref<VisualShaderNode> original = edited_shader_graph->get_node(id);
		Ref<VisualShaderNode> node = original->duplicate();

		// Expressions need special treatment since their ports aren't stored as properties.
		Ref<VisualShaderNodeGroupBase> group_base = node;
		if (group_base.is_valid()) {
			const Ref<VisualShaderNodeGroupBase> original_group_base = original;
			group_base->set_inputs(original_group_base->get_inputs());
			group_base->set_outputs(original_group_base->get_outputs());
		}

		// Inside groups, Input nodes are limited to the global built-ins of the shader mode.
		Ref<VisualShaderNodeInput> input_node = node;
		if (input_node.is_valid()) {
			input_node->set_shader_mode(_get_validation_shader_mode());
			input_node->set_shader_type(VisualShader::TYPE_MAX);
		}

		// The copies still have the original frame links, which relate to the outer graph.
		node->set_frame(VisualShader::NODE_ID_INVALID);
		Ref<VisualShaderNodeFrame> frame = node;
		if (frame.is_valid()) {
			frame->set_attached_nodes(PackedInt32Array());
		}

		const int new_id = group->get_valid_node_id();
		group->add_node(node, edited_shader_graph->get_node_position(id) + offset, new_id);
		id_map[id] = new_id;
	}

	for (const int id : in_data_arg.node_ids) {
		const int frame_id = edited_shader_graph->get_node(id)->get_frame();
		if (id_map.has(frame_id)) {
			group->attach_node_to_frame(id_map[id], id_map[frame_id]);
		}
	}

	// Connect everything inside group.
	for (const ShaderGraph::Connection &connection : in_data_arg.inner_connections) {
		group->connect_nodes_forced(id_map[connection.from_node], connection.from_port, id_map[connection.to_node], connection.to_port);
	}
	for (const ShaderGraph::Connection &connection : in_data_arg.incoming_connections) {
		const int port = _find_group_port(in_data_arg.input_ports, connection.from_node, connection.from_port);
		group->connect_nodes_forced(group_input_id, port, id_map[connection.to_node], connection.to_port);
	}
	for (uint32_t i = 0; i < in_data_arg.output_ports.size(); i++) {
		const GroupPort &port = in_data_arg.output_ports[i];
		group->connect_nodes_forced(id_map[port.source_node], port.source_port, group_output_id, int(i));
	}

	return group;
}

void VisualShaderEditor::_make_group_from_selection() {
	GroupBuildData build_data;
	const String error = _gather_group_build_data(build_data);
	if (!error.is_empty()) {
		alert->set_text(error);
		alert->popup_centered();
		return;
	}
	if (build_data.node_ids.is_empty()) {
		return; // Nothing in the selection can be grouped.
	}

	const Ref<VisualShaderGroup> group = _build_group(build_data);
	if (group.is_null()) {
		return;
	}

	const VisualShader::Type type = get_current_shader_type();

	Ref<VisualShaderNodeGroup> group_node;
	group_node.instantiate();
	group_node->set_group(group);

	// Put the group node where the selection was before (roughly, since we don't know its final size).
	Vector2 position;
	for (const int id : build_data.node_ids) {
		position += _get_node_rect(id).get_center();
	}
	position /= (real_t)build_data.node_ids.size();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Make Group"));

	// Remove the group node before _delete_nodes() restores the original connections on undo, since both connect to the same outer input ports.
	const int group_node_id = edited_shader_graph->get_valid_node_id();

	for (uint32_t i = 0; i < build_data.input_ports.size(); i++) {
		const GroupPort &port = build_data.input_ports[i];
		undo_redo->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", type, port.source_node, port.source_port, group_node_id, int(i));
	}
	for (const ShaderGraph::Connection &connection : build_data.outgoing_connections) {
		const int port = _find_group_port(build_data.output_ports, connection.from_node, connection.from_port);
		undo_redo->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", type, group_node_id, port, connection.to_node, connection.to_port);
	}
	undo_redo->add_undo_method(edited_shader_graph.ptr(), "remove_node", group_node_id);
	undo_redo->add_undo_method(graph_plugin.ptr(), "remove_node", type, group_node_id, false);

	// Delete the selection before connecting the group node, since both connect to the same outer input ports.
	_delete_nodes(type, build_data.node_ids);

	if (visual_shader.is_valid() && group_edit_stack.is_empty()) {
		undo_redo->add_do_method(visual_shader.ptr(), "add_node", type, group_node, position, group_node_id);
	} else {
		undo_redo->add_do_method(edited_shader_graph.ptr(), "add_node", group_node, position, group_node_id);
	}
	undo_redo->add_do_method(graph_plugin.ptr(), "add_node", type, group_node_id, false, false);

	// Connect everything outside.
	for (uint32_t i = 0; i < build_data.input_ports.size(); i++) {
		const GroupPort &port = build_data.input_ports[i];
		undo_redo->add_do_method(edited_shader_graph.ptr(), "connect_nodes", port.source_node, port.source_port, group_node_id, int(i));
		undo_redo->add_do_method(graph_plugin.ptr(), "connect_nodes", type, port.source_node, port.source_port, group_node_id, int(i));
	}
	for (const ShaderGraph::Connection &connection : build_data.outgoing_connections) {
		const int port = _find_group_port(build_data.output_ports, connection.from_node, connection.from_port);
		undo_redo->add_do_method(edited_shader_graph.ptr(), "connect_nodes", group_node_id, port, connection.to_node, connection.to_port);
		undo_redo->add_do_method(graph_plugin.ptr(), "connect_nodes", type, group_node_id, port, connection.to_node, connection.to_port);
	}

	undo_redo->commit_action();

	graph->set_selected(graph->get_entity_or_null(itos(group_node_id)));
}

void VisualShaderEditor::_copy_nodes(bool in_cut) {
	_clear_copy_buffer();

	_dup_copy_nodes(get_current_shader_type(), copy_items_buffer, copy_connections_buffer);

	if (in_cut) {
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		_vs_create_action(TTR("Cut VisualShader Node(s)"));

		LocalVector<int> ids;
		for (const CopyItem &E : copy_items_buffer) {
			ids.push_back(E.id);
		}

		_delete_nodes(get_current_shader_type(), ids);

		undo_redo->commit_action();
	}
}

void VisualShaderEditor::_paste_nodes(bool in_use_custom_position, const Vector2 &in_custom_position) {
	if (copy_items_buffer.is_empty()) {
		return;
	}

	int type = get_current_shader_type();

	float scale = graph->get_zoom();

	Vector2 mpos;
	if (in_use_custom_position) {
		mpos = in_custom_position;
	} else {
		mpos = graph->get_local_mouse_position();
	}

	_dup_paste_nodes(type, copy_items_buffer, copy_connections_buffer, graph->get_scroll_offset() / scale + mpos / scale - selection_center, false);
}

void VisualShaderEditor::_type_selected(int in_id_arg) {
	int offset = _get_default_shader_type();
	if (mode & MODE_FLAGS_PARTICLES) {
		if (in_id_arg + offset > VisualShader::TYPE_PROCESS) {
			custom_mode_box->set_visible(false);
			custom_mode_enabled = false;
		} else {
			custom_mode_box->set_visible(true);
			if (custom_mode_box->is_pressed()) {
				custom_mode_enabled = true;
				offset += 3;
			}
		}
	}

	set_current_shader_type(VisualShader::Type(in_id_arg + offset));
	_update_available_nodes();
	_update_graph();

	graph->grab_focus(true);
}

void VisualShaderEditor::_custom_mode_toggled(bool in_enabled) {
	if (!(mode & MODE_FLAGS_PARTICLES)) {
		return;
	}
	custom_mode_enabled = in_enabled;
	int id = edit_type->get_selected() + 3;
	if (in_enabled) {
		set_current_shader_type(VisualShader::Type(id + 3));
	} else {
		set_current_shader_type(VisualShader::Type(id));
	}
	_update_options_menu();
	_update_graph();
}

void VisualShaderEditor::_input_select_item(Ref<VisualShaderNodeInput> in_input, const String &in_name_arg) {
	String prev_name = in_input->get_input_name();

	if (in_name_arg == prev_name) {
		return;
	}

	VisualShaderNode::PortType next_input_type = in_input->get_input_type_by_name(in_name_arg);
	VisualShaderNode::PortType prev_input_type = in_input->get_input_type_by_name(prev_name);

	bool type_changed = next_input_type != prev_input_type;

	EditorUndoRedoManager *undo_redo_man = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Visual Shader Input Type Changed"));

	undo_redo_man->add_do_method(in_input.ptr(), "set_input_name", in_name_arg);
	undo_redo_man->add_undo_method(in_input.ptr(), "set_input_name", prev_name);

	if (type_changed) {
		for (int type_id = 0; type_id < VisualShader::TYPE_MAX; type_id++) {
			VisualShader::Type type = VisualShader::Type(type_id);

			int id = edited_shader_graph->find_node_id(in_input);
			if (id != ShaderGraph::NODE_ID_INVALID) {
				bool is_expanded = in_input->is_output_port_expandable(0) && in_input->_is_output_port_expanded(0);

				int type_size = 0;
				if (is_expanded) {
					switch (next_input_type) {
						case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
							type_size = 2;
						} break;
						case VisualShaderNode::PORT_TYPE_VECTOR_3D: {
							type_size = 3;
						} break;
						case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
							type_size = 4;
						} break;
						default:
							break;
					}
				}

				List<ShaderGraph::Connection> conns;
				edited_shader_graph->get_node_connections(&conns);
				for (const ShaderGraph::Connection &E : conns) {
					int cn_from_node = E.from_node;
					int cn_from_port = E.from_port;
					int cn_to_node = E.to_node;
					int cn_to_port = E.to_port;

					if (cn_from_node == id) {
						bool is_incompatible_types = !edited_shader_graph->is_port_types_compatible(in_input->get_input_type_by_name(in_name_arg), edited_shader_graph->get_node(cn_to_node)->get_input_port_type(cn_to_port));

						if (is_incompatible_types || cn_from_port > type_size) {
							undo_redo_man->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", cn_from_node, cn_from_port, cn_to_node, cn_to_port);
							undo_redo_man->add_undo_method(edited_shader_graph.ptr(), "connect_nodes", cn_from_node, cn_from_port, cn_to_node, cn_to_port);
							undo_redo_man->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);
							undo_redo_man->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, cn_from_node, cn_from_port, cn_to_node, cn_to_port);
						}
					}
				}

				undo_redo_man->add_do_method(graph_plugin.ptr(), "update_node", type_id, id);
				undo_redo_man->add_undo_method(graph_plugin.ptr(), "update_node", type_id, id);
			}
		}
	}

	undo_redo_man->commit_action();
}

void VisualShaderEditor::_parameter_ref_select_item(Ref<VisualShaderNodeParameterRef> in_parameter_ref, const String &in_name_arg) {
	String prev_name = in_parameter_ref->get_parameter_name();

	if (in_name_arg == prev_name) {
		return;
	}

	bool type_changed = in_parameter_ref->get_parameter_type_by_name(in_name_arg) != in_parameter_ref->get_parameter_type_by_name(prev_name);

	EditorUndoRedoManager *undo_redo_man = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("ParameterRef Name Changed"));

	undo_redo_man->add_do_method(in_parameter_ref.ptr(), "set_parameter_name", in_name_arg);
	undo_redo_man->add_undo_method(in_parameter_ref.ptr(), "set_parameter_name", prev_name);

	// update output port
	for (int type_id = 0; type_id < VisualShader::TYPE_MAX; type_id++) {
		VisualShader::Type type = VisualShader::Type(type_id);
		int id = visual_shader->find_node_id(type, in_parameter_ref);
		if (id != ShaderGraph::NODE_ID_INVALID) {
			if (type_changed) {
				List<ShaderGraph::Connection> conns;
				visual_shader->get_node_connections(type, &conns);
				for (const ShaderGraph::Connection &E : conns) {
					if (E.from_node == id) {
						if (visual_shader->is_port_types_compatible(in_parameter_ref->get_parameter_type_by_name(in_name_arg), visual_shader->get_node(type, E.to_node)->get_input_port_type(E.to_port))) {
							continue;
						}
						undo_redo_man->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", E.from_node, E.from_port, E.to_node, E.to_port);
						undo_redo_man->add_undo_method(edited_shader_graph.ptr(), "connect_nodes", E.from_node, E.from_port, E.to_node, E.to_port);
						undo_redo_man->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
						undo_redo_man->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
					}
				}
			}
			undo_redo_man->add_do_method(graph_plugin.ptr(), "update_node", type_id, id);
			undo_redo_man->add_undo_method(graph_plugin.ptr(), "update_node", type_id, id);
			break;
		}
	}

	undo_redo_man->commit_action();
}

void VisualShaderEditor::_varying_select_item(Ref<VisualShaderNodeVarying> in_varying, const String &in_name_arg) {
	String prev_name = in_varying->get_varying_name();

	if (in_name_arg == prev_name) {
		return;
	}

	bool is_getter = Ref<VisualShaderNodeVaryingGetter>(in_varying.ptr()).is_valid();

	EditorUndoRedoManager *undo_redo_man = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Varying Name Changed"));

	undo_redo_man->add_do_method(in_varying.ptr(), "set_varying_name", in_name_arg);
	undo_redo_man->add_undo_method(in_varying.ptr(), "set_varying_name", prev_name);

	VisualShader::VaryingType vtype = in_varying->get_varying_type_by_name(in_name_arg);
	VisualShader::VaryingType prev_vtype = in_varying->get_varying_type_by_name(prev_name);

	bool type_changed = vtype != prev_vtype;

	if (type_changed) {
		undo_redo_man->add_do_method(in_varying.ptr(), "set_varying_type", vtype);
		undo_redo_man->add_undo_method(in_varying.ptr(), "set_varying_type", prev_vtype);
	}

	// update ports
	for (int type_id = 0; type_id < VisualShader::TYPE_MAX; type_id++) {
		VisualShader::Type type = VisualShader::Type(type_id);
		int id = visual_shader->find_node_id(type, in_varying);

		if (id != ShaderGraph::NODE_ID_INVALID) {
			if (type_changed) {
				List<ShaderGraph::Connection> conns;
				visual_shader->get_node_connections(type, &conns);

				for (const ShaderGraph::Connection &E : conns) {
					if (is_getter) {
						if (E.from_node == id) {
							if (visual_shader->is_port_types_compatible(in_varying->get_varying_type_by_name(in_name_arg), visual_shader->get_node(type, E.to_node)->get_input_port_type(E.to_port))) {
								continue;
							}
							undo_redo_man->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", E.from_node, E.from_port, E.to_node, E.to_port);
							undo_redo_man->add_undo_method(edited_shader_graph.ptr(), "connect_nodes", E.from_node, E.from_port, E.to_node, E.to_port);
							undo_redo_man->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
							undo_redo_man->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
						}
					} else {
						if (E.to_node == id) {
							if (visual_shader->is_port_types_compatible(in_varying->get_varying_type_by_name(in_name_arg), visual_shader->get_node(type, E.from_node)->get_output_port_type(E.from_port))) {
								continue;
							}
							undo_redo_man->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", E.from_node, E.from_port, E.to_node, E.to_port);
							undo_redo_man->add_undo_method(edited_shader_graph.ptr(), "connect_nodes", E.from_node, E.from_port, E.to_node, E.to_port);
							undo_redo_man->add_do_method(graph_plugin.ptr(), "disconnect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
							undo_redo_man->add_undo_method(graph_plugin.ptr(), "connect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
						}
					}
				}
			}

			undo_redo_man->add_do_method(graph_plugin.ptr(), "update_node", type_id, id);
			undo_redo_man->add_undo_method(graph_plugin.ptr(), "update_node", type_id, id);
			break;
		}
	}

	undo_redo_man->commit_action();
}

void VisualShaderEditor::_float_constant_selected(int in_which) {
	RETURN_IF_BAD_INDEX(in_which, MAX_FLOAT_CONST_DEFS);

	Ref<VisualShaderNodeFloatConstant> node = edited_shader_graph->get_node(selected_float_constant);
	RETURN_IF(node.is_null());

	if (Math::is_equal_approx(node->get_constant(), float_constant_defs[in_which].value)) {
		return; // same
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(vformat(TTR("Set Constant: %s"), float_constant_defs[in_which].name));
	undo_redo->add_do_method(node.ptr(), "set_constant", float_constant_defs[in_which].value);
	undo_redo->add_undo_method(node.ptr(), "set_constant", node->get_constant());
	undo_redo->commit_action();
}

void VisualShaderEditor::_member_filter_changed(const String &in_text) {
	_update_options_menu();
}

void VisualShaderEditor::_member_selected() {
	TreeItem *item = members->get_selected();

	if (item != nullptr && item->has_meta("id")) {
		members_dialog->get_ok_button()->set_disabled(false);
		highend_label->set_visible(add_options[item->get_meta("id")].highend);
		node_desc->set_text(_get_description(item->get_meta("id")));
	} else {
		highend_label->set_visible(false);
		members_dialog->get_ok_button()->set_disabled(true);
		node_desc->set_text("");
	}
}

void VisualShaderEditor::_member_create() {
	TreeItem *item = members->get_selected();
	if (item != nullptr && item->has_meta("id")) {
		int idx = members->get_selected()->get_meta("id");
		if (connection_node_insert_requested) {
			from_node = String(clicked_connection->from_node).to_int();
			from_slot = clicked_connection->from_port;
			to_node = String(clicked_connection->to_node).to_int();
			to_slot = clicked_connection->to_port;

			connection_node_insert_requested = false;

			saved_node_pos_dirty = true;

			// Find both graph nodes and get their positions.
			GraphNode *from_graph_element = Object::cast_to<GraphNode>(graph->get_entity(itos(from_node)));
			GraphNode *to_graph_element = Object::cast_to<GraphNode>(graph->get_entity(itos(to_node)));

			RETURN_IF_NULL(from_graph_element);
			RETURN_IF_NULL(to_graph_element);

			// Since the size of the node to add is not known yet, it's not possible to center it exactly.
			float zoom = graph->get_zoom();
			saved_node_pos = 0.5 * (from_graph_element->get_position() + zoom * from_graph_element->get_output_port_position(from_slot) + to_graph_element->get_position() + zoom * to_graph_element->get_input_port_position(to_slot));
		}
		_add_node(idx, add_options[idx].ops);
		members_dialog->hide();
	}
}

void VisualShaderEditor::_member_cancel() {
	to_node = -1;
	to_slot = -1;
	from_node = -1;
	from_slot = -1;
	connection_node_insert_requested = false;
}

void VisualShaderEditor::_update_varying_tree() {
	varyings->clear();
	TreeItem *root = varyings->create_item();

	int count = visual_shader->get_varyings_count();

	for (int i = 0; i < count; i++) {
		const VisualShader::Varying *varying = visual_shader->get_varying_by_index(i);

		if (varying) {
			TreeItem *item = varyings->create_item(root);
			item->set_text(0, varying->name);

			if (i == 0) {
				item->select(0);
			}

			switch (varying->type) {
				case VisualShader::VARYING_TYPE_FLOAT:
					item->set_icon(0, EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("float"), EditorStringName(EditorIcons)));
					break;
				case VisualShader::VARYING_TYPE_INT:
					item->set_icon(0, EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("int"), EditorStringName(EditorIcons)));
					break;
				case VisualShader::VARYING_TYPE_UINT:
					item->set_icon(0, EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("uint"), EditorStringName(EditorIcons)));
					break;
				case VisualShader::VARYING_TYPE_VECTOR_2D:
					item->set_icon(0, EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Vector2"), EditorStringName(EditorIcons)));
					break;
				case VisualShader::VARYING_TYPE_VECTOR_3D:
					item->set_icon(0, EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Vector3"), EditorStringName(EditorIcons)));
					break;
				case VisualShader::VARYING_TYPE_VECTOR_4D:
					item->set_icon(0, EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Vector4"), EditorStringName(EditorIcons)));
					break;
				case VisualShader::VARYING_TYPE_BOOLEAN:
					item->set_icon(0, EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("bool"), EditorStringName(EditorIcons)));
					break;
				case VisualShader::VARYING_TYPE_TRANSFORM:
					item->set_icon(0, EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Transform3D"), EditorStringName(EditorIcons)));
					break;
				default:
					break;
			}
		}
	}

	varying_button->get_popup()->set_item_disabled(int(VaryingMenuOptions::REMOVE), count == 0);
}

void VisualShaderEditor::_varying_create() {
	_add_varying(varying_name->get_text(), (VisualShader::VaryingMode)varying_mode->get_selected(), (VisualShader::VaryingType)varying_type->get_selected());
	add_varying_dialog->hide();
}

void VisualShaderEditor::_varying_validate() {
	bool has_error = false;
	String error;
	String varname = varying_name->get_text();

	if (!varname.is_valid_ascii_identifier()) {
		error += TTR("Invalid name for varying.");
		has_error = true;
	} else if (visual_shader->has_varying(varname)) {
		error += TTR("Varying with that name already exists.");
		has_error = true;
	}

	if (varying_type->get_selected() == 6 && varying_mode->get_selected() == VisualShader::VaryingMode::VARYING_MODE_VERTEX_TO_FRAG_LIGHT) {
		if (has_error) {
			error += "\n";
		}
		error += vformat(TTR("Boolean type cannot be used with `%s` varying mode."), U"Vertex → [Fragment, Light]");
		has_error = true;
	}

	if (has_error) {
		varying_error_label->show();
		varying_error_label->set_text(error);
		add_varying_dialog->get_ok_button()->set_disabled(true);
	} else {
		varying_error_label->hide();
		varying_error_label->set_text("");
		add_varying_dialog->get_ok_button()->set_disabled(false);
	}
	add_varying_dialog->reset_size();
}

void VisualShaderEditor::_varying_type_changed(int in_index) {
	_varying_validate();
}

void VisualShaderEditor::_varying_mode_changed(int in_index) {
	_varying_validate();
}

void VisualShaderEditor::_varying_name_changed(const String &in_name_arg) {
	_varying_validate();
}

void VisualShaderEditor::_varying_deleted() {
	TreeItem *item = varyings->get_selected();

	if (item != nullptr) {
		_remove_varying(item->get_text(0));
		remove_varying_dialog->hide();
	}
}

void VisualShaderEditor::_varying_selected() {
	add_varying_dialog->get_ok_button()->set_disabled(false);
}

void VisualShaderEditor::_varying_unselected() {
	add_varying_dialog->get_ok_button()->set_disabled(true);
}

void VisualShaderEditor::_tools_menu_option(int in_idx_arg) {
	TreeItem *category = members->get_root()->get_first_child();

	switch (in_idx_arg) {
		case EXPAND_ALL:

			while (category) {
				category->set_collapsed(false);
				TreeItem *sub_category = category->get_first_child();
				while (sub_category) {
					sub_category->set_collapsed(false);
					sub_category = sub_category->get_next();
				}
				category = category->get_next();
			}

			break;

		case COLLAPSE_ALL:

			while (category) {
				category->set_collapsed(true);
				TreeItem *sub_category = category->get_first_child();
				while (sub_category) {
					sub_category->set_collapsed(true);
					sub_category = sub_category->get_next();
				}
				category = category->get_next();
			}

			break;
		default:
			break;
	}
}

void VisualShaderEditor::_node_menu_id_pressed(int in_idx_arg) {
	switch (NodeMenuOptions(in_idx_arg)) {
		case NodeMenuOptions::ADD:
			_show_members_dialog(true);
			break;
		case NodeMenuOptions::CUT:
			_copy_nodes(true);
			break;
		case NodeMenuOptions::COPY:
			_copy_nodes(false);
			break;
		case NodeMenuOptions::PASTE:
			_paste_nodes(true, menu_point);
			break;
		case NodeMenuOptions::DELETE_:
			_delete_nodes_request(TypedArray<StringName>());
			break;
		case NodeMenuOptions::DUPLICATE:
			_duplicate_nodes();
			break;
		case NodeMenuOptions::MAKE_GROUP:
			_make_group_from_selection();
			break;
		case NodeMenuOptions::CLEAR_COPY_BUFFER:
			_clear_copy_buffer();
			break;
		case NodeMenuOptions::CONVERT_CONSTANTS_TO_PARAMETERS:
			_convert_constants_to_parameters(false);
			break;
		case NodeMenuOptions::CONVERT_PARAMETERS_TO_CONSTANTS:
			_convert_constants_to_parameters(true);
			break;
		case NodeMenuOptions::UNLINK_FROM_PARENT_FRAME:
			_detach_nodes_from_frame_request();
			break;
		case NodeMenuOptions::SET_FRAME_TITLE:
			_frame_title_popup_show(get_screen_position() + get_local_mouse_position(), selected_frame);
			break;
		case NodeMenuOptions::ENABLE_FRAME_COLOR:
			_frame_color_enabled_changed(selected_frame);
			break;
		case NodeMenuOptions::SET_FRAME_COLOR:
			_frame_color_popup_show(get_screen_position() + get_local_mouse_position(), selected_frame);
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
			EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
			_vs_create_action(TTR("Disconnect"));
			undo_redo->add_do_method(edited_shader_graph.ptr(), "disconnect_nodes", String(clicked_connection->from_node).to_int(), clicked_connection->from_port, String(clicked_connection->to_node).to_int(), clicked_connection->to_port);
			undo_redo->add_undo_method(edited_shader_graph.ptr(), "connect_nodes", String(clicked_connection->from_node).to_int(), clicked_connection->from_port, String(clicked_connection->to_node).to_int(), clicked_connection->to_port);
			undo_redo->add_do_method(graph_plugin.ptr(), "disconnect_nodes", get_current_shader_type(), String(clicked_connection->from_node).to_int(), clicked_connection->from_port, String(clicked_connection->to_node).to_int(), clicked_connection->to_port);
			undo_redo->add_undo_method(graph_plugin.ptr(), "connect_nodes", get_current_shader_type(), String(clicked_connection->from_node).to_int(), clicked_connection->from_port, String(clicked_connection->to_node).to_int(), clicked_connection->to_port);
			undo_redo->commit_action();
		} break;
		case ConnectionMenuOptions::INSERT_NEW_NODE: {
			VisualShaderNode::PortType input_port_type = VisualShaderNode::PORT_TYPE_MAX;
			VisualShaderNode::PortType output_port_type = VisualShaderNode::PORT_TYPE_MAX;
			Ref<VisualShaderNode> node1 = edited_shader_graph->get_node(String(clicked_connection->from_node).to_int());
			if (node1.is_valid()) {
				output_port_type = node1->get_output_port_type(from_slot);
			}
			Ref<VisualShaderNode> node2 = edited_shader_graph->get_node(String(clicked_connection->to_node).to_int());
			if (node2.is_valid()) {
				input_port_type = node2->get_input_port_type(to_slot);
			}

			connection_node_insert_requested = true;
			_show_members_dialog(true, input_port_type, output_port_type);
		} break;
		case ConnectionMenuOptions::INSERT_NEW_REROUTE: {
			from_node = String(clicked_connection->from_node).to_int();
			from_slot = clicked_connection->from_port;
			to_node = String(clicked_connection->to_node).to_int();
			to_slot = clicked_connection->to_port;

			// Manual offset to place the port exactly at the mouse position.
			saved_node_pos -= Vector2(11 * EDSCALE * graph->get_zoom(), 50 * EDSCALE * graph->get_zoom());

			// Find reroute addoptions.
			int idx = -1;
			for (int i = 0; i < add_options.size(); i++) {
				if (add_options[i].name == "Reroute") {
					idx = i;
					break;
				}
			}
			_add_node(idx, add_options[idx].ops);
		} break;
		case ConnectionMenuOptions::MAKE_GROUP: {
			_make_group_from_selection();
		} break;
		default:
			break;
	}
}

Variant VisualShaderEditor::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	if (in_point == Vector2(Math::INF, Math::INF)) {
		return Variant();
	}

	if (in_from == members) {
		TreeItem *it = members->get_item_at_position(in_point);
		if (!it) {
			return Variant();
		}
		if (!it->has_meta("id")) {
			return Variant();
		}

		int id = it->get_meta("id");
		AddOption op = add_options[id];

		Dictionary d;
		d["id"] = id;

		Label *label = heap_new(Label);
		label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
		label->set_text(it->get_text(0));
		label->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		set_drag_preview(label);
		return d;
	}
	return Variant();
}

bool VisualShaderEditor::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	if (in_point == Vector2(Math::INF, Math::INF)) {
		return false;
	}

	if (in_from == graph) {
		Dictionary d = in_data_arg;

		if (d.has("id")) {
			return true;
		}
		if (d.has("files")) {
			return true;
		}
	}

	return false;
}

int VisualShaderEditor::_option_for_dropped_type(const String &in_type) const {
	if (in_type == "CurveTexture") {
		return curve_node_option_idx;
	}
	if (in_type == "CurveXYZTexture") {
		return curve_xyz_node_option_idx;
	}
	const auto parent = ClassRegistry::get_parent_class(in_type);
	if (parent == "Texture2D") {
		return texture2d_node_option_idx;
	}
	if (in_type == "Texture2DArray") {
		return texture2d_array_node_option_idx;
	}
	if (parent == "Texture3D") {
		return texture3d_node_option_idx;
	}
	if (in_type == "Cubemap") {
		return cubemap_node_option_idx;
	}
	const bool in_start_stage = get_current_shader_type() == VisualShader::TYPE_START || get_current_shader_type() == VisualShader::TYPE_START_CUSTOM;
	if (in_type == "Mesh" && visual_shader->get_mode() == Shader::MODE_PARTICLES && in_start_stage) {
		return mesh_emitter_option_idx;
	}
	return -1;
}

void VisualShaderEditor::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (in_point == Vector2(Math::INF, Math::INF)) {
		return;
	}

	if (in_from == graph) {
		Dictionary d = in_data_arg;

		if (d.has("id")) {
			int idx = d["id"];
			saved_node_pos = in_point;
			saved_node_pos_dirty = true;
			_add_node(idx, add_options[idx].ops);
		} else if (d.has("files")) {
			EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
			_vs_create_action(TTR("Add Node(s) to Visual Shader"));

			if (d["files"].get_type() == Variant::PACKED_STRING_ARRAY) {
				const PackedStringArray files = d["files"];
				for (int i = 0; i < files.size(); i++) {
					const int option = _option_for_dropped_type(ResourceLoader::get_resource_type(files[i]));
					if (option < 0) {
						continue;
					}
					saved_node_pos = in_point + Vector2(0, i * 250 * EDSCALE);
					saved_node_pos_dirty = true;
					_add_node(option, {}, files[i], i);
				}
			}
			undo_redo->commit_action();
		}
	}
}

void VisualShaderEditor::_show_preview_text() {
	code_preview_showed = !code_preview_showed;
	if (code_preview_showed) {
		if (code_preview_first) {
			code_preview_window->set_size(Size2(400 * EDSCALE, 600 * EDSCALE));
			code_preview_window->popup_centered();
			code_preview_first = false;
		} else {
			code_preview_window->popup();
		}

		if (pending_update_preview) {
			_update_preview();
			pending_update_preview = false;
		}
	} else {
		code_preview_window->hide();
	}
}

void VisualShaderEditor::_preview_close_requested() {
	code_preview_showed = false;
	code_preview_button->set_pressed(false);
}

static ShaderLanguage::DataType _visual_shader_editor_get_global_shader_uniform_type(const StringName &in_variable) {
	RenderingSystemEnums::GlobalShaderParameterType gvt = RS::get_singleton()->global_shader_parameter_get_type(in_variable);
	return (ShaderLanguage::DataType)RS::global_shader_uniform_type_get_shader_datatype(gvt);
}

void VisualShaderEditor::_update_preview() {
	if (!code_preview_showed) {
		pending_update_preview = true;
		return;
	}

	String code = visual_shader->get_code();

	preview_text->set_text(code);

	ShaderLanguage::ShaderCompileInfo info;
	info.functions = ShaderTypes::get_singleton()->get_functions(RenderingSystemEnums::ShaderMode(visual_shader->get_mode()));
	info.render_modes = ShaderTypes::get_singleton()->get_modes(RenderingSystemEnums::ShaderMode(visual_shader->get_mode()));
	info.stencil_modes = ShaderTypes::get_singleton()->get_stencil_modes(RenderingSystemEnums::ShaderMode(visual_shader->get_mode()));
	info.shader_types = ShaderTypes::get_singleton()->get_types();
	info.global_shader_uniform_type_func = _visual_shader_editor_get_global_shader_uniform_type;

	for (int i = 0; i < preview_text->get_line_count(); i++) {
		preview_text->set_line_background_color(i, Color(0, 0, 0, 0));
	}

	String preprocessed_code;
	{
		String path = visual_shader->get_path();
		String error_pp;
		List<ShaderPreprocessor::FilePosition> err_positions;
		ShaderPreprocessor preprocessor;
		Error err = preprocessor.preprocess_for_editor(code, path, preprocessed_code, &error_pp, &err_positions);
		if (err != OK) {
			RETURN_IF(err_positions.is_empty());

			String file = err_positions.front()->get().file;
			int err_line = err_positions.front()->get().line;
			Color error_line_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/mark_color");
			preview_text->set_line_background_color(err_line - 1, error_line_color);
			error_panel->show();

			error_label->set_text("error(" + file + ":" + itos(err_line) + "): " + error_pp);
			shader_error = true;
			return;
		}
	}

	ShaderLanguage sl;
	Error err = sl.compile(preprocessed_code, info);
	if (err != OK) {
		int err_line;
		String err_text;
		Vector<ShaderLanguage::FilePosition> include_positions = sl.get_include_positions();
		if (include_positions.size() > 1) {
			// Error is in an include.
			err_line = include_positions[0].line;
			err_text = "error(" + itos(err_line) + ") in include " + include_positions[include_positions.size() - 1].file + ":" + itos(include_positions[include_positions.size() - 1].line) + ": " + sl.get_error_text();
		} else {
			err_line = sl.get_error_line();
			err_text = "error(" + itos(err_line) + "): " + sl.get_error_text();
		}

		Color error_line_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/mark_color");
		preview_text->set_line_background_color(err_line - 1, error_line_color);
		error_panel->show();

		error_label->set_text(err_text);
		shader_error = true;
	} else {
		error_panel->hide();
		shader_error = false;
	}
}

void VisualShaderEditor::_update_next_previews(int in_node_id) {
	VisualShader::Type type = get_current_shader_type();

	LocalVector<int> nodes;
	_get_next_nodes_recursively(type, in_node_id, nodes);

	for (int node_id : nodes) {
		if (graph_plugin->is_preview_visible(node_id)) {
			graph_plugin->update_node_deferred(type, node_id);
		}
	}
}

void VisualShaderEditor::_get_next_nodes_recursively(VisualShader::Type in_type_arg, int in_node_id, LocalVector<int> &out_nodes) const {
	const LocalVector<int> &next_connections = edited_shader_graph->get_next_connected_node_ids(in_node_id);

	for (int node_id : next_connections) {
		out_nodes.push_back(node_id);
		_get_next_nodes_recursively(in_type_arg, node_id, out_nodes);
	}
}

void VisualShaderEditor::_visibility_changed() {
	if (!is_visible()) {
		if (code_preview_window->is_visible()) {
			code_preview_button->set_pressed(false);
			code_preview_window->hide();
			code_preview_showed = false;
		}
	}
}

void VisualShaderEditor::_show_shader_preview() {
	shader_preview_showed = !shader_preview_showed;
	if (shader_preview_showed) {
		shader_preview_vbox->show();
	} else {
		shader_preview_vbox->hide();

		_param_unselected();
	}
}

void VisualShaderEditor::register_members() {
	ClassRegistry::bind_method("_update_available_nodes", &VisualShaderEditor::_update_available_nodes);
	ClassRegistry::bind_method("_update_graph", &VisualShaderEditor::_update_graph);
	ClassRegistry::bind_method("_input_select_item", &VisualShaderEditor::_input_select_item);
	ClassRegistry::bind_method("_parameter_ref_select_item", &VisualShaderEditor::_parameter_ref_select_item);
	ClassRegistry::bind_method("_varying_select_item", &VisualShaderEditor::_varying_select_item);
	ClassRegistry::bind_method("_set_node_size", &VisualShaderEditor::_set_node_size);
	ClassRegistry::bind_method("_update_parameters", &VisualShaderEditor::_update_parameters);
	ClassRegistry::bind_method("_update_varyings", &VisualShaderEditor::_update_varyings);
	ClassRegistry::bind_method("_update_varying_tree", &VisualShaderEditor::_update_varying_tree);
	ClassRegistry::bind_method("_set_mode", &VisualShaderEditor::_set_mode);
	ClassRegistry::bind_method("_restore_graph_context", &VisualShaderEditor::_restore_graph_context);
	ClassRegistry::bind_method("_update_constant", &VisualShaderEditor::_update_constant);
	ClassRegistry::bind_method("_update_parameter", &VisualShaderEditor::_update_parameter);
	ClassRegistry::bind_method("_update_next_previews", &VisualShaderEditor::_update_next_previews);
	ClassRegistry::bind_method("_update_current_param", &VisualShaderEditor::_update_current_param);
}

ScriptEditorBase *VisualShaderEditor::create_editor(const Ref<Resource> &in_resource) {
	if (Object::cast_to<VisualShader>(*in_resource)) {
		return heap_new(VisualShaderEditor);
	}
	return nullptr;
}

void VisualShaderEditor::register_editor() {
	ScriptEditor::register_create_script_editor_function(create_editor);
}

VisualShaderEditor::VisualShaderEditor() {
	vs_editor_cache.instantiate();
	vs_editor_cache->load(EditorPaths::get_singleton()->get_project_settings_dir().path_join("vs_editor_cache.cfg"));

	ShaderLanguage::get_keyword_list(&keyword_list);
	EditorNode::get_singleton()->connect("resource_saved", member_callable(this, &VisualShaderEditor::_resource_saved));
	FileSystemDock::get_singleton()->get_script_create_dialog()->connect("script_created", member_callable(this, &VisualShaderEditor::_script_created));
	FileSystemDock::get_singleton()->connect("resource_removed", member_callable(this, &VisualShaderEditor::_resource_removed));

	HSplitContainer *main_box = heap_new(HSplitContainer);
	main_box->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	main_box->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(main_box);

	_build_graph(main_box);
	_build_toolbar();
	_build_code_preview();
	_build_context_menus();
	_build_preview_pane(main_box);
	_build_members_dialog();
	_build_varying_dialogs();
	_build_frame_popups();
	_build_node_catalogue();
	_build_support_objects();
}

VisualShaderEditor::~VisualShaderEditor() {
	save_editor_layout();
	if (EditorNode::get_editor_data().get_edited_scene_count() > 0) { // Avoid crash on shutdown.
		EditorUndoRedoManager::get_singleton()->clear_history(); // To prevent undo on deleted graphs.
	}
}

class VisualShaderNodePluginInputEditor : public OptionButton {
	ORBLIT_CLASS(VisualShaderNodePluginInputEditor, OptionButton);

	VisualShaderEditor *editor = nullptr;
	Ref<VisualShaderNodeInput> input;

public:
	void _notification(int in_what) {
		switch (in_what) {
			case NOTIFICATION_START: {
				connect(SCENE_NAME(item_selected), member_callable(this, &VisualShaderNodePluginInputEditor::_item_selected));
			} break;
		}
	}

	void _item_selected(int in_item) {
		editor->call_deferred(CACHED_NAME("_input_select_item"), input, get_item_metadata(in_item));
	}

	void setup(VisualShaderEditor *in_editor_arg, const Ref<VisualShaderNodeInput> &in_input) {
		set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);

		editor = in_editor_arg;
		input = in_input;

		add_item(TTR("[None]"));
		set_item_metadata(-1, "[None]");

		int to_select = -1;
		for (int i = 0; i < input->get_input_index_count(); i++) {
			if (input->get_input_name() == input->get_input_index_name(i)) {
				to_select = i + 1;
			}
			add_icon_item(EditorNode::get_singleton()->get_editor_theme()->get_icon(VisualShaderNode::get_port_type_icon_name(input->get_input_index_type(i)), EditorStringName(EditorIcons)), input->get_input_index_name(i));
			set_item_metadata(-1, input->get_input_index_name(i));
		}

		if (to_select >= 0) {
			select(to_select);
		}
	}
};

////////////////

class VisualShaderNodePluginVaryingEditor : public OptionButton {
	ORBLIT_CLASS(VisualShaderNodePluginVaryingEditor, OptionButton);

	VisualShaderEditor *editor = nullptr;
	Ref<VisualShaderNodeVarying> varying;

public:
	void _notification(int in_what) {
		if (in_what == NOTIFICATION_START) {
			connect(SCENE_NAME(item_selected), member_callable(this, &VisualShaderNodePluginVaryingEditor::_item_selected));
		}
	}

	void _item_selected(int in_item) {
		editor->call_deferred(CACHED_NAME("_varying_select_item"), varying, get_item_metadata(in_item));
	}

	void setup(VisualShaderEditor *in_editor_arg, const Ref<VisualShaderNodeVarying> &in_varying, VisualShader::Type in_type_arg) {
		set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);

		editor = in_editor_arg;
		varying = in_varying;

		bool is_getter = Ref<VisualShaderNodeVaryingGetter>(in_varying.ptr()).is_valid();

		add_item(TTR("[None]"));
		set_item_metadata(-1, "[None]");

		int to_select = -1;
		for (int i = 0, j = 0; i < varying->get_varyings_count(); i++) {
			VisualShader::VaryingMode mode = varying->get_varying_mode_by_index(i);
			if (is_getter) {
				if (mode == VisualShader::VARYING_MODE_FRAG_TO_LIGHT) {
					if (in_type_arg != VisualShader::TYPE_LIGHT) {
						j++;
						continue;
					}
				} else {
					if (in_type_arg != VisualShader::TYPE_FRAGMENT && in_type_arg != VisualShader::TYPE_LIGHT) {
						j++;
						continue;
					}
				}
			} else {
				if (mode == VisualShader::VARYING_MODE_FRAG_TO_LIGHT) {
					if (in_type_arg != VisualShader::TYPE_FRAGMENT) {
						j++;
						continue;
					}
				} else {
					if (in_type_arg != VisualShader::TYPE_VERTEX) {
						j++;
						continue;
					}
				}
			}
			if (varying->get_varying_name() == varying->get_varying_name_by_index(i)) {
				to_select = i - j + 1;
			}
			add_icon_item(EditorNode::get_singleton()->get_editor_theme()->get_icon(VisualShaderNode::get_port_type_icon_name((VisualShaderNode::PortType)varying->get_varying_type_by_index(i)), EditorStringName(EditorIcons)), varying->get_varying_name_by_index(i));
			set_item_metadata(-1, varying->get_varying_name_by_index(i));
		}

		if (to_select >= 0) {
			select(to_select);
		}
	}
};

////////////////

class VisualShaderNodePluginParameterRefEditor : public OptionButton {
	ORBLIT_CLASS(VisualShaderNodePluginParameterRefEditor, OptionButton);

	VisualShaderEditor *editor = nullptr;
	Ref<VisualShaderNodeParameterRef> parameter_ref;

public:
	void _notification(int in_what) {
		switch (in_what) {
			case NOTIFICATION_START: {
				connect(SCENE_NAME(item_selected), member_callable(this, &VisualShaderNodePluginParameterRefEditor::_item_selected));
			} break;
		}
	}

	void _item_selected(int in_item) {
		editor->call_deferred(CACHED_NAME("_parameter_ref_select_item"), parameter_ref, get_item_metadata(in_item));
	}

	void setup(VisualShaderEditor *in_editor_arg, const Ref<VisualShaderNodeParameterRef> &in_parameter_ref) {
		set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);

		editor = in_editor_arg;
		parameter_ref = in_parameter_ref;

		Ref<Texture2D> type_icon[] = {
			EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("float"), EditorStringName(EditorIcons)),
			EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("int"), EditorStringName(EditorIcons)),
			EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("uint"), EditorStringName(EditorIcons)),
			EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("bool"), EditorStringName(EditorIcons)),
			EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Vector2"), EditorStringName(EditorIcons)),
			EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Vector3"), EditorStringName(EditorIcons)),
			EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Vector4"), EditorStringName(EditorIcons)),
			EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Transform3D"), EditorStringName(EditorIcons)),
			EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Color"), EditorStringName(EditorIcons)),
			EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("ImageTexture"), EditorStringName(EditorIcons)),
		};

		add_item(TTR("[None]"));
		set_item_metadata(-1, "[None]");

		int to_select = -1;
		for (int i = 0; i < in_parameter_ref->get_parameters_count(); i++) {
			if (in_parameter_ref->get_parameter_name() == in_parameter_ref->get_parameter_name_by_index(i)) {
				to_select = i + 1;
			}
			add_icon_item(type_icon[in_parameter_ref->get_parameter_type_by_index(i)], in_parameter_ref->get_parameter_name_by_index(i));
			set_item_metadata(-1, in_parameter_ref->get_parameter_name_by_index(i));
		}

		if (to_select >= 0) {
			select(to_select);
		}
	}
};

////////////////

class VisualShaderNodePluginDefaultEditor : public VBoxContainer {
	ORBLIT_CLASS(VisualShaderNodePluginDefaultEditor, VBoxContainer);
	VisualShaderEditor *editor = nullptr;
	Ref<Resource> parent_resource;
	int node_id = 0;
	VisualShader::Type shader_type;

public:
	void _property_changed(const String &in_property, const Variant &in_value, const String &in_field = "", bool in_changing = false) {
		if (in_changing) {
			return;
		}

		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();

		updating = true;
		editor->_vs_create_action(vformat(TTR("Edit Visual Property: %s"), in_property), UndoRedo::MERGE_ENDS);
		undo_redo->add_do_property(node.ptr(), in_property, in_value);
		undo_redo->add_undo_property(node.ptr(), in_property, node->get(in_property));

		Ref<VisualShaderNode> vsnode = editor->get_shader_graph()->get_node(node_id);
		RETURN_IF(vsnode.is_null());

		// Check for invalid connections due to removed ports.
		// We need to know the new state of the node to generate the proper undo/redo instructions.
		// Quite hacky but the best way I could come up with for now.
		Ref<VisualShaderNode> vsnode_new = vsnode->duplicate();
		vsnode_new->set(in_property, in_value);
		const int input_port_count = vsnode_new->get_input_port_count();
		const int output_port_count = vsnode_new->get_expanded_output_port_count();

		List<ShaderGraph::Connection> conns;
		editor->get_shader_graph()->get_node_connections(&conns);
		VisualShaderGraphPlugin *graph_plugin = editor->get_graph_plugin();
		bool undo_node_already_updated = false;
		for (const ShaderGraph::Connection &c : conns) {
			if ((c.from_node == node_id && c.from_port >= output_port_count) || (c.to_node == node_id && c.to_port >= input_port_count)) {
				undo_redo->add_do_method(editor->get_shader_graph().ptr(), "disconnect_nodes", c.from_node, c.from_port, c.to_node, c.to_port);
				undo_redo->add_do_method(graph_plugin, "disconnect_nodes", shader_type, c.from_node, c.from_port, c.to_node, c.to_port);
				// We need to update the node before reconnecting to avoid accessing a non-existing port.
				undo_redo->add_undo_method(graph_plugin, "update_node_deferred", shader_type, node_id);
				undo_node_already_updated = true;
				undo_redo->add_undo_method(editor->get_shader_graph().ptr(), "connect_nodes", c.from_node, c.from_port, c.to_node, c.to_port);
				undo_redo->add_undo_method(graph_plugin, "connect_nodes", shader_type, c.from_node, c.from_port, c.to_node, c.to_port);
			}
		}

		if (in_value.get_type() == Variant::OBJECT) {
			Ref<Resource> prev_res = vsnode->get(in_property);
			Ref<Resource> curr_res = in_value;

			if (curr_res.is_null()) {
				undo_redo->add_do_method(this, "_open_inspector", (Ref<Resource>)parent_resource.ptr());
			} else {
				undo_redo->add_do_method(this, "_open_inspector", (Ref<Resource>)curr_res.ptr());
			}
			if (prev_res.is_valid()) {
				undo_redo->add_undo_method(this, "_open_inspector", (Ref<Resource>)prev_res.ptr());
			} else {
				undo_redo->add_undo_method(this, "_open_inspector", (Ref<Resource>)parent_resource.ptr());
			}
		}
		if (in_property != "constant") {
			if (graph_plugin) {
				undo_redo->add_do_method(editor, "_update_next_previews", node_id);
				undo_redo->add_undo_method(editor, "_update_next_previews", node_id);
				undo_redo->add_do_method(graph_plugin, "update_node_deferred", shader_type, node_id);
				if (!undo_node_already_updated) {
					undo_redo->add_undo_method(graph_plugin, "update_node_deferred", shader_type, node_id);
				}
			}
		}

		undo_redo->commit_action();

		updating = false;
	}

	void _node_changed() {
		if (updating) {
			return;
		}
		for (int i = 0; i < properties.size(); i++) {
			properties[i]->update_property();
		}
	}

	void _resource_selected(const String &in_path, Ref<Resource> in_resource) {
		_open_inspector(in_resource);
	}

	void _open_inspector(Ref<Resource> in_resource) {
		InspectorDock::get_inspector_singleton()->edit(in_resource.ptr());
	}

	bool updating = false;
	Ref<VisualShaderNode> node;
	Vector<EditorProperty *> properties;
	Vector<Label *> prop_names;

	void _show_prop_names(bool in_show) {
		for (int i = 0; i < prop_names.size(); i++) {
			prop_names[i]->set_visible(in_show);
		}
	}

	void setup(VisualShaderEditor *in_editor_arg, Ref<Resource> in_parent_resource, const Vector<EditorProperty *> &in_properties, const Vector<StringName> &in_names, const HashMap<StringName, String> &in_overrided_names, Ref<VisualShaderNode> in_node_arg) {
		editor = in_editor_arg;
		parent_resource = in_parent_resource;
		updating = false;
		node = in_node_arg;
		properties = in_properties;

		node_id = (int)in_node_arg->get_meta("id");
		shader_type = VisualShader::Type((int)in_node_arg->get_meta("shader_type"));

		for (int i = 0; i < in_properties.size(); i++) {
			HBoxContainer *hbox = heap_new(HBoxContainer);
			hbox->set_h_size_flags(SIZE_EXPAND_FILL);
			add_child(hbox);

			Label *prop_name = heap_new(Label);
			prop_name->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
			String prop_name_str = in_names[i];
			if (in_overrided_names.has(in_names[i])) {
				prop_name_str = in_overrided_names[in_names[i]] + ":";
			} else {
				prop_name_str = prop_name_str.capitalize() + ":";
			}
			prop_name->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED); // TODO: Implement proper translation switch.
			prop_name->set_text(prop_name_str);
			prop_name->set_visible(false);
			hbox->add_child(prop_name);
			prop_names.push_back(prop_name);

			in_properties[i]->set_h_size_flags(SIZE_EXPAND_FILL);
			hbox->add_child(in_properties[i]);

			bool res_prop = Object::cast_to<EditorPropertyResource>(in_properties[i]);
			if (res_prop) {
				in_properties[i]->connect("resource_selected", member_callable(this, &VisualShaderNodePluginDefaultEditor::_resource_selected));
			}

			properties[i]->connect("property_changed", member_callable(this, &VisualShaderNodePluginDefaultEditor::_property_changed));
			properties[i]->set_object_and_property(node.ptr(), in_names[i]);
			properties[i]->update_property();
			properties[i]->set_name_split_ratio(0);
		}
		node->connect_changed(member_callable(this, &VisualShaderNodePluginDefaultEditor::_node_changed));
	}

	static void register_members() {
		ClassRegistry::bind_method("_open_inspector", &VisualShaderNodePluginDefaultEditor::_open_inspector); // Used by UndoRedo.
		ClassRegistry::bind_method("_show_prop_names", &VisualShaderNodePluginDefaultEditor::_show_prop_names); // Used with call_deferred.
	}
};

Control *VisualShaderNodePluginDefault::create_editor(const Ref<Resource> &in_parent_resource, const Ref<VisualShaderNode> &in_node_arg) {
	Ref<VisualShader> in_shader = Ref<VisualShader>(in_parent_resource.ptr());

	if (in_shader.is_valid() && (in_node_arg->is_class("VisualShaderNodeVaryingGetter") || in_node_arg->is_class("VisualShaderNodeVaryingSetter"))) {
		VisualShaderNodePluginVaryingEditor *editor = heap_new(VisualShaderNodePluginVaryingEditor);
		editor->setup(vseditor, in_node_arg, vseditor->get_current_shader_type());
		return editor;
	}

	if (in_node_arg->is_class("VisualShaderNodeParameterRef")) {
		VisualShaderNodePluginParameterRefEditor *editor = heap_new(VisualShaderNodePluginParameterRefEditor);
		editor->setup(vseditor, in_node_arg);
		return editor;
	}

	if (in_node_arg->is_class("VisualShaderNodeInput")) {
		VisualShaderNodePluginInputEditor *editor = heap_new(VisualShaderNodePluginInputEditor);
		editor->setup(vseditor, in_node_arg);
		return editor;
	}

	Vector<StringName> properties = in_node_arg->get_editable_properties();
	if (properties.is_empty()) {
		return nullptr;
	}

	List<PropertyInfo> props;
	in_node_arg->get_property_list(&props);

	Vector<PropertyInfo> pinfo;

	for (const PropertyInfo &E : props) {
		for (int i = 0; i < properties.size(); i++) {
			if (E.name == String(properties[i])) {
				pinfo.push_back(E);
			}
		}
	}

	if (pinfo.is_empty()) {
		return nullptr;
	}

	properties.clear();

	Ref<VisualShaderNode> node = in_node_arg;
	Vector<EditorProperty *> editors;

	for (int i = 0; i < pinfo.size(); i++) {
		EditorProperty *prop = EditorInspector::instantiate_property_editor(node.ptr(), pinfo[i].type, pinfo[i].name, pinfo[i].hint, pinfo[i].hint_string, pinfo[i].usage);
		if (!prop) {
			return nullptr;
		}
		prop->set_deferred_drag_mode_enabled();

		if (Object::cast_to<EditorPropertyResource>(prop)) {
			Object::cast_to<EditorPropertyResource>(prop)->set_use_sub_inspector(false);
			prop->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
		} else if (Object::cast_to<EditorPropertyTransform3D>(prop) || Object::cast_to<EditorPropertyVector3>(prop)) {
			prop->set_custom_minimum_size(Size2(250 * EDSCALE, 0));
		} else if (Object::cast_to<EditorPropertyVector4>(prop)) {
			prop->set_custom_minimum_size(Size2(320 * EDSCALE, 0));
		} else if (Object::cast_to<EditorPropertyFloat>(prop)) {
			prop->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
		} else if (Object::cast_to<EditorPropertyEnum>(prop)) {
			prop->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
			Object::cast_to<EditorPropertyEnum>(prop)->set_option_button_clip(false);
		} else if (Object::cast_to<EditorPropertyColor>(prop)) {
			Object::cast_to<EditorPropertyColor>(prop)->set_live_changes_enabled(false);
		}

		editors.push_back(prop);
		properties.push_back(pinfo[i].name);
	}
	VisualShaderNodePluginDefaultEditor *editor = heap_new(VisualShaderNodePluginDefaultEditor);
	editor->setup(vseditor, in_parent_resource, editors, properties, in_node_arg->get_editable_properties_names(), in_node_arg);
	return editor;
}

void EditorPropertyVisualShaderMode::_option_selected(int in_which) {
	Ref<VisualShader> visual_shader(Object::cast_to<VisualShader>(get_edited_object()));
	if (visual_shader->get_mode() == in_which) {
		return;
	}

	VisualShaderEditor *editor = Object::cast_to<VisualShaderEditor>(ShaderEditorPlugin::get_singleton()->get_shader_container()->get_resource_editor(visual_shader));
	if (!editor) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	editor->_vs_create_action(TTR("Visual Shader Mode Changed"));
	//do is easy
	undo_redo->add_do_method(visual_shader.ptr(), "set_mode", in_which);
	undo_redo->add_undo_method(visual_shader.ptr(), "set_mode", visual_shader->get_mode());

	undo_redo->add_do_method(editor, "_set_mode", in_which);
	undo_redo->add_undo_method(editor, "_set_mode", visual_shader->get_mode());

	//now undo is hell

	//1. restore connections to output
	for (int i = 0; i < VisualShader::TYPE_MAX; i++) {
		VisualShader::Type type = VisualShader::Type(i);
		List<ShaderGraph::Connection> conns;
		visual_shader->get_node_connections(type, &conns);
		for (const ShaderGraph::Connection &E : conns) {
			if (E.to_node == ShaderGraph::NODE_ID_OUTPUT) {
				undo_redo->add_undo_method(visual_shader.ptr(), "connect_nodes", type, E.from_node, E.from_port, E.to_node, E.to_port);
			}
		}
	}
	//2. restore input indices
	for (int i = 0; i < VisualShader::TYPE_MAX; i++) {
		VisualShader::Type type = VisualShader::Type(i);
		Vector<int> nodes = visual_shader->get_node_list(type);
		for (int j = 0; j < nodes.size(); j++) {
			Ref<VisualShaderNodeInput> input = visual_shader->get_node(type, nodes[j]);
			if (input.is_null()) {
				continue;
			}

			undo_redo->add_undo_method(input.ptr(), "set_input_name", input->get_input_name());
		}
	}

	//3. restore enums and flags
	List<PropertyInfo> props;
	visual_shader->get_property_list(&props);

	for (const PropertyInfo &E : props) {
		if (E.name.begins_with("flags/") || E.name.begins_with("modes/")) {
			undo_redo->add_undo_property(visual_shader.ptr(), E.name, visual_shader->get(E.name));
		}
	}

	//4. delete varyings (if needed)
	if (in_which == VisualShader::MODE_PARTICLES || in_which == VisualShader::MODE_SKY || in_which == VisualShader::MODE_FOG || in_which == VisualShader::MODE_TEXTURE_BLIT) {
		int var_count = visual_shader->get_varyings_count();

		if (var_count > 0) {
			for (int i = 0; i < var_count; i++) {
				const VisualShader::Varying *var = visual_shader->get_varying_by_index(i);
				undo_redo->add_do_method(visual_shader.ptr(), "remove_varying", var->name);
				undo_redo->add_undo_method(visual_shader.ptr(), "add_varying", var->name, var->mode, var->type);
			}

			undo_redo->add_do_method(editor, "_update_varyings");
			undo_redo->add_undo_method(editor, "_update_varyings");
		}
	}

	undo_redo->add_do_method(editor, "_update_available_nodes");
	undo_redo->add_undo_method(editor, "_update_available_nodes");

	undo_redo->add_do_method(editor, "_update_graph");
	undo_redo->add_undo_method(editor, "_update_graph");

	undo_redo->commit_action();
}

void EditorPropertyVisualShaderMode::update_property() {
	int which = get_edited_property_value();
	options->select(which);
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
	return true; // Can handle everything.
}

bool EditorInspectorVisualShaderModePlugin::parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) {
	if (in_path == "mode" && in_object->is_class("VisualShader") && in_type_arg == Variant::INT) {
		EditorPropertyVisualShaderMode *mode_editor = heap_new(EditorPropertyVisualShaderMode);
		Vector<String> options = in_hint_text.split(",");
		mode_editor->setup(options);
		add_property_editor(in_path, mode_editor);

		return true;
	}

	return false;
}

//////////////////////////////////

void VisualShaderNodePortPreview::_shader_changed() {
	if (!is_valid || shader_graph.is_null()) {
		return;
	}

	Vector<ShaderGraph::DefaultTextureParam> default_textures;
	String shader_code = shader_graph->generate_preview_shader(node, port, default_textures);

	Ref<Shader> preview_shader;
	preview_shader.instantiate();
	preview_shader->set_code(shader_code);
	for (int i = 0; i < default_textures.size(); i++) {
		int j = 0;
		for (List<Ref<Texture>>::ConstIterator itr = default_textures[i].params.begin(); itr != default_textures[i].params.end(); ++itr, ++j) {
			preview_shader->set_default_texture_parameter(default_textures[i].name, *itr, j);
		}
	}

	Ref<ShaderMaterial> mat;
	mat.instantiate();
	mat->set_shader(preview_shader);

	if (preview_mat.is_valid() && preview_mat->get_shader().is_valid()) {
		List<PropertyInfo> params;
		preview_mat->get_shader()->get_shader_uniform_list(&params);
		for (const PropertyInfo &E : params) {
			mat->set_shader_parameter(E.name, preview_mat->get_shader_parameter(E.name));
		}
	}

	set_material(mat);
}

void VisualShaderNodePortPreview::setup(const Ref<ShaderGraph> &in_shader_graph, Ref<ShaderMaterial> &in_preview_material, bool in_has_transparency, int in_node_arg, int in_port_arg, bool in_is_valid) {
	if (in_has_transparency) {
		checkerboard = heap_new(TextureRect);
		checkerboard->set_stretch_mode(TextureRect::STRETCH_TILE);
		checkerboard->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
		checkerboard->set_draw_behind_parent(true);
		add_child(checkerboard);
	}

	set_mouse_filter(MOUSE_FILTER_PASS);
	shader_graph = in_shader_graph;
	shader_graph->connect("graph_changed", member_callable(this, &VisualShaderNodePortPreview::_shader_changed), CONNECT_DEFERRED);
	preview_mat = in_preview_material;
	port = in_port_arg;
	node = in_node_arg;
	is_valid = in_is_valid;
	queue_redraw();
	_shader_changed();
}

Size2 VisualShaderNodePortPreview::get_minimum_size() const {
	int port_preview_size = GET_EDITOR_SETTING("editors/visual_editors/visual_shader/port_preview_size");
	return Size2(port_preview_size, port_preview_size) * EDSCALE;
}

void VisualShaderNodePortPreview::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			if (checkerboard != nullptr) {
				checkerboard->set_texture(get_theme_icon(CACHED_NAME("GuiMiniCheckerboard"), EditorStringName(EditorIcons)));
			}
		} break;
		case NOTIFICATION_DRAW: {
			Vector<Vector2> points = {
				Vector2(),
				Vector2(get_size().width, 0),
				get_size(),
				Vector2(0, get_size().height)
			};

			Vector<Vector2> uvs = {
				Vector2(0, 0),
				Vector2(1, 0),
				Vector2(1, 1),
				Vector2(0, 1)
			};

			if (is_valid) {
				Vector<Color> colors = {
					Color(1, 1, 1, 1),
					Color(1, 1, 1, 1),
					Color(1, 1, 1, 1),
					Color(1, 1, 1, 1)
				};
				draw_primitive(points, colors, uvs);
			} else {
				Vector<Color> colors = {
					Color(0, 0, 0, 1),
					Color(0, 0, 0, 1),
					Color(0, 0, 0, 1),
					Color(0, 0, 0, 1)
				};
				draw_primitive(points, colors, uvs);
			}

		} break;
	}
}

//////////////////////////////////

String VisualShaderConversionPlugin::converts_to() const {
	return "Shader";
}

bool VisualShaderConversionPlugin::handles(const Ref<Resource> &in_resource) const {
	Ref<VisualShader> vshader = in_resource;
	return vshader.is_valid();
}

Ref<Resource> VisualShaderConversionPlugin::convert(const Ref<Resource> &in_resource) const {
	Ref<VisualShader> vshader = in_resource;
	RETURN_VALUE_IF(vshader.is_null(), Ref<Resource>());
	int embed = vshader->has_node_embeds();

	EditorToaster *toast = EditorToaster::get_singleton();
	if (toast == nullptr) {
		RETURN_VALUE_IF_MSG(embed == 2, Ref<Resource>(), "Cannot convert VisualShader to GDShader because VisualShader has embedded subresources.");
		if (embed == 1) {
			PRINT_WARNING("Visual Shader conversion cannot convert external dependencies. Resource references from Nodes will have to be rebound as ShaderParameters on a Material.");
		}
	} else if (embed == 2) {
		toast->popup_str(TTR("Cannot convert VisualShader to GDShader because VisualShader has embedded subresources."), EditorToaster::SEVERITY_ERROR);
		return Ref<Resource>();
	} else if (embed == 1) {
		toast->popup_str(TTR("Visual Shader conversion cannot convert external dependencies. Resource references from Nodes will have to be rebound as ShaderParameters on a Material."), EditorToaster::SEVERITY_WARNING);
	}

	Ref<Shader> shader;
	shader.instantiate();

	String code = vshader->get_code();
	shader->set_code(code);

	return shader;
}
