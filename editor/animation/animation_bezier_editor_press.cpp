/**************************************************************************/
/*  animation_bezier_editor_press.cpp                                     */

#include "editor/animation/animation_bezier_editor.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/ui/option_button.h"

void AnimationBezierTrackEdit::_press_left(const Ref<InputEventMouseButton> &in_event) {
	const Point2 pos = in_event->get_position();
	const CurveView view = _get_view();

	const bool plain_click = !in_event->is_alt_pressed() && !in_event->is_shift_pressed() && !in_event->is_command_or_control_pressed();
	if (in_event->is_double_click() && !key_drag.active && plain_click) {
		const int column = pos.x - view.name_limit;
		const float time = column / view.scale + view.scroll;
		emit_signal(CACHED_NAME("timeline_changed"), time, false);
	}

	// A click on a track row picks that track, unless it is locked or hidden.
	for (const KeyValue<int, Rect2> &row : subtracks) {
		if (!row.value.has_point(pos)) {
			continue;
		}
		if (!locked_tracks.has(row.key) && !hidden_tracks.has(row.key)) {
			set_animation_and_track(animation, row.key, read_only);
			_clear_selection();
		}
		return;
	}
	if (_click_track_icon(pos) || _click_node_icon(pos)) {
		return;
	}

	// The box handles come first, so a key inside the box does not steal a scale or a move.
	const bool inside_box = !read_only && selection_handles_rect.has_point(pos);

	// Holding ctrl skips the keys, so handles that sit on top of a key can still be reached.
	if (!inside_box && !in_event->is_command_or_control_pressed() && _try_select_at_ui_pos(pos, in_event->is_shift_pressed(), true)) {
		return;
	}
	if (_start_handle_drag(pos)) {
		return;
	}
	if (inside_box) {
		_start_box_scale(pos);
		return;
	}

	const bool in_curve_area = pos.x >= view.name_limit && pos.x < get_size().width;
	if (in_curve_area && in_event->is_command_or_control_pressed()) {
		_insert_key_with_drag(pos);
	} else if (in_curve_area) {
		box_drag.pending = true;
		box_drag.active = false;
		box_drag.additive = false;
		box_drag.from = pos;
	}
}

bool AnimationBezierTrackEdit::_start_handle_drag(const Point2 &in_pos) {
	if (read_only) {
		return false;
	}

	for (const EditPoint &point : edit_points) {
		int side = 0;
		if (point.in_rect.has_point(in_pos)) {
			side = -1;
		} else if (point.out_rect.has_point(in_pos)) {
			side = 1;
		}
		if (side == 0) {
			continue;
		}

		handle_drag.side = side;
		handle_drag.key = point.key;
		handle_drag.track = point.track;
		handle_drag.left = animation->bezier_track_get_key_in_handle(point.track, point.key);
		handle_drag.right = animation->bezier_track_get_key_out_handle(point.track, point.key);
		queue_redraw();
		return true;
	}
	return false;
}

void AnimationBezierTrackEdit::_start_box_scale(const Point2 &in_pos) {
	const CurveView view = _get_view();

	const Vector2i rel_pos = in_pos - selection_rect.position;
	scale_drag.sides = AnimationBezierRules::get_grabbed_sides(rel_pos, selection_rect.size);
	if (scale_drag.sides != Vector2i()) {
		// The corner or edge opposite the grabbed one stays where it is.
		scale_drag.active = true;
		const float time = view.get_time(selection_rect.position.x);
		const float value = view.get_value(selection_rect.position.y);
		scale_drag.pivot = Point2(time, value);
		return;
	}

	// Inside the box but on no handle, so the keys move, with the pointer position as the pivot.
	key_drag.pending = true;
	key_drag.active = false;
	key_drag.mouse_begin = in_pos;
	key_drag.from_key = -1;
	key_drag.from_track = selected_track;
	key_drag.offset = Vector2();
	key_drag.single_pick = IntPair(-1, -1);
}

void AnimationBezierTrackEdit::_insert_key_with_drag(const Point2 &in_pos) {
	const CurveView view = _get_view();
	const Array new_point = animation->make_default_bezier_key(view.get_value(in_pos.y));

	// A key already at that time would be overwritten, so the new one moves up until it is free.
	real_t time = view.get_time(in_pos.x);
	while (animation->track_find_key(selected_track, time, Animation::FIND_MODE_APPROX) != -1) {
		time += 0.0001;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add Bezier Point"));
	const Animation::HandleMode picked_mode = (Animation::HandleMode)editor->bezier_key_mode->get_selected_id();
	undo_redo->add_undo_method(animation.ptr(), "track_remove_key_at_time", selected_track, time);
	undo_redo->add_do_method(animation.ptr(), "bezier_track_insert_key", selected_track, time, new_point[0], Vector2(new_point[1], new_point[2]), Vector2(new_point[3], new_point[4]));
	undo_redo->add_do_method(editor, "_bezier_track_set_key_handle_mode_at_time", animation.ptr(), selected_track, time, picked_mode, Animation::HANDLE_SET_MODE_AUTO);
	undo_redo->commit_action();

	// The new key is picked up right away, so the same press can drag it into place.
	const int key = animation->track_find_key(selected_track, time, Animation::FIND_MODE_APPROX);
	RETURN_IF(key == -1);
	_clear_selection();
	_select_at_anim(animation, selected_track, animation->track_get_key_time(selected_track, key), true);

	key_drag.pending = true;
	key_drag.inserted_key = true;
	key_drag.active = false;
	key_drag.mouse_begin = in_pos;
	key_drag.from_key = key;
	key_drag.from_track = selected_track;
	key_drag.offset = Vector2();
	key_drag.single_pick = IntPair(-1, -1);
	queue_redraw();
}
