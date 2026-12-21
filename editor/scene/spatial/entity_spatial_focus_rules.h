/**************************************************************************/
/*  entity_spatial_focus_rules.h                                          */

#pragma once

#include "core/math/aabb.h"
#include "core/math/vector3.h"

// The maths that frames the selection in a 3D viewport. Nothing here reads the scene.
namespace EntityFocusRules {

// The centre of a set of points. A point that is not finite is skipped so one bad node cannot send the camera away.
class PointAverage {
	Vector3 sum;
	int count = 0;

public:
	void add(const Vector3 &in_point);
	[[nodiscard]] Vector3 get_center() const;
};

// The box that holds the nodes to frame. The first item sets the box and later ones grow it.
class FocusBounds {
	AABB box;
	bool valid = false;

public:
	void add_box(const AABB &in_global_box);
	void add_point(const Vector3 &in_point);
	[[nodiscard]] bool is_valid() const { return valid; }
	[[nodiscard]] const AABB &get_box() const { return box; }
};

// How far the camera backs off to see the whole box, with 20 percent to spare. The fov is in degrees.
[[nodiscard]] float get_focus_distance(const AABB &in_box, float in_fov_degrees, float in_znear, float in_zfar);

} //namespace EntityFocusRules
