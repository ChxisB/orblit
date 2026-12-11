/**************************************************************************/
/*  tree_hover.cpp                                                        */

#include "scene/stage/timer.h"
#include "scene/ui/tree.h"

Tree::HoverState Tree::_get_hover_state() const {
	HoverState state;
	state.header_row = cache.hover_header_row;
	state.header_column = cache.hover_header_column;
	state.item = cache.hover_item;
	state.column = cache.hover_column;
	state.button_index = cache.hover_button_index_in_column;
	return state;
}

void Tree::_update_header_hover() {
	cache.hover_header_row = false;
	cache.hover_header_column = 0;
	if (!show_column_titles || !is_mouse_hovering) {
		return;
	}

	Point2 pos = hovered_pos;
	if (is_layout_rtl()) {
		pos.x = get_size().width - pos.x - 1;
	}
	pos -= theme_cache.panel_style->get_offset();

	const int title_height = _get_title_button_height();
	pos.y -= title_height;
	if (pos.y >= 0 || pos.y < -title_height) {
		return;
	}

	pos.x += theme_cache.offset.x;
	int right_edge = 0;
	for (int i = 0; i < columns.size(); i++) {
		right_edge += get_column_width(i);
		if (pos.x < right_edge) {
			cache.hover_header_row = true;
			cache.hover_header_column = i;
			cache.hover_button_index_in_column = -1;
			break;
		}
	}
}

bool Tree::_has_selected_ancestor(const TreeItem *in_item) const {
	for (const TreeItem *check = in_item->get_parent(); check; check = check->get_parent()) {
		if (check->is_any_column_selected()) {
			return true;
		}
	}
	return false;
}

bool Tree::_is_drop_in_place() const {
	TreeItem *child = selected_item;
	TreeItem *parent = child->get_parent();
	if (drop_mode_over == child) {
		return true;
	}

	// Dropping next to its current neighbors, or at the end it already sits at, leaves the item where it is.
	switch (drop_mode_section) {
		case -1:
			return drop_mode_over->get_prev() == child && parent == drop_mode_over->get_parent();
		case 1:
			return drop_mode_over->get_next() == child && parent == drop_mode_over->get_parent();
		case 0:
			return drop_mode_over == parent && child == parent->get_last_child();
		case 2:
			return drop_mode_over == parent && child == parent->get_first_child();
		default:
			return false;
	}
}

void Tree::_update_drop_target(TreeItem *in_hovered, int in_section) {
	if (in_hovered != drop_mode_over) {
		drop_mode_over = (in_section != COLUMN_NOT_FOUND) ? in_hovered : nullptr;

		// A dragged item cannot be dropped inside itself.
		if (drop_mode_over && dragging_within_self && _has_selected_ancestor(drop_mode_over)) {
			drop_mode_over = nullptr;
		}

		if (enable_drag_unfolding) {
			dropping_unfold_timer->start(theme_cache.dragging_unfold_wait_msec * 0.001);
		}
		queue_redraw();
	}

	if (in_hovered && in_section != COLUMN_NOT_FOUND && in_section != drop_mode_section) {
		drop_mode_section = in_section;
		queue_redraw();
	}

	drop_mode_unchanged = false;
	if (drop_mode_over && selected_item && dragging_within_self) {
		if (selected_item == root && drop_mode_over == root) {
			drop_mode_over = nullptr; // Prevent root from being dragged onto itself.
		} else {
			drop_mode_unchanged = _is_drop_in_place();
		}
	}
}

void Tree::_update_row_hover(const HoverState &in_old) {
	const ButtonHit hit = _find_button_hit(hovered_pos);
	TreeItem *item = hit.item;
	const int col = hit.column;

	if (drop_mode_flags) {
		_update_drop_target(item, hit.section);
	}

	cache.hover_item = item;
	cache.hover_column = col;
	cache.hover_button_index_in_column = hit.button;

	if (item == in_old.item && col == in_old.column) {
		return;
	}
	if (in_old.item && in_old.column >= in_old.item->cells.size()) {
		// Columns may have changed since last `redraw()`.
		queue_redraw();
		return;
	}
	// Only need to update if mouse enters/exits a button.
	const bool was_over_button = in_old.item && in_old.item->cells[in_old.column].custom_button;
	const bool is_over_button = item && item->cells[col].custom_button;
	if (was_over_button || is_over_button) {
		queue_redraw();
	}
}

void Tree::_redraw_for_hover_change(const HoverState &in_old) {
	const bool button_changed = cache.hover_button_index_in_column != in_old.button_index;
	const bool column_changed = cache.hover_column != in_old.column;

	// The mouse moved from row to row, or from cell to cell in the same row. Full row selection skips the cell case.
	const bool item_changed = !cache.hover_header_row && (cache.hover_item != in_old.item || button_changed || (select_mode != SELECT_ROW && column_changed));
	const bool header_changed = cache.hover_header_row && cache.hover_header_column != in_old.header_column;
	// The mouse moved between the header and the main area.
	const bool area_changed = cache.hover_header_row != in_old.header_row;

	if (cache.hover_item != nullptr && (header_changed || item_changed)) {
		// Play sound if the hover state has changed, but don't play it when unhovering.
		play_theme_sound(theme_cache.item_hovered_sound);
	}
	if (area_changed || header_changed || item_changed) {
		queue_redraw();
	}
}

void Tree::_determine_hovered_item() {
	hovered_update_queued = false;

	const HoverState old = _get_hover_state();
	_update_header_hover();
	if (root && is_mouse_hovering && hovered_pos.y >= 0) {
		_update_row_hover(old);
	}
	_redraw_for_hover_change(old);
}
