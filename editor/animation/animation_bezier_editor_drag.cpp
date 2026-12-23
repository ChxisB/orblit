/**************************************************************************/
/*  animation_bezier_editor_drag.cpp                                      */

#include "editor/animation/animation_bezier_editor.h"

void AnimationBezierTrackEdit::_drag_keys(const Ref<InputEventMouseMotion> &in_event) {
	Point2 pointer = in_event->get_position();
	if (in_event->is_alt_pressed()) {
		pointer = AnimationBezierRules::lock_to_dominant_axis(pointer, key_drag.mouse_begin);
	}

	if (!key_drag.active) {
		key_drag.active = true;
		key_drag.single_pick = IntPair(-1, -1);
	}

	if (!read_only) {
		const CurveView view = _get_view();

		// The key that was grabbed is the pivot. A drag that began in the box has no key, so time 0 stands in.
		const float pivot_time = key_drag.from_key != -1 ? animation->track_get_key_time(key_drag.from_track, key_drag.from_key) : 0;
		const float begin_time = view.get_time(key_drag.mouse_begin.x);
		const float pointer_time = view.get_time(pointer.x);
		const float time_delta = pointer_time - begin_time;
		const float snapped_time = editor->snap_time(pivot_time + time_delta);
		const float time_shift = AnimationBezierRules::get_time_shift(pivot_time, snapped_time, time_delta, key_drag.offset.x);

		const float begin_value = key_drag.from_key == -1 ? view.get_value(key_drag.mouse_begin.y) : animation->bezier_track_get_key_value(key_drag.from_track, key_drag.from_key);
		key_drag.offset = Vector2(time_shift, view.get_value(pointer.y) - begin_value);
	}
	queue_redraw();
}

void AnimationBezierTrackEdit::_drag_box(const Ref<InputEventMouseMotion> &in_event) {
	if (!box_drag.active) {
		box_drag.active = true;
		box_drag.additive = in_event->is_shift_pressed();
	}

	box_drag.to = in_event->get_position();
	queue_redraw();
}

void AnimationBezierTrackEdit::_drag_scale(const Ref<InputEventMouseMotion> &in_event) {
	const CurveView view = _get_view();
	Point2 pointer = in_event->get_position();
	const int handle_length = Math::round((selection_handles_rect.size.width - selection_rect.size.width) / 4.0);

	// The pointer is pulled into the handle first, then the box is stretched until its edge meets it.
	if (scale_drag.sides.x != 0) {
		pointer.x = AnimationBezierRules::pull_pointer_inside(pointer.x, selection_rect.position.x, selection_rect.size.width, scale_drag.scale.x, scale_drag.sides.x, handle_length);

		const bool snapping = editor->is_snap_keys_enabled();
		const auto snapped_time_at = [&](float in_x) -> float {
			return editor->snap_time((in_x - view.name_limit) / view.scale, true) + view.scroll;
		};
		if (scale_drag.sides.x == 1) {
			if (snapping) {
				pointer.x = view.get_x(snapped_time_at(pointer.x));
			}
		} else {
			// The left side also moves the keys, by how far its edge went.
			const float edge_time = snapped_time_at(pointer.x);
			scale_drag.offset.x = scale_drag.pivot.x - edge_time;
			if (snapping) {
				pointer.x = view.get_x(edge_time);
			}
		}

		const float extent = AnimationBezierRules::get_scaled_extent(pointer.x, selection_rect.position.x, selection_rect.size.width, scale_drag.scale.x, scale_drag.sides.x);
		scale_drag.scale.x = AnimationBezierRules::get_next_scale(scale_drag.scale.x, extent, selection_rect.size.width);
	}

	if (scale_drag.sides.y != 0) {
		pointer.y = AnimationBezierRules::pull_pointer_inside(pointer.y, selection_rect.position.y, selection_rect.size.height, scale_drag.scale.y, scale_drag.sides.y, handle_length);

		if (scale_drag.sides.y == -1) {
			scale_drag.offset.y = scale_drag.pivot.y - view.get_value(pointer.y);
		}

		const float extent = AnimationBezierRules::get_scaled_extent(pointer.y, selection_rect.position.y, selection_rect.size.height, scale_drag.scale.y, scale_drag.sides.y);
		scale_drag.scale.y = AnimationBezierRules::get_next_scale(scale_drag.scale.y, extent, selection_rect.size.height);
	}

	queue_redraw();
}

void AnimationBezierTrackEdit::_drag_handle(const Ref<InputEventMouseMotion> &in_event) {
	const CurveView view = _get_view();
	const Point2 pointer = in_event->get_position();

	const float time = editor->snap_time((pointer.x - view.name_limit) / view.scale) + view.scroll;
	const float value = view.get_value(pointer.y);
	const Vector2 key_pos(animation->track_get_key_time(handle_drag.track, handle_drag.key), animation->bezier_track_get_key_value(handle_drag.track, handle_drag.key));
	const Vector2 dragged = Vector2(time, value) - key_pos;

	handle_drag.left = animation->bezier_track_get_key_in_handle(handle_drag.track, handle_drag.key);
	handle_drag.right = animation->bezier_track_get_key_out_handle(handle_drag.track, handle_drag.key);

	// The other handle of the key may have to follow, depending on the mode of the key.
	const Animation::HandleMode mode = animation->bezier_track_get_key_handle_mode(handle_drag.track, handle_drag.key);
	const real_t ratio = view.scale * timeline_v_zoom;
	if (handle_drag.side == -1) {
		handle_drag.left = dragged;
		handle_drag.right = AnimationBezierRules::get_counter_handle(dragged, handle_drag.right, mode, ratio);
	} else {
		handle_drag.right = dragged;
		handle_drag.left = AnimationBezierRules::get_counter_handle(dragged, handle_drag.left, mode, ratio);
	}
	queue_redraw();
}
