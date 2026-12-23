/**************************************************************************/
/*  animation_marker_edit_input.cpp                                       */

#include "core/input/input.h"
#include "core/string/translation_system.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/popup_menu.h"

namespace {

// A click that adds to the selection instead of replacing it.
bool is_aggregate_click(const Ref<InputEventMouseButton> &in_button) {
	return in_button->is_command_or_control_pressed() || in_button->is_shift_pressed();
}

bool is_left_press(const Ref<InputEventMouseButton> &in_button) {
	return in_button->is_pressed() && in_button->get_button_index() == MouseButton::LEFT;
}

bool is_right_press(const Ref<InputEventMouseButton> &in_button) {
	return in_button->is_pressed() && in_button->get_button_index() == MouseButton::RIGHT;
}

} //namespace

bool AnimationMarkerEdit::_is_in_time_area(float in_x) const {
	return in_x >= timeline->get_name_limit() && in_x <= get_size().width - timeline->get_buttons_width();
}

bool AnimationMarkerEdit::_is_in_key_area(float in_x) const {
	// The key at time zero hangs half an icon left of the time area, and it can still be hit there.
	const int hitbox_start = timeline->get_name_limit() - type_icon->get_width();
	return in_x >= hitbox_start && in_x <= get_size().width - timeline->get_buttons_width();
}

bool AnimationMarkerEdit::_find_marker_at(const Point2 &in_pos, bool in_reverse, StringName &out_name) const {
	const PackedStringArray names = animation->get_marker_names();
	Vector<double> times;
	for (int i = 0; i < names.size(); i++) {
		times.push_back(animation->get_marker_time(names[i]));
	}

	const AnimationMarkerRules::HitOrder order = in_reverse ? AnimationMarkerRules::HitOrder::REVERSE : AnimationMarkerRules::HitOrder::FORWARD;
	const int hit = AnimationMarkerRules::find_marker_at(times, get_key_rect(timeline->get_zoom_scale()), _get_marker_view(), in_pos, order, is_key_selectable_by_distance());
	if (hit == -1) {
		return false;
	}
	out_name = names[hit];
	return true;
}

void AnimationMarkerEdit::_begin_aggregate_selection(const StringName &in_name, float in_x, bool in_deselectable) {
	if (selection.has(in_name)) {
		if (in_deselectable) {
			call_deferred("_deselect_key", in_name);
			moving_selection_pivot = 0.0f;
			moving_selection_mouse_begin_x = 0.0f;
		}
		return;
	}

	call_deferred("_select_key", in_name, false);
	moving_selection_attempt = true;
	moving_selection_effective = false;
	select_single_attempt = StringName();
	moving_selection_pivot = animation->get_marker_time(in_name);
	moving_selection_mouse_begin_x = in_x;
}

void AnimationMarkerEdit::_begin_single_selection(const StringName &in_name, float in_x) {
	if (selection.has(in_name)) {
		select_single_attempt = in_name;
	} else {
		call_deferred("_select_key", in_name, true);
		select_single_attempt = StringName();
	}

	moving_selection_attempt = true;
	moving_selection_effective = false;
	moving_selection_pivot = animation->get_marker_time(in_name);
	moving_selection_mouse_begin_x = in_x;
}

bool AnimationMarkerEdit::_try_select_at_ui_pos(const Point2 &in_pos_arg, bool in_aggregate, bool in_deselectable) {
	StringName name;
	if (!_is_in_key_area(in_pos_arg.x) || !_find_marker_at(in_pos_arg, false, name)) {
		return false;
	}

	if (in_aggregate) {
		_begin_aggregate_selection(name, in_pos_arg.x, in_deselectable);
	} else {
		_begin_single_selection(name, in_pos_arg.x);
	}

	// A read-only animation can be selected from, but not moved.
	if (read_only) {
		moving_selection_attempt = false;
		moving_selection_pivot = 0.0f;
		moving_selection_mouse_begin_x = 0.0f;
	}
	return true;
}

bool AnimationMarkerEdit::_is_ui_pos_in_current_section(const Point2 &in_pos_arg) {
	if (!_is_in_time_area(in_pos_arg.x)) {
		return false;
	}
	const PackedStringArray section = get_selected_section();
	if (section.is_empty()) {
		return false;
	}

	const int limit = timeline->get_name_limit();
	const double scroll = timeline->get_value();
	const float scale = timeline->get_zoom_scale();
	const float start_x = (animation->get_marker_time(section[0]) - scroll) * scale + limit;
	const float end_x = (animation->get_marker_time(section[1]) - scroll) * scale + limit;
	return in_pos_arg.x >= start_x && in_pos_arg.x <= end_x;
}

void AnimationMarkerEdit::_menu_selected(int in_index) {
	switch (in_index) {
		case MENU_KEY_INSERT:
			_insert_marker(insert_at_pos);
			break;
		case MENU_KEY_RENAME:
			if (!selection.is_empty()) {
				_rename_marker(*selection.last());
			}
			break;
		case MENU_KEY_DELETE:
			_delete_selected_markers();
			break;
		case MENU_KEY_TOGGLE_MARKER_NAMES:
			should_show_all_marker_names = !should_show_all_marker_names;
			queue_redraw();
			break;
	}
}

void AnimationMarkerEdit::_handle_shortcuts(const Ref<InputEvent> &in_event) {
	if (!in_event->is_pressed() || read_only) {
		return;
	}

	if (ED_IS_SHORTCUT("animation_marker_edit/rename_marker", in_event)) {
		_menu_selected(MENU_KEY_RENAME);
	}
	if (ED_IS_SHORTCUT("animation_marker_edit/delete_selection", in_event)) {
		_menu_selected(MENU_KEY_DELETE);
	}
	if (ED_IS_SHORTCUT("animation_marker_edit/toggle_marker_names", in_event)) {
		_menu_selected(MENU_KEY_TOGGLE_MARKER_NAMES);
	}
}

void AnimationMarkerEdit::_handle_left_press(const Ref<InputEventMouseButton> &in_button) {
	const Point2 pos = in_button->get_position();
	if (_try_select_at_ui_pos(pos, is_aggregate_click(in_button), true)) {
		accept_event();
	} else if (!_is_ui_pos_in_current_section(pos)) {
		_clear_selection_for_anim(animation);
	}
}

void AnimationMarkerEdit::_fill_context_menu(bool in_has_selection) {
	menu->clear();
	menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Key")), TTRC("Insert Marker..."), MENU_KEY_INSERT);

	if (in_has_selection) {
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Edit")), TTRC("Rename Marker"), MENU_KEY_RENAME);
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Remove")), TTRC("Delete Marker(s)"), MENU_KEY_DELETE);
	}

	const StringName check_icon = should_show_all_marker_names ? CACHED_NAME("GuiChecked") : CACHED_NAME("GuiUnchecked");
	menu->add_icon_item(get_editor_theme_icon(check_icon), TTRC("Show All Marker Names"), MENU_KEY_TOGGLE_MARKER_NAMES);
	menu->reset_size();
}

void AnimationMarkerEdit::_open_context_menu(const Ref<InputEventMouseButton> &in_button) {
	const Point2 pos = in_button->get_position();
	if (read_only || !_is_in_time_area(pos.x)) {
		return;
	}

	const bool selected = _try_select_at_ui_pos(pos, is_aggregate_click(in_button), false);
	moving_selection_attempt = false;

	_fill_context_menu(selected || selection.size() > 0);
	menu->set_position(get_screen_position() + get_local_mouse_position());
	menu->popup();

	insert_at_pos = AnimationMarkerRules::get_time_at_x(pos.x, _get_marker_view());
	accept_event();

	timeline->_stop_dragging();
}

void AnimationMarkerEdit::_finish_single_click(const Ref<InputEventMouseButton> &in_button) {
	call_deferred("_select_key", select_single_attempt, true);

	// The click that selects a marker leaves the play position alone. Later clicks snap to the marker.
	if (selection.has(select_single_attempt)) {
		const double marker_time = animation->get_marker_time(select_single_attempt);
		timeline->set_play_position(marker_time);
		timeline->emit_signal(CACHED_NAME("timeline_changed"), marker_time, in_button->is_alt_pressed());
	}
	accept_event();
}

void AnimationMarkerEdit::_finish_marker_click(const Ref<InputEventMouseButton> &in_button) {
	if (select_single_attempt) {
		_finish_single_click(in_button);
	} else if (!selection.has(select_single_attempt)) {
		accept_event();
	}
}

void AnimationMarkerEdit::_handle_selection_gesture(const Ref<InputEventMouseButton> &in_button) {
	if (!in_button->is_pressed() && in_button->get_button_index() == MouseButton::LEFT) {
		moving_selection_attempt = false;
		const bool was_dragging = moving_selection && moving_selection_effective;
		if (!was_dragging) {
			_finish_marker_click(in_button);
		} else if (Math::abs(moving_selection_offset) > CMP_EPSILON) {
			_move_selection_commit();
			// Without this the play position would jump to the end of the move.
			accept_event();
		}

		moving_selection = false;
		select_single_attempt = StringName();
	}

	// A right click during a move cancels it.
	if (moving_selection && is_right_press(in_button)) {
		moving_selection_attempt = false;
		moving_selection = false;
		_move_selection_cancel();
	}
}

void AnimationMarkerEdit::_handle_button(const Ref<InputEventMouseButton> &in_button) {
	if (is_left_press(in_button)) {
		_handle_left_press(in_button);
	}

	// A move in progress or a timeline resize is canceled by the right click, so it is checked first.
	if (!moving_selection && !timeline->resizing_timeline && is_right_press(in_button)) {
		_open_context_menu(in_button);
	}

	if (moving_selection_attempt) {
		_handle_selection_gesture(in_button);
	}
}

void AnimationMarkerEdit::_update_hover(const Point2 &in_pos) {
	if (!_is_in_key_area(in_pos.x)) {
		return;
	}

	// The hit test runs against the draw order backwards, so the marker on top is the one lit up.
	const StringName previous = hovering_marker;
	hovering_marker = StringName();
	_find_marker_at(in_pos, true, hovering_marker);
	if (hovering_marker != previous) {
		queue_redraw();
	}
}

void AnimationMarkerEdit::_drag_markers(float in_x) {
	if (!moving_selection) {
		moving_selection = true;
		_move_selection_begin();
	}

	const AnimationMarkerRules::MarkerView view = _get_marker_view();
	const float delta = AnimationMarkerRules::get_time_at_x(in_x, view) - AnimationMarkerRules::get_time_at_x(moving_selection_mouse_begin_x, view);
	const float snapped_time = editor->snap_time(moving_selection_pivot + delta);

	const AnimationMarkerRules::MoveStep step = AnimationMarkerRules::get_move_step(moving_selection_pivot, snapped_time, delta, editor->get_moving_selection_offset());
	if (step.effective) {
		moving_selection_effective = true;
	}
	_move_selection(step.offset);
}

void AnimationMarkerEdit::_handle_motion(const Ref<InputEventMouseMotion> &in_motion) {
	_update_hover(in_motion->get_position());

	if (moving_selection_attempt && in_motion->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		_drag_markers(in_motion->get_position().x);
	}
}

void AnimationMarkerEdit::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());
	if (animation.is_null()) {
		return;
	}

	_handle_shortcuts(in_event);

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		_handle_button(button);
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_handle_motion(motion);
	}
}

String AnimationMarkerEdit::get_tooltip(const Point2 &in_pos_arg) const {
	StringName name;
	if (animation.is_null() || !_is_in_key_area(in_pos_arg.x) || !_find_marker_at(in_pos_arg, true, name)) {
		return Control::get_tooltip(in_pos_arg);
	}

	const double marker_time = Math::snapped(animation->get_marker_time(name), 0.0001);
	String text = TTR("Time (s):") + " " + TranslationSystem::get_singleton()->format_number(rtos(marker_time), _get_locale()) + "\n";
	text += TTR("Marker:") + " " + name + "\n";
	return text;
}
