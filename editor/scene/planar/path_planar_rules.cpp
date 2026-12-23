/**************************************************************************/
/*  path_planar_rules.cpp                                                 */

#include "path_planar_rules.h"

namespace path_planar_rules {

Vector2 mirrored_handle(const Vector2 &p_handle, bool p_same_length, float p_own_length) {
	return p_same_length ? -p_handle : -p_handle.normalized() * p_own_length;
}

int segment_at_offset(const Ref<Curve2D> &p_curve, float p_offset) {
	const int count = p_curve->get_point_count();
	int found = count - 2;
	// Finding an offset is a search over the baked curve, so each point is
	// looked up once.
	float from = count > 1 ? p_curve->get_closest_offset(p_curve->get_point_position(0)) : 0.0f;
	for (int i = 0; i < count - 1; i++) {
		const float to = p_curve->get_closest_offset(p_curve->get_point_position(i + 1));
		if (p_offset >= from && p_offset <= to) {
			found = i;
		}
		from = to;
	}
	return found;
}

bool is_near_handle(const Ref<Curve2D> &p_curve, const Transform2D &p_to_screen, const Vector2 &p_screen, real_t p_radius) {
	const auto is_near = [&](const Vector2 &p_at) {
		return p_to_screen.xform(p_at).distance_to(p_screen) <= p_radius;
	};
	for (int i = 0; i < p_curve->get_point_count(); i++) {
		const Vector2 position = p_curve->get_point_position(i);
		if (is_near(position) || is_near(position + p_curve->get_point_in(i)) || is_near(position + p_curve->get_point_out(i))) {
			return true;
		}
	}
	return false;
}

bool leans_toward(const Vector2 &p_drag, const Vector2 &p_first, const Vector2 &p_second) {
	return Math::abs(p_drag.angle_to(p_first)) < Math::abs(p_drag.angle_to(p_second));
}

} // namespace path_planar_rules
