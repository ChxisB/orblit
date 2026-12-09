/**************************************************************************/
/*  tree_lookup.cpp                                                       */

#include "core/math/math_funcs.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/tree.h"

const Rect2 &Tree::_get_focus_rect(const TreeItem *in_item, int in_col) const {
	return select_mode == SELECT_ROW ? in_item->cells[in_col].focus_rect : in_item->focus_rect;
}

void Tree::_set_focus_rect(TreeItem *in_item, int in_col, const Rect2 &in_rect) {
	if (select_mode == SELECT_ROW) {
		in_item->cells.write[in_col].focus_rect = in_rect;
	} else {
		in_item->focus_rect = in_rect;
	}
}

int Tree::_get_hit_width(int in_col, int in_merged) const {
	int width = get_column_width(in_col);
	for (int next = in_col + 1; next <= in_col + in_merged; next++) {
		width += theme_cache.h_separation + get_column_width(next);
	}
	return width;
}

Tree::ColumnSpan Tree::_find_column_at_x(const TreeItem *in_item, real_t in_x) const {
	ColumnSpan span;
	span.x = in_x;
	for (int i = 0; i < columns.size(); i++) {
		// Empty cells to the right belong to the cell that expands over them.
		const int merged = _count_merged_columns(in_item, i);
		span.width = _get_hit_width(i, merged);
		if (span.x < span.width) {
			span.column = i;
			return span;
		}
		span.offset += span.width;
		span.x -= span.width;
		i += merged;
	}
	return span;
}

int Tree::_find_button_in_column(const TreeItem::Cell &in_cell, int in_x, int &io_width) const {
	// The first half of the button margin belongs to the left button and the other half to the right one.
	const int half_margin = theme_cache.button_margin / 2;
	for (int j = in_cell.buttons.size() - 1; j >= 0; j--) {
		const int width = _get_button_size(in_cell.buttons[j]).width;
		if (in_x >= io_width - width - half_margin - 1) {
			return j;
		}
		io_width -= width + theme_cache.button_margin;
	}
	return -1;
}

Tree::FindColumnButtonResult Tree::_find_column_and_button_at_pos(int in_x_arg, const TreeItem *in_item, int in_x_ofs, int in_x_limit) const {
	const ColumnSpan span = _find_column_at_x(in_item, in_x_arg);

	int x = span.x;
	int width = span.width;
	int offset = span.offset;
	int limit = in_x_limit - span.offset;

	FindColumnButtonResult result;
	if (span.column >= 0) {
		// The first column also holds the indent. The others start after the column gap.
		const bool is_first = span.column == 0;
		const int margin = is_first ? in_x_ofs + theme_cache.item_margin : theme_cache.h_separation;
		width -= margin;
		limit -= margin;
		x -= margin;
		if (is_first) {
			offset += margin;
		}

		const TreeItem::Cell &cell = in_item->cells[span.column];
		if (!cache.rtl && !cell.buttons.is_empty()) {
			width = MAX(_get_buttons_width(cell), MIN(limit, width));
		}
		result.button_index = _find_button_in_column(cell, x, width);
	}

	result.column_index = span.column;
	result.column_offset = offset;
	result.column_width = width;
	result.pos_x = x;
	return result;
}

int Tree::_get_drop_target_depth(int in_item_depth, real_t in_x) const {
	if (drop_mode_flags == DROP_MODE_ON_ITEM) {
		return in_item_depth; // Ignore the indent space and aim at the item.
	}

	// The extra level lets the pointer overlap the relationship lines.
	int depth = MAX(0, (in_x / theme_cache.item_margin) + 1);
	if (drop_mode_flags) {
		depth = MIN(depth, in_item_depth);
	}
	return depth;
}

int Tree::_get_mixed_drop_section(const DropProbe &in_probe) const {
	const int sibling_above = in_probe.parent_accepts ? -1 : COLUMN_NOT_FOUND;
	const int sibling_below = in_probe.parent_accepts ? 1 : COLUMN_NOT_FOUND;
	const int on_item = in_probe.item_accepts ? 0 : COLUMN_NOT_FOUND;

	if (!in_probe.over_content) {
		// The indent space can only hold a sibling.
		return (in_probe.y < in_probe.height / 2 && in_probe.can_have_siblings) ? sibling_above : sibling_below;
	}
	if (in_probe.y < in_probe.height / 4) {
		return in_probe.can_have_siblings ? sibling_above : on_item;
	}
	if (in_probe.y >= in_probe.height * 3 / 4) {
		return (in_probe.has_children && in_probe.item_accepts) ? 2 : sibling_below;
	}
	if (in_probe.item_accepts) {
		return 0;
	}
	return in_probe.parent_accepts ? in_probe.side() : COLUMN_NOT_FOUND;
}

int Tree::_get_drop_section_in_row(TreeItem *in_item, int in_depth, const Point2 &in_pos, int in_height) const {
	TreeItem *parent = in_item->get_parent();

	DropProbe probe;
	probe.y = in_pos.y;
	probe.height = in_height;
	probe.item_accepts = in_item->is_accepting_children();
	probe.parent_accepts = parent && parent->is_accepting_children();
	probe.has_children = in_item->first_child != nullptr;
	// A hidden root has no row, so its children can take a sibling above.
	probe.can_have_siblings = (in_item != root) && (in_depth > 0 || hide_root);

	int content_start = in_depth * theme_cache.item_margin;
	if (!in_item->first_child) {
		content_start += ((in_item->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin);
	}
	probe.over_content = in_pos.x >= content_start;

	if (drop_mode_flags == DROP_MODE_ON_ITEM) {
		return probe.item_accepts ? 0 : COLUMN_NOT_FOUND;
	}
	if (drop_mode_flags == DROP_MODE_INBETWEEN) {
		return probe.parent_accepts ? probe.side() : COLUMN_NOT_FOUND;
	}
	return drop_mode_flags ? _get_mixed_drop_section(probe) : 0;
}

bool Tree::_search_sticky_rows(const Point2 &in_pos, RowSearch &out_result) const {
	const Point2 relative = in_pos - theme_cache.offset;
	for (TreeItem *item : sticky_list) {
		if (item && relative.y >= item->sticky_offset.y && relative.y < item->sticky_offset.y + item->cached_label_height) {
			out_result = _search_rows(item, relative - Point2(0, item->cached_start), false);
			return true;
		}
	}
	return false;
}

Tree::RowSearch Tree::_search_rows(TreeItem *in_item, const Point2 &in_pos, bool in_check_sticky) const {
	RowSearch result;
	if (!root) {
		return result;
	}
	if (in_check_sticky && _search_sticky_rows(in_pos, result)) {
		return result;
	}

	const int item_depth = _get_item_depth(in_item);
	const int target_depth = _get_drop_target_depth(item_depth, in_pos.x);
	const bool has_row = (root != in_item || !hide_root) && in_item->is_visible_in_tree();

	Point2 pos = in_pos;
	if (has_row) {
		result.height = compute_item_height(in_item) + theme_cache.v_separation;
		if (pos.y < result.height) {
			// While dropping, only rows at the target depth can be hit. The others leave the pointer to their children.
			if (!drop_mode_flags || item_depth == target_depth) {
				result.section = _get_drop_section_in_row(in_item, item_depth, pos, result.height);
				const ColumnSpan span = _find_column_at_x(in_item, pos.x);
				if (span.column >= 0) {
					result.item = in_item;
					result.column = span.column;
				}
				return result;
			}
		} else {
			pos.y -= result.height;
		}
	}

	if (in_item->is_collapsed() || !in_item->is_visible_in_tree()) {
		return result;
	}

	for (TreeItem *child = in_item->get_first_child(); child; child = child->get_next()) {
		RowSearch found = _search_rows(child, pos, false);
		pos.y -= found.height;
		result.height += found.height;
		if (found.item) {
			found.height = result.height;
			return found;
		}
	}

	// Below every row, in drop mode, the pointer drops after the last item at the target depth.
	if (drop_mode_flags && item_depth == target_depth && has_row && pos.y < 0) {
		TreeItem *parent = in_item->get_parent();
		if (!parent || !parent->is_accepting_children()) {
			return result;
		}
		result.section = 1;
		const ColumnSpan span = _find_column_at_x(in_item, in_pos.x);
		if (span.column >= 0) {
			result.item = in_item;
			result.column = span.column;
		}
	}
	return result;
}

Tree::RowSearch Tree::_find_row_at(const Point2 &in_pos) const {
	Point2 pos = in_pos;
	if (is_layout_rtl()) {
		pos.x = get_size().width - pos.x - 1;
	}
	const Point2 margin = theme_cache.panel_style->get_offset();
	pos -= margin;
	pos.y -= _get_title_button_height();
	if (pos.y + margin.y < 0) {
		return RowSearch(); // Over the column titles.
	}

	if (h_scroll->is_visible_in_stage()) {
		pos.x += h_scroll->get_value();
	}
	if (v_scroll->is_visible_in_stage()) {
		pos.y += v_scroll->get_value();
	}
	return _search_rows(root, pos, true);
}

Tree::ButtonHit Tree::_find_button_hit(const Point2 &in_pos) const {
	ButtonHit hit;
	if (!root) {
		return hit;
	}

	Point2 pos = in_pos;
	if (cache.rtl) {
		pos.x = get_size().width - pos.x - 1;
	}
	const Point2 margin = theme_cache.panel_style->get_offset();
	pos -= margin;
	pos.y -= _get_title_button_height();
	if (pos.y + margin.y < 0) {
		return hit;
	}
	pos += theme_cache.offset; // Scrolling.
	if (pos.y < 0) {
		return hit; // Above all items.
	}

	Size2 limit = _get_content_rect().size;
	limit.width += theme_cache.offset.x;
	real_t limit_height = limit.height;
	if (v_scroll->is_visible()) {
		limit_height += v_scroll->get_value();
	}
	if (pos.x > limit.width || pos.y > limit_height) {
		return hit; // Inside the scroll area.
	}

	const RowSearch row = _search_rows(root, pos, true);
	if (!row.item) {
		return hit;
	}
	hit.item = row.item;
	hit.column = row.column;
	hit.section = row.section;

	if (!row.item->cells[row.column].buttons.is_empty()) {
		hit.button = _find_column_and_button_at_pos(pos.x, row.item, 0, limit.width).button_index;
	}
	return hit;
}

int Tree::get_column_at_position(const Point2 &in_pos_arg) const {
	if (!root || !Rect2(Vector2(), get_size()).has_point(in_pos_arg)) {
		return -1;
	}

	const RowSearch row = _find_row_at(in_pos_arg);
	return row.item ? row.column : -1;
}

int Tree::get_drop_section_at_position(const Point2 &in_pos_arg) const {
	if (!root || !Rect2(Vector2(), get_size()).has_point(in_pos_arg) || !drop_mode_flags) {
		return COLUMN_NOT_FOUND;
	}

	const RowSearch row = _find_row_at(in_pos_arg);
	if (!row.item) {
		return COLUMN_NOT_FOUND;
	}

	if (dragging_within_self) {
		// An item cannot be dropped into a branch that is being dragged.
		for (TreeItem *ancestor = row.item->get_parent(); ancestor; ancestor = ancestor->get_parent()) {
			if (ancestor->is_any_column_selected()) {
				return COLUMN_NOT_FOUND;
			}
		}
	}
	return row.section;
}

TreeItem *Tree::get_item_at_position(const Point2 &in_pos_arg) const {
	if (!root) {
		return nullptr;
	}

	Size2 size = get_size();
	size.height -= theme_cache.panel_style->get_margin(SIDE_BOTTOM);
	if (!Rect2(Vector2(), size).has_point(in_pos_arg)) {
		return nullptr;
	}
	return _find_row_at(in_pos_arg).item;
}

int Tree::get_button_id_at_position(const Point2 &in_pos_arg) const {
	if (!root) {
		return -1;
	}

	if (in_pos_arg == Vector2(Math::INF, Math::INF)) {
		// Infinity asks for the button the keyboard cursor is on.
		if (selected_item && selected_button >= 0) {
			return selected_item->cells[selected_col].buttons[selected_button].id;
		}
		return -1;
	}

	Size2 size = get_size();
	size.height -= theme_cache.panel_style->get_margin(SIDE_BOTTOM);
	if (!Rect2(Vector2(), size).has_point(in_pos_arg)) {
		return -1;
	}

	const ButtonHit hit = _find_button_hit(in_pos_arg);
	if (hit.button == -1) {
		return -1;
	}
	return hit.item->cells[hit.column].buttons[hit.button].id;
}

bool Tree::_is_over_header(const Point2 &in_pos) const {
	return in_pos.y - theme_cache.panel_style->get_offset().y - _get_title_button_height() < 0;
}

String Tree::_get_header_tooltip(const Point2 &in_pos) const {
	real_t x = in_pos.x;
	if (is_layout_rtl()) {
		x = get_size().width - x;
	}
	x -= theme_cache.panel_style->get_offset().x;
	if (h_scroll->is_visible_in_stage()) {
		x += h_scroll->get_value();
	}

	int right_edge = 0;
	for (int i = 0; i < columns.size(); i++) {
		right_edge += get_column_width(i);
		if (x < right_edge) {
			if (!columns[i].title_tooltip.is_empty()) {
				return columns[i].title_tooltip;
			}
			break;
		}
	}
	return Control::get_tooltip(in_pos);
}

String Tree::_get_cell_tooltip(TreeItem *in_item, int in_col) const {
	const String tooltip = in_item->get_tooltip_text(in_col);
	if (!enable_auto_tooltip || !tooltip.is_empty()) {
		return tooltip;
	}

	// Without a tooltip of its own, a cell shows its text so that clipped text can be read.
	if (in_item->cells[in_col].mode == TreeItem::CELL_MODE_RANGE) {
		return _get_range_cell_text(in_item->cells[in_col]);
	}
	return in_item->get_text(in_col);
}

String Tree::get_tooltip(const Point2 &in_pos_arg) const {
	if (_is_over_header(in_pos_arg)) {
		return _get_header_tooltip(in_pos_arg);
	}

	const ButtonHit hit = _find_button_hit(in_pos_arg);
	if (hit.button != -1) {
		return hit.item->cells[hit.column].buttons[hit.button].tooltip;
	}
	if (hit.item) {
		return _get_cell_tooltip(hit.item, hit.column);
	}
	return Control::get_tooltip(in_pos_arg);
}

Entity::AutoTranslateMode Tree::get_tooltip_auto_translate_mode_at(const Point2 &in_at) const {
	// Columns have no auto translate mode of their own.
	if (!_is_over_header(in_at)) {
		const ButtonHit hit = _find_button_hit(in_at);
		if (hit.item) {
			return hit.item->get_auto_translate_mode(hit.column);
		}
	}
	return Control::get_tooltip_auto_translate_mode_at(in_at);
}

real_t Tree::_get_column_left(int in_column) const {
	int start = 0;
	for (int i = 0; i < in_column; i++) {
		start += get_column_width(i);
	}

	const real_t margin_left = theme_cache.panel_style->get_margin(SIDE_LEFT);
	if (is_layout_rtl()) {
		return get_size().x - (start - theme_cache.offset.x) - get_column_width(in_column) - margin_left;
	}
	return start - theme_cache.offset.x + margin_left;
}

Rect2 Tree::_clamp_button_rect(const Rect2 &in_column, const Rect2 &in_button, int in_buttons_width) const {
	const Rect2 content = _get_content_rect();
	const real_t content_end = content.position.x + content.size.width;
	const real_t column_end = in_column.position.x + in_column.size.x;
	if (column_end < content_end) {
		return in_button;
	}

	// The block of buttons can reach past the content area.
	Rect2 result = in_button;
	if (content_end - (in_column.position.x + theme_cache.h_separation) < in_buttons_width) {
		result.position = in_column.position + Point2(theme_cache.h_separation + (in_buttons_width - (column_end - in_button.position.x)), 0);
	} else {
		result.position = in_button.position - Vector2(column_end - content_end, 0);
	}
	return result;
}

Rect2 Tree::_get_button_rect(const TreeItem::Cell &in_cell, int in_button, const Rect2 &in_column) const {
	const bool rtl = is_layout_rtl();
	const int buttons_width = _get_buttons_width(in_cell);

	Rect2 column = in_column;
	Vector2 ofst = Vector2(column.position.x + column.size.x + theme_cache.button_margin, column.position.y);
	for (int j = in_cell.buttons.size() - 1; j >= 0; j--) {
		const Size2 size = _get_button_size(in_cell.buttons[j]);
		ofst.x -= size.x + theme_cache.button_margin;

		// In RTL the buttons do not follow a scrolled tree the way they do in LTR, so each one is placed from the column start.
		if (rtl) {
			if (j == in_button) {
				return Rect2(column.position, Size2(size.x, column.size.y));
			}
			column.position.x += size.x + theme_cache.button_margin;
			continue;
		}
		if (j == in_button) {
			return _clamp_button_rect(column, Rect2(ofst, Size2(size.x, column.size.y)), buttons_width);
		}
	}
	return column;
}

Rect2 Tree::get_item_rect(TreeItem *in_item, int in_column, int in_button) const {
	RETURN_VALUE_IF_NULL(in_item, Rect2());
	RETURN_VALUE_IF(in_item->tree != this, Rect2());
	if (in_column != -1) {
		RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), Rect2());
	}
	if (in_button != -1) {
		RETURN_VALUE_IF(in_column == -1, Rect2()); // Pass a column if you want to pass a button.
		RETURN_VALUE_IF_BAD_INDEX(in_button, in_item->cells[in_column].buttons.size(), Rect2());
	}

	Rect2 rect;
	rect.position.y = get_item_offset(in_item) - theme_cache.offset.y + theme_cache.panel_style->get_offset().y;
	rect.size.height = compute_item_height(in_item) + theme_cache.v_separation;

	if (in_column == -1) {
		rect.position.x = 0;
		rect.size.x = get_size().width;
		return rect;
	}
	rect.position.x = _get_column_left(in_column);
	rect.size.x = get_column_width(in_column);
	if (in_button == -1) {
		return rect;
	}
	return _get_button_rect(in_item->cells[in_column], in_button, rect);
}
