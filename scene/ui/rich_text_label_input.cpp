/**************************************************************************/
/*  rich_text_label_input.cpp                                             */

#include "core/os/os.h"
#ifdef TOOLS_ENABLED
#include "editor/themes/editor_scale.h"
#endif
#include "scene/resources/font.h"
#include "scene/resources/text_paragraph.h"
#include "scene/stage/stage.h"
#include "scene/stage/timer.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/scroll_bar.h"
#include "systems/display/display_system.h"
#include "systems/text/text_system.h"

namespace rich_text_input {

/* A press within this many milliseconds and pixels of a double click is a triple click. */
constexpr int TRIPLE_CLICK_TIMEOUT_MSEC = 600;
constexpr int TRIPLE_CLICK_TOLERANCE_PX = 5;

} // namespace rich_text_input

void RichTextLabel::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		_handle_mouse_button(button);
		return;
	}

	const Ref<InputEventPanGesture> pan = in_event;
	if (pan.is_valid()) {
		if (scroll_active) {
			vscroll->scroll(pan->get_delta().y);
			queue_accessibility_update();
		}
		return;
	}

	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->is_pressed()) {
		_handle_key(key);
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_update_meta_hover();
	}
}

void RichTextLabel::_handle_mouse_button(const Ref<InputEventMouseButton> &in_button) {
	if (in_button->get_button_index() == MouseButton::LEFT) {
		if (!in_button->is_pressed()) {
			_handle_left_release(in_button);
		} else if (!in_button->is_double_click()) {
			_handle_left_press(in_button);
		} else if (selection.enabled) {
			_select_word_at_double_click(in_button);
		}
	}

	if (_scroll_with_wheel(in_button)) {
		accept_event();
		return;
	}
	if (in_button->get_button_index() == MouseButton::RIGHT && context_menu_enabled) {
		_popup_context_menu(get_screen_transform().xform(in_button->get_position()));
	}
}

/* Returns whether the wheel moved the text. */
bool RichTextLabel::_scroll_with_wheel(const Ref<InputEventMouseButton> &in_button) {
	const double previous = vscroll->get_value();
	if (scroll_active) {
		const MouseButton index = in_button->get_button_index();
		if (index == MouseButton::WHEEL_UP) {
			vscroll->scroll(-vscroll->get_page() * in_button->get_factor() * 0.5 / 8);
		}
		if (index == MouseButton::WHEEL_DOWN) {
			vscroll->scroll(vscroll->get_page() * in_button->get_factor() * 0.5 / 8);
		}
	}
	return vscroll->get_value() != previous;
}

/* A press starts a selection, or the drag of an existing one. Three quick presses select a paragraph. */
void RichTextLabel::_handle_left_press(const Ref<InputEventMouseButton> &in_button) {
	scroll_updated = false;
	selection.selection_mode = Selection::SINGLE_CLICK;
	selection.drag_attempt = false;

	const uint64_t since_double_click = OS::get_singleton()->get_ticks_msec() - last_double_click;
	const bool is_triple_click = selection.enabled && since_double_click < (uint64_t)rich_text_input::TRIPLE_CLICK_TIMEOUT_MSEC && in_button->get_position().distance_to(last_double_click_pos) < rich_text_input::TRIPLE_CLICK_TOLERANCE_PX;
	if (is_triple_click) {
		last_double_click = 0;
	}

	ClickResult click;
	_find_click(in_button->get_position(), false, click);
	if (is_triple_click) {
		if (click.frame) {
			_select_paragraph(click);
		}
	} else if (click.item != nullptr && selection.enabled) {
		_start_selection_at(click);
	}
}

void RichTextLabel::_select_paragraph(const ClickResult &in_click) {
	_set_selection_span(in_click, 0, in_click.frame->lines[in_click.line].char_count);
	_remember_click(in_click);
	selection.active = true;
	selection.selection_mode = Selection::TRIPLE_CLICK;
	_publish_selection_to_primary_clipboard();
	_begin_drag_selecting();
	queue_accessibility_update();
	queue_redraw();
}

void RichTextLabel::_start_selection_at(const ClickResult &in_click) {
	_remember_click(in_click);
	if (selection.active) {
		if (drag_and_drop_selection_enabled && _is_click_inside_selection()) {
			selection.drag_attempt = true;
			selection.click_item = nullptr;
		} else {
			_clear_selection_ends();
			deselect();
		}
	}
	if (!selection.drag_attempt) {
		_begin_drag_selecting();
	}
}

void RichTextLabel::_select_word_at_double_click(const Ref<InputEventMouseButton> &in_button) {
	selection.drag_attempt = false;
	ClickResult click;
	_find_click(in_button->get_position(), false, click);
	if (!click.frame) {
		return;
	}

	const Line &line = click.frame->lines[click.line];
	MutexLock lock(line.text_buf->get_mutex());
	const PackedInt32Array words = TS->shaped_text_get_word_breaks(line.text_buf->get_rid());
	for (int i = 0; i < words.size(); i = i + 2) {
		if (click.character >= words[i] && click.character < words[i + 1]) {
			_set_selection_span(click, words[i], words[i + 1]);
			selection.active = true;
			_publish_selection_to_primary_clipboard();
			queue_accessibility_update();
			queue_redraw();
			break;
		}
	}

	_remember_click(click);
	selection.selection_mode = Selection::DOUBLE_CLICK;
	last_double_click = OS::get_singleton()->get_ticks_msec();
	last_double_click_pos = in_button->get_position();
	_begin_drag_selecting();
}

void RichTextLabel::_handle_left_release(const Ref<InputEventMouseButton> &in_button) {
	if (selection.enabled) {
		_publish_selection_to_primary_clipboard();
	}
	selection.click_item = nullptr;
	if (selection.drag_attempt) {
		selection.drag_attempt = false;
		if (_is_click_inside_selection()) {
			_clear_selection_ends();
			deselect();
		}
	}
	if (!in_button->is_double_click() && !scroll_updated && !selection.active) {
		Item *target = _find_item_under(in_button->get_position());
		Variant meta;
		if (target && _find_meta(target, &meta)) {
			emit_signal(CACHED_NAME("meta_clicked"), meta);
		}
	}
	is_selecting_text = false;
	click_select_held->stop();
}

void RichTextLabel::_begin_drag_selecting() {
	is_selecting_text = true;
	click_select_held->start();
}

void RichTextLabel::_publish_selection_to_primary_clipboard() {
	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_CLIPBOARD_PRIMARY)) {
		DisplaySystem::get_singleton()->clipboard_set_primary(get_selected_text());
	}
}

void RichTextLabel::_set_selection_span(const ClickResult &in_where, int in_from_char, int in_to_char) {
	selection.from_frame = in_where.frame;
	selection.from_line = in_where.line;
	selection.from_item = in_where.item;
	selection.from_char = in_from_char;

	selection.to_frame = in_where.frame;
	selection.to_line = in_where.line;
	selection.to_item = in_where.item;
	selection.to_char = in_to_char;
}

void RichTextLabel::_clear_selection_ends() {
	selection.from_frame = nullptr;
	selection.from_line = 0;
	selection.from_item = nullptr;
	selection.from_char = 0;
	selection.to_frame = nullptr;
	selection.to_line = 0;
	selection.to_item = nullptr;
	selection.to_char = 0;
}

void RichTextLabel::_remember_click(const ClickResult &in_click) {
	selection.click_frame = in_click.frame;
	selection.click_item = in_click.item;
	selection.click_line = in_click.line;
	selection.click_char = in_click.character;
}

void RichTextLabel::_popup_context_menu(const Point2 &in_screen_position) {
	_update_context_menu();
	menu->set_position(in_screen_position);
	menu->reset_size();
	menu->popup();
	menu->grab_focus();
}

void RichTextLabel::_handle_key(const Ref<InputEventKey> &in_key) {
	bool handled = _scroll_with_key(in_key);
	if (get_stage()->is_accessibility_enabled()) {
		handled |= _move_keyboard_focus(in_key);
	}
	if (is_shortcut_keys_enabled()) {
		handled |= _handle_shortcut_key(in_key);
	}
	if (in_key->is_action("ui_menu", true)) {
		if (context_menu_enabled) {
			_popup_context_menu(get_screen_position());
		}
		handled = true;
	}
	if (handled) {
		accept_event();
	}
}

bool RichTextLabel::_scroll_with_key(const Ref<InputEventKey> &in_key) {
	/* The keys are tried in this order, and every one that matches is applied. */
	static const struct {
		const char *action;
		ScrollStep step;
	} SCROLL_KEYS[] = {
		{ "ui_page_up", ScrollStep::PAGE_UP },
		{ "ui_page_down", ScrollStep::PAGE_DOWN },
		{ "ui_up", ScrollStep::LINE_UP },
		{ "ui_down", ScrollStep::LINE_DOWN },
		{ "ui_home", ScrollStep::TOP },
		{ "ui_end", ScrollStep::BOTTOM },
	};
	bool handled = false;
	for (const auto &entry : SCROLL_KEYS) {
		if (in_key->is_action(entry.action, true) && vscroll->is_visible_in_stage()) {
			_scroll_by_step(entry.step);
			queue_accessibility_update();
			handled = true;
		}
	}
	return handled;
}

void RichTextLabel::_scroll_by_step(ScrollStep in_step) {
	switch (in_step) {
		case ScrollStep::PAGE_UP:
			vscroll->scroll(-vscroll->get_page());
			break;
		case ScrollStep::PAGE_DOWN:
			vscroll->scroll(vscroll->get_page());
			break;
		case ScrollStep::LINE_UP:
			vscroll->scroll(-theme_cache.normal_font->get_height(theme_cache.normal_font_size));
			break;
		case ScrollStep::LINE_DOWN:
			vscroll->scroll(theme_cache.normal_font->get_height(theme_cache.normal_font_size));
			break;
		case ScrollStep::TOP:
			vscroll->scroll_to(0);
			break;
		case ScrollStep::BOTTOM:
			vscroll->scroll_to(vscroll->get_max());
			break;
	}
}

bool RichTextLabel::_move_keyboard_focus(const Ref<InputEventKey> &in_key) {
	bool handled = false;
	if (in_key->is_action("ui_left", true)) {
		_focus_previous_item();
		handled = true;
	}
	if (in_key->is_action("ui_right", true)) {
		_focus_next_item();
		handled = true;
	}
	return handled;
}

bool RichTextLabel::_handle_shortcut_key(const Ref<InputEventKey> &in_key) {
	bool handled = false;
	if (in_key->is_action("ui_text_select_all", true)) {
		select_all();
		handled = true;
	}
	if (in_key->is_action("ui_copy", true)) {
		const String line_text = get_selected_text();
		if (!line_text.is_empty()) {
			DisplaySystem::get_singleton()->clipboard_set(line_text);
		}
		handled = true;
	}
	return handled;
}

void RichTextLabel::_set_keyboard_focus(ItemFrame *in_frame, Item *in_item, bool in_on_text) {
	keyboard_focus_frame = in_frame;
	keyboard_focus_line = in_item->line;
	keyboard_focus_item = in_item;
	keyboard_focus_on_text = in_on_text;
}

/* Images and tables are focused as objects, apart from the text of their line. */
bool RichTextLabel::_try_focus_object(ItemFrame *in_frame, Item *in_item) {
	if (in_item->type != ITEM_IMAGE && in_item->type != ITEM_TABLE) {
		return false;
	}
	_set_keyboard_focus(in_frame, in_item, false);
	return true;
}

bool RichTextLabel::_try_focus_line_start(ItemFrame *in_frame, Item *in_item) {
	if (in_frame == nullptr || in_frame->lines.is_empty() || in_frame->lines[in_item->line].from != in_item) {
		return false;
	}
	_set_keyboard_focus(in_frame, in_item, true);
	return true;
}

void RichTextLabel::_focus_previous_item() {
	if (keyboard_focus_frame != nullptr) {
		const bool at_object_text = !keyboard_focus_on_text && keyboard_focus_line < (int)keyboard_focus_frame->lines.size() && keyboard_focus_frame->lines[keyboard_focus_line].from == keyboard_focus_item;
		if (at_object_text) {
			keyboard_focus_on_text = true;
		} else {
			Item *item = keyboard_focus_item;
			while (item) {
				item = _get_prev_item(item, true);
				if (!item) {
					break;
				}
				ItemFrame *frame = nullptr;
				_find_frame(item, &frame, nullptr);
				if (_try_focus_object(frame, item) || _try_focus_line_start(frame, item)) {
					break;
				}
			}
		}
	}
	queue_accessibility_update();
	queue_redraw();
}

void RichTextLabel::_focus_next_item() {
	if (keyboard_focus_frame == nullptr) {
		keyboard_focus_frame = main;
		keyboard_focus_line = 0;
		keyboard_focus_item = main->lines.is_empty() ? nullptr : main->lines[0].from;
		keyboard_focus_on_text = true;
	} else if (keyboard_focus_on_text && keyboard_focus_item && (keyboard_focus_item->type == ITEM_IMAGE || keyboard_focus_item->type == ITEM_TABLE)) {
		keyboard_focus_on_text = false;
	} else {
		Item *item = keyboard_focus_item;
		while (item) {
			item = _get_next_item(item, true);
			if (!item) {
				break;
			}
			ItemFrame *frame = nullptr;
			_find_frame(item, &frame, nullptr);
			if (_try_focus_line_start(frame, item) || _try_focus_object(frame, item)) {
				break;
			}
		}
	}
	queue_accessibility_update();
	queue_redraw();
}

/* Returns the item under a point, or null when the point is outside the text. */
RichTextLabel::Item *RichTextLabel::_find_item_under(const Point2i &in_point) const {
	ClickResult click;
	const_cast<RichTextLabel *>(this)->_find_click(in_point, true, click);
	return click.outside ? nullptr : click.item;
}

void RichTextLabel::_update_meta_hover() {
	local_mouse_pos = get_local_mouse_position();
	last_clamped_mouse_pos = local_mouse_pos.clamp(Vector2(), get_size());

	Item *hovered = _find_item_under(local_mouse_pos);
	Variant meta;
	ItemMeta *item_meta = nullptr;
	ItemMeta *prev_meta = meta_hovering;
	if (hovered && _find_meta(hovered, &meta, &item_meta)) {
		if (meta_hovering != item_meta) {
			if (meta_hovering) {
				emit_signal(CACHED_NAME("meta_hover_ended"), current_meta);
			}
			meta_hovering = item_meta;
			current_meta = meta;
			emit_signal(CACHED_NAME("meta_hover_started"), meta);
			if ((item_meta && item_meta->underline == META_UNDERLINE_ON_HOVER) || (prev_meta && prev_meta->underline == META_UNDERLINE_ON_HOVER)) {
				queue_redraw();
			}
		}
	} else if (meta_hovering) {
		meta_hovering = nullptr;
		emit_signal(CACHED_NAME("meta_hover_ended"), current_meta);
		current_meta = false;
		if (prev_meta->underline == META_UNDERLINE_ON_HOVER) {
			queue_redraw();
		}
	}
}

Control::CursorShape RichTextLabel::get_cursor_shape(const Point2 &in_pos_arg) const {
	if (selection.click_item) {
		return CURSOR_IBEAM;
	}
	Item *target = _find_item_under(in_pos_arg);
	if (target && const_cast<RichTextLabel *>(this)->_find_meta(target, nullptr)) {
		return CURSOR_POINTING_HAND;
	}
	return get_default_cursor_shape();
}

String RichTextLabel::get_tooltip(const Point2 &in_pos_arg) const {
	Item *target = _find_item_under(in_pos_arg);
	if (target) {
		RichTextLabel *self = const_cast<RichTextLabel *>(this);
		String description;
		ItemMeta *meta = nullptr;
		if (self->_find_hint(target, &description)) {
			return description;
		} else if (target->type == ITEM_IMAGE && !static_cast<ItemImage *>(target)->tooltip.is_empty()) {
			return static_cast<ItemImage *>(target)->tooltip;
		} else if (self->_find_meta(target, nullptr, &meta) && meta && !meta->tooltip.is_empty()) {
			return meta->tooltip;
		}
	}
	return Control::get_tooltip(in_pos_arg);
}

/* Dragging a selection outside the control scrolls the text, faster the farther the pointer is. */
void RichTextLabel::_scroll_while_dragging() {
	const Size2 size = get_size();
	const bool inside = local_mouse_pos.x >= 0.0 && local_mouse_pos.y >= 0.0 && local_mouse_pos.x < size.x && local_mouse_pos.y < size.y;
	if (inside) {
		return;
	}
	real_t speed = 2.0;
#ifdef TOOLS_ENABLED
	speed *= EDSCALE;
#endif
	real_t scroll_delta = 0.0;
	if (local_mouse_pos.y < 0) {
		scroll_delta = -speed * (1 - (local_mouse_pos.y / 15.0));
	} else if (local_mouse_pos.y > size.y) {
		scroll_delta = speed * (1 + (local_mouse_pos.y - size.y) / 15.0);
	}
	if (scroll_delta != 0.0) {
		vscroll->scroll(scroll_delta);
		queue_redraw();
	}
}

/* The first and last character of a word that strictly contains a position. The position itself when it is on a word edge. */
Vector2i RichTextLabel::_find_word_around(ItemFrame *in_frame, int in_line, int in_position) {
	Line &line = in_frame->lines[in_line];
	MutexLock lock(line.text_buf->get_mutex());
	const PackedInt32Array words = TS->shaped_text_get_word_breaks(line.text_buf->get_rid());
	for (int i = 0; i < words.size(); i = i + 2) {
		if (in_position > words[i] && in_position < words[i + 1]) {
			return Vector2i(words[i], words[i + 1]);
		}
	}
	return Vector2i(in_position, in_position);
}

void RichTextLabel::_update_selection() {
	_scroll_while_dragging();

	ClickResult click;
	_find_click(last_clamped_mouse_pos, false, click);
	if (!selection.click_item || !click.item) {
		return;
	}
	selection.from_frame = selection.click_frame;
	selection.from_line = selection.click_line;
	selection.from_item = selection.click_item;
	selection.from_char = selection.click_char;
	selection.to_frame = click.frame;
	selection.to_line = click.line;
	selection.to_item = click.item;
	selection.to_char = click.character;

	if (selection.click_frame && click.frame) {
		const int pointer_pos = click.frame->lines[click.line].char_offset + click.character;
		const int anchor_pos = selection.click_frame->lines[selection.click_line].char_offset + selection.click_char;
		if (pointer_pos < anchor_pos) {
			SWAP(selection.from_frame, selection.to_frame);
			SWAP(selection.from_line, selection.to_line);
			SWAP(selection.from_item, selection.to_item);
			SWAP(selection.from_char, selection.to_char);
		} else if (pointer_pos == anchor_pos && selection.selection_mode == Selection::SINGLE_CLICK) {
			deselect();
			return;
		}
	}

	if (click.frame) {
		_expand_selection_to_mode();
	}
	selection.active = true;
	queue_accessibility_update();
	queue_redraw();
}

/* A paragraph or word selection grows with the drag to whole paragraphs or words. */
void RichTextLabel::_expand_selection_to_mode() {
	if (selection.selection_mode == Selection::TRIPLE_CLICK) {
		selection.from_char = 0;
		selection.to_char = selection.to_frame->lines[selection.to_line].char_count;
	} else if (selection.selection_mode == Selection::DOUBLE_CLICK) {
		selection.from_char = _find_word_around(selection.from_frame, selection.from_line, selection.from_char).x;
		selection.to_char = _find_word_around(selection.to_frame, selection.to_line, selection.to_char).y;
	}
}
