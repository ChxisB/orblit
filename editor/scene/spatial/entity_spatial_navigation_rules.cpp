/**************************************************************************/
/*  entity_spatial_navigation_rules.cpp                                   */

#include "entity_spatial_navigation_rules.h"

#include "core/math/math_funcs.h"

namespace EntityNavigationRules {

namespace {

constexpr double MAX_STICK_FACTOR = 3.0;
constexpr double MIN_AXIS_ALPHA = 0.35;

// The pad width is divided by this much before it scales the stick. Moving needs the most travel.
double get_travel_scale(View3DController::NavigationMode in_mode) {
	switch (in_mode) {
		case View3DController::NAV_MODE_MOVE:
			return 100.0;
		case View3DController::NAV_MODE_LOOK:
			return 2.5;
		default:
			return 1.0;
	}
}

struct FartherFirst {
	bool operator()(const AxisPoint &in_left, const AxisPoint &in_right) const {
		return in_left.z_axis < in_right.z_axis;
	}
};

AxisPoint make_point(int in_axis, const Vector2 &in_screen_point, float in_depth, bool in_positive) {
	AxisPoint point;
	point.axis = in_axis;
	point.screen_point = in_screen_point;
	point.z_axis = in_depth;
	point.is_positive = in_positive;
	return point;
}

} //namespace

real_t get_stick_speed_factor(View3DController::NavigationMode in_mode, real_t in_stick_length, real_t in_pad_width) {
	const double travel = in_pad_width * get_travel_scale(in_mode);
	return MIN(in_stick_length / travel, MAX_STICK_FACTOR);
}

Vector<AxisPoint> get_axis_points(const Basis &in_camera_basis, const Vector2 &in_center, real_t in_radius) {
	Vector<AxisPoint> points;
	for (int i = 0; i < 3; i++) {
		const Vector3 column = in_camera_basis.get_column(i);
		const Vector2 offset = Vector2(column.x, -column.y) * in_radius;

		if (Math::abs(column.z) < 1.0) {
			points.push_back(make_point(i, in_center + offset, column.z, true));
			points.push_back(make_point(i + 3, in_center - offset, -column.z, false));
			continue;
		}

		// The axis points at the camera or away from it. Its end is drawn the other way round, so that the
		// near end shows as the one that faces the viewer.
		points.push_back(make_point(i + (column.z <= 0 ? 0 : 3), in_center, 1.0, column.z > 0));
	}

	points.sort_custom<FartherFirst>();
	return points;
}

AxisPalette get_axis_palette(const Color &in_base, bool in_focused, bool in_positive, double in_depth) {
	AxisPalette palette;
	if (in_focused) {
		palette.fill = Color(in_base.lightened(0.25), 1.0);
		palette.label = Color(1.0, 1.0, 1.0, 1.0);
		return palette;
	}

	const double alpha = Math::remap((in_depth + 1.0) / 2.0, 0, 0.5, MIN_AXIS_ALPHA, 1.0);
	palette.fill = Color(in_base, alpha);
	palette.label = in_positive ? Color(0.0, 0.0, 0.0, alpha * 0.6) : Color(in_base, 0);
	return palette;
}

String get_axis_label(int in_axis, bool in_positive) {
	static const char *const NAMES[] = { "X", "Y", "Z" };
	const String name = NAMES[in_axis % 3];
	return in_positive ? name : "-" + name;
}

} //namespace EntityNavigationRules
