/**************************************************************************/
/*  tree_click.cpp                                                        */

#include "scene/stage/timer.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/tree.h"

void Tree::_toggle_folding(TreeItem *in_item, const Ref<InputEventWithModifiers> &in_mods) {
	if (enable_recursive_folding && in_mods->is_shift_pressed()) {
		in_item->set_collapsed_recursive(!in_item->is_collapsed());
	} else {
		in_item->set_collapsed(!in_item->is_collapsed());
	}
}

void Tree::_cancel_button_press() {
	pressed_button = -1;
	cache.click_type = Cache::CLICK_NONE;
}

void Tree::_press_cell_button(TreeItem *in_item, int in_col, int in_button_index) {
	const TreeItem::Cell::Button &button = in_item->cells[in_col].buttons[in_button_index];
	if (button.disabled) {
		_cancel_button_press();
		return;
	}

	// Make sure the click is correct.
	const Point2 click_pos = get_local_mouse_position();
	if (!get_item_at_position(click_pos)) {
		_cancel_button_press();
		return;
	}

	pressed_button = in_button_index;
	cache.click_type = Cache::CLICK_BUTTON;
	cache.click_index = in_button_index;
	cache.click_id = button.id;
	cache.click_item = in_item;
	cache.click_column = in_col;
	cache.click_pos = click_pos;
	queue_redraw();
}

void Tree::_toggle_cell_selection(const ClickContext &in_click, const ClickedCell &in_cell) {
	const bool is_selected = in_cell.item->cells[in_cell.col].selected;
	if (is_selected && in_click.button == MouseButton::LEFT) {
		in_cell.item->deselect(in_cell.col);
		play_theme_sound(theme_cache.item_selected_sound);
		emit_signal(CACHED_NAME("multi_selected"), in_cell.item, in_cell.col, false);
		return;
	}
	in_cell.item->select(in_cell.col);
	play_theme_sound(theme_cache.item_selected_sound);
	emit_signal(CACHED_NAME("multi_selected"), in_cell.item, in_cell.col, true);
	emit_signal(CACHED_NAME("item_mouse_selected"), get_local_mouse_position(), in_click.button);
}

void Tree::_select_range_to(const ClickContext &in_click, const ClickedCell &in_cell) {
	bool in_range = false;
	play_theme_sound(theme_cache.item_selected_sound);
	select_single_item(in_cell.item, root, in_cell.col, selected_item, &in_range);
	emit_signal(CACHED_NAME("item_mouse_selected"), get_local_mouse_position(), in_click.button);
}

void Tree::_defer_single_select(const ClickedCell &in_cell) {
	// With several cells selected, the press only narrows the selection on release so a drag can still carry them all.
	if (!in_cell.already_selected) {
		select_single_item(in_cell.item, root, in_cell.col);
		if (in_cell.is_sticky) {
			ensure_cursor_is_visible();
		}
	}
	single_select_defer = in_cell.item;
	single_select_defer_column = in_cell.col;
}

void Tree::_select_only_cell(const ClickContext &in_click, const ClickedCell &in_cell) {
	const bool is_right = in_click.button == MouseButton::RIGHT;
	if (!is_right || !in_cell.item->cells[in_cell.col].selected) {
		select_single_item(in_cell.item, root, in_cell.col);
		if (in_cell.is_sticky && !is_right) {
			ensure_cursor_is_visible();
		}
	}

	play_theme_sound(theme_cache.item_selected_sound);
	emit_signal(CACHED_NAME("item_mouse_selected"), get_local_mouse_position(), in_click.button);
}

bool Tree::_select_clicked_cell(const ClickContext &in_click, const ClickedCell &in_cell) {
	const TreeItem::Cell &cell = in_cell.item->cells[in_cell.col];
	if (in_click.double_click && (!cell.editable || cell.mode == TreeItem::CELL_MODE_CUSTOM || cell.mode == TreeItem::CELL_MODE_ICON)) {
		// Emits the `item_activated` signal.
		propagate_mouse_activated = true;

		incr_search.clear();
		return false;
	}
	if (!cell.selectable) {
		return true;
	}

	const bool is_multi = select_mode == SELECT_MULTI;
	if (is_multi && in_click.mods->is_command_or_control_pressed()) {
		_toggle_cell_selection(in_click, in_cell);
		return true;
	}

	if (is_multi && in_click.mods->is_shift_pressed() && selected_item && selected_item != in_cell.item) {
		_select_range_to(in_click, in_cell);
	} else if (is_multi && _count_selected_items(root) > 1 && in_click.button != MouseButton::RIGHT) {
		_defer_single_select(in_cell);
	} else {
		_select_only_cell(in_click, in_cell);
	}
	queue_accessibility_update();
	queue_redraw();
	return true;
}

void Tree::_toggle_check_cell(const ClickContext &in_click, const ClickedCell &in_cell) {
	if (force_edit_checkbox_only_on_checkbox && in_cell.x >= theme_cache.checked->get_width()) {
		return;
	}
	in_cell.item->set_checked(in_cell.col, !in_cell.item->cells[in_cell.col].checked);
	item_edited(in_cell.col, in_cell.item, in_click.button);
}

void Tree::_open_choice_popup(const ClickCursor &in_cursor, const ClickedCell &in_cell) {
	_update_popup_menu(in_cell.item->cells[in_cell.col]);
	popup_menu->set_size(Size2(in_cell.col_width, 0));

	const Point2 panel_ofs = theme_cache.panel_style->get_offset();
	int pos_x = 0;
	if (is_layout_rtl()) {
		pos_x = get_size().width - in_cell.col_ofs - panel_ofs.x - popup_menu->get_size().width;
	} else {
		pos_x = in_cell.col_ofs + panel_ofs.x;
	}
	popup_menu->set_position(get_screen_position() + Point2i(pos_x, _get_title_button_height() + in_cursor.y_ofs + in_cell.item_h + panel_ofs.y) - theme_cache.offset);

	popup_menu->popup();
	popup_edited_item = in_cell.item;
	popup_edited_item_col = in_cell.col;
}

bool Tree::_step_range_cell(const ClickContext &in_click, const ClickCursor &in_cursor, const ClickedCell &in_cell) {
	const TreeItem::Cell &cell = in_cell.item->cells[in_cell.col];
	// The upper half of the arrows raises the value and the lower half lowers it.
	const bool up = in_cursor.pos.y < (in_cell.item_h / 2);

	switch (in_click.button) {
		case MouseButton::LEFT:
			if (range_click_timer->get_time_left() == 0) {
				range_item_last = in_cell.item;
				range_up_last = up;

				range_click_timer->set_wait_time(0.6);
				range_click_timer->set_one_shot(true);
				range_click_timer->start();
			} else if (up != range_up_last) {
				return false; // Avoid changing direction on mouse held.
			}
			in_cell.item->set_range(in_cell.col, cell.val + (up ? 1.0 : -1.0) * cell.step);
			break;
		case MouseButton::RIGHT:
			in_cell.item->set_range(in_cell.col, (up ? cell.max : cell.min));
			break;
		case MouseButton::WHEEL_UP:
			in_cell.item->set_range(in_cell.col, cell.val + cell.step);
			break;
		case MouseButton::WHEEL_DOWN:
			in_cell.item->set_range(in_cell.col, cell.val - cell.step);
			break;
		default:
			return true;
	}
	item_edited(in_cell.col, in_cell.item, in_click.button);
	return true;
}

bool Tree::_click_range_cell(const ClickContext &in_click, const ClickCursor &in_cursor, const ClickedCell &in_cell, bool &io_bring_up_editor) {
	if (!in_cell.item->cells[in_cell.col].text.is_empty()) {
		_open_choice_popup(in_cursor, in_cell);
		io_bring_up_editor = false;
		return true;
	}

	// Touching the combo.
	if (in_cell.x >= (in_cell.col_width - in_cell.item_h / 2)) {
		if (!_step_range_cell(in_click, in_cursor, in_cell)) {
			return false;
		}
		io_bring_up_editor = false;
	} else if (select_mode == SELECT_MULTI && get_viewport()->get_processed_events_count() == focus_in_id) {
		io_bring_up_editor = false;
	}
	return true;
}

void Tree::_click_custom_cell(const ClickContext &in_click, const ClickCursor &in_cursor, const ClickedCell &in_cell) {
	edited_item = in_cell.item;
	edited_col = in_cell.col;
	const bool has_button = in_cell.item->cells[in_cell.col].custom_button;
	const bool on_arrow = in_cell.x > in_cell.col_width - theme_cache.select_arrow->get_width();

	custom_popup_rect = Rect2i(get_global_position() + Point2i(in_cell.col_ofs, _get_title_button_height() + in_cursor.y_ofs + in_cell.item_h - theme_cache.offset.y), Size2(get_column_width(in_cell.col), in_cell.item_h));

	if (on_arrow || !has_button) {
		emit_signal(CACHED_NAME("custom_popup_edited"), ((bool)(in_cell.x >= (in_cell.col_width - in_cell.item_h / 2))));
	}
	if (!has_button || !on_arrow) {
		item_edited(in_cell.col, in_cell.item, in_click.button);
	}
	click_handled = true;
}

void Tree::_edit_clicked_cell(const ClickContext &in_click, const ClickCursor &in_cursor, const ClickedCell &in_cell) {
	const TreeItem::Cell &cell = in_cell.item->cells[in_cell.col];
	bool bring_up_editor = allow_reselect ? (cell.selected && in_cell.already_selected) : cell.selected;

	switch (cell.mode) {
		case TreeItem::CELL_MODE_STRING:
			if (select_mode == SELECT_MULTI && (get_viewport()->get_processed_events_count() == focus_in_id || !in_cell.already_cursor)) {
				bring_up_editor = false;
			}
			break;
		case TreeItem::CELL_MODE_CHECK:
			bring_up_editor = false; // Checkboxes are not edited with editor.
			_toggle_check_cell(in_click, in_cell);
			click_handled = true;
			break;
		case TreeItem::CELL_MODE_RANGE:
			if (!_click_range_cell(in_click, in_cursor, in_cell, bring_up_editor)) {
				return;
			}
			click_handled = true;
			break;
		case TreeItem::CELL_MODE_ICON:
			bring_up_editor = false;
			break;
		case TreeItem::CELL_MODE_CUSTOM:
			_click_custom_cell(in_click, in_cursor, in_cell);
			return;
	}

	if (!bring_up_editor || in_click.button != MouseButton::LEFT) {
		return;
	}

	// The editor opens on release, so a press can still turn into a range drag.
	click_handled = true;
	popup_pressing_edited_item = in_cell.item;
	popup_pressing_edited_item_column = in_cell.col;
	pressing_for_editor = true;
}

void Tree::_click_row(const ClickContext &in_click, const ClickCursor &in_cursor, TreeItem *in_item, int in_item_h, bool in_is_sticky) {
	if (range_click_timer->get_time_left() > 0 && in_item != range_item_last) {
		return;
	}

	if (!in_item->disable_folding && !hide_folding && in_item->first_child && (in_cursor.pos.x < (in_cursor.x_ofs + theme_cache.item_margin))) {
		_toggle_folding(in_item, in_click.mods);
		return;
	}

	const FindColumnButtonResult found = _find_column_and_button_at_pos(in_cursor.pos.x, in_item, in_cursor.x_ofs, in_click.limit.width);
	if (found.column_index == -1) {
		return;
	}
	if (found.button_index >= 0) {
		_press_cell_button(in_item, found.column_index, found.button_index);
		return;
	}

	const TreeItem::Cell &cell = in_item->cells[found.column_index];
	if (!in_item->disable_folding && !hide_folding && !cell.editable && !cell.selectable && in_item->get_first_child()) {
		// Nothing can be done with the cell, so the click folds the item instead.
		_toggle_folding(in_item, in_click.mods);
		return;
	}

	ClickedCell clicked;
	clicked.item = in_item;
	clicked.col = found.column_index;
	clicked.col_width = found.column_width;
	clicked.col_ofs = found.column_offset;
	clicked.x = found.pos_x;
	clicked.item_h = in_item_h;
	clicked.already_selected = cell.selected;
	clicked.already_cursor = (in_item == selected_item) && clicked.col == selected_col;
	clicked.is_sticky = in_is_sticky;

	if (in_click.button == MouseButton::LEFT || (in_click.button == MouseButton::RIGHT && allow_rmb_select)) {
		if (!_select_clicked_cell(in_click, clicked)) {
			return;
		}
	}
	if (cell.editable) {
		_edit_clicked_cell(in_click, in_cursor, clicked);
	}
}

int Tree::_find_click(const ClickContext &in_click, const ClickCursor &in_cursor, TreeItem *in_item, bool in_is_sticky) {
	if (in_item && !in_item->is_visible_in_tree()) {
		return 0; // Skip any processing of invisible items.
	}

	float limit_height = in_click.limit.height;
	if (v_scroll->is_visible()) {
		limit_height += v_scroll->get_value();
	}
	if (in_cursor.pos.x > in_click.limit.width || in_cursor.pos.y > limit_height) {
		return -1; // Outside the scroll area.
	}

	int item_h = compute_item_height(in_item) + theme_cache.v_separation;
	const bool is_hidden_root = in_item == root && hide_root;

	if (!is_hidden_root && in_cursor.pos.y >= 0 && in_cursor.pos.y < item_h) {
		_click_row(in_click, in_cursor, in_item, item_h, in_is_sticky);
		return -1;
	}

	// The click is below this row, so it is looked for in the children, each row moving it up.
	ClickCursor below = in_cursor;
	if (!is_hidden_root) {
		below.x_ofs += theme_cache.item_margin;
		below.y_ofs += item_h;
		below.pos.y -= item_h;
	}

	// A sticky row stands alone, so its children are not searched.
	if (in_item && !in_item->collapsed && !in_is_sticky) {
		for (TreeItem *child = in_item->first_child; child; child = child->next) {
			const int child_h = _find_click(in_click, below, child, false);
			if (child_h < 0) {
				return -1;
			}
			below.pos.y -= child_h;
			below.y_ofs += child_h;
			item_h += child_h;
		}
	}
	if (in_item == root) {
		emit_signal(CACHED_NAME("empty_clicked"), get_local_mouse_position(), in_click.button);
	}
	return item_h;
}

void Tree::_click_tree(const ClickContext &in_click, const Point2i &in_pos) {
	// Sticky rows are drawn over the scrolled rows, so they get the click first.
	for (TreeItem *item : sticky_list) {
		Point2 relative_pos = in_pos;
		relative_pos.y -= theme_cache.offset.y;
		relative_pos.y -= item->sticky_offset.y;
		if (relative_pos.y > item->cached_label_height) {
			continue;
		}

		ClickCursor cursor;
		cursor.pos = relative_pos;
		cursor.x_ofs = item->sticky_offset.x;
		cursor.y_ofs = item->sticky_offset.y;
		if (_find_click(in_click, cursor, item, true) < 0) {
			return;
		}
	}

	ClickCursor cursor;
	cursor.pos = in_pos;
	_find_click(in_click, cursor, root, false);
}
