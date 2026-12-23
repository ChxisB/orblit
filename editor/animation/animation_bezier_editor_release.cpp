/**************************************************************************/
/*  animation_bezier_editor_release.cpp                                   */

#include "editor/animation/animation_bezier_editor.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_undo_redo_manager.h"

#include <climits>

void AnimationBezierTrackEdit::_release_left(const Ref<InputEventMouseButton> &in_event) {
	if (in_event->get_button_index() != MouseButton::LEFT) {
		return;
	}

	if (box_drag.pending) {
		_finish_box_select(in_event->get_position());
	}
	// A read only animation keeps its drag state, as there is nothing to commit.
	if (key_drag.pending && !read_only) {
		_finish_key_drag();
	}
	if (scale_drag.active && !read_only) {
		_finish_scale_drag();
	}
	if (handle_drag.side != 0 && !read_only) {
		_finish_handle_drag();
	}
}

void AnimationBezierTrackEdit::_finish_box_select(const Point2 &in_pos) {
	if (box_drag.active) {
		if (!box_drag.additive) {
			_clear_selection();
		}

		const Rect2 box = _get_box_selection_rect();
		int picked = 0;
		for (const EditPoint &point : edit_points) {
			if (!point.point_rect.intersects(box)) {
				continue;
			}

			_select_at_anim(animation, point.track, animation->track_get_key_time(point.track, point.key), picked == 0 && !box_drag.additive);
			if (picked == 0) {
				set_animation_and_track(animation, point.track, read_only);
			}
			picked++;
		}
	} else {
		// A click that did not drag selects nothing, but may pick the track whose curve is under it.
		_clear_selection();
		_select_track_at_curve(in_pos);
	}

	box_drag.pending = false;
	box_drag.active = false;
	queue_redraw();
}

void AnimationBezierTrackEdit::_select_track_at_curve(const Point2 &in_pos) {
	const CurveView view = _get_view();

	// The curve is only sampled where the animation has keys, so the length is lifted for the lookup.
	const real_t animation_length = animation->get_length();
	animation->set_length(real_t(INT_MAX));

	const real_t time = view.get_time(in_pos.x);
	for (int track = 0; track < animation->get_track_count(); track++) {
		if (animation->track_get_type(track) != Animation::TrackType::TYPE_BEZIER || hidden_tracks.has(track) || locked_tracks.has(track)) {
			continue;
		}

		const float curve_y = view.get_y(animation->bezier_track_interpolate(track, time));
		if (Math::abs(in_pos.y - curve_y) < 10) {
			set_animation_and_track(animation, track, read_only);
			break;
		}
	}

	animation->set_length(animation_length);
}

void AnimationBezierTrackEdit::_finish_key_drag() {
	const bool shifted = Math::abs(key_drag.offset.x) > CMP_EPSILON || Math::abs(key_drag.offset.y) > CMP_EPSILON;
	if (key_drag.active && shifted) {
		_commit_key_move();
	} else if (key_drag.single_pick != IntPair(-1, -1)) {
		// A plain click on a key of a group selects just that key.
		selection.clear();
		set_animation_and_track(animation, key_drag.single_pick.first, read_only);
		_select_at_anim(animation, key_drag.single_pick.first, animation->track_get_key_time(key_drag.single_pick.first, key_drag.single_pick.second), true);
	}

	key_drag.active = false;
	key_drag.pending = false;
	key_drag.inserted_key = false;
	key_drag.mouse_begin = Point2();
	queue_redraw();
}

void AnimationBezierTrackEdit::_finish_scale_drag() {
	const bool scaled = Math::abs(scale_drag.scale.x - 1) > CMP_EPSILON || Math::abs(scale_drag.scale.y - 1) > CMP_EPSILON;
	if (scaled) {
		_commit_key_scale();
	}

	scale_drag.active = false;
	scale_drag.scale = Vector2(1, 1);
	scale_drag.offset = Vector2();
	queue_redraw();
}

void AnimationBezierTrackEdit::_finish_handle_drag() {
	const real_t ratio = timeline->get_zoom_scale() * timeline_v_zoom;
	const bool is_in_handle = handle_drag.side < 0;
	const String setter = is_in_handle ? "bezier_track_set_key_in_handle" : "bezier_track_set_key_out_handle";
	const Vector2 dragged = is_in_handle ? handle_drag.left : handle_drag.right;
	const Vector2 before = is_in_handle ? animation->bezier_track_get_key_in_handle(handle_drag.track, handle_drag.key) : animation->bezier_track_get_key_out_handle(handle_drag.track, handle_drag.key);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Move Bezier Points"));
	undo_redo->add_do_method(animation.ptr(), setter, handle_drag.track, handle_drag.key, dragged, ratio);
	undo_redo->add_undo_method(animation.ptr(), setter, handle_drag.track, handle_drag.key, before, ratio);
	_add_key_frame_refresh(undo_redo);
	undo_redo->commit_action();

	handle_drag.side = 0;
	queue_redraw();
}
