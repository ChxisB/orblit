/**************************************************************************/
/*  animation_bezier_editor_curve.cpp                                     */

#include "editor/animation/animation_bezier_editor.h"
#include "editor/themes/editor_scale.h"

Vector2 AnimationBezierTrackEdit::_get_displayed_key(int in_track, int in_key, const SelectionTransform &in_pending) const {
	float time = animation->track_get_key_time(in_track, in_key);
	float value = animation->bezier_track_get_key_value(in_track, in_key);
	if (selection.has(IntPair(in_track, in_key))) {
		time = in_pending.map_time(time);
		value = in_pending.map_value(value);
	}
	return Vector2(time, value);
}

AnimationBezierTrackEdit::HandlePair AnimationBezierTrackEdit::_get_displayed_handles(int in_track, int in_key) const {
	// The handle under the pointer shows the values of the drag, which are not in the animation yet.
	if (handle_drag.side != 0 && handle_drag.track == in_track && handle_drag.key == in_key) {
		return HandlePair{ handle_drag.left, handle_drag.right };
	}
	return HandlePair{ animation->bezier_track_get_key_in_handle(in_track, in_key), animation->bezier_track_get_key_out_handle(in_track, in_key) };
}

AnimationBezierTrackEdit::KeyOrder AnimationBezierTrackEdit::_get_key_order(int in_track, const SelectionTransform &in_pending) const {
	KeyOrder order;
	for (int key = 0; key < animation->track_get_key_count(in_track); key++) {
		real_t time = animation->track_get_key_time(in_track, key);
		if (selection.has(IntPair(in_track, key))) {
			time = in_pending.map_time(time);
		}
		order[time] = key;
	}
	return order;
}

void AnimationBezierTrackEdit::_apply_auto_handles_to_segment(int in_track, const KeyOrder::Element *in_element, const Vector2 &in_start, const Vector2 &in_end, HandlePair &io_handles) const {
	const int key = in_element->get();
	const int next_key = in_element->next()->get();

	if (key_drag.from_key == key) {
		const Animation::HandleMode mode = animation->bezier_track_get_key_handle_mode(in_track, key);
		if (mode == Animation::HANDLE_MODE_FREE) {
			return;
		}

		Vector2 before = in_start;
		if (in_element->prev()) {
			const int before_key = in_element->prev()->get();
			before = Vector2(animation->track_get_key_time(in_track, before_key), animation->bezier_track_get_key_value(in_track, before_key));
		}
		animation->bezier_track_calculate_handles(in_start.x, before.x, before.y, in_end.x, in_end.y, mode, Animation::HANDLE_SET_MODE_AUTO, nullptr, &io_handles.out_handle);
	} else if (key_drag.from_key == next_key) {
		const Animation::HandleMode mode = animation->bezier_track_get_key_handle_mode(in_track, next_key);
		if (mode == Animation::HANDLE_MODE_FREE) {
			return;
		}

		Vector2 after = in_end;
		if (in_element->next()->next()) {
			const int after_key = in_element->next()->next()->get();
			after = Vector2(animation->track_get_key_time(in_track, after_key), animation->bezier_track_get_key_value(in_track, after_key));
		}
		animation->bezier_track_calculate_handles(in_end.x, in_start.x, in_start.y, after.x, after.y, mode, Animation::HANDLE_SET_MODE_AUTO, &io_handles.in_handle, nullptr);
	}
}

void AnimationBezierTrackEdit::_draw_bezier_segment(const Vector2 &in_start, const Vector2 &in_end, const Vector2 &in_out_handle, const Vector2 &in_in_handle, const Color &in_color) {
	const CurveView view = _get_view();
	const int right_limit = get_size().width;

	const int start_px = view.get_x(in_start.x);
	const int end_px = view.get_x(in_end.x);
	const bool in_view = start_px <= right_limit && end_px >= view.name_limit;
	if (!in_view) {
		return;
	}

	const int from_px = MAX(start_px, view.name_limit);
	const int to_px = MIN(end_px, right_limit);

	Vector<Vector2> lines;
	Vector2 previous;
	for (int column = from_px; column <= to_px; column++) {
		// The ends are pinned to their keys so that neighboring segments always join.
		float height;
		if (column == end_px) {
			height = in_end.y;
		} else if (column == start_px) {
			height = in_start.y;
		} else {
			height = AnimationBezierRules::get_segment_height(in_start, in_out_handle, in_in_handle, in_end, view.get_time(column));
		}

		const Vector2 point(column, view.get_y(height));
		if (column > from_px) {
			lines.push_back(previous);
			lines.push_back(point);
		}
		previous = point;
	}

	if (lines.size() >= 2) {
		draw_multiline(lines, in_color, Math::round(EDSCALE), true);
	}
}

void AnimationBezierTrackEdit::_draw_track(int in_track, const Color &in_color) {
	const SelectionTransform pending = _get_pending_transform();
	const bool inserting_here = key_drag.inserted_key && key_drag.from_track == in_track;

	// A drag may reorder the keys, so the segments follow the order they are shown in.
	const KeyOrder order = _get_key_order(in_track, pending);
	for (const KeyOrder::Element *element = order.front(); element && element->next(); element = element->next()) {
		const int key = element->get();
		const int next_key = element->next()->get();

		const Vector2 start = _get_displayed_key(in_track, key, pending);
		const Vector2 end = _get_displayed_key(in_track, next_key, pending);
		HandlePair handles;
		handles.out_handle = _get_displayed_handles(in_track, key).out_handle;
		handles.in_handle = _get_displayed_handles(in_track, next_key).in_handle;
		if (inserting_here) {
			_apply_auto_handles_to_segment(in_track, element, start, end, handles);
		}

		_draw_bezier_segment(start, end, start + handles.out_handle, end + handles.in_handle, in_color);
	}
}
