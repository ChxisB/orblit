/**************************************************************************/
/*  tree_item.cpp                                                         */

#include "scene/ui/tree.h"

void TreeItem::_free_cell_elements() {
	AccessibilitySystem *ax = AccessibilitySystem::get_singleton();
	for (Cell &cell : cells) {
		if (cell.accessibility_cell_element.is_valid()) {
			ax->free_element(cell.accessibility_cell_element);
			cell.accessibility_cell_element = RID();
		}
		for (Cell::Button &button : cell.buttons) {
			if (button.accessibility_button_element.is_valid()) {
				ax->free_element(button.accessibility_button_element);
				button.accessibility_button_element = RID();
			}
		}
	}
}

void TreeItem::_free_accessibility_elements() {
	if (accessibility_row_element.is_valid()) {
		AccessibilitySystem::get_singleton()->free_element(accessibility_row_element);
		accessibility_row_element = RID();
	}
	_free_cell_elements();
}

void Tree::_forget_item(TreeItem *in_item) {
	sticky_list.clear();
	if (root == in_item) {
		root = nullptr;
	}

	if (popup_edited_item == in_item) {
		popup_edited_item = nullptr;
		popup_pressing_edited_item = nullptr;
		pressing_for_editor = false;
	}
	if (cache.hover_item == in_item) {
		cache.hover_item = nullptr;
	}
	if (selected_item == in_item) {
		for (int i = 0; i < in_item->cells.size(); i++) {
			in_item->cells.write[i].selected = false;
		}
		selected_item = nullptr;
	}
	if (drop_mode_over == in_item) {
		_reset_drop_mode_over();
	}
	if (single_select_defer == in_item) {
		single_select_defer = nullptr;
	}
	if (edited_item == in_item) {
		edited_item = nullptr;
		pressing_for_editor = false;
	}

	update_min_size_for_item_change();
	queue_accessibility_update();
	queue_redraw();
}

void TreeItem::_change_tree(Tree *in_tree_arg) {
	if (in_tree_arg == tree) {
		return;
	}
	accessibility_row_dirty = true;

	for (TreeItem *child = first_child; child; child = child->next) {
		child->_change_tree(in_tree_arg);
	}

	if (tree) {
		tree->_forget_item(this);
	}

	tree = in_tree_arg;

	// The accessibility elements belong to the old tree, so the new one builds its own.
	_free_accessibility_elements();

	if (tree) {
		tree->queue_accessibility_update();
		tree->queue_redraw();
		cells.resize(tree->columns.size());
	}
}

void TreeItem::_splice_child(TreeItem *in_child, int in_index, TreeItem *&out_prev) {
	TreeItem *item_prev = nullptr;
	TreeItem *item_next = first_child;

	if (in_index < 0 && last_child) {
		out_prev = last_child;
		return;
	}

	int idx = 0;
	if (!children_cache.is_empty()) {
		// The cache gives a direct jump to the slot.
		idx = MIN(int(children_cache.size()) - 1, in_index);
		item_next = children_cache[idx];
		item_prev = item_next->prev;
	}
	while (item_next) {
		if (idx == in_index) {
			item_next->prev = in_child;
			in_child->next = item_next;
			break;
		}

		item_prev = item_next;
		item_next = item_next->next;
		idx++;
	}
	out_prev = item_prev;
}

void TreeItem::_register_child(TreeItem *in_child, TreeItem *in_prev, int in_index) {
	if (in_prev) {
		in_prev->next = in_child;
		in_child->prev = in_prev;

		if (!children_cache.is_empty()) {
			if (in_child->next) {
				children_cache.insert(in_index, in_child);
			} else {
				children_cache.push_back(in_child);
			}
		}
	} else {
		first_child = in_child;
		// With other children but an empty cache, the cache has not been built, so it cannot be updated.
		if (!children_cache.is_empty() || !in_child->next) {
			children_cache.insert(0, in_child);
		}
	}

	if (in_prev == last_child) {
		last_child = in_child;
	}

	in_child->parent = this;
	in_child->parent_visible_in_tree = is_visible_in_tree();
}

TreeItem *TreeItem::create_child(int in_index) {
	TreeItem *child = heap_new(TreeItem(tree));
	if (tree) {
		child->cells.resize(tree->columns.size());
		tree->update_min_size_for_item_change();
		tree->queue_accessibility_update();
		tree->queue_redraw();
	}

	TreeItem *prev_sibling = nullptr;
	_splice_child(child, in_index, prev_sibling);
	_register_child(child, prev_sibling, in_index);
	return child;
}

void TreeItem::CellMeasure::add(real_t in_width, real_t in_height) {
	size.width += in_width;
	content_height = MAX(content_height, in_height);
}

void TreeItem::_measure_text(Tree *in_tree, int in_col, CellMeasure &io_measure) {
	const Cell &cell = cells[in_col];
	if (cell.text.is_empty()) {
		return;
	}

	if (cell.dirty) {
		in_tree->update_item_cell(this, in_col);
	}
	const Size2 text_size = cell.text_buf->get_size();
	const bool is_trimmed = get_text_overrun_behavior(in_col) != TextSystem::OVERRUN_NO_TRIMMING;
	io_measure.add(is_trimmed ? 0 : text_size.width, text_size.height);
}

void TreeItem::_measure_mode_decoration(Tree *in_tree, int in_col, CellMeasure &io_measure) {
	const Cell &cell = cells[in_col];
	const auto &theme = in_tree->theme_cache;

	if (cell.mode == CELL_MODE_CHECK) {
		const Size2i check_size = theme.checked->get_size();
		io_measure.add(check_size.width + theme.h_separation, check_size.height);
	} else if (cell.mode == CELL_MODE_RANGE) {
		const Ref<Texture2D> arrows = cell.text.is_empty() ? theme.updown : theme.select_arrow;
		const Size2i arrows_size = arrows->get_size();
		io_measure.add(arrows_size.width + theme.h_separation, arrows_size.height);
	} else if (cell.mode == CELL_MODE_CUSTOM && cell.editable) {
		// An editable custom cell draws an arrow at its right edge.
		io_measure.size.width += theme.select_arrow->get_width();
	}
}

void TreeItem::_measure_icon_and_buttons(Tree *in_tree, int in_col, CellMeasure &io_measure) {
	const Cell &cell = cells[in_col];
	const auto &theme = in_tree->theme_cache;

	if (cell.icon.is_valid()) {
		const Size2i icon_size = in_tree->_get_cell_icon_size(cell);
		io_measure.add(icon_size.width + theme.icon_h_separation, icon_size.height);
	}

	for (const Cell::Button &button : cell.buttons) {
		if (button.texture.is_valid()) {
			Size2 button_size = button.texture->get_size();
			button_size.width += theme.button_pressed->get_minimum_size().width;
			io_measure.add(button_size.width + theme.button_margin, button_size.height);
		}
	}
}

Size2 TreeItem::_measure_cell(Tree *in_tree, int in_col) {
	const auto &theme = in_tree->theme_cache;

	CellMeasure measure;
	measure.size = Size2(theme.inner_item_margin_left + theme.inner_item_margin_right, theme.inner_item_margin_top + theme.inner_item_margin_bottom);
	measure.content_height = measure.size.height;

	_measure_text(in_tree, in_col, measure);
	_measure_mode_decoration(in_tree, in_col, measure);
	_measure_icon_and_buttons(in_tree, in_col, measure);

	// The tallest part sets the row height, on top of the inner margins.
	measure.size.height += measure.content_height;
	return measure.size;
}

Size2 TreeItem::get_minimum_size(int in_column) {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Size2());
	Tree *parent_tree = get_tree();
	RETURN_VALUE_IF_NULL(parent_tree, Size2());

	const Cell &cell = cells[in_column];
	if (cell.cached_minimum_size_dirty || cell.text_buf->is_dirty() || cell.dirty) {
		cells.write[in_column].cached_minimum_size = _measure_cell(parent_tree, in_column);
		cells.write[in_column].cached_minimum_size_dirty = false;
	}
	return cell.cached_minimum_size;
}
