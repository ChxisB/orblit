/**************************************************************************/
/*  tree_input.cpp                                                        */

#include "core/input/input.h"
#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "scene/stage/timer.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/tree.h"
#include "systems/display/display_system.h"

void Tree::_track_native_touch(const Ref<InputEvent> &in_event) {
	if (in_event->get_device() == InputEvent::DEVICE_ID_EMULATION) {
		return;
	}
	using_native_touch = false;
	const Ref<InputEventScreenTouch> touch = in_event;
	const Ref<InputEventScreenDrag> drag = in_event;
	if (touch.is_valid() || drag.is_valid()) {
		using_native_touch = true;
	}
}

bool Tree::_is_shift_held(const Ref<InputEventKey> &in_key) {
	return in_key.is_valid() && in_key->is_shift_pressed();
}

void Tree::_keep_cursor_inside() {
	if (!cursor_can_exit_tree) {
		accept_event();
	}
}

bool Tree::_has_cursor_button() const {
	return selected_item && selected_col != -1 && selected_button != -1;
}

void Tree::_emit_cursor_button_clicked() {
	const TreeItem::Cell &cell = selected_item->cells[selected_col];
	emit_signal("button_clicked", selected_item, selected_col, cell.buttons[selected_button].id, MouseButton::LEFT);
}

void Tree::_place_cursor_on(TreeItem *in_item) {
	selected_item = in_item;
	emit_signal(CACHED_NAME("cell_selected"));
	queue_accessibility_update();
	queue_redraw();
}

TreeItem *Tree::_find_selectable_below(TreeItem *in_item, int in_col) {
	while (in_item && !in_item->cells[in_col].selectable) {
		in_item = in_item->get_next_visible();
	}
	return in_item;
}

TreeItem *Tree::_find_selectable_above(TreeItem *in_item, int in_col) {
	while (in_item && !in_item->cells[in_col].selectable) {
		in_item = in_item->get_prev_visible();
	}
	return in_item;
}

bool Tree::_jump_cursor_to(TreeItem *in_target, int in_col, SelectableFinder in_find_selectable) {
	if (select_mode == SELECT_MULTI) {
		_place_cursor_on(in_target);
	} else {
		const int column = MAX(in_col, 0); // With no column selected, the first one is used.
		TreeItem *item = (this->*in_find_selectable)(in_target, column);
		if (!item) {
			return false;
		}
		item->select(column);
	}
	ensure_cursor_is_visible();
	return true;
}

bool Tree::_handle_step_in(const Ref<InputEventKey> &in_key) {
	_keep_cursor_inside();
	if (!selected_item || selected_col > (columns.size() - 1)) {
		return true;
	}

	if (_is_shift_held(in_key)) {
		selected_item->set_collapsed_recursive(false);
	} else if (select_mode != SELECT_ROW) {
		_go_right();
	} else if (selected_item->get_first_child() != nullptr && selected_item->is_collapsed()) {
		selected_item->set_collapsed(false);
	} else {
		_go_down();
	}
	return false;
}

bool Tree::_handle_step_out(const Ref<InputEventKey> &in_key) {
	_keep_cursor_inside();
	if (!selected_item || selected_col < 0) {
		return true;
	}

	if (_is_shift_held(in_key)) {
		selected_item->set_collapsed_recursive(true);
	} else if (select_mode != SELECT_ROW) {
		_go_left();
	} else if (selected_item->get_first_child() != nullptr && !selected_item->is_collapsed()) {
		selected_item->set_collapsed(true);
	} else {
		_go_up();
	}
	return false;
}

void Tree::_handle_step_up(const Ref<InputEventKey> &in_key) {
	_keep_cursor_inside();
	if (_is_shift_held(in_key) && selected_item && select_mode == SELECT_MULTI) {
		_shift_select_range(selected_item->get_prev_visible(false));
	} else {
		_go_up();
	}
}

void Tree::_handle_step_down(const Ref<InputEventKey> &in_key) {
	_keep_cursor_inside();
	if (_is_shift_held(in_key) && selected_item && select_mode == SELECT_MULTI) {
		_shift_select_range(selected_item->get_next_visible(false));
	} else {
		_go_down();
	}
}

bool Tree::_handle_page_down() {
	_keep_cursor_inside();
	if (!selected_item) {
		return true;
	}

	TreeItem *target = selected_item;
	for (int i = 0; i < 10; i++) {
		TreeItem *next = target->get_next_visible();
		if (!next) {
			break;
		}
		target = next;
	}
	return target == selected_item || !_jump_cursor_to(target, selected_col, &Tree::_find_selectable_below);
}

bool Tree::_handle_page_up() {
	_keep_cursor_inside();
	if (!selected_item) {
		return true;
	}

	TreeItem *target = selected_item;
	for (int i = 0; i < 10; i++) {
		TreeItem *prev = target->get_prev_visible();
		if (!prev) {
			break;
		}
		target = prev;
	}
	return target == selected_item || !_jump_cursor_to(target, selected_col, &Tree::_find_selectable_above);
}

bool Tree::_handle_home() {
	_keep_cursor_inside();
	if (!root) {
		return true;
	}

	TreeItem *first = hide_root ? root->get_next_visible() : root;
	if (!first || first == selected_item) {
		return true;
	}
	return !_jump_cursor_to(first, MAX(selected_col, 0), &Tree::_find_selectable_below);
}

bool Tree::_handle_end() {
	_keep_cursor_inside();
	if (!root) {
		return true;
	}

	TreeItem *last = root->get_prev_visible(true);
	if (!last || (hide_root && last == root) || last == selected_item) {
		return true;
	}
	return !_jump_cursor_to(last, MAX(selected_col, 0), &Tree::_find_selectable_above);
}

bool Tree::_handle_select_action() {
	if (select_mode == SELECT_MULTI) {
		if (!selected_item) {
			return true;
		}
		if (_has_cursor_button()) {
			_emit_cursor_button_clicked();
		} else if (selected_item->is_selected(selected_col)) {
			selected_item->deselect(selected_col);
			emit_signal(CACHED_NAME("multi_selected"), selected_item, selected_col, false);
		} else if (selected_item->is_selectable(selected_col)) {
			selected_item->select(selected_col);
			emit_signal(CACHED_NAME("multi_selected"), selected_item, selected_col, true);
		}
	} else if (_has_cursor_button()) {
		_emit_cursor_button_clicked();
	}
	accept_event();
	return false;
}

void Tree::_handle_accept_action() {
	if (selected_item) {
		if (_has_cursor_button()) {
			play_theme_sound(theme_cache.item_selected_sound);
			_emit_cursor_button_clicked();
		} else if (!edit_selected()) {
			play_theme_sound(theme_cache.item_selected_sound);
			emit_signal(CACHED_NAME("item_activated"));
			incr_search.clear();
		}
	}
	accept_event();
}

bool Tree::_handle_key_action(const Ref<InputEvent> &in_event, const Ref<InputEventKey> &in_key) {
	const bool is_command = in_key.is_valid() && in_key->is_command_or_control_pressed();
	if (in_event->is_action_just_pressed_or_echo(cache.rtl ? "ui_left" : "ui_right")) {
		return _handle_step_in(in_key);
	}
	if (in_event->is_action_just_pressed_or_echo(cache.rtl ? "ui_right" : "ui_left")) {
		return _handle_step_out(in_key);
	}
	if (in_event->is_action_just_pressed_or_echo("ui_up") && !is_command) {
		_handle_step_up(in_key);
	} else if (in_event->is_action_just_pressed_or_echo("ui_down") && !is_command) {
		_handle_step_down(in_key);
	} else if (in_event->is_action("ui_menu") && in_event->is_pressed()) {
		if (allow_rmb_select && selected_item) {
			emit_signal(CACHED_NAME("item_mouse_selected"), get_item_rect(selected_item).position, MouseButton::RIGHT);
		}
		accept_event();
	} else if (in_event->is_action("ui_page_down") && in_event->is_pressed()) {
		return _handle_page_down();
	} else if (in_event->is_action("ui_page_up") && in_event->is_pressed()) {
		return _handle_page_up();
	} else if (in_event->is_action("ui_home") && in_event->is_pressed() && !in_event->is_echo()) {
		return _handle_home();
	} else if (in_event->is_action("ui_end") && in_event->is_pressed() && !in_event->is_echo()) {
		return _handle_end();
	} else if (in_event->is_action("ui_select") && in_event->is_pressed()) {
		return _handle_select_action();
	} else if (in_event->is_action("ui_accept") && in_event->is_pressed()) {
		_handle_accept_action();
	}
	return false;
}

bool Tree::_handle_search_key(const Ref<InputEventKey> &in_key) {
	if (!in_key->is_pressed()) {
		return true;
	}
	if (in_key->is_command_or_control_pressed() || (in_key->is_shift_pressed() && in_key->get_unicode() == 0) || in_key->is_meta_pressed()) {
		return true;
	}
	if (!root || (hide_root && !root->get_next_visible())) {
		return true;
	}

	if (in_key->get_unicode() > 0) {
		// Only try to search for the typed letter if it was not a valid shortcut.
		member_callable(this, &Tree::_incr_search_as_needed).call_deferred(in_key);
		return true;
	}
	if (in_key->get_keycode() != Key::SHIFT) {
		last_keypress = 0;
	}
	return false;
}

bool Tree::_is_pressing_range_cell() const {
	return pressing_for_editor && popup_pressing_edited_item && !popup_pressing_edited_item->cells.is_empty() && (popup_pressing_edited_item->get_cell_mode(popup_pressing_edited_item_column) == TreeItem::CELL_MODE_RANGE);
}

void Tree::_start_range_drag(const Ref<InputEventMouseMotion> &in_motion) {
	Vector2 pos = in_motion->get_position();
	if (is_layout_rtl()) {
		pos.x = get_size().width - pos.x;
	}
	// A small dead zone keeps a plain click from turning into a drag.
	if (pos.distance_to(pressing_pos) > 2) {
		range_drag_enabled = true;
		range_drag_capture_pos = pos;
		range_drag_base = popup_edited_item->get_range(popup_edited_item_col);
		Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_CAPTURED);
	}
}

void Tree::_continue_range_drag(const Ref<InputEventMouseMotion> &in_motion) {
	const TreeItem::Cell &cell = popup_edited_item->cells[popup_edited_item_col];
	// Fast drags change the value faster than slow ones.
	float diff_y = -in_motion->get_relative().y;
	diff_y = Math::pow(Math::abs(diff_y), 1.8f) * SIGN(diff_y);
	diff_y *= 0.1;
	range_drag_base = CLAMP(range_drag_base + cell.step * diff_y, cell.min, cell.max);
	popup_edited_item->set_range(popup_edited_item_col, range_drag_base);
	item_edited(popup_edited_item_col, popup_edited_item);
}

void Tree::_handle_mouse_motion(const Ref<InputEventMouseMotion> &in_motion) {
	hovered_pos = in_motion->get_position();
	_determine_hovered_item();

	if (_is_pressing_range_cell()) {
		// This needs to happen now, because the popup can be closed when pressing another item, and must remain the popup edited item until it actually closes.
		popup_edited_item = popup_pressing_edited_item;
		popup_edited_item_col = popup_pressing_edited_item_column;

		popup_pressing_edited_item = nullptr;
		popup_pressing_edited_item_column = -1;

		if (range_drag_enabled) {
			_continue_range_drag(in_motion);
		} else {
			_start_range_drag(in_motion);
		}
	}

	if (drag_touching && !drag_touching_deaccel) {
		drag_accum -= in_motion->get_relative().y;
		v_scroll->set_value(drag_from + drag_accum);
		drag_speed = -in_motion->get_velocity().y;
	}
}

Tree::TitleHit Tree::_hit_test_titles(const Ref<InputEventMouseButton> &in_event, Point2 &out_body_pos) const {
	Point2 pos = in_event->get_position();
	if (is_layout_rtl()) {
		pos.x = get_size().width - pos.x - 1;
	}
	pos -= theme_cache.panel_style->get_offset();

	TitleHit hit;
	if (show_column_titles) {
		const int title_button_height = _get_title_button_height();
		pos.y -= title_button_height;

		if (pos.y < 0 && pos.y >= -title_button_height) {
			hit.in_band = true;
			pos.x += theme_cache.offset.x;
			int right_edge = 0;
			for (int i = 0; i < columns.size(); i++) {
				right_edge += get_column_width(i);
				if (pos.x < static_cast<real_t>(right_edge)) {
					hit.column = i;
					break;
				}
			}
		}
	}
	out_body_pos = pos;
	return hit;
}

void Tree::_finish_editor_press(const Ref<InputEventMouseButton> &in_event) {
	if (range_drag_enabled) {
		range_drag_enabled = false;
		Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_VISIBLE);
		warp_mouse(range_drag_capture_pos);
		return;
	}

	const Rect2 rect = _get_focus_rect(get_selected(), selected_col);
	Point2 mpos = in_event->get_position();
	int icon_size_x = 0;
	if (get_selected()->get_icon(selected_col).is_valid()) {
		icon_size_x = _get_cell_icon_size(get_selected()->cells[selected_col]).x;
	}
	// Icon is treated as if it is outside of the rect so that double clicking on it will emit the `item_icon_double_clicked` signal.
	if (is_layout_rtl()) {
		mpos.x = get_size().width - (mpos.x + icon_size_x);
	} else {
		mpos.x -= icon_size_x;
	}
	if (!rect.has_point(mpos) || !edit_selected()) {
		emit_signal(CACHED_NAME("item_icon_double_clicked"));
	}
}

void Tree::_finish_left_press(const Ref<InputEventMouseButton> &in_event) {
	if (single_select_defer) {
		select_single_item(single_select_defer, root, single_select_defer_column);
		single_select_defer = nullptr;
	}

	range_click_timer->stop();

	if (pressing_for_editor) {
		_finish_editor_press(in_event);
		pressing_for_editor = false;
	}

	if (!drag_touching) {
		return;
	}
	if (drag_speed == 0) {
		drag_touching_deaccel = false;
		drag_touching = false;
		set_internal_frame_enabled(false);
	} else {
		drag_touching_deaccel = true;
	}
}

void Tree::_finish_button_click(const Ref<InputEventMouseButton> &in_event) {
	if (cache.click_type != Cache::CLICK_BUTTON || cache.click_item == nullptr) {
		return;
	}
	// Make sure the reference is current in case TreeItems is reconstructed.
	cache.click_item = get_item_at_position(cache.click_pos);

	// Only emit the event if the click is still within the button rect.
	const ButtonHit current = _find_button_hit(in_event->get_position());
	if (current.item == cache.click_item && current.column == cache.click_column && current.button == cache.click_index) {
		emit_signal("button_clicked", cache.click_item, cache.click_column, cache.click_id, in_event->get_button_index());
	}
}

void Tree::_handle_mouse_release(const Ref<InputEventMouseButton> &in_event) {
	const MouseButton button = in_event->get_button_index();
	if (button == MouseButton::LEFT || button == MouseButton::RIGHT) {
		Point2 body_pos;
		const TitleHit hit = _hit_test_titles(in_event, body_pos);
		if (hit.column != -1) {
			emit_signal(CACHED_NAME("column_title_clicked"), hit.column, button);
		}
	}

	if (button == MouseButton::LEFT) {
		_finish_left_press(in_event);
	}
	_finish_button_click(in_event);

	cache.click_type = Cache::CLICK_NONE;
	cache.click_index = -1;
	cache.click_id = -1;
	cache.click_item = nullptr;
	cache.click_column = 0;
	queue_redraw();
}

void Tree::_handle_empty_press(const Ref<InputEventMouseButton> &in_event) {
	drag_speed = 0;
	drag_accum = 0;
	drag_from = v_scroll->get_value();

	drag_touching = using_native_touch && DisplaySystem::get_singleton()->is_touchscreen_available();
	drag_touching_deaccel = false;
	if (drag_touching) {
		set_internal_frame_enabled(true);
	}

	if (in_event->get_button_index() == MouseButton::LEFT && get_item_at_position(in_event->get_position()) == nullptr && !in_event->is_shift_pressed() && !in_event->is_command_or_control_pressed()) {
		emit_signal(CACHED_NAME("nothing_selected"));
	}
}

void Tree::_handle_click(const Ref<InputEventMouseButton> &in_event) {
	Point2 body_pos;
	const TitleHit hit = _hit_test_titles(in_event, body_pos);
	cache.click_type = Cache::CLICK_NONE;
	if (hit.in_band) {
		if (hit.column != -1) {
			cache.click_type = Cache::CLICK_TITLE;
			cache.click_index = hit.column;
			queue_redraw();
		}
		return;
	}

	if (!root || (!root->get_first_child() && hide_root)) {
		emit_signal(CACHED_NAME("empty_clicked"), get_local_mouse_position(), in_event->get_button_index());
		return;
	}

	click_handled = false;
	pressing_for_editor = false;
	propagate_mouse_activated = false;

	Size2 limit = _get_content_rect().size;
	limit.width += theme_cache.offset.width;

	ClickContext click;
	click.limit = limit;
	click.double_click = in_event->is_double_click();
	click.button = in_event->get_button_index();
	click.mods = in_event;

	cache.rtl = is_layout_rtl();
	blocked++;
	_click_tree(click, body_pos + theme_cache.offset);
	blocked--;

	if (pressing_for_editor) {
		pressing_pos = in_event->get_position();
		if (cache.rtl) {
			pressing_pos.x = get_size().width - pressing_pos.x;
		}
	} else if (in_event->is_double_click() && cache.click_type != Cache::CLICK_BUTTON && get_item_at_position(in_event->get_position()) != nullptr) {
		emit_signal(CACHED_NAME("item_icon_double_clicked"));
	}

	if (in_event->get_button_index() == MouseButton::RIGHT) {
		return;
	}

	if (drag_touching) {
		set_internal_frame_enabled(false);
		drag_touching_deaccel = false;
		drag_touching = false;
		drag_speed = 0;
		drag_from = 0;
	}

	if (!click_handled) {
		_handle_empty_press(in_event);
	}

	if (propagate_mouse_activated) {
		emit_signal(CACHED_NAME("item_activated"));
		propagate_mouse_activated = false;
	}
}

void Tree::_handle_wheel(const Ref<InputEventMouseButton> &in_event) {
	const MouseButton button = in_event->get_button_index();
	const bool is_vertical = button == MouseButton::WHEEL_UP || button == MouseButton::WHEEL_DOWN;
	const bool is_backwards = button == MouseButton::WHEEL_UP || button == MouseButton::WHEEL_LEFT;
	const bool shift = in_event->is_shift_pressed();
	if (_scroll(is_vertical ? shift : !shift, (is_backwards ? -1 : 1) * in_event->get_factor() / 8)) {
		accept_event();
	}
}

void Tree::_handle_mouse_button(const Ref<InputEventMouseButton> &in_event) {
	if (!in_event->is_pressed()) {
		_handle_mouse_release(in_event);
		return;
	}
	if (range_drag_enabled) {
		return;
	}

	switch (in_event->get_button_index()) {
		case MouseButton::RIGHT:
		case MouseButton::LEFT:
			_handle_click(in_event);
			break;
		case MouseButton::WHEEL_UP:
		case MouseButton::WHEEL_DOWN:
		case MouseButton::WHEEL_LEFT:
		case MouseButton::WHEEL_RIGHT:
			_handle_wheel(in_event);
			break;
		default:
			break;
	}
}

void Tree::_handle_pan_gesture(const Ref<InputEventPanGesture> &in_gesture) {
	const double prev_v = v_scroll->get_value();
	v_scroll->set_value(v_scroll->get_value() + in_gesture->get_delta().y);

	const double prev_h = h_scroll->get_value();
	const double delta_x = in_gesture->get_delta().x;
	h_scroll->set_value(h_scroll->get_value() + (is_layout_rtl() ? -delta_x : delta_x));

	if (v_scroll->get_value() != prev_v || h_scroll->get_value() != prev_h) {
		accept_event();
	}
}

void Tree::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	_track_native_touch(in_event);

	const Ref<InputEventKey> key = in_event;
	if (key.is_valid() && key->get_keycode() == Key::SHIFT && !key->is_pressed()) {
		shift_anchor = nullptr;
	}

	if (_handle_key_action(in_event, key)) {
		return;
	}
	if (allow_search && key.is_valid() && _handle_search_key(key)) {
		return;
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_handle_mouse_motion(motion);
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		_handle_mouse_button(button);
	}

	const Ref<InputEventPanGesture> pan_gesture = in_event;
	if (pan_gesture.is_valid()) {
		_handle_pan_gesture(pan_gesture);
	}
}
