/**************************************************************************/
/*  tree_select.cpp                                                       */

#include "scene/stage/stage.h"
#include "scene/ui/popup.h"
#include "scene/ui/tree.h"

void Tree::_select_row_mode_cell(const SelectPass &in_pass, int in_col, TreeItem::Cell &io_cell, bool &io_emitted_row) {
	if (in_pass.selected_cell == &io_cell) {
		selected_col = in_col;
		io_emitted_row = false;
	}

	if (in_pass.selected == in_pass.current && (!io_cell.selected || allow_reselect)) {
		io_cell.selected = true;
		selected_item = in_pass.selected;
		// The signal waits until the chosen column has been reached, so it fires once for the row.
		if (!io_emitted_row) {
			emit_signal(SCENE_NAME(item_selected));
			io_emitted_row = true;
		}
	} else if (io_cell.selected && in_pass.selected != in_pass.current) {
		io_cell.selected = false; // Another row was chosen.
	}
}

void Tree::_select_chosen_cell(const SelectPass &in_pass, int in_col) {
	TreeItem::Cell &cell = *in_pass.selected_cell;
	if (!cell.selected || allow_reselect) {
		cell.selected = true;
		selected_item = in_pass.selected;
		selected_col = in_col;
		selected_button = -1;

		emit_signal(CACHED_NAME("cell_selected"));
		if (select_mode == SELECT_MULTI) {
			emit_signal(CACHED_NAME("multi_selected"), in_pass.current, in_col, true);
		} else if (select_mode == SELECT_SINGLE) {
			emit_signal(SCENE_NAME(item_selected));
		}
	} else if (select_mode == SELECT_MULTI && (selected_item != in_pass.selected || selected_col != in_col)) {
		// The cell was already selected, so only the cursor moves.
		selected_item = in_pass.selected;
		selected_col = in_col;
		selected_button = -1;
		emit_signal(CACHED_NAME("cell_selected"));
	}
}

void Tree::_select_other_cell(const SelectPass &in_pass, int in_col, TreeItem::Cell &io_cell) {
	if (in_pass.in_range && *in_pass.in_range && !in_pass.force_deselect) {
		// Inside a shift range every cell is selected.
		if (!io_cell.selected) {
			io_cell.selected = true;
			emit_signal(CACHED_NAME("multi_selected"), in_pass.current, in_col, true);
		}
	} else if (!in_pass.in_range || in_pass.force_deselect) {
		if (select_mode == SELECT_MULTI && io_cell.selected) {
			emit_signal(CACHED_NAME("multi_selected"), in_pass.current, in_col, false);
		}
		io_cell.selected = false;
	}
}

void Tree::_select_cells_of_row(const SelectPass &in_pass) {
	bool emitted_row = true;

	for (int i = 0; i < columns.size(); i++) {
		TreeItem::Cell &cell = in_pass.current->cells.write[i];
		if (!cell.selectable) {
			continue;
		}

		if (select_mode == SELECT_ROW) {
			_select_row_mode_cell(in_pass, i, cell, emitted_row);
		} else if (select_mode == SELECT_SINGLE || select_mode == SELECT_MULTI) {
			if (!in_pass.in_range && in_pass.selected_cell == &cell) {
				_select_chosen_cell(in_pass, i);
			} else {
				_select_other_cell(in_pass, i, cell);
			}
		}
	}
}

void Tree::select_single_item(TreeItem *in_selected, TreeItem *in_current, int in_col, TreeItem *in_prev, bool *out_in_range, bool in_force_deselect) {
	popup_editor->hide();

	SelectPass pass;
	pass.selected = in_selected;
	pass.current = in_current;
	pass.selected_cell = &in_selected->cells.write[in_col];
	pass.in_range = out_in_range;
	pass.force_deselect = in_force_deselect;

	// A shift range starts and ends at the clicked item and the previous cursor item.
	const bool is_range_edge = in_current == in_selected || in_current == in_prev;
	bool range_started_here = false;
	if (out_in_range && !*out_in_range && is_range_edge) {
		*out_in_range = true;
		range_started_here = true;
	}

	_select_cells_of_row(pass);

	if (!range_started_here && out_in_range && *out_in_range && is_range_edge) {
		*out_in_range = false;
	}

	for (TreeItem *child = in_current->first_child; child; child = child->next) {
		if (child->is_visible()) {
			select_single_item(in_selected, child, in_col, in_prev, out_in_range, in_current->is_collapsed() || in_force_deselect);
		}
	}
}

void Tree::_move_cursor_column(int in_step) {
	if (select_mode == SELECT_MULTI) {
		selected_col += in_step;
		play_theme_sound(theme_cache.focus_sound);
		emit_signal(CACHED_NAME("cell_selected"));
	} else {
		play_theme_sound(theme_cache.focus_sound);
		selected_item->select(selected_col + in_step);
	}
}

void Tree::_collapse_or_go_to_parent() {
	if (selected_item->get_first_child() != nullptr && !selected_item->is_collapsed()) {
		selected_item->set_collapsed(true);
	} else if (columns.size() == 1) {
		// With one column the left key goes up to the parent.
		TreeItem *parent = selected_item->get_parent();
		if (selected_item != get_root() && parent && parent->is_selectable(selected_col) && !(hide_root && parent == get_root())) {
			select_single_item(parent, get_root(), selected_col);
		}
	} else if (selected_item->get_prev_visible()) {
		selected_col = columns.size() - 1;
		_go_up(); // Wraps to the last column of the row above.
	}
}

void Tree::_expand_or_go_to_next_row() {
	if (selected_item->get_first_child() != nullptr && selected_item->is_collapsed()) {
		selected_item->set_collapsed(false);
	} else if (selected_item->get_next_visible()) {
		selected_col = 0;
		_go_down(); // Wraps to the first column of the row below.
	}
}

void Tree::_go_left() {
	if (get_stage()->is_accessibility_enabled() && selected_button >= 0) {
		selected_button--;
	} else if (selected_col == 0) {
		selected_button = -1;
		_collapse_or_go_to_parent();
	} else {
		selected_button = -1;
		_move_cursor_column(-1);
	}
	queue_accessibility_update();
	queue_redraw();
	accept_event();
	ensure_cursor_is_visible();
}

void Tree::_go_right() {
	const bool has_cell = selected_item && selected_col >= 0 && selected_col < columns.size();
	const int buttons = has_cell ? selected_item->cells[selected_col].buttons.size() : 0;
	if (get_stage()->is_accessibility_enabled() && selected_button < buttons - 1) {
		selected_button++;
	} else if (selected_col == (columns.size() - 1)) {
		selected_button = -1;
		_expand_or_go_to_next_row();
	} else {
		selected_button = -1;
		_move_cursor_column(1);
	}
	queue_accessibility_update();
	queue_redraw();
	ensure_cursor_is_visible();
	accept_event();
}

void Tree::_step_cursor_to(TreeItem *in_target, SelectableFinder in_find_selectable) {
	const int col = MAX(selected_col, 0);

	if (select_mode == SELECT_MULTI) {
		if (!in_target) {
			return;
		}
		selected_item = in_target;
		play_theme_sound(theme_cache.focus_sound);
		emit_signal(CACHED_NAME("cell_selected"));
		queue_redraw();
	} else {
		TreeItem *item = (this->*in_find_selectable)(in_target, col);
		if (!item) {
			return; // Do nothing.
		}
		play_theme_sound(theme_cache.focus_sound);
		item->select(col);
	}

	queue_accessibility_update();
	ensure_cursor_is_visible();
	accept_event();
}

void Tree::_go_up() {
	TreeItem *target = nullptr;
	if (!selected_item) {
		target = get_last_item();
		selected_col = 0;
		selected_button = -1;
	} else {
		target = selected_item->get_prev_visible();
	}
	_step_cursor_to(target, &Tree::_find_selectable_above);
}

void Tree::_go_down() {
	TreeItem *target = nullptr;
	if (!selected_item) {
		if (root) {
			target = hide_root ? root->get_next_visible() : root;
			selected_col = 0;
		}
	} else {
		target = selected_item->get_next_visible();
	}
	_step_cursor_to(target, &Tree::_find_selectable_below);
}

void Tree::_shift_select_cell(TreeItem *in_item, int in_col) {
	if (in_item->is_selected(in_col) || !in_item->is_selectable(in_col)) {
		return;
	}
	in_item->select(in_col);
	play_theme_sound(theme_cache.focus_sound);
	emit_signal(CACHED_NAME("multi_selected"), in_item, in_col, true);
}

void Tree::_shift_deselect_cell(TreeItem *in_item, int in_col) {
	if (!in_item->is_selected(in_col)) {
		return;
	}
	in_item->deselect(in_col);
	play_theme_sound(theme_cache.focus_sound);
	emit_signal(CACHED_NAME("multi_selected"), in_item, in_col, false);
}

void Tree::_shift_select_range(TreeItem *new_item) {
	if (!new_item) {
		new_item = selected_item;
	}
	const int cursor_col = selected_col;
	if (!shift_anchor) {
		shift_anchor = selected_item;
	}

	// Walk every row once. The range opens at the first edge it meets and closes at the second.
	bool in_range = false;
	for (TreeItem *item = root; item; item = item->get_next_in_tree(false)) {
		const bool at_edge = item == shift_anchor || item == new_item;
		if (at_edge) {
			in_range = !in_range;
		}
		if (new_item == shift_anchor) {
			in_range = false;
		}
		if (!item->is_visible_in_tree()) {
			continue;
		}

		if (in_range || at_edge) {
			_shift_select_cell(item, selected_col);
		} else {
			_shift_deselect_cell(item, selected_col);
		}
	}

	selected_item = new_item;
	selected_col = cursor_col;
	ensure_cursor_is_visible();
	queue_redraw();
	accept_event();
}
