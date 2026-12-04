/**************************************************************************/
/*  text_edit_events.cpp                                                  */

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "core/os/main_loop.h"
#include "scene/ui/text_edit.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/display_system.h"

namespace {
// A flick loses this much speed every second while the editor coasts to a stop.
constexpr float TOUCH_DECELERATION = 1000.0f;
// Touch speed is sampled when no motion arrived for this long, in seconds.
constexpr double TOUCH_SPEED_SAMPLE_DELAY = 0.1;
// Scrolling to a minimap click ignores the scroll speed setting so that it stays responsive.
constexpr float MINIMAP_SCROLL_SPEED = 3000;

struct CoastPosition {
	float position;
	bool at_limit;
};

// Keeps a coasting scroll position inside the scrollbar's range. When the range is empty the
// upper limit wins, as it did before this was split out.
CoastPosition clamp_coast_position(float in_position, double in_upper_limit) {
	CoastPosition result = { in_position, false };
	if (result.position < 0) {
		result.position = 0;
		result.at_limit = true;
	}
	if (result.position > in_upper_limit) {
		result.position = in_upper_limit;
		result.at_limit = true;
	}
	return result;
}

struct CoastSpeed {
	float speed;
	bool stopped;
};

// Takes one frame of deceleration off a flick. The speed may cross zero, which flips its
// direction for one more frame. The scroll stops on that frame.
CoastSpeed decelerate(float in_speed, double in_delta) {
	const float direction = in_speed < 0 ? -1 : 1;
	const float remaining = Math::abs(in_speed) - TOUCH_DECELERATION * in_delta;
	return { direction * remaining, remaining < 0 };
}

// What the actions registered on the root accessibility element call.
struct RootAccessibilityAction {
	AccessibilitySystemEnums::AccessibilityAction action;
	void (TextEdit::*handler)(const Variant &);
};
} // namespace

void TextEdit::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_EXIT_STAGE:
		case NOTIFICATION_ACCESSIBILITY_INVALIDATE:
			text.clear_accessibility();
			break;
		case NOTIFICATION_ACCESSIBILITY_UPDATE:
			_describe_accessibility();
			break;
		case NOTIFICATION_POSTINITIALIZE:
			_update_caches();
			break;
		case NOTIFICATION_ENTER_STAGE:
			_on_enter_stage();
			break;
		case NOTIFICATION_RESIZED:
			_update_scrollbars();
			_update_wrap_at_column();
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
			_on_visibility_changed();
			break;
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_THEME_CHANGED:
			_on_look_changed(in_what == NOTIFICATION_TRANSLATION_CHANGED);
			break;
		case NOTIFICATION_WM_WINDOW_FOCUS_IN:
			_on_window_focus_in();
			break;
		case NOTIFICATION_WM_WINDOW_FOCUS_OUT:
			_on_window_focus_out();
			break;
		case NOTIFICATION_INTERNAL_FRAME:
			_on_internal_frame();
			break;
		case NOTIFICATION_DRAW:
			_draw_text_edit();
			break;
		case NOTIFICATION_FOCUS_ENTER:
			_on_focus_entered();
			break;
		case NOTIFICATION_FOCUS_EXIT:
			_on_focus_exited();
			break;
		case MainLoop::NOTIFICATION_OS_IME_UPDATE:
			_on_ime_update();
			break;
		case NOTIFICATION_DRAG_BEGIN:
			_on_drag_begin();
			break;
		case NOTIFICATION_DRAG_END:
			_on_drag_end();
			break;
		case NOTIFICATION_MOUSE_EXIT_SELF:
			_on_mouse_exit();
			break;
	}
}

/* Entering the stage and changing how the editor looks. */

void TextEdit::_on_enter_stage() {
	_update_caches();
	// Nothing was emitted while the editor was outside the stage. Refreshing the cached caret
	// position is enough, and "caret_changed" would save a needless undo state.
	if (caret_pos_dirty) {
		member_callable(this, &TextEdit::_set_caret_pos_dirty).call_deferred(false);
	}
	if (text_changed_dirty) {
		member_callable(this, &TextEdit::_emit_text_changed).call_deferred();
	}
	_update_wrap_at_column(true);
}

void TextEdit::_on_visibility_changed() {
	if (!is_visible()) {
		return;
	}
	member_callable(this, &TextEdit::_update_scrollbars).call_deferred();
	member_callable(this, &TextEdit::_update_wrap_at_column).call_deferred(false);
}

void TextEdit::_on_look_changed(bool in_text_changed) {
	if (!is_inside_stage()) {
		return;
	}
	_update_caches(in_text_changed);
	_update_wrap_at_column(true);
}

/* Window and keyboard focus. */

void TextEdit::_on_window_focus_in() {
	window_has_focus = true;
	draw_caret = true;
	queue_redraw();
}

void TextEdit::_on_window_focus_out() {
	window_has_focus = false;
	draw_caret = false;
	queue_redraw();
	set_selection_mode(SelectionMode::SELECTION_MODE_NONE);
}

void TextEdit::_on_focus_entered() {
	if (caret_blink_enabled) {
		caret_blink_timer->start();
	} else {
		draw_caret = true;
	}

	if (editable && virtual_keyboard_show_on_focus) {
		_show_virtual_keyboard();
	}
}

void TextEdit::_on_focus_exited() {
	if (caret_blink_enabled) {
		caret_blink_timer->stop();
	}

	apply_ime();
	_hide_virtual_keyboard();

	if (deselect_on_focus_loss_enabled && !selection_drag_attempt) {
		deselect();
	}
}

void TextEdit::_hide_virtual_keyboard() {
	if (virtual_keyboard_enabled && DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_VIRTUAL_KEYBOARD)) {
		DisplaySystem::get_singleton()->virtual_keyboard_hide();
	}
}

/* Input method composition. */

void TextEdit::_on_ime_update() {
	if (!has_focus() || !editable) {
		return;
	}
	const String composing_text = DisplaySystem::get_singleton()->ime_get_text();
	const Vector2i composing_selection = DisplaySystem::get_singleton()->ime_get_selection();
	if (ime_text == composing_text && ime_selection == composing_selection) {
		return;
	}
	// A window without focus must not start a composition.
	if (!window_has_focus && !composing_text.is_empty()) {
		return;
	}
	_apply_ime_composition(composing_text, composing_selection);
}

void TextEdit::_apply_ime_composition(const String &in_text, const Vector2i &in_selection) {
	const bool was_composing = has_ime_text();
	ime_text = in_text;
	ime_selection = in_selection;

	if (!was_composing && has_ime_text()) {
		_cancel_drag_and_drop_text();
	}
	// The composition replaces whatever is selected.
	if (has_ime_text() && has_selection()) {
		set_selection_mode(SELECTION_MODE_NONE);
		delete_selection();
	}

	_update_ime_text();
	adjust_viewport_to_caret(0);

	queue_accessibility_update();
	queue_redraw();
}

/* Drag and drop. */

void TextEdit::_on_drag_begin() {
	set_selection_mode(SelectionMode::SELECTION_MODE_NONE);
	click_select_held->stop();
	drag_action = true;
	dragging_minimap = false;
	dragging_selection = false;
	can_drag_minimap = false;
}

void TextEdit::_on_drag_end() {
	remove_drag_caret();
	const bool dropped_elsewhere = selection_drag_attempt && is_drag_successful();
	if (dropped_elsewhere) {
		// Holding the command or control key copies the text instead of moving it.
		if (is_editable() && !Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL)) {
			delete_selection();
		} else if (deselect_on_focus_loss_enabled) {
			deselect();
		}
	}
	selection_drag_attempt = false;
	drag_action = false;
	drag_caret_force_displayed = false;
	dragging_selection = false;
}

void TextEdit::_on_mouse_exit() {
	const bool had_drop_caret = drag_caret_force_displayed;
	const bool was_over_gutter = hovered_gutter != Vector2i(-1, -1);
	drag_caret_force_displayed = false;
	hovered_gutter = Vector2i(-1, -1);
	if (had_drop_caret || was_over_gutter) {
		queue_redraw();
	}
}

/* Scrolling that continues between frames. */

void TextEdit::_on_internal_frame() {
	if (touch_dragging_deaccel) {
		_coast_touch_scroll();
	} else if (touch_dragging_starting || touch_dragging_in_progress) {
		_track_touch_speed();
	} else if (scrolling && get_v_scroll() != target_v_scroll) {
		_step_smooth_scroll();
	} else {
		_stop_smooth_scroll();
	}
}

// The finger has lifted after a flick. The scroll keeps moving and slows down.
void TextEdit::_coast_touch_scroll() {
	const float line_height = MAX(1, get_line_height());
	const Vector2 frame_movement = drag_speed * get_frame_delta();
	// The vertical scroll is measured in lines, the drag speed in pixels.
	Vector2 target = Vector2(h_scroll->get_value(), v_scroll->get_value());
	target += Vector2(frame_movement.x, frame_movement.y / line_height);
	const CoastPosition horizontal = clamp_coast_position(target.x, h_scroll->get_max() - h_scroll->get_page());
	const CoastPosition vertical = clamp_coast_position(target.y, v_scroll->get_max() - v_scroll->get_page());

	h_scroll->scroll_to(horizontal.position);
	v_scroll->scroll_to(vertical.position);

	const CoastSpeed slower_x = decelerate(drag_speed.x, get_frame_delta());
	const CoastSpeed slower_y = decelerate(drag_speed.y, get_frame_delta());
	drag_speed = Vector2(slower_x.speed, slower_y.speed);

	const bool horizontal_done = horizontal.at_limit || slower_x.stopped;
	const bool vertical_done = vertical.at_limit || slower_y.stopped;
	if (horizontal_done && vertical_done) {
		_cancel_inertial_scroll();
	}
}

// The finger is down. The speed of the drag is measured so that a flick can carry on after it
// lifts.
void TextEdit::_track_touch_speed() {
	if (time_since_motion == 0.0 || time_since_motion > TOUCH_SPEED_SAMPLE_DELAY) {
		const Vector2 moved = drag_accum - last_drag_accum;
		last_drag_accum = drag_accum;
		drag_speed = moved / get_frame_delta();
	}
	time_since_motion += get_frame_delta();
}

// Moves the vertical scroll one frame towards the target set by a smooth scroll request.
void TextEdit::_step_smooth_scroll() {
	const double remaining = target_v_scroll - get_v_scroll();
	const double distance = Math::abs(remaining);
	const float speed = minimap_clicked ? MINIMAP_SCROLL_SPEED : v_scroll_speed;
	double step = ((remaining / distance) * speed) * get_frame_delta();

	// Prevent small velocities from blocking scrolling.
	if (Math::abs(step) < v_scroll->get_step()) {
		step = v_scroll->get_step() * SIGN(step);
	}

	if (Math::abs(step) >= distance) {
		set_v_scroll(target_v_scroll);
		_stop_smooth_scroll();
	} else {
		set_v_scroll(get_v_scroll() + step);
	}
	_selection_mode_update();
}

void TextEdit::_stop_smooth_scroll() {
	scrolling = false;
	minimap_clicked = false;
	set_internal_frame_enabled(false);
}

/* Accessibility. */

void TextEdit::_describe_accessibility() {
	const RID root = get_accessibility_element();
	RETURN_IF(root.is_null());

	_describe_accessibility_root(root);
	_describe_accessibility_lines(root);
	_describe_accessibility_selection(root);
}

void TextEdit::_describe_accessibility_root(const RID &in_root) {
	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	access->update_set_role(in_root, AccessibilitySystemEnums::AccessibilityRole::ROLE_MULTILINE_TEXT_FIELD);
	if (_is_text_empty()) {
		access->update_set_placeholder(in_root, atr(placeholder_text));
	}
	access->update_set_flag(in_root, AccessibilitySystemEnums::AccessibilityFlags::FLAG_READONLY, !editable);

	static const RootAccessibilityAction ROOT_ACTIONS[] = {
		{ AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_TEXT_SELECTION, &TextEdit::_accessibility_action_set_selection },
		{ AccessibilitySystemEnums::AccessibilityAction::ACTION_REPLACE_SELECTED_TEXT, &TextEdit::_accessibility_action_replace_selected },
		{ AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_VALUE, &TextEdit::_accessibility_action_set_value },
		{ AccessibilitySystemEnums::AccessibilityAction::ACTION_SHOW_CONTEXT_MENU, &TextEdit::_accessibility_action_menu },
		{ AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_DOWN, &TextEdit::_accessibility_scroll_down },
		{ AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_LEFT, &TextEdit::_accessibility_scroll_left },
		{ AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_RIGHT, &TextEdit::_accessibility_scroll_right },
		{ AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_UP, &TextEdit::_accessibility_scroll_up },
		{ AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_SCROLL_OFFSET, &TextEdit::_accessibility_scroll_set },
	};
	for (const RootAccessibilityAction &entry : ROOT_ACTIONS) {
		access->update_add_action(in_root, entry.action, member_callable(this, entry.handler));
	}
}

TextEdit::AccessibilityLayout TextEdit::_get_accessibility_layout() const {
	const Ref<StyleBox> style = _get_current_stylebox();
	AccessibilityLayout layout;
	layout.top_margin = style->get_margin(SIDE_TOP);
	layout.text_start_x = Math::ceil(style->get_margin(SIDE_LEFT)) + gutters_width + gutter_padding;
	layout.row_height = get_line_height();
	layout.first_visible_line = get_first_visible_line();
	layout.size = get_size();
	layout.rtl = is_layout_rtl();
	return layout;
}

void TextEdit::_describe_accessibility_lines(const RID &in_root) {
	const AccessibilityLayout layout = _get_accessibility_layout();
	int rows_before = 0;

	for (int line = 0; line < text.size(); line++) {
		text.update_accessibility(line, in_root);
		AccessibilityRows rows;
		rows.line = line;
		rows.rows_before = rows_before;
		rows.paragraph = text.get_line_data(line);
		rows.first_indent_row = 0;
		rows.indent_offset = 0.0;
		if (text.is_indent_wrapped_lines()) {
			_get_wrapped_indent_level(line, rows.first_indent_row);
			rows.indent_offset = MIN(text.get_indent_offset(line, layout.rtl), wrap_at_column * 0.6);
		}

		const Vector<RID> row_elements = text.get_accessibility_elements(line);
		for (int row = 0; row < row_elements.size(); row++) {
			_describe_accessibility_row(layout, rows, row_elements[row], row);
		}
		rows_before += rows.paragraph->get_line_count();
	}
}

void TextEdit::_describe_accessibility_row(const AccessibilityLayout &in_layout, const AccessibilityRows &in_rows, const RID &in_element, int in_row) {
	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	Transform2D placement;
	placement.set_origin(_get_accessibility_row_origin(in_layout, in_rows, in_row));

	access->update_set_flag(in_element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_HIDDEN, _is_line_hidden(in_rows.line));
	access->update_set_transform(in_element, placement);
	access->update_set_name(in_element, vformat(RTR("Line %d"), in_rows.line));
	access->element_set_meta(in_element, Vector2i(in_rows.line, in_row));
	access->update_add_action(in_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_INTO_VIEW, member_callable(this, &TextEdit::_accessibility_action_scroll_into_view).bind(in_rows.line, in_row));
}

Point2 TextEdit::_get_accessibility_row_origin(const AccessibilityLayout &in_layout, const AccessibilityRows &in_rows, int in_row) const {
	float y = in_layout.top_margin;
	y += (in_rows.rows_before + in_row) * in_layout.row_height + theme_cache.line_spacing / 2;
	y -= (in_layout.first_visible_line + first_visible_line_wrap_ofs) * in_layout.row_height;
	y -= _get_v_scroll_offset() * in_layout.row_height;

	// Wrapped rows after the first one of a line are indented.
	const float wrap_indent = in_row > in_rows.first_indent_row ? in_rows.indent_offset : 0.0;
	int x = in_layout.text_start_x - first_visible_col;
	if (in_layout.rtl) {
		x = in_layout.size.width - x - in_rows.paragraph->get_line_width(in_row) - wrap_indent;
	} else {
		x += wrap_indent;
	}
	return Point2(x, y);
}

void TextEdit::_describe_accessibility_selection(const RID &in_root) {
	if (carets.is_empty()) {
		return;
	}
	const Caret &main_caret = carets[0];
	const RID caret_element = _get_accessibility_row_at(main_caret.line, main_caret.column);
	if (!main_caret.selection.active) {
		AccessibilitySystem::get_singleton()->update_set_text_selection(in_root, caret_element, main_caret.column, caret_element, main_caret.column);
		return;
	}
	const RID origin_element = _get_accessibility_row_at(main_caret.selection.origin_line, main_caret.selection.origin_column);
	AccessibilitySystem::get_singleton()->update_set_text_selection(in_root, origin_element, main_caret.selection.origin_column, caret_element, main_caret.column);
}

RID TextEdit::_get_accessibility_row_at(int in_line, int in_column) const {
	const int row = get_line_wrap_index_at_column(in_line, in_column);
	return text.get_accessibility_elements(in_line)[row];
}
