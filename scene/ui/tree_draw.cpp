/**************************************************************************/
/*  tree_draw.cpp                                                         */

#include "core/input/input.h"
#include "core/math/math_funcs.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/tree.h"
#include "systems/rendering/rendering_system.h"

namespace tree_draw {

// Where a label starts inside the room its cell leaves for it.
static int get_label_start_offset(HorizontalAlignment in_alignment, int in_empty_width, bool in_rtl) {
	switch (in_alignment) {
		case HORIZONTAL_ALIGNMENT_FILL:
		case HORIZONTAL_ALIGNMENT_LEFT:
			return in_rtl ? in_empty_width : 0;
		case HORIZONTAL_ALIGNMENT_CENTER:
			return in_empty_width / 2;
		case HORIZONTAL_ALIGNMENT_RIGHT:
			return in_rtl ? 0 : in_empty_width;
	}
	return 0;
}

} // namespace tree_draw

Point2 Tree::_get_text_origin(const TreeItem::Cell &in_cell, const Rect2i &in_rect) const {
	Point2 origin = in_rect.position;
	origin.y += Math::floor((in_rect.size.y - in_cell.text_buf->get_size().y) * 0.5);
	return origin;
}

void Tree::_draw_cell_text(const RID &in_ci, const TreeItem::Cell &in_cell, const Point2 &in_origin, const CellInk &in_ink) const {
	if (in_ink.outline_size > 0 && in_ink.outline.a > 0) {
		in_cell.text_buf->draw_outline(in_ci, in_origin, in_ink.outline_size, in_ink.outline);
	}
	in_cell.text_buf->draw(in_ci, in_origin, in_ink.text);
}

void Tree::_draw_cell_label(const RID &in_ci, const TreeItem::Cell &in_cell, const Rect2i &in_rect, const CellInk &in_ink) const {
	RETURN_IF(theme_cache.font.is_null());

	const bool rtl = is_layout_rtl();
	const bool has_icon = in_cell.icon.is_valid();
	Size2i icon_size;
	if (has_icon) {
		icon_size = _get_cell_icon_size(in_cell);
	}

	// The icon takes its room first and the text gets what is left.
	int shown_width = 0;
	if (has_icon) {
		shown_width = MIN(shown_width + icon_size.width + theme_cache.icon_h_separation, in_rect.size.width);
	}
	Size2 text_size = in_cell.text_buf->get_size();
	if (shown_width + text_size.width > in_rect.size.width) {
		text_size.width = in_rect.size.width - shown_width;
	}
	shown_width += text_size.width;

	Rect2i rect = in_rect;
	rect.position.x += tree_draw::get_label_start_offset(in_cell.text_alignment, rect.size.width - shown_width, rtl);

	// Right to left text comes first on screen, so the icon follows it.
	if (rtl) {
		if (text_size.width > 0) {
			_draw_cell_text(in_ci, in_cell, _get_text_origin(in_cell, rect), in_ink);
		}
		rect.position.x += text_size.width + theme_cache.icon_h_separation;
	}

	if (has_icon) {
		const Point2 icon_pos = rect.position + Size2i(0, Math::floor((real_t)(rect.size.y - icon_size.y) / 2));
		Rect2i icon_region = (in_cell.icon_region == Rect2i()) ? Rect2i(Point2(), in_cell.icon->get_size()) : in_cell.icon_region;
		if (icon_size.width > rect.size.width) {
			icon_region.size.width = icon_region.size.width * rect.size.width / icon_size.width;
			icon_size.width = rect.size.width;
		}
		const Ref<StyleBox> &chip = in_cell.selected ? theme_cache.icon_chip_selected : theme_cache.icon_chip;
		chip->draw(in_ci, Rect2(icon_pos, icon_size));
		const Color tint = in_cell.selected ? in_ink.icon * theme_cache.icon_chip_selected_modulate : in_ink.icon;
		in_cell.draw_icon(in_ci, icon_pos, icon_size, icon_region, tint);
		rect.position.x += icon_size.x + theme_cache.icon_h_separation;
	}

	if (!rtl && text_size.width > 0) {
		_draw_cell_text(in_ci, in_cell, _get_text_origin(in_cell, rect), in_ink);
	}
}

real_t Tree::_get_draw_height(const Size2 &in_draw_size) const {
	// The space below the scrolling content is also valid drawing area.
	real_t draw_height = in_draw_size.height + theme_cache.panel_style->get_margin(SIDE_BOTTOM);
	draw_height += h_scroll->is_visible() ? h_scroll->get_bound_minimum_size().height : 0;
	return draw_height;
}

real_t Tree::_get_row_bottom(const ItemPaint &in_paint) const {
	return in_paint.pos.y + in_paint.label_h - theme_cache.offset.y + in_paint.draw_ofs.y;
}

void Tree::_update_row_height(ItemPaint &io_paint) const {
	io_paint.self_height = compute_item_height(io_paint.item);
	io_paint.label_h = io_paint.self_height + theme_cache.v_separation;
}

bool Tree::_is_mergeable_cell(const TreeItem::Cell &in_cell) {
	return !in_cell.editable && in_cell.mode == TreeItem::CELL_MODE_STRING && in_cell.xl_text.is_empty() && in_cell.icon.is_null() && in_cell.buttons.is_empty();
}

int Tree::_count_merged_columns(const TreeItem *in_item, int in_col) const {
	if (!in_item->cells[in_col].expand_right) {
		return 0;
	}
	int count = 0;
	while (in_col + count + 1 < columns.size() && _is_mergeable_cell(in_item->cells[in_col + count + 1])) {
		count++;
	}
	return count;
}

Size2 Tree::_get_button_size(const TreeItem::Cell::Button &in_button) const {
	return in_button.texture->get_size() + theme_cache.button_pressed->get_minimum_size();
}

int Tree::_get_buttons_width(const TreeItem::Cell &in_cell) const {
	int width = 0;
	for (int j = in_cell.buttons.size() - 1; j >= 0; j--) {
		width += _get_button_size(in_cell.buttons[j]).width + theme_cache.button_margin;
	}
	return width;
}

int Tree::_get_cell_text_width(const TreeItem::Cell &in_cell, int in_label_width) const {
	int text_width = in_label_width - theme_cache.inner_item_margin_left - theme_cache.inner_item_margin_right;
	if (in_cell.mode == TreeItem::CELL_MODE_CHECK) {
		text_width -= theme_cache.checked->get_width() + theme_cache.check_h_separation;
	}
	// A choice cell and an editable custom cell draw an arrow at the right edge, so their text trims before it.
	const bool has_choices = in_cell.mode == TreeItem::CELL_MODE_RANGE && !in_cell.text.is_empty();
	if (in_cell.editable && (has_choices || in_cell.mode == TreeItem::CELL_MODE_CUSTOM)) {
		text_width -= theme_cache.select_arrow->get_width();
	}
	if (in_cell.icon.is_valid()) {
		text_width -= _get_cell_icon_size(in_cell).x + theme_cache.icon_h_separation;
	}
	return text_width;
}

Tree::CellSlot Tree::_get_cell_slot(const TreeItem *in_item, int in_col, int in_ofs, real_t in_visible_width) const {
	const TreeItem::Cell &cell = in_item->cells[in_col];

	CellSlot slot;
	slot.x = in_ofs;
	slot.width = get_column_width(in_col);
	if (in_col == 0) {
		slot.width -= in_ofs;
	} else {
		slot.x += theme_cache.h_separation;
		slot.width -= theme_cache.h_separation;
	}

	slot.merged_columns = _count_merged_columns(in_item, in_col);
	for (int merged = 1; merged <= slot.merged_columns; merged++) {
		slot.merged_width += get_column_width(in_col + merged);
	}
	slot.width += slot.merged_width;

	slot.buttons_width = _get_buttons_width(cell);
	if (!cell.buttons.is_empty()) {
		// If part of the column is beyond the right side of the control due to scrolling, clamp the label width
		// so that all buttons attached to the cell remain within view.
		const double left_edge = slot.x - theme_cache.offset.x;
		if (left_edge + slot.width > in_visible_width) {
			slot.width = MAX(slot.buttons_width, in_visible_width - left_edge);
		}
	}

	slot.width_with_buttons = slot.width;
	for (int j = cell.buttons.size() - 1; j >= 0; j--) {
		slot.width -= _get_button_size(cell.buttons[j]).width + theme_cache.button_margin;
	}

	slot.text_width = _get_cell_text_width(cell, slot.width);
	return slot;
}

Tree::CellHover Tree::_get_cell_hover(const TreeItem *in_item, int in_col) const {
	CellHover hover;
	hover.row = !cache.hover_header_row && cache.hover_item == in_item;
	hover.cell = hover.row && cache.hover_column == in_col;
	hover.button = hover.cell && cache.hover_button_index_in_column != -1;
	return hover;
}

Rect2i Tree::_get_slot_rect(const ItemPaint &in_paint, const CellSlot &in_slot) const {
	return Rect2i(Point2i(in_slot.x, in_paint.pos.y) - theme_cache.offset + in_paint.draw_ofs, Size2i(in_slot.width, in_paint.label_h));
}

const Ref<StyleBox> &Tree::_get_selected_style(bool in_hovered) const {
	const bool focused = has_focus(true);
	if (in_hovered) {
		return focused ? theme_cache.hovered_selected_focus : theme_cache.hovered_selected;
	}
	return focused ? theme_cache.selected_focus : theme_cache.selected;
}

const Ref<StyleBox> &Tree::_get_hovered_style(bool in_dimmed) const {
	return in_dimmed ? theme_cache.hovered_dimmed : theme_cache.hovered;
}

void Tree::_draw_item_cells(ItemPaint &io_paint) {
	TreeItem *item = io_paint.item;
	int ofs = io_paint.pos.x + ((item->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin);
	int columns_to_skip = 0;
	bool row_highlight_pending = select_mode == SELECT_ROW;
	const int tail_width = _get_row_tail_width(item);

	for (int col = 0; col < columns.size(); col++) {
		if (columns_to_skip > 0) {
			columns_to_skip--;
			continue;
		}

		if (col == 0 && get_column_width(0) - ofs <= 0) {
			ofs = get_column_width(0);
			_update_row_height(io_paint);
			continue;
		}

		const CellSlot slot = _get_cell_slot(item, col, ofs, io_paint.draw_size.width);
		ofs = slot.x;
		columns_to_skip = slot.merged_columns;

		const int text_width = col == 0 && tail_width > 0 ? MAX(slot.text_width - tail_width, 1) : slot.text_width;
		item->cells.write[col].text_buf->set_width(text_width);
		_update_row_height(io_paint);

		// A row that ends above the visible area needs no drawing.
		if (_get_row_bottom(io_paint) < 0.0f) {
			continue;
		}

		const CellHover hover = _get_cell_hover(item, col);
		if (row_highlight_pending) {
			_draw_row_highlight(io_paint, slot, hover);
			row_highlight_pending = false;
		}
		_draw_cell(io_paint, col, slot, hover);

		// The next cell starts after the columns this one ran on over.
		ofs = col == 0 ? get_column_width(0) + slot.merged_width : ofs + slot.width + slot.buttons_width;
	}

	if (tail_width > 0 && _get_row_bottom(io_paint) >= 0.0f) {
		const Rect2i content_rect = _get_content_rect();
		const int top = io_paint.pos.y - theme_cache.offset.y + io_paint.draw_ofs.y;
		_draw_row_tail(item, io_paint.ci, convert_rtl_rect(Rect2i(content_rect.position.x, top, content_rect.size.x, io_paint.label_h)));
	}
}

void Tree::_draw_row_highlight(const ItemPaint &in_paint, const CellSlot &in_slot, const CellHover &in_hover) const {
	const TreeItem::Cell &first_cell = in_paint.item->cells[0];
	if (!first_cell.selected && !in_hover.row) {
		return;
	}

	const Rect2i slot_rect = _get_slot_rect(in_paint, in_slot);
	const Rect2 content_rect = _get_content_rect();
	const Rect2i row_rect = convert_rtl_rect(Rect2i(Point2i(content_rect.position.x, slot_rect.position.y), Size2i(content_rect.size.x, slot_rect.size.y)));

	if (first_cell.selected) {
		_get_selected_style(in_hover.row)->draw(in_paint.stylebox_ci, row_rect);
	} else if (!drop_mode_flags) {
		_get_hovered_style(in_hover.button)->draw(in_paint.stylebox_ci, row_rect);
	}
}

Rect2i Tree::_get_cell_rect(const ItemPaint &in_paint, int in_col, const CellSlot &in_slot) const {
	Rect2i cell_rect = _get_slot_rect(in_paint, in_slot);
	if (in_col != 0) {
		cell_rect.position.x -= theme_cache.h_separation;
		cell_rect.size.x += theme_cache.h_separation;
	}
	return cell_rect;
}

void Tree::_draw_cell(const ItemPaint &in_paint, int in_col, const CellSlot &in_slot, const CellHover &in_hover) {
	TreeItem *item = in_paint.item;
	const TreeItem::Cell &cell = item->cells[in_col];
	const Rect2i cell_rect = _get_cell_rect(in_paint, in_col, in_slot);

	_draw_cell_hover(in_paint, in_col, cell_rect, in_hover);
	_draw_cell_selection(in_paint, in_col, cell_rect, in_hover);
	_draw_cell_decorations(in_paint, in_col, in_slot, cell_rect);

	CellPaint content;
	content.col = in_col;
	content.text_width = in_slot.text_width;
	content.ink = _get_cell_ink(cell, in_hover);

	if (cell.dirty) {
		update_item_cell(item, in_col);
	}

	content.rect = convert_rtl_rect(_get_slot_rect(in_paint, in_slot));
	content.rect = content.rect.grow_individual(-theme_cache.inner_item_margin_left, -theme_cache.inner_item_margin_top, -theme_cache.inner_item_margin_right, -theme_cache.inner_item_margin_bottom);

	_draw_cell_content(in_paint, content);
	_draw_cell_buttons(in_paint, in_col, in_slot);

	if (select_mode == SELECT_MULTI && selected_item == item && selected_col == in_col) {
		const Rect2i cursor_rect = convert_rtl_rect(cell_rect);
		(has_focus(true) ? theme_cache.cursor : theme_cache.cursor_unfocus)->draw(in_paint.ci, cursor_rect);
	}
}

Tree::CellInk Tree::_get_cell_ink(const TreeItem::Cell &in_cell, const CellHover &in_hover) const {
	CellInk ink;
	ink.outline = theme_cache.font_outline_color;
	ink.outline_size = theme_cache.font_outline_size;
	ink.icon = in_cell.icon_color;

	if (in_cell.custom_color) {
		ink.text = in_cell.color;
		return ink;
	}

	const bool hovered = !drop_mode_flags && (select_mode == SELECT_ROW ? in_hover.row : in_hover.cell);
	if (in_cell.selected) {
		ink.text = hovered ? theme_cache.font_hovered_selected_color : theme_cache.font_selected_color;
	} else if (hovered) {
		ink.text = in_hover.button ? theme_cache.font_hovered_dimmed_color : theme_cache.font_hovered_color;
	} else {
		ink.text = theme_cache.font_color;
	}
	return ink;
}

void Tree::_draw_cell_hover(const ItemPaint &in_paint, int in_col, const Rect2i &in_cell_rect, const CellHover &in_hover) const {
	if (select_mode == SELECT_ROW || !in_hover.cell || in_paint.item->cells[in_col].selected || drop_mode_flags) {
		return;
	}
	_get_hovered_style(in_hover.button)->draw(in_paint.stylebox_ci, convert_rtl_rect(in_cell_rect));
}

void Tree::_draw_cell_selection(const ItemPaint &in_paint, int in_col, const Rect2i &in_cell_rect, const CellHover &in_hover) {
	TreeItem *item = in_paint.item;
	const TreeItem::Cell &cell = item->cells[in_col];

	const bool is_cursor_cell = (select_mode == SELECT_ROW && selected_item == item) || (select_mode == SELECT_MULTI && selected_item == item && selected_col == in_col);
	if (!is_cursor_cell && !cell.selected && item->focus_rect.has_area()) {
		return;
	}

	// The focus rectangle is what keyboard focus and scrolling to an item measure against.
	if (select_mode == SELECT_ROW) {
		item->cells.write[in_col].focus_rect = Rect2(in_cell_rect.position, in_cell_rect.size);
		return;
	}
	item->focus_rect = Rect2(in_cell_rect.position, in_cell_rect.size);
	if (cell.selected) {
		_get_selected_style(in_hover.cell)->draw(in_paint.stylebox_ci, convert_rtl_rect(in_cell_rect));
	}
}

Rect2i Tree::_get_background_rect(const ItemPaint &in_paint, int in_col, const CellSlot &in_slot, const Rect2i &in_cell_rect) const {
	Rect2i rect = in_cell_rect;
	// The first cell paints its background from the left edge, under the folding arrows.
	if (in_col == 0) {
		rect.position.x = in_paint.draw_ofs.x;
		rect.size.x = in_slot.width + in_slot.x;
	}
	return convert_rtl_rect(rect);
}

void Tree::_draw_cell_decorations(const ItemPaint &in_paint, int in_col, const CellSlot &in_slot, const Rect2i &in_cell_rect) const {
	const TreeItem::Cell &cell = in_paint.item->cells[in_col];
	RenderingSystem *rendering_system = RenderingSystem::get_singleton();

	if (theme_cache.draw_guides) {
		const Rect2 guide_rect = convert_rtl_rect(in_cell_rect);
		rendering_system->canvas_item_add_line(in_paint.ci, Point2i(guide_rect.position.x, guide_rect.position.y + guide_rect.size.height), guide_rect.position + guide_rect.size, theme_cache.guide_color, 1);
	}

	if (cell.custom_bg_color) {
		const Rect2 r = _get_background_rect(in_paint, in_col, in_slot, in_cell_rect);
		if (cell.custom_bg_outline) {
			rendering_system->canvas_item_add_rect(in_paint.ci, Rect2(r.position.x, r.position.y, r.size.x, 1), cell.bg_color);
			rendering_system->canvas_item_add_rect(in_paint.ci, Rect2(r.position.x, r.position.y + r.size.y - 1, r.size.x, 1), cell.bg_color);
			rendering_system->canvas_item_add_rect(in_paint.ci, Rect2(r.position.x, r.position.y, 1, r.size.y), cell.bg_color);
			rendering_system->canvas_item_add_rect(in_paint.ci, Rect2(r.position.x + r.size.x - 1, r.position.y, 1, r.size.y), cell.bg_color);
		} else {
			rendering_system->canvas_item_add_rect(in_paint.ci, r, cell.bg_color);
		}
	}

	if (cell.custom_stylebox.is_valid()) {
		cell.custom_stylebox->draw(in_paint.ci, _get_background_rect(in_paint, in_col, in_slot, in_cell_rect));
	}
}

void Tree::_draw_cell_content(const ItemPaint &in_paint, const CellPaint &in_cell) const {
	const TreeItem::Cell &cell = in_paint.item->cells[in_cell.col];
	switch (cell.mode) {
		case TreeItem::CELL_MODE_STRING:
			_draw_cell_label(in_paint.ci, cell, in_cell.rect, in_cell.ink);
			break;
		case TreeItem::CELL_MODE_CHECK:
			_draw_check_cell(in_paint, in_cell);
			break;
		case TreeItem::CELL_MODE_RANGE:
			_draw_range_cell(in_paint, in_cell);
			break;
		case TreeItem::CELL_MODE_ICON:
			_draw_icon_cell(in_paint, in_cell);
			break;
		case TreeItem::CELL_MODE_CUSTOM:
			_draw_custom_cell(in_paint, in_cell);
			break;
	}
}

const Ref<Texture2D> &Tree::_get_check_texture(const TreeItem::Cell &in_cell) const {
	if (in_cell.editable) {
		if (in_cell.indeterminate) {
			return theme_cache.indeterminate;
		}
		return in_cell.checked ? theme_cache.checked : theme_cache.unchecked;
	}
	if (in_cell.indeterminate) {
		return theme_cache.indeterminate_disabled;
	}
	return in_cell.checked ? theme_cache.checked_disabled : theme_cache.unchecked_disabled;
}

void Tree::_draw_check_cell(const ItemPaint &in_paint, const CellPaint &in_cell) const {
	const TreeItem::Cell &cell = in_paint.item->cells[in_cell.col];
	Rect2i label_rect = in_cell.rect;

	Point2i box_pos = label_rect.position;
	box_pos.y += Math::floor((real_t)(label_rect.size.y - theme_cache.checked->get_height()) / 2);
	_get_check_texture(cell)->draw(in_paint.ci, box_pos);

	const int box_width = theme_cache.checked->get_width() + theme_cache.check_h_separation;
	label_rect.size.x -= box_width;
	label_rect.position.x += box_width;

	CellInk ink = in_cell.ink;
	if (!cell.editable) {
		ink.text = theme_cache.font_disabled_color;
	}
	_draw_cell_label(in_paint.ci, cell, label_rect, ink);
}

void Tree::_draw_range_cell(const ItemPaint &in_paint, const CellPaint &in_cell) const {
	const TreeItem::Cell &cell = in_paint.item->cells[in_cell.col];
	const bool has_choices = !cell.text.is_empty();
	if (has_choices && !cell.editable) {
		return;
	}

	// Choices get a drop-down arrow. A number gets up and down arrows.
	const Ref<Texture2D> &arrow = has_choices ? theme_cache.select_arrow : theme_cache.updown;
	const Rect2i &rect = in_cell.rect;

	Point2 text_origin = _get_text_origin(cell, rect);
	if (cache.rtl) {
		text_origin.x += rect.size.x - arrow->get_width() - in_cell.text_width;
	}
	_draw_cell_text(in_paint.ci, cell, text_origin, in_cell.ink);

	if (!cell.editable) {
		return;
	}
	Point2i arrow_pos = rect.position;
	arrow_pos.x += rect.size.x - arrow->get_width();
	arrow_pos.y += Math::floor(((rect.size.y - arrow->get_height())) / 2.0);
	arrow->draw(in_paint.ci, arrow_pos);
}

void Tree::_draw_icon_cell(const ItemPaint &in_paint, const CellPaint &in_cell) const {
	const TreeItem::Cell &cell = in_paint.item->cells[in_cell.col];
	if (cell.icon.is_null()) {
		return;
	}
	const Size2i icon_size = _get_cell_icon_size(cell);
	Point2i icon_ofs = (in_cell.rect.size - icon_size) / 2;
	icon_ofs += in_cell.rect.position;
	cell.icon->draw_rect(in_paint.ci, Rect2(icon_ofs, icon_size), false, in_cell.ink.icon);
}

void Tree::_call_custom_draw(TreeItem *in_item, const TreeItem::Cell &in_cell, const Rect2i &in_rect) const {
	if (!in_cell.custom_draw_callback.is_valid()) {
		return;
	}
	Variant args[] = { in_item, Rect2(in_rect) };
	const Variant *argptrs[] = { &args[0], &args[1] };

	Callable::CallError ce;
	Variant ret;
	in_cell.custom_draw_callback.callp(argptrs, 2, ret, ce);
	if (ce.error != Callable::CallError::CALL_OK) {
		PRINT_ERROR("Error calling custom draw method: " + Variant::get_callable_error_text(in_cell.custom_draw_callback, argptrs, 2, ce) + ".");
	}
}

void Tree::_draw_custom_cell(const ItemPaint &in_paint, const CellPaint &in_cell) const {
	TreeItem *item = in_paint.item;
	const TreeItem::Cell &cell = item->cells[in_cell.col];
	_call_custom_draw(item, cell, in_cell.rect);

	CellInk ink = in_cell.ink;
	if (!cell.editable) {
		_draw_cell_label(in_paint.ci, cell, in_cell.rect, ink);
		return;
	}

	const Ref<Texture2D> &arrow = theme_cache.select_arrow;
	Rect2i label_rect = in_cell.rect;
	label_rect.size.width -= arrow->get_width();

	if (cell.custom_button) {
		const bool is_hovered = cache.hover_item == item && cache.hover_column == in_cell.col;
		if (!is_hovered) {
			theme_cache.custom_button->draw(in_paint.ci, label_rect);
		} else if (Input::get_singleton()->is_mouse_button_pressed(MouseButton::LEFT)) {
			theme_cache.custom_button_pressed->draw(in_paint.ci, label_rect);
		} else {
			theme_cache.custom_button_hover->draw(in_paint.ci, label_rect);
			ink.text = theme_cache.custom_button_font_highlight;
		}
		label_rect.size -= theme_cache.custom_button->get_minimum_size();
		label_rect.position += theme_cache.custom_button->get_offset();
	}

	_draw_cell_label(in_paint.ci, cell, label_rect, ink);

	Point2i arrow_pos = in_cell.rect.position;
	arrow_pos.x += in_cell.rect.size.x - arrow->get_width();
	arrow_pos.y += Math::floor(((in_cell.rect.size.y - arrow->get_height())) / 2.0);
	arrow->draw(in_paint.ci, arrow_pos);
}

void Tree::_draw_cell_buttons(const ItemPaint &in_paint, int in_col, const CellSlot &in_slot) const {
	const TreeItem *item = in_paint.item;
	const TreeItem::Cell &cell = item->cells[in_col];

	// Buttons stack from the right edge of the cell inwards.
	int room_left = in_slot.width_with_buttons;
	for (int j = cell.buttons.size() - 1; j >= 0; j--) {
		const TreeItem::Cell::Button &button = cell.buttons[j];
		const Size2 button_size = _get_button_size(button);

		Point2i button_ofs = Point2i(in_slot.x + room_left - button_size.width, in_paint.pos.y) - theme_cache.offset + in_paint.draw_ofs;

		const bool is_pressed = cache.click_type == Cache::CLICK_BUTTON && cache.click_item == item && cache.click_column == in_col && cache.click_index == j && !button.disabled;
		const bool is_hovered = !drop_mode_flags && cache.hover_item == item && cache.hover_column == in_col && cache.hover_button_index_in_column == j && !button.disabled;
		const bool has_cursor = selected_item == item && selected_col == in_col && selected_button == j;

		if (is_pressed || is_hovered || has_cursor) {
			const Point2 face_pos = convert_rtl_position(button_ofs, button_size.x);
			const Rect2 face(face_pos.x, face_pos.y, button_size.width, MAX(button_size.height, in_paint.label_h));
			if (is_pressed || is_hovered) {
				(is_pressed && is_hovered ? theme_cache.button_pressed : theme_cache.button_hover)->draw(in_paint.ci, face);
			}
			// The keyboard cursor draws over any pointer state, so both can show at once.
			if (has_cursor) {
				theme_cache.button_hover->draw(in_paint.ci, face);
			}
		}

		button_ofs.y += (in_paint.label_h - button_size.height) / 2;
		button_ofs += theme_cache.button_pressed->get_offset();
		button_ofs = convert_rtl_position(button_ofs, button.texture->get_width());
		button.texture->draw(in_paint.ci, button_ofs, button.disabled ? Color(1, 1, 1, 0.5) : button.color);

		room_left -= button_size.width + theme_cache.button_margin;
	}
}

void Tree::_draw_clipped_arrow(const RID &in_ci, const Ref<Texture2D> &in_arrow, const Point2 &in_pos, int in_overhang) const {
	const Size2 full_size = in_arrow->get_size();
	Size2 draw_size = full_size;
	// An arrow that sticks out past the first column is cut off at its edge.
	if (in_overhang > 0) {
		draw_size.width -= in_overhang;
	}
	if (draw_size.width <= 0) {
		return;
	}

	const Point2 pos = convert_rtl_position(in_pos, draw_size.width);
	const Point2 source_pos = cache.rtl ? Point2(full_size.width - draw_size.width, 0) : Point2();
	in_arrow->draw_rect_region(in_ci, Rect2(pos, draw_size), Rect2(source_pos, draw_size));
}

void Tree::_draw_folding_arrow(const ItemPaint &in_paint) const {
	TreeItem *item = in_paint.item;
	if (item->disable_folding || hide_folding || !item->first_child || item->get_visible_child_count() == 0) {
		return;
	}

	const Ref<Texture2D> &arrow = !item->collapsed ? theme_cache.arrow : (cache.rtl ? theme_cache.arrow_collapsed_mirrored : theme_cache.arrow_collapsed);
	const Size2 full_size = arrow->get_size();

	Point2 arrow_pos = in_paint.pos + Point2i(0, (in_paint.label_h - full_size.height) / 2) - theme_cache.offset + in_paint.draw_ofs;
	arrow_pos.x += theme_cache.item_margin - full_size.width;

	const int overhang = in_paint.pos.x + theme_cache.item_margin - get_column_width(0);
	_draw_clipped_arrow(in_paint.ci, arrow, arrow_pos, overhang);
}

Tree::BranchLineStyle Tree::_make_branch_line_style(const Color &in_color, int in_base_width) const {
	BranchLineStyle style;
	style.color = in_color;
	style.width = in_base_width * Math::round(theme_cache.base_scale);
	// Odd pixel widths are centered on a pixel by moving half a pixel.
	style.shift = int(Math::round(style.width * content_scale_factor)) % 2 == 0 ? 0.0 : 0.5;
	return style;
}

void Tree::_add_branch_horizontal(const BranchBend &in_bend, real_t in_end_x, const BranchLineStyle &in_style) const {
	if (!in_bend.has_room || !in_bend.draw_horizontal) {
		return;
	}
	const Point2 from = convert_rtl_position(Point2(in_bend.root.x, in_bend.root.y + in_style.shift));
	const Point2 to = convert_rtl_position(Point2(in_end_x, in_bend.root.y + in_style.shift));
	RenderingSystem::get_singleton()->canvas_item_add_line(in_bend.ci, from, to, in_style.color, in_style.width);
}

void Tree::_add_branch_vertical(const BranchBend &in_bend, const BranchLineStyle &in_style, real_t in_from_y, real_t in_to_y) const {
	if (!in_bend.has_room) {
		return;
	}
	const Point2 from = convert_rtl_position(Point2(in_bend.parent.x + in_style.shift, in_from_y));
	const Point2 to = convert_rtl_position(Point2(in_bend.parent.x + in_style.shift, in_to_y));
	RenderingSystem::get_singleton()->canvas_item_add_line(in_bend.ci, from, to, in_style.color, in_style.width);
}

bool Tree::_has_branch_line(const TreeItem *in_child) const {
	return theme_cache.draw_relationship_lines > 0 && (!hide_root || in_child->parent != root) && in_child->is_visible_in_tree();
}

Tree::BranchBend Tree::_get_branch_bend(const ItemPaint &in_paint, const ChildRow &in_row) const {
	const TreeItem *parent = in_paint.item;
	TreeItem *child = in_row.item;

	BranchBend bend;
	bend.ci = in_paint.ci;
	bend.draw_horizontal = in_row.draw_horizontal;

	const int parent_ofs = in_paint.pos.x + ((parent->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin - theme_cache.arrow->get_width() * 0.5);
	bend.parent = Point2i(parent_ofs, in_paint.pos.y + in_paint.label_h * 0.5 + theme_cache.arrow->get_height() * 0.5) - theme_cache.offset + in_paint.draw_ofs;

	// A child that is a drop target gets room for the arrow it shows while the drop is pending.
	const bool drop_shows_arrow = drop_mode_over == child && drop_mode_section == 0 && !child->first_child && !hide_folding;
	const bool has_arrow = child->get_visible_child_count() > 0 || drop_shows_arrow;
	int root_ofs = in_row.pos.x + ((child->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin - (has_arrow ? theme_cache.arrow->get_width() : 0));
	root_ofs = MIN(root_ofs, get_column_width(0) + in_paint.draw_ofs.x);
	bend.root = Point2i(root_ofs, in_row.pos.y + in_row.self_height * 0.5) - theme_cache.offset + in_paint.draw_ofs;

	bend.has_room = bend.root.x > bend.parent.x;
	return bend;
}

void Tree::_draw_branch_line(const ItemPaint &in_paint, const ChildRow &in_row, BranchLines &io_lines) const {
	const TreeItem *parent = in_paint.item;
	TreeItem *child = in_row.item;
	const BranchBend bend = _get_branch_bend(in_paint, in_row);
	const BranchLineStyle normal = _make_branch_line_style(theme_cache.relationship_line_color, theme_cache.relationship_line_width);
	const BranchLineStyle parent_hl = _make_branch_line_style(theme_cache.parent_hl_line_color, theme_cache.parent_hl_line_width);
	const BranchLineStyle children_hl = _make_branch_line_style(theme_cache.children_hl_line_color, theme_cache.children_hl_line_width);

	int highlight_margin = 0;
	if (bend.root.y + normal.width >= 0) {
		const float parent_bottom_y = bend.root.y + parent_hl.width * 0.5 + parent_hl.shift;

		// Each bend is the horizontal part first, then the vertical part.
		if (_is_branch_selected(child)) {
			// A selected branch is drawn in the parent highlight.
			_add_branch_horizontal(bend, bend.parent.x + parent_hl.width * 0.5 + parent_hl.shift, parent_hl);
			_add_branch_vertical(bend, parent_hl, parent_bottom_y, io_lines.prev_highlight_ofs);
			highlight_margin = theme_cache.parent_hl_line_margin;
			io_lines.prev_highlight_ofs = parent_bottom_y;
			io_lines.sibling_selected = _is_sibling_branch_selected(child);
		} else if (parent->is_any_column_selected()) {
			// Siblings of a selected branch can be drawn with a slight offset and their vertical part must appear highlighted.
			if (io_lines.sibling_selected) {
				_add_branch_horizontal(bend, bend.parent.x + parent_hl.width * 0.5 + children_hl.shift, children_hl);
				_add_branch_vertical(bend, parent_hl, parent_bottom_y, io_lines.prev_highlight_ofs);
				io_lines.prev_highlight_ofs = parent_bottom_y;
			} else {
				_add_branch_horizontal(bend, bend.parent.x + children_hl.width * 0.5 + children_hl.shift, children_hl);
				_add_branch_vertical(bend, children_hl, bend.root.y + children_hl.width * 0.5 + children_hl.shift, io_lines.prev_ofs + children_hl.width * 0.5);
			}
		} else if (io_lines.sibling_selected) {
			_add_branch_horizontal(bend, bend.parent.x + theme_cache.parent_hl_line_margin, normal);
			_add_branch_vertical(bend, parent_hl, parent_bottom_y, io_lines.prev_highlight_ofs);
			io_lines.prev_highlight_ofs = parent_bottom_y;
		} else {
			_add_branch_horizontal(bend, bend.parent.x + normal.width * 0.5 + normal.shift, normal);
			_add_branch_vertical(bend, normal, bend.root.y + normal.width * 0.5 + normal.shift, io_lines.prev_ofs + normal.width * 0.5);
		}
	} else if (_is_branch_selected(child)) {
		io_lines.sibling_selected = _is_sibling_branch_selected(child);
	}

	io_lines.prev_ofs = bend.root.y + highlight_margin + normal.shift;
}

bool Tree::_draw_children(const ItemPaint &in_paint, Point2 in_children_pos, int &io_htotal, int &io_htotal_raw) {
	TreeItem *item = in_paint.item;
	const int base_ofs = in_children_pos.y - theme_cache.offset.y + in_paint.draw_ofs.y;

	BranchLines lines;
	lines.prev_ofs = base_ofs;
	lines.prev_highlight_ofs = base_ofs;
	lines.sibling_selected = item->first_child && _is_sibling_branch_selected(item->first_child);

	for (TreeItem *child = item->first_child; child; child = child->next) {
		ChildRow row;
		row.item = child;
		row.pos = in_children_pos;
		row.draw_horizontal = io_htotal >= 0;

		int child_h = -1;
		if (row.draw_horizontal) {
			child_h = draw_item(in_children_pos, in_paint.draw_ofs, in_paint.draw_size, child, row.self_height, in_paint.ci);
			row.self_height += theme_cache.v_separation;
		}

		if (_has_branch_line(child)) {
			_draw_branch_line(in_paint, row, lines);
		}

		if (child_h >= 0) {
			io_htotal += child_h;
			io_htotal_raw += child_h;
			in_children_pos.y += child_h;
			continue;
		}

		// Everything below the visible area is skipped, but one more pass is needed to finish the lines.
		if (io_htotal == -1) {
			break;
		}
		if (theme_cache.draw_relationship_lines == 0 && theme_cache.scroll_max_sticky_items == 0) {
			return false;
		}
		io_htotal = -1;
		in_children_pos.y = theme_cache.offset.y + _get_draw_height(in_paint.draw_size);
	}
	return true;
}

int Tree::draw_item(const Point2i &in_pos_arg, const Point2 &in_draw_ofs, const Size2 &in_draw_size, TreeItem *in_item, int &out_self_height, const RID &in_ci) {
	// Cull item if it's beyond the bottom of the visible area.
	if (in_pos_arg.y - theme_cache.offset.y > _get_draw_height(in_draw_size)) {
		return -1;
	}
	if (!in_item->is_visible_in_tree()) {
		return 0;
	}

	ItemPaint paint;
	paint.item = in_item;
	paint.pos = in_pos_arg;
	paint.draw_ofs = in_draw_ofs;
	paint.draw_size = in_draw_size;
	paint.ci = in_ci;
	paint.stylebox_ci = in_ci == content_ci ? stylebox_ci : in_ci;
	paint.self_height = out_self_height;

	int htotal = 0;
	int htotal_raw = 0;
	Point2 children_pos = in_pos_arg;

	if (in_item != root || !hide_root) {
		RETURN_VALUE_IF(theme_cache.font.is_null(), -1);

		_draw_item_cells(paint);
		out_self_height = paint.self_height;
		if (_get_row_bottom(paint) >= 0.0f) {
			_draw_folding_arrow(paint);
		}

		children_pos.x += theme_cache.item_margin;
		htotal += paint.label_h;
		htotal_raw += paint.label_h;
		children_pos.y += htotal_raw;
	}

	if (!in_item->collapsed && in_ci == content_ci && !_draw_children(paint, children_pos, htotal, htotal_raw)) {
		return -1; // Nothing further down needs drawing either.
	}

	if (theme_cache.scroll_max_sticky_items > 0 && in_ci == content_ci && !in_item->collapsed) {
		sticky_candidates.push_back(in_item);
		in_item->cached_start = in_pos_arg.y;
		in_item->cached_total_end = in_pos_arg.y + htotal_raw;
		in_item->cached_label_height = paint.label_h;
	}

	return htotal_raw;
}
