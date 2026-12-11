/**************************************************************************/
/*  grid_map_editor_input.cpp                                             */

#include "grid_map_editor_plugin.h"

#include "core/input/input.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/debugger/view_spatial_controller.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/ui/button.h"
#include "scene/ui/item_list.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/spin_box.h"

bool GridMapEditor::_can_apply_action() const {
	if (input_action == INPUT_TRANSFORM || mesh_library.is_null()) {
		return false;
	}
	// Only painting and erasing need a tile of the library.
	const bool changes_cells = input_action == INPUT_PAINT || input_action == INPUT_ERASE;
	return !(changes_cells && (selected_palette < 0 || !mesh_library->has_item(selected_palette)));
}

void GridMapEditor::_select_to_cursor(bool in_click) {
	selection.current = cursor_gridpos;
	if (in_click) {
		selection.click = selection.current;
	}
	selection.active = true;
	_validate_selection();
}

void GridMapEditor::_pick_at_cursor() {
	const int picked = node->get_cell_item(cursor_gridpos);
	if (picked < 0) {
		return;
	}
	selected_palette = picked;

	// A filter that hides the picked item is cleared, so the item can be shown.
	if (mesh_library_palette->find_metadata(picked) == -1) {
		search_box->clear();
	}
	// The update selects `selected_palette` in the list when it can.
	update_palette();
	_update_cursor_instance();
}

void GridMapEditor::_record_cell(const Vector3i &in_cell, int in_value, int in_orientation) {
	SetItem changed;
	changed.position = in_cell;
	changed.new_value = in_value;
	changed.new_orientation = in_orientation;
	changed.old_value = node->get_cell_item(in_cell);
	changed.old_orientation = node->get_cell_item_orientation(in_cell);
	set_items.push_back(changed);
	node->set_cell_item(in_cell, in_value, in_orientation);
}

void GridMapEditor::_stroke_to_cursor() {
	LocalVector<Vector3i> cells;
	if (set_items.is_empty()) {
		cells.push_back(cursor_gridpos);
	} else {
		// The cursor can jump between two events, so the cells between are filled in.
		cells = GridMapEditorRules::get_stroke_cells(set_items[set_items.size() - 1].position, cursor_gridpos, _get_edit_axis(), edit_floor);
	}

	const bool painting = input_action == INPUT_PAINT;
	for (const Vector3i &cell : cells) {
		_record_cell(cell, painting ? selected_palette : -1, painting ? cursor_rot : 0);
	}
}

void GridMapEditor::_commit_stroke() {
	if (!set_items.is_empty()) {
		EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
		history->create_action(TTR("GridMap Paint"));
		for (const SetItem &changed : set_items) {
			history->add_do_method(node, "set_cell_item", changed.position, changed.new_value, changed.new_orientation);
		}
		// The undo runs the cells in the reverse order of the stroke, so a cell that was hit twice ends up as it was.
		for (uint32_t i = set_items.size(); i > 0; i--) {
			const SetItem &changed = set_items[i - 1];
			history->add_undo_method(node, "set_cell_item", changed.position, changed.old_value, changed.old_orientation);
		}
		history->commit_action();
	}
	set_items.clear();
	input_action = INPUT_NONE;
}

bool GridMapEditor::do_input_action(Camera3D *in_camera, const Point2 &in_point, bool in_click) {
	Vector3 hit;
	if (!_can_apply_action() || !_find_cursor_hit(in_camera, in_point, hit)) {
		return false;
	}
	_move_cursor_to(hit);

	switch (input_action) {
		case INPUT_PASTE:
			paste_indicator.current = cursor_gridpos;
			_update_paste_indicator();
			return false;
		case INPUT_SELECT:
			_select_to_cursor(in_click);
			return true;
		case INPUT_PICK:
			_pick_at_cursor();
			return true;
		case INPUT_PAINT:
		case INPUT_ERASE:
			_stroke_to_cursor();
			return true;
		default:
			return false;
	}
}

bool GridMapEditor::_on_menu_shortcut(const Ref<InputEvent> &in_event) {
	struct FloorShortcut {
		const char *id;
		Menu option;
	};
	static const FloorShortcut floor_shortcuts[] = {
		{ "grid_map/previous_floor", MENU_OPTION_PREV_LEVEL },
		{ "grid_map/next_floor", MENU_OPTION_NEXT_LEVEL },
	};
	for (const FloorShortcut &entry : floor_shortcuts) {
		const Ref<Shortcut> entry_shortcut = ED_GET_SHORTCUT(entry.id);
		if (entry_shortcut.is_valid() && entry_shortcut->matches_event(in_event)) {
			accept_event();
			_menu_option(entry.option);
			return true;
		}
	}

	PopupMenu *menu = options->get_popup();
	for (int i = 0; i < menu->get_item_count(); ++i) {
		const Ref<Shortcut> &item_shortcut = menu->get_item_shortcut(i);
		if (item_shortcut.is_valid() && item_shortcut->matches_event(in_event)) {
			// Consume the event, so that no other plugin acts on it as well.
			accept_event();
			_menu_option(menu->get_item_id(i));
			return true;
		}
	}
	return false;
}

void GridMapEditor::_on_escape() {
	if (input_action == INPUT_PASTE) {
		_cancel_pending_move();
	} else if (selection.active) {
		_clear_selection_with_undo();
	} else {
		input_action = INPUT_NONE;
		update_palette();
		_update_cursor_instance();
	}
}

bool GridMapEditor::_on_key_pressed(const Ref<InputEventKey> &in_key, const Ref<InputEvent> &in_event, EditorPlugin::AfterGUIInput &out_result) {
	// In transform mode the 3D editor gets the keys. Only the shortcut of the mode itself leaves it, for the selection mode.
	if (mode_buttons_group->get_pressed_button() == transform_mode_button) {
		const Ref<Shortcut> leave = transform_mode_button->get_shortcut();
		out_result = EditorPlugin::AFTER_GUI_INPUT_PASS;
		if (leave.is_valid() && leave->matches_event(in_event)) {
			select_mode_button->set_pressed(true);
			accept_event();
			out_result = EditorPlugin::AFTER_GUI_INPUT_STOP;
		}
		return true;
	}

	out_result = EditorPlugin::AFTER_GUI_INPUT_STOP;
	for (BaseButton *button : viewport_shortcut_buttons) {
		const Ref<Shortcut> button_shortcut = button->get_shortcut();
		if (button->is_disabled() || button_shortcut.is_null() || !button_shortcut->matches_event(in_event)) {
			continue;
		}
		if (!button->is_toggle_mode()) {
			// A button without toggle mode cannot be pressed, so its signal is sent directly.
			button->emit_signal(SCENE_NAME(pressed));
		} else {
			button->set_pressed(button->get_button_group().is_valid() || !button->is_pressed());
		}
		accept_event();
		return true;
	}

	if (in_key->get_keycode() == Key::ESCAPE) {
		_on_escape();
		return true;
	}
	return _on_menu_shortcut(in_event);
}

void GridMapEditor::_scroll_floor(double in_amount) {
	floor->set_value(floor->get_value() + in_amount);
}

void GridMapEditor::_begin_left_press() {
	const bool can_edit = node && node->get_mesh_library().is_valid();
	if (!can_edit) {
		return;
	}

	BaseButton *mode = mode_buttons_group->get_pressed_button();
	if (mode == select_mode_button) {
		input_action = INPUT_SELECT;
		last_selection = selection;
	} else if (mode == pick_mode_button) {
		input_action = INPUT_PICK;
	} else if (mode == paint_mode_button || mode == erase_mode_button) {
		input_action = mode == paint_mode_button ? INPUT_PAINT : INPUT_ERASE;
		set_items.clear();
	}
}

bool GridMapEditor::_on_button_pressed(Camera3D *in_camera, const Ref<InputEventMouseButton> &in_button, EditorPlugin::AfterGUIInput &out_result) {
	out_result = EditorPlugin::AFTER_GUI_INPUT_PASS;
	const MouseButton which = in_button->get_button_index();

	if (which == MouseButton::RIGHT) {
		if (input_action == INPUT_PASTE) {
			_cancel_pending_move();
			out_result = EditorPlugin::AFTER_GUI_INPUT_STOP;
		} else if (selection.active) {
			_clear_selection_with_undo();
			if (input_action == INPUT_SELECT) {
				input_action = INPUT_NONE;
			}
			out_result = EditorPlugin::AFTER_GUI_INPUT_STOP;
		}
		// Otherwise the event goes on, so that freelook can start.
		return true;
	}
	if (which != MouseButton::LEFT) {
		return true;
	}

	const View3DController::NavigationScheme scheme = (View3DController::NavigationScheme)GET_EDITOR_SETTING("editors/spatial/navigation/navigation_scheme").operator int();
	if ((scheme == View3DController::NAV_SCHEME_MAYA || scheme == View3DController::NAV_SCHEME_MODO) && in_button->is_alt_pressed()) {
		return true;
	}

	valid_mb_press = true;
	out_result = EditorPlugin::AFTER_GUI_INPUT_STOP;
	if (input_action == INPUT_PASTE) {
		_do_paste();
		input_action = INPUT_NONE;
		_update_paste_indicator();
		return true;
	}
	_begin_left_press();
	do_input_action(in_camera, Point2(in_button->get_position().x, in_button->get_position().y), true);
	return true;
}

bool GridMapEditor::_on_button_released(const Ref<InputEventMouseButton> &in_button, EditorPlugin::AfterGUIInput &out_result) {
	if (in_button->get_button_index() != MouseButton::LEFT) {
		return false;
	}

	if (input_action == INPUT_ERASE || input_action == INPUT_PAINT) {
		_commit_stroke();
		out_result = EditorPlugin::AFTER_GUI_INPUT_PASS;
		return true;
	}
	if (!valid_mb_press) {
		return false;
	}

	valid_mb_press = false;
	if (input_action == INPUT_SELECT && selection.active && (selection.begin != last_selection.begin || selection.end != last_selection.end)) {
		EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
		history->create_action(TTR("GridMap Selection"));
		history->add_do_method(this, "_set_selection", selection.active, selection.begin, selection.end);
		history->add_undo_method(this, "_set_selection", last_selection.active, last_selection.begin, last_selection.end);
		history->commit_action();
	}
	if (input_action == INPUT_NONE) {
		return false;
	}
	set_items.clear();
	input_action = INPUT_NONE;
	out_result = EditorPlugin::AFTER_GUI_INPUT_STOP;
	return true;
}

bool GridMapEditor::_on_mouse_button(Camera3D *in_camera, const Ref<InputEventMouseButton> &in_button, EditorPlugin::AfterGUIInput &out_result) {
	const MouseButton which = in_button->get_button_index();
	const bool wheel = which == MouseButton::WHEEL_UP || which == MouseButton::WHEEL_DOWN;
	if (wheel && in_button->is_command_or_control_pressed()) {
		if (in_button->is_pressed()) {
			_scroll_floor(which == MouseButton::WHEEL_UP ? in_button->get_factor() : -in_button->get_factor());
		}
		out_result = EditorPlugin::AFTER_GUI_INPUT_STOP;
		return true;
	}
	return in_button->is_pressed() ? _on_button_pressed(in_camera, in_button, out_result) : _on_button_released(in_button, out_result);
}

EditorPlugin::AfterGUIInput GridMapEditor::forward_spatial_input_event(Camera3D *in_camera, const Ref<InputEvent> &in_event) {
	// A captured mouse means freelook, and its keys must not trigger the shortcuts of this editor.
	if (!node || Input::get_singleton()->get_mouse_mode() == Input::MouseMode::MOUSE_MODE_CAPTURED) {
		return EditorPlugin::AFTER_GUI_INPUT_PASS;
	}

	// The camera is missing when the focus leaves the editor in the middle of a stroke.
	if (in_camera && allow_viewport_override && last_viewport != in_camera->get_viewport()) {
		last_viewport = in_camera->get_viewport();
		_update_edit_axis();
	}

	EditorPlugin::AfterGUIInput result = EditorPlugin::AFTER_GUI_INPUT_PASS;
	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->is_pressed() && !key->is_echo() && _on_key_pressed(key, in_event, result)) {
		return result;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && _on_mouse_button(in_camera, button, result)) {
		return result;
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		// The grid may have to move to a tile cursor.
		update_grid();
		return do_input_action(in_camera, motion->get_position(), false) ? EditorPlugin::AFTER_GUI_INPUT_STOP : EditorPlugin::AFTER_GUI_INPUT_PASS;
	}

	// Alt and Ctrl with a two finger scroll steps through the floors.
	const Ref<InputEventPanGesture> pan = in_event;
	if (pan.is_valid() && pan->is_alt_pressed() && pan->is_command_or_control_pressed()) {
		const real_t delta = pan->get_delta().y * 0.5;
		const GridMapEditorRules::FloorScroll scroll = GridMapEditorRules::add_floor_scroll(accumulated_floor_delta, delta);
		accumulated_floor_delta = scroll.rest;
		if (scroll.step) {
			_scroll_floor(scroll.step);
		}
		return EditorPlugin::AFTER_GUI_INPUT_STOP;
	}
	accumulated_floor_delta = 0.0;

	return EditorPlugin::AFTER_GUI_INPUT_PASS;
}
