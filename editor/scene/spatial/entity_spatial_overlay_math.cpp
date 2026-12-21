/**************************************************************************/
/*  entity_spatial_overlay_math.cpp                                       */

#include "editor/scene/spatial/entity_spatial_overlay_math.h"

#include "core/math/math_funcs.h"

namespace EntityOverlayMath {

namespace {

constexpr int ARC_SEGMENTS = 64;
constexpr int MIN_FAN_SEGMENTS = 8;

} //namespace

DisplayAngle get_display_angle(float in_rotation_angle) {
	DisplayAngle display;
	display.angle = in_rotation_angle;
	display.abs_angle = Math::abs(in_rotation_angle);
	if (display.abs_angle > Math::TAU) {
		float remainder = Math::fmod((double)display.abs_angle, Math::TAU);
		remainder = remainder < 0.01 ? Math::TAU : remainder;
		display.angle = SIGN(in_rotation_angle) * remainder;
		display.abs_angle = remainder;
	}
	return display;
}

int get_fan_segment_count(float in_abs_angle) {
	const int wanted = MAX(MIN_FAN_SEGMENTS, int(in_abs_angle / (Math::TAU / ARC_SEGMENTS) * ARC_SEGMENTS));
	return MIN(wanted, ARC_SEGMENTS);
}

ArcFrame get_arc_frame(const Vector3 &in_axis, const Vector3 &in_initial_click) {
	ArcFrame frame;
	frame.right = in_initial_click - in_axis * in_axis.dot(in_initial_click);
	frame.right.normalize();
	frame.forward = in_axis.cross(frame.right);
	return frame;
}

Vector3 get_ring_point(const Vector3 &in_center, real_t in_extent, const ArcFrame &in_frame, float in_angle) {
	return in_center + in_extent * (in_frame.right * Math::cos(in_angle) + in_frame.forward * Math::sin(in_angle));
}

real_t get_log_bar_position(real_t in_value, real_t in_min, real_t in_range_length) {
	return 1.0 - Math::log1p(in_value - in_min) / Math::log1p(in_range_length);
}

Rect2 get_preview_frame(const Size2 &in_viewport_size, real_t in_aspect, bool in_keep_width) {
	Rect2 frame;
	if (in_keep_width) {
		frame.size = Size2(in_viewport_size.width, in_viewport_size.width / in_aspect);
		frame.position.x = 0;
		frame.position.y = (in_viewport_size.height - frame.size.y) * 0.5;
	} else {
		frame.size = Size2(in_viewport_size.height * in_aspect, in_viewport_size.height);
		frame.position.y = 0;
		frame.position.x = (in_viewport_size.width - frame.size.x) * 0.5;
	}
	return Rect2(Vector2(), in_viewport_size).intersection(frame);
}

} //namespace EntityOverlayMath
