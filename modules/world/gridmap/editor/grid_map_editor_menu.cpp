/**************************************************************************/
/*  grid_map_editor_menu.cpp                                              */

#include "grid_map_editor_plugin.h"

#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/spin_box.h"

namespace {

// A quarter turn that runs against the right hand rule, as the rotate commands turn the cursor.
constexpr float menu_quarter_turn = -Math::PI / 2.0;

} //namespace

void GridMapEditor::_menu_option(int in_option) {
	// The axis entries and the rotate entries are consecutive in the enum.
	if (in_option >= MENU_OPTION_X_AXIS && in_option <= MENU_OPTION_Z_AXIS) {
		_pick_edit_axis(in_option - MENU_OPTION_X_AXIS);
		return;
	}
	if (in_option >= MENU_OPTION_CURSOR_ROTATE_X && in_option <= MENU_OPTION_CURSOR_BACK_ROTATE_Z) {
		_rotate_cursor(in_option);
		return;
	}

	switch (in_option) {
		case MENU_OPTION_NEXT_LEVEL:
			_step_level(1);
			break;
		case MENU_OPTION_PREV_LEVEL:
			_step_level(-1);
			break;
		case MENU_OPTION_VIEWPORT_OVERRIDE:
			_toggle_viewport_override();
			break;
		case MENU_OPTION_CURSOR_CLEAR_ROTATION:
			_clear_cursor_rotation();
			break;
		case MENU_OPTION_PASTE_SELECTS:
			_toggle_paste_selects();
			break;
		case MENU_OPTION_SELECTION_DUPLICATE:
			_copy_selection(false);
			break;
		case MENU_OPTION_SELECTION_MOVE:
			_copy_selection(true);
			break;
		case MENU_OPTION_SELECTION_CLEAR:
			_delete_selection_with_undo();
			break;
		case MENU_OPTION_SELECTION_FILL:
			_fill_selection();
			break;
		case MENU_OPTION_GRIDMAP_SETTINGS:
			settings_dialog->popup_centered(settings_vbc->get_combined_minimum_size() + Size2(50, 50) * EDSCALE);
			break;
		default:
			break;
	}
}

void GridMapEditor::_step_level(int in_delta) {
	floor->set_value(floor->get_value() + in_delta);
	// A selection that is being dragged follows the floor.
	if (selection.active && input_action == INPUT_SELECT) {
		selection.current[_get_edit_axis()] += in_delta;
		_validate_selection();
	}
}

void GridMapEditor::_pick_edit_axis(int in_axis) {
	PopupMenu *menu = options->get_popup();
	for (int axis = 0; axis < 3; axis++) {
		menu->set_item_checked(menu->get_item_index(MENU_OPTION_X_AXIS + axis), axis == in_axis);
	}
	edit_axis_select = Vector3::Axis(in_axis);
	_update_edit_axis();
}

void GridMapEditor::_toggle_viewport_override() {
	allow_viewport_override = !allow_viewport_override;
	PopupMenu *menu = options->get_popup();
	menu->set_item_checked(menu->get_item_index(MENU_OPTION_VIEWPORT_OVERRIDE), allow_viewport_override);
	_update_edit_axis();
}

void GridMapEditor::_toggle_paste_selects() {
	PopupMenu *menu = options->get_popup();
	const int index = menu->get_item_index(MENU_OPTION_PASTE_SELECTS);
	menu->set_item_checked(index, !menu->is_item_checked(index));
}

int GridMapEditor::_get_turned_orientation(int in_orientation, const Vector3 &in_turn) const {
	Basis turned = node->get_basis_with_orthogonal_index(in_orientation);
	turned.rotate(in_turn, menu_quarter_turn);
	return node->get_orthogonal_index_from_basis(turned);
}

void GridMapEditor::_turn_selected_cells(const Vector3 &in_turn) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("GridMap Rotate"));

	const Array cells = _get_selected_cells();
	for (int i = 0; i < cells.size(); i++) {
		const Vector3i cell = cells[i];
		const int item = node->get_cell_item(cell);
		const int orientation = node->get_cell_item_orientation(cell);
		history->add_do_method(node, "set_cell_item", cell, item, _get_turned_orientation(orientation, in_turn));
		history->add_undo_method(node, "set_cell_item", cell, item, orientation);
	}
	history->commit_action();
}

void GridMapEditor::_rotate_cursor(int in_option) {
	const int offset = in_option - MENU_OPTION_CURSOR_ROTATE_X;
	const bool backward = in_option >= MENU_OPTION_CURSOR_BACK_ROTATE_X;
	const Vector3 turn = GridMapEditorRules::get_turn_axis(Vector3::Axis(offset % 3), backward);

	if (input_action == INPUT_PASTE) {
		paste_indicator.orientation = _get_turned_orientation(paste_indicator.orientation, turn);
		_update_paste_indicator();
	} else if (_has_selection()) {
		_turn_selected_cells(turn);
	} else {
		cursor_rot = _get_turned_orientation(cursor_rot, turn);
		_update_cursor_transform();
	}
}

void GridMapEditor::_clear_cursor_rotation() {
	if (input_action == INPUT_PASTE) {
		paste_indicator.orientation = 0;
		_update_paste_indicator();
		return;
	}
	cursor_rot = 0;
	_update_cursor_transform();
}

void GridMapEditor::_copy_selection(bool in_move) {
	if (!selection.active || input_action != INPUT_NONE) {
		return;
	}

	_set_clipboard_data();
	clipboard_is_move = in_move;
	if (clipboard_items.is_empty()) {
		return;
	}
	// A move empties the cells at once, and the paste puts them back down.
	if (in_move) {
		_delete_selection();
	}
	_setup_paste_mode();
}
