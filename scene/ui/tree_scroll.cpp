/**************************************************************************/
/*  tree_scroll.cpp                                                       */

#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "scene/stage/viewport.h"
#include "scene/ui/popup.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/tree.h"

namespace tree_scroll {

/* What a scrollbar must do to bring a span into view. */
enum class Need {
	NONE,
	OVERSIZED,
	PAST_END,
	BEFORE_START,
};

struct Plan {
	Need need = Need::NONE;
	double target = 0;
};

/* A span taller than the window jumps to its start. Otherwise the view moves the least that shows it. */
Plan plan_scroll_into_view(double in_start, double in_extent, double in_visible, double in_current) {
	Plan plan;
	plan.target = in_current;
	if (in_extent > in_visible) {
		plan.need = Need::OVERSIZED;
		plan.target = in_start;
	} else if (in_start + in_extent > in_current + in_visible) {
		plan.need = Need::PAST_END;
		plan.target = in_start - in_visible + in_extent;
	} else if (in_start < in_current) {
		plan.need = Need::BEFORE_START;
		plan.target = in_start;
	}
	return plan;
}

struct BarSetup {
	bool shown = false;
	real_t max = 0;
	real_t page = 0;
};

void configure_scrollbar(ScrollBar *in_bar, const BarSetup &in_setup, real_t &out_offset) {
	if (in_setup.shown) {
		in_bar->show();
		in_bar->set_max(in_setup.max);
		in_bar->set_page(in_setup.page);
		out_offset = in_bar->get_value();
	} else {
		in_bar->hide();
		in_bar->set_value(0);
		out_offset = 0;
	}
}

/* How far past the edge of a band the pointer is, or zero when it is not in the band. */
real_t edge_push(real_t in_mouse, real_t in_size, real_t in_border) {
	if (Math::abs(in_mouse) < Math::abs(in_mouse - in_size) && Math::abs(in_mouse) < in_border) {
		return in_mouse - in_border;
	}
	if (Math::abs(in_mouse - in_size) < in_border) {
		return in_mouse - (in_size - in_border);
	}
	return 0;
}

} // namespace tree_scroll

Rect2 Tree::_get_panel_content_rect() const {
	const Ref<StyleBox> &panel = theme_cache.panel_style;
	const Size2 size = get_size();
	const real_t width = size.x - panel->get_margin(SIDE_LEFT) - panel->get_margin(SIDE_RIGHT);
	const real_t height = size.y - panel->get_margin(SIDE_TOP) - panel->get_margin(SIDE_BOTTOM);
	return Rect2(panel->get_offset(), Size2(width, height));
}

Rect2 Tree::_get_scrollbar_layout_rect() const {
	const Size2 size = get_size();
	const Rect2 panel = _get_panel_content_rect();

	// The panel margins are the default. The `scrollbar_margin_*` theme items override them.
	const real_t top = theme_cache.scrollbar_margin_top < 0 ? panel.get_position().y : theme_cache.scrollbar_margin_top;
	const real_t right = theme_cache.scrollbar_margin_right < 0 ? panel.get_end().x : (size.x - theme_cache.scrollbar_margin_right);
	const real_t bottom = theme_cache.scrollbar_margin_bottom < 0 ? panel.get_end().y : (size.y - theme_cache.scrollbar_margin_bottom);
	const real_t left = theme_cache.scrollbar_margin_left < 0 ? panel.get_position().x : theme_cache.scrollbar_margin_left;

	return Rect2(left, top, right - left, bottom - top);
}

Rect2 Tree::_get_content_rect() const {
	const Rect2 panel = _get_panel_content_rect();

	// A scrollbar takes room from the content only when it is visible and reaches into the panel.
	const real_t v_size = v_scroll->is_visible() ? v_scroll->get_bound_minimum_size().x : 0;
	const real_t h_size = h_scroll->is_visible() ? h_scroll->get_bound_minimum_size().y : 0;
	const Point2 scroll_begin = _get_scrollbar_layout_rect().get_end() - Vector2(v_size, h_size);
	const Size2 overlap = (panel.get_end() - scroll_begin).maxf(0);

	return panel.grow_individual(0, 0, -overlap.x, -overlap.y);
}

Tree::ScrollbarLayout Tree::_decide_scrollbars(const Rect2 &in_panel, int in_title_height, const Size2 &in_internal_min) const {
	const Size2 h_bar_min = h_scroll->get_bound_minimum_size();
	const Size2 v_bar_min = v_scroll->get_bound_minimum_size();

	ScrollbarLayout layout;
	layout.page = in_panel.get_size() - Vector2(0, in_title_height);
	layout.show_vertical = in_internal_min.height > layout.page.height;
	layout.show_horizontal = in_internal_min.width > layout.page.width;

	// Each bar shrinks the room the other one has. Two passes settle the pair.
	for (int pass = 0; pass < 2; pass++) {
		if (layout.show_horizontal) {
			layout.page.height = in_panel.get_size().height - in_title_height - h_bar_min.height - theme_cache.scrollbar_v_separation;
			layout.show_vertical = in_internal_min.height > layout.page.height;
		}
		if (layout.show_vertical) {
			layout.page.width = in_panel.get_size().width - v_bar_min.width;
			layout.show_horizontal = in_internal_min.width > layout.page.width;
		}
	}
	return layout;
}

void Tree::_place_scrollbars(const ScrollbarLayout &in_layout) {
	const Size2 h_bar_min = h_scroll->get_bound_minimum_size();
	const Size2 v_bar_min = v_scroll->get_bound_minimum_size();
	const Rect2 area = _get_scrollbar_layout_rect();

	v_scroll->set_begin(area.get_position() + Vector2(area.get_size().x - v_bar_min.width, 0));
	v_scroll->set_end(area.get_end() - Vector2(0, in_layout.show_horizontal ? h_bar_min.height : 0));
	h_scroll->set_begin(area.get_position() + Vector2(0, area.get_size().y - h_bar_min.height));
	h_scroll->set_end(area.get_end() - Vector2(in_layout.show_vertical ? v_bar_min.width : 0, 0));
}

void Tree::update_scrollbars() {
	const Size2 internal_min = get_internal_min_size();
	const ScrollbarLayout layout = _decide_scrollbars(_get_panel_content_rect(), _get_title_button_height(), internal_min);

	tree_scroll::configure_scrollbar(v_scroll, { layout.show_vertical, internal_min.height, layout.page.height }, theme_cache.offset.y);
	tree_scroll::configure_scrollbar(h_scroll, { layout.show_horizontal, internal_min.width, layout.page.width }, theme_cache.offset.x);
	_place_scrollbars(layout);
}

bool Tree::_scroll(bool in_horizontal, float in_pages) {
	ScrollBar *bar = in_horizontal ? (ScrollBar *)h_scroll : (ScrollBar *)v_scroll;

	const double before = bar->get_value();
	bar->set_value(before + bar->get_page() * in_pages);

	const bool moved = bar->get_value() != before;
	if (moved) {
		_determine_hovered_item();
	}
	return moved;
}

void Tree::_scroll_moved(float) {
	_determine_hovered_item();
	queue_redraw();

	if (scroll_pending > 0) {
		// A vertical and a horizontal move in one frame both come here, so each pending move cancels one call.
		scroll_pending--;
	} else {
		popup_editor->hide();
	}
}

int Tree::_get_offset_below_sticky(const TreeItem *in_item, int in_y_offset) const {
	// Sticky rows cover the top of the view, so a row must stop below them. A sticky row is drawn at its own offset.
	for (const TreeItem *item : sticky_list) {
		if (item == in_item) {
			return in_y_offset - item->sticky_offset.y;
		}
	}
	return in_y_offset - sticky_stack_end;
}

Tree::RowSpan Tree::_get_row_span(TreeItem *in_item, const Size2 &in_area) const {
	RowSpan span;
	const int offset = get_item_offset(in_item);
	if (offset == -1) {
		return span;
	}

	const int title_height = _get_title_button_height();
	span.is_valid = true;
	span.top = _get_offset_below_sticky(in_item, offset - title_height);
	span.height = compute_item_height(in_item) + theme_cache.v_separation;
	span.visible = in_area.height - title_height - sticky_stack_end;
	return span;
}

void Tree::_reveal_cursor_row(const Size2 &in_area, double &out_moved) {
	const RowSpan span = _get_row_span(selected_item, in_area);
	if (!span.is_valid) {
		return;
	}

	const tree_scroll::Plan plan = tree_scroll::plan_scroll_into_view(span.top, span.height, span.visible, v_scroll->get_value());
	out_moved = plan.target - v_scroll->get_value();
	switch (plan.need) {
		case tree_scroll::Need::NONE:
			break;
		case tree_scroll::Need::PAST_END:
			// Rows below the view may not have their size yet, so the move waits for the next idle call.
			scroll_pending++;
			member_callable((Range *)v_scroll, &Range::set_value).call_deferred(plan.target);
			break;
		case tree_scroll::Need::OVERSIZED:
		case tree_scroll::Need::BEFORE_START:
			v_scroll->set_value(plan.target);
			break;
	}
}

void Tree::_reveal_cursor_column(const Size2 &in_area, double &out_moved) {
	if (select_mode == SELECT_ROW) {
		return; // The cursor stays in column 0.
	}

	int column_start = 0;
	for (int i = 0; i < selected_col; i++) {
		column_start += get_column_width(i);
	}
	const int column_width = get_column_width(selected_col);
	const int is_shown = in_area.width;

	const tree_scroll::Plan plan = tree_scroll::plan_scroll_into_view(column_start, column_width, is_shown, h_scroll->get_value());
	out_moved = plan.target - h_scroll->get_value();
	switch (plan.need) {
		case tree_scroll::Need::NONE:
			break;
		case tree_scroll::Need::OVERSIZED:
			scroll_pending++;
			h_scroll->set_value(plan.target);
			break;
		case tree_scroll::Need::PAST_END:
			scroll_pending++;
			member_callable((Range *)h_scroll, &Range::set_value).call_deferred(plan.target);
			break;
		case tree_scroll::Need::BEFORE_START:
			h_scroll->set_value(plan.target);
			break;
	}
}

void Tree::ensure_cursor_is_visible() {
	if (!is_inside_stage()) {
		return;
	}
	if (!selected_item || (selected_col == -1)) {
		return; // Nothing under cursor.
	}

	const Size2 area = _get_content_rect().size;
	double moved_v = 0;
	double moved_h = 0;
	_reveal_cursor_row(area, moved_v);
	_reveal_cursor_column(area, moved_h);

	// The cursor rectangle was measured before the scroll, so it follows the view.
	Rect2 focus = _get_focus_rect(selected_item, selected_col);
	focus.position -= Vector2(moved_h, moved_v);
	_set_focus_rect(selected_item, selected_col, focus);

	queue_accessibility_update();
}

void Tree::scroll_to_item(TreeItem *in_item, bool in_center_on_item) {
	RETURN_IF_NULL(in_item);

	update_scrollbars();

	const RowSpan span = _get_row_span(in_item, _get_content_rect().size);
	if (span.is_valid) {
		if (in_center_on_item) {
			// The spare room is never negative, so a tall row cannot push the view past its start.
			v_scroll->set_value(span.top - MAX((span.visible - span.height) / 2.0, 0.0));
		} else {
			const tree_scroll::Plan plan = tree_scroll::plan_scroll_into_view(span.top, span.height, span.visible, v_scroll->get_value());
			if (plan.need != tree_scroll::Need::NONE) {
				v_scroll->set_value(plan.target);
			}
		}
	}
	queue_accessibility_update();
}

void Tree::_stop_touch_scrolling() {
	set_internal_frame_enabled(false);
	drag_touching = false;
	drag_touching_deaccel = false;
}

void Tree::_coast_after_touch_drag() {
	const double frame_delta = get_frame_delta();
	float pos = v_scroll->get_value();
	pos += drag_speed * frame_delta;

	bool stop = false;
	if (pos < 0) {
		pos = 0;
		stop = true;
	}
	if (pos > (v_scroll->get_max() - v_scroll->get_page())) {
		pos = v_scroll->get_max() - v_scroll->get_page();
		stop = true;
	}
	v_scroll->set_value(pos);

	// Friction takes a fixed amount of speed each second.
	float slowed = Math::abs(drag_speed);
	slowed -= 1000 * frame_delta;
	if (slowed < 0) {
		stop = true;
	}
	drag_speed = (drag_speed < 0 ? -1 : 1) * slowed;

	if (stop) {
		_stop_touch_scrolling();
	}
}

void Tree::_scroll_when_dragging_near_edge() {
	const Point2 mouse = get_viewport()->get_mouse_position() - get_global_position();
	if (!Rect2(Point2(), get_size()).grow(theme_cache.scroll_border).has_point(mouse)) {
		return;
	}

	const Size2 size = get_size();
	Point2 push(tree_scroll::edge_push(mouse.x, size.width, theme_cache.scroll_border), tree_scroll::edge_push(mouse.y, size.height, theme_cache.scroll_border));
	push *= theme_cache.scroll_speed * get_frame_delta();
	push += get_scroll();
	h_scroll->set_value(push.x);
	v_scroll->set_value(push.y);
}

void Tree::_scroll_on_frame() {
	if (drag_touching && drag_touching_deaccel) {
		_coast_after_touch_drag();
	}
	if (scrolling) {
		_scroll_when_dragging_near_edge();
	}
}
