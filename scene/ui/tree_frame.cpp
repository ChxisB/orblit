/**************************************************************************/
/*  tree_frame.cpp                                                        */

#include "scene/stage/window.h"
#include "scene/ui/popup.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/tree.h"
#include "systems/rendering/rendering_system.h"

int Tree::_count_ancestors(const TreeItem *in_item) const {
	int count = 0;
	for (const TreeItem *iter = in_item->parent; iter; iter = iter->parent) {
		count++;
	}
	return count;
}

int Tree::_get_item_depth(const TreeItem *in_item) const {
	int depth = 0;
	for (const TreeItem *iter = in_item->parent; iter; iter = iter->parent) {
		// A hidden root does not indent its children.
		if (iter == root && hide_root) {
			break;
		}
		depth++;
	}
	return depth;
}

Tree::FrameLayout Tree::_get_frame_layout() const {
	FrameLayout layout;
	layout.content_rect = _get_content_rect();
	layout.draw_ofs = layout.content_rect.position;
	layout.draw_size = layout.content_rect.size;
	layout.title_height = _get_title_button_height();
	layout.draw_ofs.y += layout.title_height;
	layout.draw_size.y -= layout.title_height;

	const real_t clip_top = show_column_titles ? layout.draw_ofs.y : 0.0f; // Start clipping below headers when they are visible.
	// End clip after the bottom scroll and margin.
	real_t clip_bottom = layout.draw_ofs.y + layout.draw_size.y + theme_cache.panel_style->get_margin(SIDE_BOTTOM);
	clip_bottom += h_scroll->is_visible() ? h_scroll->get_bound_minimum_size().height : 0;
	layout.main_clip_rect = Rect2(0.0f, clip_top, get_size().x, clip_bottom - clip_top);

	// Keep headers out of the scrollbar area.
	layout.header_clip_rect = Rect2(layout.content_rect.position.x, 0.0f, layout.content_rect.size.x, get_size().y);
	if (v_scroll->is_visible()) {
		const Rect2 v_scroll_rect = Rect2(v_scroll->get_position(), v_scroll->get_size());
		Rect2 &header = layout.header_clip_rect;
		if (v_scroll_rect.position.x <= header.position.x) {
			const real_t header_right = header.get_end().x;
			header.position.x = v_scroll_rect.get_end().x;
			header.size.x = MAX(0.0f, header_right - header.position.x);
		} else if (v_scroll_rect.position.x < header.get_end().x) {
			header.size.x = MAX(0.0f, v_scroll_rect.position.x - header.position.x);
		}
	}
	return layout;
}

void Tree::_reset_layer(const RID &in_layer, const Rect2 &in_clip_rect) const {
	RenderingSystem *rendering_system = RenderingSystem::get_singleton();
	rendering_system->canvas_item_clear(in_layer);
	rendering_system->canvas_item_set_custom_rect(in_layer, !is_visibility_clip_disabled(), in_clip_rect);
	rendering_system->canvas_item_set_clip(in_layer, true);
}

void Tree::_reset_layers(const FrameLayout &in_layout) const {
	_reset_layer(stylebox_ci, in_layout.main_clip_rect);
	_reset_layer(custom_ci, in_layout.main_clip_rect);
	_reset_layer(header_ci, in_layout.header_clip_rect);
	_reset_layer(content_ci, in_layout.main_clip_rect);
	_reset_layer(drop_indicator_ci, in_layout.main_clip_rect);

	// The last sticky item has no clip rectangle of its own until the sticky items are placed.
	RenderingSystem::get_singleton()->canvas_item_clear(last_sticky_ci);
	RenderingSystem::get_singleton()->canvas_item_set_clip(last_sticky_ci, true);
}

void Tree::_draw_frame() {
	const int font_height = cache.font_height != -1 ? cache.font_height : theme_cache.font->get_height(theme_cache.font_size);
	v_scroll->set_custom_step(font_height);
	update_scrollbars();

	const FrameLayout layout = _get_frame_layout();
	theme_cache.panel_style->draw(get_canvas_item(), Rect2(Point2(), get_size()));
	_reset_layers(layout);

	cache.rtl = is_layout_rtl();
	content_scale_factor = popup_editor->is_embedded() ? 1.0 : popup_editor->get_parent_visible_window()->get_content_scale_factor();

	sticky_candidates.clear();
	if (root && get_size().x > 0 && get_size().y > 0) {
		int self_height = 0; // Just to pass a reference, we don't need the root's `self_height`.
		draw_item(Point2(), layout.draw_ofs, layout.draw_size, root, self_height, content_ci);

		if (drop_mode_flags && drop_mode_over) {
			_draw_drop_indicator(layout.draw_ofs);
		}
	}

	if (show_column_titles) {
		_draw_column_titles(layout);
	}

	sticky_stack_end = 0;
	sticky_list.clear();
	if (root && !drop_mode_flags) {
		_draw_sticky_items(layout);
	}

	if (scroll_hint_mode != SCROLL_HINT_MODE_DISABLED) {
		_draw_scroll_hint(layout);
	}

	// Draw the focus outline last, so that it is drawn in front of the section headings.
	// Otherwise, section heading backgrounds can appear to be in front of the focus outline when scrolling.
	if (has_focus(true)) {
		RenderingSystem::get_singleton()->canvas_item_add_clip_ignore(get_canvas_item(), true);
		theme_cache.focus_style->draw(get_canvas_item(), Rect2(Point2(), get_size()));
		RenderingSystem::get_singleton()->canvas_item_add_clip_ignore(get_canvas_item(), false);
	}
}

const Ref<StyleBox> &Tree::_get_title_style(int in_col) const {
	if (cache.click_type == Cache::CLICK_TITLE && cache.click_index == in_col) {
		return theme_cache.title_button_pressed;
	}
	if (cache.hover_header_row && cache.hover_header_column == in_col) {
		return theme_cache.title_button_hover;
	}
	return theme_cache.title_button;
}

real_t Tree::_get_title_text_x(int in_col, real_t in_title_width, const Ref<StyleBox> &in_style) const {
	const real_t text_width = columns[in_col].text_buf->get_size().x;
	const real_t margin = in_style->get_offset().x;
	switch (columns[in_col].title_alignment) {
		case HORIZONTAL_ALIGNMENT_LEFT:
			return cache.rtl ? in_title_width - (margin + text_width) : margin;
		case HORIZONTAL_ALIGNMENT_RIGHT:
			return cache.rtl ? margin : in_title_width - (margin + text_width);
		default:
			return (in_title_width - text_width) / 2;
	}
}

void Tree::_draw_column_title(int in_col, const Rect2 &in_rect) {
	const Ref<StyleBox> &style = _get_title_style(in_col);
	style->draw(header_ci, in_rect);

	// The title text trims to what the button leaves free.
	const int text_room = in_rect.size.width - style->get_minimum_size().width;
	columns.write[in_col].text_buf->set_width(text_room);
	columns.write[in_col].cached_minimum_width_dirty = true;

	const Ref<TextParagraph> &text = columns[in_col].text_buf;
	Vector2 text_pos = Point2i(in_rect.position.x, in_rect.position.y + (in_rect.size.height - text->get_size().y) / 2);
	text_pos.x += _get_title_text_x(in_col, in_rect.size.width, style);

	if (theme_cache.font_outline_size > 0 && theme_cache.font_outline_color.a > 0) {
		text->draw_outline(header_ci, text_pos, theme_cache.font_outline_size, theme_cache.font_outline_color);
	}
	text->draw(header_ci, text_pos, theme_cache.title_button_color);
}

void Tree::_draw_column_titles(const FrameLayout &in_layout) {
	int x = theme_cache.panel_style->get_margin(SIDE_LEFT);
	for (int col = 0; col < columns.size(); col++) {
		Rect2 rect = Rect2(x - theme_cache.offset.x, theme_cache.panel_style->get_margin(SIDE_TOP), get_column_width(col), in_layout.title_height);
		if (cache.rtl) {
			rect.position.x = get_size().width - rect.size.x - rect.position.x;
		}
		_draw_column_title(col, rect);
		x += rect.size.width;
	}
}

bool Tree::_can_stick(TreeItem *in_item) const {
	return !in_item->collapsed && in_item->get_child_count() > 0 && !(hide_root && in_item == root);
}

void Tree::_stack_sticky_items(Vector2 &out_last_ofs) {
	Vector2 stick_ofs;
	out_last_ofs = stick_ofs;
	const real_t height_limit = get_size().y * .4; // Prevent sticky items from ever exceeding 40% of the space.

	// Walk from the deepest candidate up and keep those whose row has scrolled past the top.
	for (int i = sticky_candidates.size() - 1; i >= 0; i--) {
		TreeItem *item = sticky_candidates[i];
		const bool past_top = item->cached_start - theme_cache.offset.y < stick_ofs.y;
		if (past_top && _can_stick(item) && item->cached_total_end - theme_cache.offset.y > stick_ofs.y) {
			out_last_ofs = stick_ofs;
			stick_ofs.y = MIN(stick_ofs.y, item->cached_total_end - theme_cache.offset.y - item->cached_label_height);
			item->sticky_offset = stick_ofs;
			sticky_list.push_back(item);
			stick_ofs.x += theme_cache.item_margin;
			stick_ofs.y += item->cached_label_height;
		}
		if ((int)sticky_list.size() >= theme_cache.scroll_max_sticky_items || stick_ofs.y >= height_limit) {
			break;
		}
	}

	sticky_stack_end = stick_ofs.y;
}

void Tree::_draw_sticky_items(const FrameLayout &in_layout) {
	Vector2 last_ofs;
	_stack_sticky_items(last_ofs);

	for (int i = sticky_list.size() - 1; i >= 0; i--) {
		const bool is_last = i == (int)sticky_list.size() - 1;
		TreeItem *item = sticky_list[i];

		// Sticky items are drawn without the scroll offset.
		const Point2 scrolled_offset = theme_cache.offset;
		theme_cache.offset.y = 0;
		int self_height = 0;
		draw_item(item->sticky_offset, in_layout.draw_ofs, in_layout.draw_size, item, self_height, is_last ? last_sticky_ci : header_ci);
		theme_cache.offset = scrolled_offset;
	}

	if (sticky_list.is_empty()) {
		return;
	}

	// The scrolling layers end where the sticky stack begins.
	RenderingSystem *rendering_system = RenderingSystem::get_singleton();
	const bool clip_enabled = !is_visibility_clip_disabled();
	rendering_system->canvas_item_set_custom_rect(last_sticky_ci, clip_enabled, Rect2(0, last_ofs.y + in_layout.draw_ofs.y, get_size().x, sticky_stack_end - last_ofs.y));
	int grow_top = -sticky_stack_end;
	if (!show_column_titles) {
		grow_top -= in_layout.content_rect.position.y;
	}
	const Rect2 body_clip_rect = in_layout.main_clip_rect.grow_side(SIDE_TOP, grow_top);
	rendering_system->canvas_item_set_custom_rect(content_ci, clip_enabled, body_clip_rect);
	rendering_system->canvas_item_set_custom_rect(stylebox_ci, clip_enabled, body_clip_rect);
	rendering_system->canvas_item_set_custom_rect(custom_ci, clip_enabled, body_clip_rect);
	rendering_system->canvas_item_set_custom_rect(header_ci, clip_enabled, in_layout.header_clip_rect.grow_side(SIDE_BOTTOM, last_ofs.y + in_layout.content_rect.position.y));
}

void Tree::_draw_scroll_hint(const FrameLayout &in_layout) {
	const Size2 size = get_size();
	const float v_scroll_value = v_scroll->get_value();
	const bool can_scroll_down = v_scroll_value < (get_internal_min_size().height - (in_layout.content_rect.get_size().height - _get_title_button_height()) - 1);
	const bool can_scroll_up = v_scroll_value > 1;
	if (!can_scroll_up && !can_scroll_down) {
		return;
	}

	const int hint_height = theme_cache.scroll_hint->get_height();
	const bool shows_top = scroll_hint_mode == SCROLL_HINT_MODE_BOTH || scroll_hint_mode == SCROLL_HINT_MODE_TOP;
	const bool shows_bottom = scroll_hint_mode == SCROLL_HINT_MODE_BOTH || scroll_hint_mode == SCROLL_HINT_MODE_BOTTOM;
	if (shows_top && can_scroll_up) {
		draw_texture_rect(theme_cache.scroll_hint, Rect2(0, sticky_stack_end > 0 ? sticky_stack_end + in_layout.draw_ofs.y : 0, size.width, hint_height), tile_scroll_hint, theme_cache.scroll_hint_color);
	}
	// The bottom hint is mirrored, so its height is negative.
	if (shows_bottom && can_scroll_down) {
		draw_texture_rect(theme_cache.scroll_hint, Rect2(Point2(0, size.height - hint_height), Size2(size.width, -hint_height)), tile_scroll_hint, theme_cache.scroll_hint_color);
	}
}

void Tree::_add_drop_line(const Point2 &in_from, const Point2 &in_to, const BranchLineStyle &in_style) const {
	RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, in_from, in_to, in_style.color, in_style.width);
}

real_t Tree::_get_folding_line_x(real_t in_x, const TreeItem *in_item, const Point2 &in_draw_ofs) const {
	real_t x = in_x + ((in_item->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin - theme_cache.arrow->get_width() * 0.5);
	return x - theme_cache.offset.x + in_draw_ofs.x;
}

bool Tree::_find_height_above(TreeItem *in_item, const TreeItem *in_ancestor, real_t &out_height) {
	out_height = 0;
	TreeItem *walk = in_item->get_prev_visible(false);
	while (walk && walk != in_ancestor) {
		out_height += compute_item_height(walk) + theme_cache.v_separation;
		walk = walk->get_prev_visible(false);
	}
	return walk == in_ancestor;
}

int Tree::_get_descendants_height(TreeItem *in_item) {
	if (in_item->is_collapsed()) {
		return 0;
	}
	int height = 0;
	const int base_depth = _count_ancestors(in_item);
	for (TreeItem *next = in_item->get_next_visible(true); next; next = next->get_next_visible(true)) {
		if (_count_ancestors(next) <= base_depth) {
			break; // No longer a descendant.
		}
		height += compute_item_height(next) + theme_cache.v_separation;
	}
	return height;
}

Tree::DropIndicator Tree::_get_drop_indicator(const Point2 &in_draw_ofs) const {
	TreeItem *target = drop_mode_over;

	DropIndicator indicator;
	indicator.draw_ofs = in_draw_ofs;
	// The row's Y comes from get_item_offset, moved up by the title bar.
	indicator.item_pos = Point2(theme_cache.item_margin * _get_item_depth(target), get_item_offset(target) - _get_title_button_height());
	indicator.line = _make_branch_line_style(theme_cache.drop_position_color, theme_cache.parent_hl_line_width);
	indicator.join_nudge = indicator.line.width * 0.5 - indicator.line.shift;
	indicator.stub_height = theme_cache.arrow->get_height() * 0.5;

	const int item_h = compute_item_height(target) + theme_cache.v_separation;
	indicator.cell_ofs = indicator.item_pos.x + ((target->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin);
	indicator.cell_width = get_column_width(0) - indicator.cell_ofs;
	indicator.rect = convert_rtl_rect(Rect2i(Point2i(indicator.cell_ofs, indicator.item_pos.y) - theme_cache.offset + in_draw_ofs, Size2i(indicator.cell_width, item_h)));
	return indicator;
}

void Tree::_draw_drop_indicator(const Point2 &in_draw_ofs) {
	const DropIndicator indicator = _get_drop_indicator(in_draw_ofs);
	if (drop_mode_flags == DROP_MODE_ON_ITEM) {
		_draw_drop_outline(indicator);
	} else if (drop_mode_unchanged) {
		_draw_drop_unchanged(indicator);
	} else {
		_draw_drop_between(indicator);
	}
}

void Tree::_draw_drop_outline(const DropIndicator &in_indicator) const {
	// When only "on item" drops are allowed, draw an accented outline around the target node.
	const BranchLineStyle outline = _make_branch_line_style(theme_cache.drop_on_item_color, theme_cache.children_hl_line_width);
	const Rect2 &r = in_indicator.rect;
	const Point2 top_right = Point2(r.position.x + r.size.x, r.position.y);
	const Point2 bottom_left = Point2(r.position.x, r.position.y + r.size.y);
	_add_drop_line(r.position, top_right, outline);
	_add_drop_line(top_right, r.position + r.size, outline);
	_add_drop_line(r.position + r.size, bottom_left, outline);
	_add_drop_line(bottom_left, r.position, outline);
}

void Tree::_draw_drop_unchanged(const DropIndicator &in_indicator) {
	// The dragged item would stay where it is, so show the relationship line it already has.
	const BranchLineStyle &line = in_indicator.line;
	const Point2 &draw_ofs = in_indicator.draw_ofs;
	TreeItem *target_parent = selected_item->get_parent();

	const int selected_y = get_item_offset(selected_item) - _get_title_button_height();
	const int selected_h = compute_item_height(selected_item) + theme_cache.v_separation;
	const Rect2 selected_rect = convert_rtl_rect(Rect2i(Point2i(in_indicator.cell_ofs, selected_y) - theme_cache.offset + draw_ofs, Size2i(in_indicator.cell_width, selected_h)));
	const int selected_x = theme_cache.item_margin * _get_item_depth(selected_item);

	float parent_x = selected_rect.position.x;
	if (target_parent) {
		parent_x = _get_folding_line_x(selected_x - theme_cache.item_margin, target_parent, draw_ofs);
	}

	int root_ofs = selected_x + ((selected_item->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin - (selected_item->get_visible_child_count() > 0 ? theme_cache.arrow->get_width() : 0));
	root_ofs = MIN(root_ofs, get_column_width(0) + draw_ofs.x);
	const float line_end_x = root_ofs - theme_cache.offset.x + draw_ofs.x;

	const float horizontal_y = selected_y - theme_cache.offset.y + draw_ofs.y + selected_h * 0.5;
	_add_drop_line(Point2(parent_x - in_indicator.join_nudge, horizontal_y + line.shift), Point2(line_end_x, horizontal_y + line.shift), line);

	real_t height_above = 0;
	if (_find_height_above(selected_item, target_parent, height_above)) {
		_add_drop_line(Point2(parent_x + line.shift, selected_rect.position.y - height_above), Point2(parent_x + line.shift, horizontal_y), line);
	}
}

void Tree::_draw_drop_between(const DropIndicator &in_indicator) {
	const Rect2 &r = in_indicator.rect;
	const int descendants_height = _get_descendants_height(drop_mode_over);

	float total_columns_width = 0;
	for (int i = 0; i < columns.size(); i++) {
		total_columns_width += get_column_width(i);
	}
	const float line_end_x = total_columns_width - theme_cache.offset.x + in_indicator.draw_ofs.x;

	if (drop_mode_section == 0 || drop_mode_section == 2) {
		_draw_drop_as_child(in_indicator, descendants_height, line_end_x);
	} else if (drop_mode_over->get_parent()) {
		// Total height includes item height for the drop below section.
		const int total_height = (drop_mode_section == 1) ? r.size.y + descendants_height : 0;
		_draw_drop_as_sibling(in_indicator, total_height, line_end_x);
	}
}

void Tree::_draw_drop_as_child(const DropIndicator &in_indicator, int in_descendants_height, real_t in_line_end_x) {
	const BranchLineStyle &line = in_indicator.line;
	const Rect2 &r = in_indicator.rect;
	const Ref<Texture2D> &arrow = theme_cache.arrow;
	const Size2 arrow_full_size = arrow->get_size();
	const bool has_open_children = drop_mode_over->first_child && !drop_mode_over->is_collapsed();

	const float item_line_x = _get_folding_line_x(in_indicator.item_pos.x, drop_mode_over, in_indicator.draw_ofs);

	// Section 0 with visible children inserts as the last child. Section 2 inserts as the first child.
	const float child_height = (drop_mode_section == 0 && has_open_children) ? in_descendants_height : 0;
	const float horizontal_y = r.position.y + r.size.y + child_height;
	_add_drop_line(Point2(item_line_x - in_indicator.join_nudge, horizontal_y + line.shift), Point2(in_line_end_x, horizontal_y + line.shift), line);

	const Point2 stub_top = Point2(item_line_x + line.shift, horizontal_y - in_indicator.stub_height);
	const Point2 stub_bottom = Point2(item_line_x + line.shift, horizontal_y);
	if (drop_mode_section == 2) {
		_add_drop_line(stub_top, stub_bottom, line);
		return;
	}

	// Only draw the dropdown arrow if the item doesn't already have children and the folding arrow isn't hidden entirely.
	if (!drop_mode_over->first_child && !hide_folding) {
		const Point2 arrow_pos = Point2(item_line_x - arrow_full_size.width * 0.5, r.position.y + (r.size.y - arrow_full_size.height) / 2);
		const int overhang = (arrow_pos.x + arrow_full_size.width) - (get_column_width(0) - theme_cache.offset.x + in_indicator.draw_ofs.x);
		_draw_clipped_arrow(drop_indicator_ci, arrow, arrow_pos, overhang);
	}

	if (has_open_children) {
		// A line down to the end of the visible expanded children.
		_add_drop_line(Point2(item_line_x + line.shift, r.position.y + r.size.y), stub_bottom, line);
	} else {
		_add_drop_line(stub_top, stub_bottom, line);
	}
}

void Tree::_draw_drop_as_sibling(const DropIndicator &in_indicator, int in_total_height, real_t in_line_end_x) {
	const BranchLineStyle &line = in_indicator.line;
	const Rect2 &r = in_indicator.rect;
	TreeItem *target_parent = drop_mode_over->get_parent();

	// Align with the relationship lines.
	const float parent_x = _get_folding_line_x(in_indicator.item_pos.x - theme_cache.item_margin, target_parent, in_indicator.draw_ofs);
	const float horizontal_y = r.position.y + in_total_height;
	_add_drop_line(Point2(parent_x - in_indicator.join_nudge, horizontal_y + line.shift), Point2(in_line_end_x, horizontal_y + line.shift), line);

	real_t height_above = 0;
	const bool reaches_parent = _find_height_above(drop_mode_over, target_parent, height_above);
	const float line_height = (drop_mode_section == 1) ? height_above + in_total_height : height_above;
	if (reaches_parent && line_height > 0) {
		// From the parent's bottom edge to the horizontal line.
		_add_drop_line(Point2(parent_x + line.shift, r.position.y - height_above), Point2(parent_x + line.shift, horizontal_y), line);
		return;
	}

	// A stub is only drawn below the root level.
	const bool is_depth_zero = target_parent == root && hide_root;
	if (!is_depth_zero) {
		_add_drop_line(Point2(parent_x + line.shift, horizontal_y - in_indicator.stub_height), Point2(parent_x + line.shift, horizontal_y), line);
	}
}
