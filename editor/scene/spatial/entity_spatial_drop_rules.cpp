/**************************************************************************/
/*  entity_spatial_drop_rules.cpp                                         */

#include "editor/scene/spatial/entity_spatial_drop_rules.h"

#include "core/math/plane.h"

namespace EntityDropRules {

namespace {

constexpr float MAX_GROUND_DISTANCE = 50.0;
constexpr float FALLBACK_DISTANCE = 5.0;

Vector3 remove_component_along(const Vector3 &in_vector, const Vector3 &in_axis) {
	return in_vector - in_vector.project(in_axis);
}

} //namespace

Basis get_surface_basis(const Vector3 &in_normal) {
	// Gram-Schmidt. The Z axis steps in when the normal is parallel to the up direction.
	Vector3 y_axis = remove_component_along(Vector3(0, 1, 0), in_normal);
	if (y_axis.is_zero_approx()) {
		y_axis = remove_component_along(Vector3(0, 0, 1), in_normal);
	}
	y_axis = y_axis.normalized();
	return Basis(in_normal, y_axis, in_normal.cross(y_axis));
}

Vector3 get_air_position(const AirParams &in_params) {
	Vector3 intersection;
	Plane plane(Vector3(0, 1, 0));
	if (plane.intersects_ray(in_params.ray_origin, in_params.ray_direction, &intersection)) {
		if (in_params.orthogonal || in_params.ray_origin.distance_to(intersection) <= MAX_GROUND_DISTANCE) {
			return intersection;
		}
	}

	if (in_params.orthogonal) {
		const Vector3 behind_cursor = in_params.cursor_position - in_params.ray_direction * (in_params.cursor_distance - FALLBACK_DISTANCE);
		plane = Plane(in_params.ray_direction, behind_cursor);
	} else {
		plane = Plane(in_params.ray_direction, in_params.ray_origin + in_params.ray_direction * FALLBACK_DISTANCE);
	}
	if (plane.intersects_ray(in_params.ray_origin, in_params.ray_direction, &intersection)) {
		return intersection;
	}

	// A ray parallel to the plane. This should not happen with a camera ray.
	return in_params.ray_origin + in_params.ray_direction * FALLBACK_DISTANCE;
}

Transform3D get_child_placement(const Transform3D &in_parent_global, const Transform3D &in_local, const Vector3 &in_drop_position, bool in_top_level) {
	Transform3D placed = in_local;
	if (in_top_level) {
		placed.origin += in_drop_position;
		return placed;
	}

	const Transform3D to_parent = in_parent_global.affine_inverse();
	placed.origin = to_parent.xform(in_drop_position + in_local.origin);
	placed.basis = to_parent.basis * in_local.basis;
	return placed;
}

ParentChoice choose_parent(bool in_alt, bool in_shift, bool in_selected_is_root) {
	if (in_alt) {
		return ParentChoice::ROOT;
	}
	if (in_shift) {
		return ParentChoice::SELECTED;
	}
	return in_selected_is_root ? ParentChoice::ROOT : ParentChoice::SELECTED_PARENT;
}

} //namespace EntityDropRules
