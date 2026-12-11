/**************************************************************************/
/*  tree_accessibility.cpp                                                */

#include "core/object/callable_mp.h"
#include "scene/stage/window.h"
#include "scene/ui/popup.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/tree.h"

namespace tree_accessibility {

using Action = AccessibilitySystemEnums::AccessibilityAction;
using Flag = AccessibilitySystemEnums::AccessibilityFlags;
using Role = AccessibilitySystemEnums::AccessibilityRole;

/* Scrolls by a quarter page for an item step and by a whole page otherwise. */
void scroll_by_page_fraction(ScrollBar *in_bar, int in_direction, const Variant &in_unit) {
	const bool by_item = (AccessibilitySystemEnums::AccessibilityScrollUnit)in_unit == AccessibilitySystemEnums::SCROLL_UNIT_ITEM;
	const double step = by_item ? in_bar->get_page() / 4 : in_bar->get_page();
	in_bar->set_value(in_bar->get_value() + in_direction * step);
}

} // namespace tree_accessibility

void Tree::_check_item_accessibility(TreeItem *in_item, PackedStringArray &out_warnings, int &out_row_arg) const {
	for (int i = 0; i < in_item->cells.size(); i++) {
		const TreeItem::Cell &cell = in_item->cells[i];
		if (cell.description.strip_edges().is_empty() && cell.text.strip_edges().is_empty()) {
			out_warnings.push_back(vformat(RTR("Cell %d x %d: either text or alternative text must not be empty."), out_row_arg, i));
		}
		for (int j = 0; j < cell.buttons.size(); j++) {
			if (cell.buttons[j].description.strip_edges().is_empty()) {
				out_warnings.push_back(vformat(RTR("Button %d in %d x %d: alternative text must not be empty."), j, out_row_arg, i));
			}
		}
	}
	out_row_arg++;

	if (in_item->collapsed) {
		return;
	}
	for (TreeItem *child = in_item->first_child; child; child = child->next) {
		_check_item_accessibility(child, out_warnings, out_row_arg);
	}
}

PackedStringArray Tree::get_accessibility_configuration_warnings() const {
	PackedStringArray warnings = Control::get_accessibility_configuration_warnings();

	if (root) {
		int row = 1;
		_check_item_accessibility(root, warnings, row);
	}
	return warnings;
}

void Tree::_accessibility_action_scroll_down(const Variant &in_data_arg) {
	tree_accessibility::scroll_by_page_fraction(v_scroll, 1, in_data_arg);
}

void Tree::_accessibility_action_scroll_left(const Variant &in_data_arg) {
	tree_accessibility::scroll_by_page_fraction(h_scroll, -1, in_data_arg);
}

void Tree::_accessibility_action_scroll_right(const Variant &in_data_arg) {
	tree_accessibility::scroll_by_page_fraction(h_scroll, 1, in_data_arg);
}

void Tree::_accessibility_action_scroll_up(const Variant &in_data_arg) {
	tree_accessibility::scroll_by_page_fraction(v_scroll, -1, in_data_arg);
}

void Tree::_accessibility_action_scroll_set(const Variant &in_data_arg) {
	const Point2 &pos = in_data_arg;
	h_scroll->set_value(pos.x);
	v_scroll->set_value(pos.y);
}

void Tree::_accessibility_action_scroll_into_view(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	scroll_to_item(in_item);
}

void Tree::_accessibility_action_focus(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->select(in_col);
}

void Tree::_accessibility_action_blur(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->deselect(in_col);
}

void Tree::_accessibility_action_collapse(const Variant &in_data_arg, TreeItem *in_item) {
	in_item->set_collapsed(true);
}

void Tree::_accessibility_action_expand(const Variant &in_data_arg, TreeItem *in_item) {
	in_item->set_collapsed(false);
}

void Tree::_accessibility_action_set_text_value(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->set_text(in_col, in_data_arg);
}

void Tree::_accessibility_action_set_num_value(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->set_range(in_col, in_data_arg);
}

void Tree::_accessibility_action_set_bool_value(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->set_checked(in_col, !in_item->cells[in_col].checked);
}

void Tree::_accessibility_action_set_inc(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->set_range(in_col, in_item->cells[in_col].val + in_item->cells[in_col].step);
}

void Tree::_accessibility_action_set_dec(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->set_range(in_col, in_item->cells[in_col].val - in_item->cells[in_col].step);
}

void Tree::_accessibility_action_edit_custom(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	// An embedded popup is already in the scale of the tree. A window popup has its own scale.
	const float popup_scale = popup_editor->is_embedded() ? 1.0 : popup_editor->get_parent_visible_window()->get_content_scale_factor();
	Rect2 rect = _get_focus_rect(in_item, in_col);
	rect.position *= popup_scale;

	edited_item = in_item;
	edited_col = in_col;
	custom_popup_rect = Rect2i(get_global_position() + rect.position, rect.size);
	emit_signal(CACHED_NAME("custom_popup_edited"), false);
	item_edited(in_col, in_item);
}

void Tree::_accessibility_action_button_press(const Variant &in_data_arg, TreeItem *in_item, int in_col, int in_btn) {
	emit_signal("button_clicked", in_item, in_col, in_btn, MouseButton::LEFT);
}

RID Tree::get_focused_accessibility_element() const {
	if (!selected_item) {
		return get_accessibility_element();
	}
	if (selected_col < 0) {
		return selected_item->accessibility_row_element;
	}
	if (selected_button < 0) {
		return selected_item->cells[selected_col].accessibility_cell_element;
	}
	return selected_item->cells[selected_col].buttons[selected_button].accessibility_button_element;
}

void Tree::_forget_item_elements(TreeItem *in_item) {
	in_item->accessibility_row_element = RID();
	for (TreeItem::Cell &cell : in_item->cells) {
		cell.accessibility_cell_element = RID();
		for (TreeItem::Cell::Button &button : cell.buttons) {
			button.accessibility_button_element = RID();
		}
	}

	for (TreeItem *child = in_item->first_child; child; child = child->next) {
		_forget_item_elements(child);
	}
}

void Tree::_forget_accessibility_elements() {
	if (root) {
		_forget_item_elements(root);
	}
	for (ColumnInfo &column : columns) {
		column.accessibility_col_element = RID();
	}
	accessibility_scroll_element = RID();
}

void Tree::_update_accessibility_buttons(TreeItem *in_item, int in_col, Vector2 in_right_edge) {
	AccessibilitySystem *ax = AccessibilitySystem::get_singleton();
	const TreeItem::Cell &cell = in_item->cells[in_col];

	// Buttons are laid out from the right edge of the cell, so the last one comes first.
	for (int j = cell.buttons.size() - 1; j >= 0; j--) {
		const TreeItem::Cell::Button &button = cell.buttons[j];
		if (button.accessibility_button_element.is_null()) {
			button.accessibility_button_element = ax->create_sub_element(cell.accessibility_cell_element, tree_accessibility::Role::ROLE_BUTTON);
		}
		const RID element = button.accessibility_button_element;

		ax->update_add_action(element, tree_accessibility::Action::ACTION_CLICK, member_callable(this, &Tree::_accessibility_action_button_press).bind(in_item, in_col, j));
		ax->update_set_flag(element, tree_accessibility::Flag::FLAG_DISABLED, button.disabled);
		ax->update_set_tooltip(element, button.tooltip);
		ax->update_set_name(element, button.description.is_empty() ? button.tooltip : button.description);

		const Size2 size = _get_button_size(button);
		in_right_edge.x -= size.x;
		ax->update_set_bounds(element, Rect2(in_right_edge, size));
	}
}

void Tree::_update_accessibility_cell_value(TreeItem *in_item, int in_col) {
	AccessibilitySystem *ax = AccessibilitySystem::get_singleton();
	const TreeItem::Cell &cell = in_item->cells[in_col];
	const RID element = cell.accessibility_cell_element;

	switch (cell.mode) {
		case TreeItem::CELL_MODE_STRING: {
			ax->update_add_action(element, tree_accessibility::Action::ACTION_SET_VALUE, member_callable(this, &Tree::_accessibility_action_set_text_value).bind(in_item, in_col));
			ax->update_set_value(element, cell.xl_text);
		} break;
		case TreeItem::CELL_MODE_CHECK: {
			ax->update_add_action(element, tree_accessibility::Action::ACTION_CLICK, member_callable(this, &Tree::_accessibility_action_set_bool_value).bind(in_item, in_col));
			ax->update_set_checked(element, cell.checked);
		} break;
		case TreeItem::CELL_MODE_RANGE: {
			ax->update_add_action(element, tree_accessibility::Action::ACTION_DECREMENT, member_callable(this, &Tree::_accessibility_action_set_dec).bind(in_item, in_col));
			ax->update_add_action(element, tree_accessibility::Action::ACTION_INCREMENT, member_callable(this, &Tree::_accessibility_action_set_inc).bind(in_item, in_col));
			ax->update_add_action(element, tree_accessibility::Action::ACTION_SET_VALUE, member_callable(this, &Tree::_accessibility_action_set_num_value).bind(in_item, in_col));
			ax->update_set_num_value(element, cell.val);
			ax->update_set_num_range(element, cell.min, cell.max);
			// A range without a step still moves one unit at a time for a screen reader.
			ax->update_set_num_step(element, cell.step > 0 ? cell.step : 1);
		} break;
		case TreeItem::CELL_MODE_ICON: {
			// An icon carries no value.
		} break;
		case TreeItem::CELL_MODE_CUSTOM: {
			ax->update_add_action(element, tree_accessibility::Action::ACTION_CLICK, member_callable(this, &Tree::_accessibility_action_edit_custom).bind(in_item, in_col));
		} break;
	}
}

void Tree::_update_accessibility_cell(TreeItem *in_item, int in_col, int in_row) {
	AccessibilitySystem *ax = AccessibilitySystem::get_singleton();
	TreeItem::Cell &cell = in_item->cells.write[in_col];
	if (cell.accessibility_cell_element.is_null()) {
		cell.accessibility_cell_element = ax->create_sub_element(in_item->accessibility_row_element, tree_accessibility::Role::ROLE_CELL);
	}
	const RID element = cell.accessibility_cell_element;

	ax->update_add_action(element, tree_accessibility::Action::ACTION_SCROLL_INTO_VIEW, member_callable(this, &Tree::_accessibility_action_scroll_into_view).bind(in_item, in_col));
	ax->update_add_action(element, tree_accessibility::Action::ACTION_FOCUS, member_callable(this, &Tree::_accessibility_action_focus).bind(in_item, in_col));
	ax->update_add_action(element, tree_accessibility::Action::ACTION_BLUR, member_callable(this, &Tree::_accessibility_action_blur).bind(in_item, in_col));
	ax->update_add_action(element, tree_accessibility::Action::ACTION_COLLAPSE, member_callable(this, &Tree::_accessibility_action_collapse).bind(in_item));
	ax->update_add_action(element, tree_accessibility::Action::ACTION_EXPAND, member_callable(this, &Tree::_accessibility_action_expand).bind(in_item));

	ax->update_set_table_cell_position(element, in_row, in_col);
	ax->update_set_list_item_selected(element, cell.selected);
	ax->update_set_name(element, cell.description.is_empty() ? cell.xl_text : cell.description);
	ax->update_set_text_align(element, cell.text_alignment);
	ax->update_set_flag(element, tree_accessibility::Flag::FLAG_HIDDEN, !(in_item->visible && in_item->parent_visible_in_tree));
	ax->update_set_flag(element, tree_accessibility::Flag::FLAG_READONLY, !cell.editable);
	ax->update_set_tooltip(element, cell.tooltip);

	_update_accessibility_cell_value(in_item, in_col);

	ax->update_set_background_color(element, cell.bg_color);
	ax->update_set_foreground_color(element, cell.color);
}

void Tree::_update_accessibility_cells(TreeItem *in_item, int in_row, real_t in_row_height) {
	AccessibilitySystem *ax = AccessibilitySystem::get_singleton();

	int column_start = 0;
	for (int i = 0; i < in_item->cells.size(); i++) {
		const float width = get_column_width(i);

		_update_accessibility_cell(in_item, i, in_row);
		ax->update_set_bounds(in_item->cells[i].accessibility_cell_element, Rect2(Point2(column_start, 0), Size2(width, in_row_height)));
		_update_accessibility_buttons(in_item, i, Vector2(column_start + width, 0));

		column_start += width;
	}
}

void Tree::_update_accessibility_row(TreeItem *in_item, int in_level, AccessibilityWalk &io_walk) {
	AccessibilitySystem *ax = AccessibilitySystem::get_singleton();
	if (in_item->accessibility_row_element.is_null()) {
		in_item->accessibility_row_element = ax->create_sub_element(accessibility_scroll_element, tree_accessibility::Role::ROLE_TREE_ITEM);
		in_item->accessibility_row_dirty = true;
	}
	const RID row = in_item->accessibility_row_element;

	ax->update_set_table_row_index(row, io_walk.row);
	ax->update_set_list_item_level(row, in_level);
	ax->update_set_list_item_expanded(row, !in_item->collapsed);
	ax->update_set_flag(row, tree_accessibility::Flag::FLAG_HIDDEN, !(in_item->visible && in_item->parent_visible_in_tree));
	ax->update_add_action(row, tree_accessibility::Action::ACTION_COLLAPSE, member_callable(this, &Tree::_accessibility_action_collapse).bind(in_item));
	ax->update_add_action(row, tree_accessibility::Action::ACTION_EXPAND, member_callable(this, &Tree::_accessibility_action_expand).bind(in_item));

	ax->update_set_list_item_selected(row, selected_item == in_item);
	if (in_item == root && is_root_hidden()) {
		ax->update_set_flag(row, tree_accessibility::Flag::FLAG_HIDDEN, true);
	}

	Transform2D row_transform;
	row_transform.set_origin(io_walk.ofs);
	ax->update_set_transform(row, row_transform);

	const Size2 row_size = Size2(get_size().width, compute_item_height(in_item));
	ax->update_set_bounds(row, Rect2(Vector2(), row_size));

	// The cells are rebuilt only when the row was created or its columns changed.
	if (in_item->accessibility_row_dirty) {
		_update_accessibility_cells(in_item, io_walk.row, row_size.y);
	}

	io_walk.ofs.y += row_size.y;
	io_walk.ofs.y += theme_cache.v_separation;
	in_item->accessibility_row_dirty = false;
	io_walk.row++;
}

void Tree::_update_accessibility_branch(TreeItem *in_item, int in_level, AccessibilityWalk &io_walk) {
	if ((in_item != root || !hide_root) && in_item->is_visible()) {
		_update_accessibility_row(in_item, in_level, io_walk);
	}

	if (in_item->collapsed) {
		return;
	}
	for (TreeItem *child = in_item->first_child; child; child = child->next) {
		_update_accessibility_branch(child, in_level + 1, io_walk);
	}
}

void Tree::_update_accessibility_columns(const RID &in_tree_element, int in_header_height) {
	AccessibilitySystem *ax = AccessibilitySystem::get_singleton();
	const Ref<StyleBox> &panel = theme_cache.panel_style;

	int column_start = panel->get_margin(SIDE_LEFT);
	for (int i = 0; i < columns.size(); i++) {
		ColumnInfo &column = columns.write[i];
		if (column.accessibility_col_element.is_null()) {
			column.accessibility_col_element = ax->create_sub_element(in_tree_element, tree_accessibility::Role::ROLE_COLUMN_HEADER);
		}

		ax->update_set_table_column_index(column.accessibility_col_element, i);
		ax->update_set_name(column.accessibility_col_element, column.xl_title);
		ax->update_set_text_align(column.accessibility_col_element, column.title_alignment);

		Rect2 header_rect = Rect2(column_start - theme_cache.offset.x, panel->get_margin(SIDE_TOP), get_column_width(i), in_header_height);
		if (cache.rtl) {
			header_rect.position.x = get_size().width - header_rect.size.x - header_rect.position.x;
		}
		column_start += header_rect.size.width;
		ax->update_set_bounds(column.accessibility_col_element, header_rect);
	}

	ax->update_set_table_column_count(in_tree_element, columns.size());
}

void Tree::_update_accessibility_scroll_area(const RID &in_tree_element) {
	AccessibilitySystem *ax = AccessibilitySystem::get_singleton();
	if (accessibility_scroll_element.is_null()) {
		accessibility_scroll_element = ax->create_sub_element(in_tree_element, tree_accessibility::Role::ROLE_CONTAINER);
	}

	// The rows live in one container that is moved as a whole when the tree scrolls.
	Transform2D scroll_transform;
	scroll_transform.set_origin(Vector2i(-h_scroll->get_value(), -v_scroll->get_value()));
	ax->update_set_transform(accessibility_scroll_element, scroll_transform);
	ax->update_set_bounds(accessibility_scroll_element, Rect2(0, 0, h_scroll->get_max(), v_scroll->get_max()));
}

void Tree::_update_accessibility() {
	AccessibilitySystem *ax = AccessibilitySystem::get_singleton();
	const RID tree_element = get_accessibility_element();
	RETURN_IF(tree_element.is_null());

	ax->update_set_role(tree_element, tree_accessibility::Role::ROLE_TREE);
	ax->update_add_action(tree_element, tree_accessibility::Action::ACTION_SCROLL_DOWN, member_callable(this, &Tree::_accessibility_action_scroll_down));
	ax->update_add_action(tree_element, tree_accessibility::Action::ACTION_SCROLL_LEFT, member_callable(this, &Tree::_accessibility_action_scroll_left));
	ax->update_add_action(tree_element, tree_accessibility::Action::ACTION_SCROLL_RIGHT, member_callable(this, &Tree::_accessibility_action_scroll_right));
	ax->update_add_action(tree_element, tree_accessibility::Action::ACTION_SCROLL_UP, member_callable(this, &Tree::_accessibility_action_scroll_up));
	ax->update_add_action(tree_element, tree_accessibility::Action::ACTION_SET_SCROLL_OFFSET, member_callable(this, &Tree::_accessibility_action_scroll_set));

	const int header_height = _get_title_button_height();
	_update_accessibility_columns(tree_element, header_height);
	_update_accessibility_scroll_area(tree_element);

	AccessibilityWalk walk;
	walk.ofs = Point2(theme_cache.panel_style->get_margin(SIDE_LEFT) - theme_cache.offset.x, theme_cache.panel_style->get_margin(SIDE_TOP) + header_height);
	if (root) {
		_update_accessibility_branch(root, 0, walk);
	}
	ax->update_set_table_row_count(tree_element, walk.row);
}
