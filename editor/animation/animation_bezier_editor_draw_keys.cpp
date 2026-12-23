/**************************************************************************/
/*  animation_bezier_editor_draw_keys.cpp                                 */

#include "core/string/translation_system.h"
#include "editor/animation/animation_bezier_draw_context.h"
#include "editor/themes/editor_scale.h"

void AnimationBezierTrackEdit::_draw_key_widgets(DrawContext &in_ctx, LocalVector<Point2> &out_selected_pos) {
	edit_points.clear();
	const bool grouped = selection.size() > 1;

	for (int track = 0; track < animation->get_track_count(); track++) {
		const bool curve_shown = _is_track_curves_displayed(track) && !locked_tracks.has(track);
		// With a group selected the box needs the position of every selected key, shown or not.
		if (!grouped && !curve_shown) {
			continue;
		}

		for (int key = 0; key < animation->track_get_key_count(track); key++) {
			_draw_key_widgets_of(in_ctx, track, key, curve_shown, out_selected_pos);
		}
	}

	_move_selected_track_points_first();
}

void AnimationBezierTrackEdit::_apply_auto_handles_to_inserted_key(int in_track, int in_key, real_t in_time, real_t in_value, HandlePair &io_handles) const {
	const Animation::HandleMode mode = animation->bezier_track_get_key_handle_mode(in_track, in_key);
	if (mode == Animation::HANDLE_MODE_FREE) {
		return;
	}

	// The neighbors are the keys of the track that sit on either side of the new key's time.
	const int key_count = animation->track_get_key_count(in_track);
	int before = 0;
	int after = key_drag.from_key;
	for (int other = 0; other < key_count; other++) {
		if (other == key_drag.from_key) {
			continue;
		}
		if (animation->track_get_key_time(in_track, other) < in_time) {
			before = other;
		} else {
			after = other;
			break;
		}
	}

	float before_time = in_time;
	float before_value = in_value;
	if (before != key_drag.from_key) {
		before_time = animation->track_get_key_time(in_track, before);
		before_value = animation->bezier_track_get_key_value(in_track, before);
	}

	float after_time = in_time;
	float after_value = in_value;
	if (after != key_drag.from_key) {
		after_time = animation->track_get_key_time(in_track, after);
		after_value = animation->bezier_track_get_key_value(in_track, after);
	}

	animation->bezier_track_calculate_handles(in_time, before_time, before_value, after_time, after_value, mode, Animation::HANDLE_SET_MODE_AUTO, &io_handles.in_handle, &io_handles.out_handle);
}

void AnimationBezierTrackEdit::_draw_key_widgets_of(DrawContext &in_ctx, int in_track, int in_key, bool in_curve_shown, LocalVector<Point2> &out_selected_pos) {
	const bool is_selected = selection.has(IntPair(in_track, in_key));
	const Vector2 key = _get_displayed_key(in_track, in_key, _get_pending_transform());
	const Vector2 pos(in_ctx.view.get_x(key.x), in_ctx.view.get_y(key.y));

	if (selection.size() > 1 && is_selected) {
		out_selected_pos.push_back(pos);
	}
	if (!in_curve_shown) {
		return;
	}

	HandlePair handles = _get_displayed_handles(in_track, in_key);
	// The inserted key is not final yet, so its handles follow its neighbors while it is dragged.
	if (key_drag.inserted_key && key_drag.from_track == in_track && key_drag.from_key == in_key) {
		_apply_auto_handles_to_inserted_key(in_track, in_key, key.x, key.y, handles);
	}

	const Vector2 pos_in(in_ctx.view.get_x(key.x + handles.in_handle.x), in_ctx.view.get_y(key.y + handles.in_handle.y));
	const Vector2 pos_out(in_ctx.view.get_x(key.x + handles.out_handle.x), in_ctx.view.get_y(key.y + handles.out_handle.y));

	const bool shows_handles = in_track == selected_track || is_selected;
	if (shows_handles) {
		_draw_line_clipped(pos, pos_in, in_ctx.accent, in_ctx.limit, in_ctx.right_limit);
		_draw_line_clipped(pos, pos_out, in_ctx.accent, in_ctx.limit, in_ctx.right_limit);
	}

	EditPoint point;
	point.track = in_track;
	point.key = in_key;
	_draw_key_point(in_ctx, point, pos, key, is_selected);

	// A linear key has no handles to grab.
	if (shows_handles && animation->bezier_track_get_key_handle_mode(in_track, in_key) != Animation::HANDLE_MODE_LINEAR) {
		_draw_handle_icon(in_ctx, point.in_rect, pos_in);
		_draw_handle_icon(in_ctx, point.out_rect, pos_out);
	}
	if (!locked_tracks.has(in_track)) {
		edit_points.push_back(point);
	}
}

void AnimationBezierTrackEdit::_draw_key_point(DrawContext &in_ctx, EditPoint &io_point, const Vector2 &in_pos, const Vector2 &in_key, bool in_selected) {
	const bool in_view = in_pos.x >= in_ctx.limit && in_pos.x <= in_ctx.right_limit;
	if (in_view) {
		io_point.point_rect.position = (in_pos - bezier_icon->get_size() / 2.0).floor();
		io_point.point_rect.size = bezier_icon->get_size();

		if (in_selected) {
			draw_texture(selected_icon, io_point.point_rect.position);

			// The labels sit above the key and name its exact time and value.
			const Vector2 label_origin = io_point.point_rect.position;
			const float line_height = in_ctx.font->get_height(in_ctx.font_size);
			const String time_text = TranslationSystem::get_singleton()->format_number(rtos(Math::snapped(in_key.x, 0.0001)), in_ctx.lang);
			draw_string(in_ctx.font, label_origin + Vector2(8, -line_height - 8), TTR("Time:") + " " + time_text, HORIZONTAL_ALIGNMENT_LEFT, -1, in_ctx.font_size, in_ctx.accent);

			const String value_text = TranslationSystem::get_singleton()->format_number(rtos(Math::snapped(in_key.y, 0.001)), in_ctx.lang);
			draw_string(in_ctx.font, label_origin + Vector2(8, -8), TTR("Value:") + " " + value_text, HORIZONTAL_ALIGNMENT_LEFT, -1, in_ctx.font_size, in_ctx.accent);
		} else {
			const Color tint = io_point.track == selected_track ? Color(1, 1, 1, 1) : in_ctx.subtrack_colors[io_point.track];
			draw_texture(bezier_icon, io_point.point_rect.position, tint);
		}
		io_point.point_rect = io_point.point_rect.grow(io_point.point_rect.size.width * 0.5);
	}
	// A key out of view still grows its rect, which stays empty.
	io_point.point_rect = io_point.point_rect.grow(io_point.point_rect.size.width * 0.5);
}

void AnimationBezierTrackEdit::_draw_handle_icon(const DrawContext &in_ctx, Rect2 &out_rect, const Vector2 &in_center) {
	const bool in_view = in_center.x >= in_ctx.limit && in_center.x <= in_ctx.right_limit;
	if (!in_view) {
		return;
	}

	out_rect.position = (in_center - bezier_handle_icon->get_size() / 2.0).floor();
	out_rect.size = bezier_handle_icon->get_size();
	draw_texture(bezier_handle_icon, out_rect.position);
	out_rect = out_rect.grow(out_rect.size.width * 0.5);
}

void AnimationBezierTrackEdit::_move_selected_track_points_first() {
	// The points of the edited track come first so they win a click, and their order is reversed.
	Vector<EditPoint> reordered;
	for (int i = edit_points.size() - 1; i >= 0; i--) {
		if (edit_points[i].track == selected_track) {
			reordered.push_back(edit_points[i]);
		}
	}
	for (const EditPoint &point : edit_points) {
		if (point.track != selected_track) {
			reordered.push_back(point);
		}
	}
	edit_points = reordered;
}
