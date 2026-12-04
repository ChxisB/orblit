/**************************************************************************/
/*  animation_bezier_rules.cpp                                            */

#include "animation_bezier_rules.h"

#include "core/math/math_funcs.h"
#include "core/math/transform_planar.h"

namespace AnimationBezierRules {

double CurveView::get_x(double in_time) const {
	return (in_time - scroll) * scale + name_limit;
}

double CurveView::get_time(float in_x) const {
	return ((in_x - name_limit) / scale) + scroll;
}

float CurveView::get_y(float in_value) const {
	const float centered = (in_value - v_scroll) / v_zoom;
	return (height / 2.0) - centered;
}

float CurveView::get_value(float in_y) const {
	return (height / 2.0 - in_y) * v_zoom + v_scroll;
}

SelectionTransform SelectionTransform::moved(const Vector2 &in_offset) {
	SelectionTransform result;
	result.kind = Kind::MOVE;
	result.move_offset = in_offset;
	return result;
}

SelectionTransform SelectionTransform::scaled(const Vector2 &in_offset, const Vector2 &in_pivot, const Vector2 &in_scale) {
	SelectionTransform result;
	result.kind = Kind::SCALE;
	result.scale_offset = in_offset;
	result.scale_pivot = in_pivot;
	result.scale = in_scale;
	return result;
}

real_t SelectionTransform::map_time(double in_time) const {
	switch (kind) {
		case Kind::MOVE:
			return in_time + move_offset.x;
		case Kind::SCALE: {
			const real_t time = in_time;
			return time + (-scale_offset.x + (time - scale_pivot.x) * (scale.x - 1));
		}
		case Kind::NONE:
			break;
	}
	return in_time;
}

real_t SelectionTransform::map_value(real_t in_value) const {
	switch (kind) {
		case Kind::MOVE:
			return in_value + move_offset.y;
		case Kind::SCALE:
			return in_value + (-scale_offset.y + (in_value - scale_pivot.y) * (scale.y - 1));
		case Kind::NONE:
			break;
	}
	return in_value;
}

Segment clip_segment(const Vector2 &in_from, const Vector2 &in_to, int in_left, int in_right) {
	Segment cut;
	cut.from = in_from;
	cut.to = in_to;

	if (in_from == in_to) {
		return cut;
	}
	// The cut below assumes the line runs left to right.
	if (cut.to.x < cut.from.x) {
		SWAP(cut.to, cut.from);
	}
	if (cut.to.x < in_left || cut.from.x > in_right) {
		return cut;
	}

	if (cut.to.x > in_right) {
		const float along = (in_right - cut.from.x) / (cut.to.x - cut.from.x);
		cut.to = cut.from.lerp(cut.to, along);
	}
	if (cut.from.x < in_left) {
		const float along = (in_left - cut.from.x) / (cut.to.x - cut.from.x);
		cut.from = cut.from.lerp(cut.to, along);
	}
	cut.visible = true;
	return cut;
}

float get_segment_height(const Vector2 &in_start, const Vector2 &in_out_control, const Vector2 &in_in_control, const Vector2 &in_end, float in_time) {
	float low = 0;
	float high = 1;
	for (int step = 0; step < 10; step++) {
		const float middle = (low + high) / 2.0;
		const Vector2 sample = in_start.bezier_interpolate(in_out_control, in_in_control, in_end, middle);
		if (sample.x < in_time) {
			low = middle;
		} else {
			high = middle;
		}
	}

	const Vector2 below = in_start.bezier_interpolate(in_out_control, in_in_control, in_end, low);
	const Vector2 above = in_start.bezier_interpolate(in_out_control, in_in_control, in_end, high);
	const float blend = (in_time - below.x) / (above.x - below.x);
	return below.lerp(above, blend).y;
}

GuideSpacing get_guide_spacing(float in_min_left_scale, float in_v_zoom) {
	GuideSpacing spacing;
	const float wanted = (in_min_left_scale * 2) * in_v_zoom;
	// Steps are 5 times a power of ten, so the labels stay short.
	spacing.step = Math::pow(10.0, Math::round(Math::log(wanted / 5.0) / Math::log(10.0))) * 5.0;
	spacing.scale = Math::snapped(wanted, spacing.step);

	while (spacing.scale / in_v_zoom < in_min_left_scale * 2) {
		spacing.scale += spacing.step;
	}
	return spacing;
}

float get_track_hue(const String &in_subpath) {
	if (in_subpath.ends_with(":x")) {
		return 0;
	}
	if (in_subpath.ends_with(":y")) {
		return 0.33f;
	}
	if (in_subpath.ends_with(":z")) {
		return 0.66f;
	}

	uint32_t mixed = in_subpath.hash();
	for (int pass = 0; pass < 2; pass++) {
		mixed = ((mixed >> 16) ^ mixed) * 0x45d9f3b;
	}
	mixed = (mixed >> 16) ^ mixed;
	return (mixed % 65535) / 65536.0;
}

CursorKind get_scaling_cursor(const Vector2i &in_sides) {
	const bool same_sign = in_sides == Vector2i(1, 1) || in_sides == Vector2i(-1, -1);
	const bool opposite_sign = in_sides == Vector2i(1, -1) || in_sides == Vector2i(-1, 1);
	if (same_sign) {
		return CursorKind::FDIAG;
	}
	if (opposite_sign) {
		return CursorKind::BDIAG;
	}
	if (Math::abs(in_sides.x) == 1) {
		return CursorKind::HORIZONTAL;
	}
	if (Math::abs(in_sides.y) == 1) {
		return CursorKind::VERTICAL;
	}
	return CursorKind::NONE;
}

CursorKind get_hover_cursor(const Vector2i &in_rel_pos, const Size2 &in_box_size) {
	const bool left = in_rel_pos.x < 0;
	const bool right = in_rel_pos.x > in_box_size.width;
	const bool top = in_rel_pos.y < 0;
	const bool bottom = in_rel_pos.y > in_box_size.height;

	if ((left && top) || (right && bottom)) {
		return CursorKind::FDIAG;
	}
	if ((left && bottom) || (right && top)) {
		return CursorKind::BDIAG;
	}
	if (left || right) {
		return CursorKind::HORIZONTAL;
	}
	if (top || bottom) {
		return CursorKind::VERTICAL;
	}
	return CursorKind::MOVE;
}

Vector2i get_grabbed_sides(const Vector2i &in_rel_pos, const Size2 &in_box_size) {
	Vector2i sides;
	if (in_box_size.width > CMP_EPSILON) {
		sides.x = in_rel_pos.x <= 0 ? -1 : (in_rel_pos.x >= in_box_size.width ? 1 : 0);
	}
	if (in_box_size.height > CMP_EPSILON) {
		sides.y = in_rel_pos.y <= 0 ? -1 : (in_rel_pos.y >= in_box_size.height ? 1 : 0);
	}
	return sides;
}

// The edge that stays put while a side is dragged. A negative scale has turned the box inside out.
static float get_fixed_edge(float in_box_start, float in_box_size, float in_scale, int in_side) {
	const bool start_is_fixed = (in_side > 0) == (in_scale >= 0);
	return start_is_fixed ? in_box_start : in_box_start + in_box_size;
}

float pull_pointer_inside(float in_pointer, float in_box_start, float in_box_size, float in_scale, int in_side, int in_handle_length) {
	const float fixed_edge = get_fixed_edge(in_box_start, in_box_size, in_scale, in_side);
	const int adjust = Math::round(in_side * (in_pointer - fixed_edge));
	return in_pointer - MIN(Math::abs(adjust), in_handle_length) * in_side * SIGN(adjust);
}

float get_scaled_extent(float in_pointer, float in_box_start, float in_box_size, float in_scale, int in_side) {
	const float fixed_edge = get_fixed_edge(in_box_start, in_box_size, in_scale, in_side);
	const bool grows_away = (in_side > 0) == (in_scale >= 0);
	return grows_away ? in_pointer - fixed_edge : fixed_edge - in_pointer;
}

float get_next_scale(float in_scale, float in_extent, float in_box_size) {
	const float next = in_scale * (in_extent / in_box_size);
	return next == 0 ? CMP_EPSILON : next;
}

float get_time_shift(float in_pivot, float in_snapped_time, float in_delta, float in_current_shift) {
	const bool running = Math::abs(in_current_shift) > CMP_EPSILON;
	const bool moved_later = in_snapped_time > in_pivot && in_delta > CMP_EPSILON;
	const bool moved_earlier = in_snapped_time < in_pivot && in_delta < -CMP_EPSILON;
	return (running || moved_later || moved_earlier) ? in_snapped_time - in_pivot : 0.0;
}

Point2 lock_to_dominant_axis(const Point2 &in_pos, const Point2 &in_origin) {
	Point2 locked = in_pos;
	if (Math::abs(in_pos.x - in_origin.x) > Math::abs(in_pos.y - in_origin.y)) {
		locked.y = in_origin.y;
	} else {
		locked.x = in_origin.x;
	}
	return locked;
}

Vector2 get_counter_handle(const Vector2 &in_moved, const Vector2 &in_other, Animation::HandleMode in_mode, real_t in_ratio) {
	if (in_mode == Animation::HANDLE_MODE_MIRRORED) {
		return -in_moved;
	}
	if (in_mode != Animation::HANDLE_MODE_BALANCED) {
		return in_other;
	}

	// Lengths only compare when both axes are in the same unit, so the value axis is stretched to pixels.
	Transform2D to_pixels;
	to_pixels.set_scale(Vector2(1.0, 1.0 / in_ratio));
	const Vector2 other_in_pixels = to_pixels.xform(in_other);
	const Vector2 moved_in_pixels = to_pixels.xform(in_moved);
	return to_pixels.affine_inverse().xform(-moved_in_pixels.normalized() * other_in_pixels.length());
}

HashSet<int> get_indices_after_removal(const HashSet<int> &in_indices, int in_removed) {
	HashSet<int> result;
	for (const int &index : in_indices) {
		if (index != in_removed) {
			result.insert(index > in_removed ? index - 1 : index);
		}
	}
	return result;
}

VerticalFit get_vertical_fit(real_t in_min, real_t in_max, float in_view_height) {
	VerticalFit fit;
	const real_t span = in_max - in_min;
	if (span <= CMP_EPSILON) {
		fit.scroll = in_max;
		return fit;
	}

	fit.scroll = (in_max + in_min) / 2.0;
	fit.changes_zoom = true;
	fit.zoom = span / (in_view_height * 0.9);
	return fit;
}

FocusRange get_focus_range(real_t in_min_time, real_t in_max_time, float in_width) {
	const float padding = in_width * 0.1;
	const float desired_scale = (in_width - padding / 2.0) / (in_max_time - in_min_time);

	FocusRange range;
	range.start_time = MAX(0, in_min_time - (padding / 2.0) / desired_scale);

	float step = Math::pow(100 / desired_scale, 0.125f);
	if (step < 1) {
		step = 1 - (Math::pow(desired_scale / 100, 0.125f) - 1);
	}
	range.zoom_step = step;
	return range;
}

void KeyExtents::include_value(real_t in_value) {
	min_value = MIN(in_value, min_value);
	max_value = MAX(in_value, max_value);
}

void KeyExtents::include(real_t in_time, real_t in_value) {
	min_time = MIN(in_time, min_time);
	max_time = MAX(in_time, max_time);
	include_value(in_value);
}

} //namespace AnimationBezierRules
