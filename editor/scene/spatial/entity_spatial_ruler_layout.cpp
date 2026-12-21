/**************************************************************************/
/*  entity_spatial_ruler_layout.cpp                                       */

#include "editor/scene/spatial/entity_spatial_ruler_layout.h"

namespace EntityRulerLayout {

Vector3 get_component_delta(const Vector3 &in_start, const Vector3 &in_end) {
	Vector3 delta = (in_end - in_start).abs();
	for (int axis = 0; axis < 3; axis++) {
		if (delta[axis] < COMPONENT_THRESHOLD) {
			delta[axis] = 0.0;
		}
	}
	return delta;
}

int count_active_axes(const Vector3 &in_delta) {
	return (in_delta.x > 0.0) + (in_delta.y > 0.0) + (in_delta.z > 0.0);
}

Elbow get_elbow(const Vector3 &in_delta, const Vector3 &in_start, const Vector3 &in_end) {
	const bool has_x = in_delta.x > 0.0;
	const bool has_y = in_delta.y > 0.0;
	const bool has_z = in_delta.z > 0.0;
	const Vector3 along_x(in_end.x, in_start.y, in_start.z);

	Elbow elbow;
	if (has_x && has_y && !has_z) {
		elbow = { along_x, Axis::X, Axis::Y };
	} else if (has_x && has_z && !has_y) {
		elbow = { along_x, Axis::X, Axis::Z };
	} else if (has_y && has_z && !has_x) {
		elbow = { Vector3(in_start.x, in_start.y, in_end.z), Axis::Z, Axis::Y };
	} else if (has_x && has_y && has_z) {
		elbow = { along_x, Axis::X, Axis::Y };
	} else {
		elbow = { in_end, Axis::X, Axis::X };
	}
	return elbow;
}

LabelPlan get_label_plan(const Vector3 &in_delta, const Vector3 &in_start, const Vector3 &in_end) {
	LabelPlan plan;
	const Vector3 center = (in_start + in_end) / 2;
	const int active_axes = count_active_axes(in_delta);

	if (active_axes >= 2) {
		const Elbow elbow = get_elbow(in_delta, in_start, in_end);
		plan.slots[0] = { true, elbow.first, (in_start + elbow.corner) / 2 };
		plan.slots[1] = { true, elbow.second, (elbow.corner + in_end) / 2 };
		if (active_axes == 3) {
			plan.slots[2] = { true, Axis::Z, center + Vector3(0, 0, -0.5) };
		}
	} else if (active_axes == 1) {
		const Axis only = in_delta.x > 0.0 ? Axis::X : (in_delta.y > 0.0 ? Axis::Y : Axis::Z);
		plan.slots[0] = { true, only, center };
	}
	return plan;
}

} //namespace EntityRulerLayout
