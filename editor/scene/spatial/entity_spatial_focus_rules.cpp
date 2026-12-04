/**************************************************************************/
/*  entity_spatial_focus_rules.cpp                                        */

#include "editor/scene/spatial/entity_spatial_focus_rules.h"

#include "core/math/math_funcs.h"

namespace EntityFocusRules {

void PointAverage::add(const Vector3 &in_point) {
	if (in_point.is_finite()) {
		sum += in_point;
		count++;
	}
}

Vector3 PointAverage::get_center() const {
	return count > 1 ? sum / count : sum;
}

void FocusBounds::add_box(const AABB &in_global_box) {
	box = valid ? box.merge(in_global_box) : in_global_box;
	valid = true;
}

void FocusBounds::add_point(const Vector3 &in_point) {
	if (valid) {
		box.expand_to(in_point);
	} else {
		box = AABB(in_point, Vector3());
		valid = true;
	}
}

float get_focus_distance(const AABB &in_box, float in_fov_degrees, float in_znear, float in_zfar) {
	const float radius = in_box.get_size().length() * 0.5f;
	const float half_fov = Math::deg_to_rad(in_fov_degrees) * 0.5f;
	const float distance = radius / Math::tan(half_fov) * 1.2f;
	return CLAMP(distance, in_znear * 2.0f, in_zfar * 0.8f);
}

} //namespace EntityFocusRules
