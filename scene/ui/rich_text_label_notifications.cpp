/**************************************************************************/
/*  rich_text_label_notifications.cpp                                     */

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "scene/stage/stage.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/scroll_bar.h"
#include "systems/display/accessibility_system.h"
#include "systems/rendering/rendering_system.h"

/* Accessibility elements are rebuilt on the next update. Dropping the
 * references is enough, the owner of the elements frees them. */
void RichTextLabel::_drop_line_elements() {
	accessibility_scroll_element = RID();
	for (Item *item = main; item != nullptr; item = _get_next_item(item, true)) {
		if (item->type != ITEM_FRAME) {
			continue;
		}
		for (Line &line : static_cast<ItemFrame *>(item)->lines) {
			line.accessibility_line_element = RID();
			line.accessibility_text_element = RID();
		}
	}
}

void RichTextLabel::_on_accessibility_invalidate() {
	_drop_line_elements();
	for (Item *item = main; item != nullptr; item = _get_next_item(item, true)) {
		item->accessibility_item_element = RID();
	}
}

void RichTextLabel::_describe_accessibility_actions(const RID &in_element) {
	using AccessAction = AccessibilitySystemEnums::AccessibilityAction;
	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	access->update_add_action(in_element, AccessAction::ACTION_SHOW_CONTEXT_MENU, member_callable(this, &RichTextLabel::_accessibility_action_menu));
	access->update_add_action(in_element, AccessAction::ACTION_SCROLL_DOWN, member_callable(this, &RichTextLabel::_accessibility_scroll_down));
	access->update_add_action(in_element, AccessAction::ACTION_SCROLL_UP, member_callable(this, &RichTextLabel::_accessibility_scroll_up));
	access->update_add_action(in_element, AccessAction::ACTION_SET_SCROLL_OFFSET, member_callable(this, &RichTextLabel::_accessibility_scroll_set));
}

void RichTextLabel::_update_accessibility_lines(const Rect2 &in_text_rect) {
	MutexLock data_lock(data_mutex);

	const int to_line = main->first_invalid_line.load();
	int line_index = 0;
	const VerticalLayout layout = _get_vertical_layout(in_text_rect, line_index, to_line);

	ac_element_bounds_cache.clear();
	Point2 offset = in_text_rect.get_position() + Vector2(0, layout.begin + main->lines[line_index].offset.y);
	for (; line_index < to_line; line_index++) {
		MutexLock lock(main->lines[line_index].text_buf->get_mutex());
		_accessibility_update_line(accessibility_scroll_element, { main, line_index, offset, int(in_text_rect.size.x), layout.separation });
		offset.y += main->lines[line_index].text_buf->get_size().y + main->lines[line_index].text_buf->get_line_count() * (theme_cache.line_separation + layout.separation);
	}
}

void RichTextLabel::_update_accessibility_tree() {
	const RID element = get_accessibility_element();
	RETURN_IF(element.is_null());

	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	access->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_CONTAINER);
	_describe_accessibility_actions(element);

	const bool ready = _validate_line_caches();
	access->update_set_flag(element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_BUSY, !ready);
	RETURN_IF(!ready); // The lines are still being processed on another thread.

	if (accessibility_scroll_element.is_null()) {
		accessibility_scroll_element = access->create_sub_element(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_CONTAINER);
	}
	const Rect2 text_rect = _get_text_rect();
	Transform2D scroll_transform;
	scroll_transform.set_origin(Vector2i(0, -vscroll->get_value()));
	access->update_set_transform(accessibility_scroll_element, scroll_transform);
	access->update_set_bounds(accessibility_scroll_element, text_rect);

	_update_accessibility_lines(text_rect);
}

void RichTextLabel::_on_mouse_exit() {
	if (meta_hovering == nullptr) {
		return;
	}
	meta_hovering = nullptr;
	emit_signal(CACHED_NAME("meta_hover_ended"), current_meta);
	current_meta = false;
	queue_redraw();
}

void RichTextLabel::_on_resized() {
	_stop_thread();
	if (resize_font_to_fit) {
		main->first_invalid_line.store(0);
	}
	main->first_resized_line.store(0);
	_invalidate_accessibility();
	queue_accessibility_update();
	queue_redraw();
}

/* Horizontal rules are images that show the rule of the theme. */
void RichTextLabel::_restyle_horizontal_rules() {
	for (const RID &key : hr_list) {
		ItemImage *rule = static_cast<ItemImage *>(items.get_or_null(key));
		if (rule == nullptr) {
			continue;
		}
		if (rule->image.is_valid()) {
			rule->image->disconnect_changed(member_callable(this, &RichTextLabel::_texture_changed));
		}
		rule->image = theme_cache.horizontal_rule;
		if (rule->image.is_valid()) {
			rule->image->connect_changed(member_callable(this, &RichTextLabel::_texture_changed).bind(rule->rid), CONNECT_REFERENCE_COUNTED);
		}
	}
}

void RichTextLabel::_on_theme_changed() {
	_stop_thread();
	if (resize_font_to_fit) {
		main->first_invalid_line.store(0);
	} else {
		current_fitted_font_size = 0;
	}
	main->first_invalid_font_line.store(0);
	main->first_resized_line.store(0);
	_restyle_horizontal_rules();
	_invalidate_accessibility();
	queue_accessibility_update();
	queue_redraw();
}

void RichTextLabel::_on_enter_stage() {
	_stop_thread();
	if (!text.is_empty()) {
		set_text(text);
	}

	main->first_invalid_line.store(0);
	_invalidate_accessibility();
	queue_accessibility_update();
	queue_redraw();
}

void RichTextLabel::_on_exit_stage() {
	_stop_thread();
	_drop_line_elements();
}

void RichTextLabel::_on_translation_changed() {
	if (!stack_externally_modified) {
		_apply_translation();
	}
	queue_redraw();
}

void RichTextLabel::_on_internal_frame() {
	if (!is_visible_in_stage() || !is_finished()) {
		return;
	}
	_update_fx(main, get_frame_delta());
	queue_redraw();
}

/* A bar along the bottom edge shows how much of the text is shaped, once the
 * delay for it has passed. */
void RichTextLabel::_draw_loading_progress(const Size2 &in_size) {
	const bool delay_passed = OS::get_singleton()->get_ticks_msec() - loading_started >= (uint64_t)progress_delay;
	if (progress_delay <= 0 || !delay_passed) {
		return;
	}

	const float bar_thickness = vscroll->get_bound_minimum_size().width;
	const Point2 style_offset = theme_cache.normal_style->get_offset();
	const Vector2 bar_size = Vector2(in_size.width - (style_offset.x + bar_thickness) * 2, bar_thickness);
	const Vector2 bar_position = Vector2(style_offset.x, in_size.height - style_offset.y - bar_thickness);
	draw_style_box(theme_cache.progress_bg_style, Rect2(bar_position, bar_size));

	const double loaded_fraction = loaded.load();
	const int fill_minimum = theme_cache.progress_fg_style->get_minimum_size().width;
	const int fill_width = std::round(loaded_fraction * (bar_size.width - fill_minimum));
	const Size2 fill_size(fill_width + theme_cache.progress_fg_style->get_minimum_size().width, bar_size.height);

	Point2 fill_position = bar_position;
	if (is_layout_rtl()) {
		fill_position += Point2(int(std::round((1.0 - loaded_fraction) * (bar_size.width - fill_minimum))), 0);
	}
	draw_style_box(theme_cache.progress_fg_style, Rect2(fill_position, fill_size));
}

/* Keeps the scroll bar in step with the characters that are shown. */
void RichTextLabel::_update_scroll_for_visible_characters() {
	scroll_visible = follow_vc_pos > 0;
	if (scroll_visible) {
		_prepare_scroll_anchor();
	} else {
		scroll_w = 0;
	}
	vscroll->set_visible(scroll_visible);
}

void RichTextLabel::_draw_text(const Size2 &in_size) {
	const Rect2 text_rect = _get_text_rect();
	const float scroll_offset = vscroll->get_value();

	const int to_line = main->first_invalid_line.load();
	first_line = _find_first_line(0, to_line, scroll_offset);
	int line_index = first_line;
	const float bottom_limit = in_size.height - theme_cache.normal_style->get_margin(SIDE_BOTTOM);
	const VerticalLayout layout = _get_vertical_layout(text_rect, line_index, to_line);

	visible_paragraph_count = 0;
	visible_line_count = 0;
	visible_rect = Rect2i();
	character_inside_first_drawn_subline = 0;

	const Point2 shadow_offset(theme_cache.shadow_offset_x, theme_cache.shadow_offset_y);
	const DrawStyle style = { theme_cache.default_color, theme_cache.outline_size, theme_cache.font_outline_color, theme_cache.font_shadow_color, theme_cache.shadow_outline_size, shadow_offset };
	Point2 offset = text_rect.get_position() + Vector2(0, layout.begin + main->lines[line_index].offset.y - scroll_offset);
	int processed_glyphs = 0;
	while (offset.y < bottom_limit && line_index < to_line) {
		MutexLock lock(main->lines[line_index].text_buf->get_mutex());

		const int drawn_lines = _draw_line({ main, line_index, offset, int(text_rect.size.x), layout.separation }, style, processed_glyphs);
		visible_line_count += drawn_lines;
		if (drawn_lines > 0) {
			visible_paragraph_count++;
		}
		offset.y += main->lines[line_index].text_buf->get_size().y + main->lines[line_index].text_buf->get_line_count() * (theme_cache.line_separation + layout.separation) + theme_cache.paragraph_separation;
		line_index++;
	}

	if (scroll_follow_visible_characters && scroll_active) {
		_update_scroll_for_visible_characters();
	}
}

void RichTextLabel::_on_draw() {
	const Size2 size = get_size();
	draw_style_box(theme_cache.normal_style, Rect2(Point2(), size));
	if (has_focus(true)) {
		const RID item_rid = get_canvas_item();
		RenderingSystem::get_singleton()->canvas_item_add_clip_ignore(item_rid, true);
		draw_style_box(theme_cache.focus_style, Rect2(Point2(), size));
		RenderingSystem::get_singleton()->canvas_item_add_clip_ignore(item_rid, false);
	}

	if (_validate_line_caches()) {
		set_internal_step_enabled(false); // The text is fully processed, so it no longer needs to refresh itself.
	} else {
		_draw_loading_progress(size);
	}

	_draw_text(size);

	if (has_focus() && get_stage()->is_accessibility_enabled()) {
		RID element;
		_find_focused_accessibility_element(element);
		if (ac_element_bounds_cache.has(element)) {
			draw_style_box(theme_cache.focus_style, ac_element_bounds_cache[element]);
		}
	}
}

void RichTextLabel::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_INVALIDATE:
			_on_accessibility_invalidate();
			break;
		case NOTIFICATION_ACCESSIBILITY_UPDATE:
			_update_accessibility_tree();
			break;
		case NOTIFICATION_MOUSE_EXIT:
			_on_mouse_exit();
			break;
		case NOTIFICATION_RESIZED:
			_on_resized();
			break;
		case NOTIFICATION_THEME_CHANGED:
			_on_theme_changed();
			break;
		case NOTIFICATION_ENTER_STAGE:
			_on_enter_stage();
			break;
		case NOTIFICATION_PREDELETE:
		case NOTIFICATION_EXIT_STAGE:
			_on_exit_stage();
			break;
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_TRANSLATION_CHANGED:
			_on_translation_changed();
			break;
		case NOTIFICATION_INTERNAL_STEP:
			if (is_visible_in_stage()) {
				queue_redraw();
			}
			break;
		case NOTIFICATION_DRAW:
			_on_draw();
			break;
		case NOTIFICATION_INTERNAL_FRAME:
			_on_internal_frame();
			break;
		case NOTIFICATION_FOCUS_EXIT:
			if (deselect_on_focus_loss_enabled) {
				deselect();
			}
			break;
		case NOTIFICATION_DRAG_END:
			selection.drag_attempt = false;
			break;
	}
}

/* Effects that run on a timer keep a clock. A shake also picks new random
 * offsets once per cycle. */
void RichTextLabel::_update_fx(ItemFrame *in_frame_arg, double in_delta_time) {
	for (Item *item = in_frame_arg; item != nullptr; item = _get_next_item(item, true)) {
		if (!_is_effect_item(*item)) {
			continue;
		}
		ItemFX *effect = static_cast<ItemFX *>(item);
		effect->elapsed_time += in_delta_time;

		if (item->type != ITEM_SHAKE) {
			continue;
		}
		ItemShake *shake = static_cast<ItemShake *>(item);
		if (shake->elapsed_time > (1.0f / shake->rate)) {
			shake->elapsed_time -= (1.0f / shake->rate);
			shake->reroll_random();
		}
	}
}

void RichTextLabel::_scroll_changed(double) {
	if (updating_scroll) {
		return;
	}

	scroll_following = scroll_follow && vscroll->get_value() > (vscroll->get_max() - vscroll->get_page() - 1);
	scroll_updated = true;
	queue_redraw();
}
