/**************************************************************************/
/*  entity_spatial_gizmo_picking.cpp                                      */

#include "entity_spatial_gizmo_picking.h"

#include "core/math/geometry_spatial.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"

namespace EntityGizmoPicking {

namespace {

using namespace Entity3DEditorConstants;

constexpr real_t HANDLE_MARGIN = 1.5;

Vector3 get_axis_direction(const Transform3D &in_transform, int in_axis) {
	return in_transform.basis.get_column(in_axis).normalized();
}

// The ring that an axis rotates in is the circle where the sphere of the gizmo meets the plane of the axis.
bool is_on_ring(real_t in_distance, real_t in_scale) {
	return in_distance > in_scale * (GIZMO_CIRCLE_SIZE - GIZMO_RING_HALF_WIDTH) && in_distance < in_scale * (GIZMO_CIRCLE_SIZE + GIZMO_RING_HALF_WIDTH);
}

// A ray that passes close to the sphere of the gizmo, on the side that faces the camera, hits the ring
// of the axis that the hit point is nearest to.
int pick_axis_on_sphere(const GizmoFrame &in_frame, const PickRay &in_ray, const Vector3 &in_camera_normal) {
	const Transform3D &frame = in_frame.transform;
	const real_t ray_length = frame.origin.distance_to(in_ray.origin) + (GIZMO_CIRCLE_SIZE * in_frame.scale) * 4.0f;

	Vector3 hit_position;
	Vector3 hit_normal;
	if (!Geometry3D::segment_intersects_sphere(in_ray.origin, in_ray.origin + in_ray.direction * ray_length, frame.origin, in_frame.scale * GIZMO_CIRCLE_SIZE, &hit_position, &hit_normal)) {
		return -1;
	}
	if (!(hit_normal.dot(in_camera_normal) < 0.05)) {
		return -1;
	}

	const Vector3 local_hit = frame.xform_inv(hit_position).abs();
	const int nearest_axis = local_hit.min_axis_index();
	return local_hit[nearest_axis] < in_frame.scale * GIZMO_RING_HALF_WIDTH ? nearest_axis : -1;
}

// With no sphere hit, the rings are tested by their flat circles. The nearest one along the ray wins.
int pick_axis_on_planes(const GizmoFrame &in_frame, const PickRay &in_ray, const Vector3 &in_camera_normal) {
	const Transform3D &frame = in_frame.transform;

	int picked = -1;
	float nearest = 1e20;
	for (int axis = 0; axis < 3; axis++) {
		const Plane ring_plane(get_axis_direction(frame, axis), frame.origin);
		Vector3 point;
		if (!ring_plane.intersects_ray(in_ray.origin, in_ray.direction, &point)) {
			continue;
		}

		const Vector3 outward = (point - frame.origin).normalized();
		if (!(in_camera_normal.dot(outward) <= 0.005) || !is_on_ring(point.distance_to(frame.origin), in_frame.scale)) {
			continue;
		}

		const real_t distance = in_ray.origin.distance_to(point);
		if (distance < nearest) {
			nearest = distance;
			picked = axis;
		}
	}
	return picked;
}

} //namespace

void collect_arrow_candidates(const GizmoFrame &in_frame, const PickRay &in_ray, const ArrowLayout &in_layout, Vector<GrabCandidate> &out_candidates) {
	for (int axis = 0; axis < 3; axis++) {
		GrabCandidate candidate;
		candidate.axis = axis;
		candidate.center = in_frame.transform.origin + get_axis_direction(in_frame.transform, axis) * in_frame.scale * (in_layout.offset + in_layout.size * 0.5);
		candidate.radius = in_frame.scale * in_layout.size * 0.5 * HANDLE_MARGIN;

		if (Geometry3D::segment_intersects_sphere(in_ray.origin, in_ray.origin + in_ray.direction * MAX_Z, candidate.center, candidate.radius, &candidate.hit)) {
			out_candidates.push_back(candidate);
		}
	}
}

void collect_plane_candidates(const GizmoFrame &in_frame, const PickRay &in_ray, const Vector3 &in_camera_position, bool in_orthogonal, Vector<GrabCandidate> &out_candidates) {
	Transform3D flipped = in_frame.transform;
	if (!in_orthogonal) {
		const Vector3 to_gizmo = in_camera_position.direction_to(flipped.origin);
		for (int axis = 0; axis < 3; axis++) {
			// An axis that points away from the camera has its plane mirrored to the near side.
			const bool points_away = get_axis_direction(flipped, axis).dot(to_gizmo) > CMP_EPSILON;
			flipped.basis.set_column(axis, (points_away ? -1 : 1) * flipped.basis.get_column(axis));
		}
	}

	for (int axis = 0; axis < 3; axis++) {
		const Vector3 first = get_axis_direction(flipped, (axis + 1) % 3);
		const Vector3 second = get_axis_direction(flipped, (axis + 2) % 3);

		GrabCandidate candidate;
		candidate.axis = axis;
		candidate.is_plane = true;
		candidate.center = flipped.origin + (first + second) * in_frame.scale * (GIZMO_PLANE_DST + GIZMO_PLANE_SIZE * 0.5);
		candidate.radius = in_frame.scale * GIZMO_PLANE_SIZE * 0.5 * HANDLE_MARGIN;

		// The margin makes the plane easy to click, even a little outside its square.
		const Plane handle_plane(get_axis_direction(flipped, axis), flipped.origin);
		if (handle_plane.intersects_ray(in_ray.origin, in_ray.direction, &candidate.hit) && candidate.hit.distance_to(candidate.center) < candidate.radius) {
			out_candidates.push_back(candidate);
		}
	}
}

RotationPick pick_rotation_handle(const GizmoFrame &in_frame, const PickRay &in_ray, const RotationOptions &in_options) {
	RotationPick pick;

	int axis = pick_axis_on_sphere(in_frame, in_ray, in_options.camera_normal);
	if (axis == -1) {
		axis = pick_axis_on_planes(in_frame, in_ray, in_options.camera_normal);
	}
	if (axis != -1) {
		pick.kind = RotationPick::Kind::AXIS;
		pick.axis = axis;
		return pick;
	}

	const Vector3 to_center = in_frame.transform.origin - in_ray.origin;
	const real_t along_ray = to_center.dot(in_ray.direction);
	const real_t miss_distance = (in_ray.origin + in_ray.direction * along_ray).distance_to(in_frame.transform.origin);
	if (!(along_ray > 0)) {
		return pick;
	}

	const real_t ring_radius = in_frame.scale * in_options.view_ring_scale;
	if (Math::abs(miss_distance - ring_radius) < in_frame.scale * GIZMO_RING_HALF_WIDTH) {
		pick.kind = RotationPick::Kind::VIEW_RING;
	} else if (in_options.trackball_enabled && miss_distance < in_frame.scale * (GIZMO_CIRCLE_SIZE - GIZMO_RING_HALF_WIDTH)) {
		pick.kind = RotationPick::Kind::TRACKBALL;
	}
	return pick;
}

} //namespace EntityGizmoPicking
