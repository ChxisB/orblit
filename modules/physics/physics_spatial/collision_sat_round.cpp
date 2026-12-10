/**************************************************************************/
/*  collision_sat_round.cpp                                               */

#include "collision_sat_pairs.h"

// Spheres and capsules touch at a distance from a point or a segment, so no axis search is needed.

static void _touch_spheres(const SatPair &in_pair, SatSphere in_a, SatSphere in_b) {
	if (in_pair.has_margin()) {
		in_a.radius += in_pair.margin_a;
		in_b.radius += in_pair.margin_b;
	}
	Vector3 b_to_a = in_a.center - in_b.center;
	const real_t distance = b_to_a.length();
	const real_t overlap = in_a.radius + in_b.radius - distance;
	if (overlap < 0) {
		return;
	}

	SatContactSink &sink = *in_pair.sink;
	sink.touching = true;
	if (!sink.report) {
		return;
	}
	if (distance < CMP_EPSILON) {
		b_to_a = Vector3(0, 1, 0);
	} else {
		b_to_a /= distance;
	}

	// Start on the smaller sphere and step across by the overlap, so a huge sphere costs no precision.
	if (in_a.radius < in_b.radius) {
		const Vector3 on_a = in_a.center - b_to_a * in_a.radius;
		sink.emit(on_a, on_a + b_to_a * overlap, b_to_a);
	} else {
		const Vector3 on_b = in_b.center + b_to_a * in_b.radius;
		sink.emit(on_b - b_to_a * overlap, on_b, b_to_a);
	}
}

void sat_collide_sphere_sphere(const SatPair &in_pair) {
	const OrblitSphereShape3D &a = *static_cast<const OrblitSphereShape3D *>(in_pair.shape_a);
	const OrblitSphereShape3D &b = *static_cast<const OrblitSphereShape3D *>(in_pair.shape_b);
	_touch_spheres(in_pair,
			{ in_pair.xform_a->origin, a.get_radius() * sat_get_scale(*in_pair.xform_a) },
			{ in_pair.xform_b->origin, b.get_radius() * sat_get_scale(*in_pair.xform_b) });
}

void sat_collide_sphere_box(const SatPair &in_pair) {
	const OrblitSphereShape3D &sphere = *static_cast<const OrblitSphereShape3D *>(in_pair.shape_a);
	const OrblitBoxShape3D &box = *static_cast<const OrblitBoxShape3D *>(in_pair.shape_b);
	const Transform3D &box_xform = *in_pair.xform_b;

	const Vector3 local = box_xform.affine_inverse().xform(in_pair.xform_a->origin);
	const Vector3 half = box.get_half_extents();
	const Vector3 clamped(MIN(MAX(local.x, -half.x), half.x), MIN(MAX(local.y, -half.y), half.y), MIN(MAX(local.z, -half.z), half.z));

	const real_t radius = sphere.get_radius() * sat_get_scale(*in_pair.xform_a);
	sat_touch_sphere_point(in_pair, { in_pair.xform_a->origin, radius }, box_xform.xform(clamped));
}

void sat_collide_sphere_capsule(const SatPair &in_pair) {
	const OrblitSphereShape3D &sphere = *static_cast<const OrblitSphereShape3D *>(in_pair.shape_a);
	const OrblitCapsuleShape3D &capsule = *static_cast<const OrblitCapsuleShape3D *>(in_pair.shape_b);
	const Vector3 &center = in_pair.xform_a->origin;
	const Vector3 &middle = in_pair.xform_b->origin;
	const Vector3 spine = sat_get_capsule_spine(capsule, *in_pair.xform_b);
	const Vector3 nearest = Geometry3D::get_closest_point_to_segment(center, middle + spine, middle - spine);
	_touch_spheres(in_pair,
			{ center, sphere.get_radius() * sat_get_scale(*in_pair.xform_a) },
			{ nearest, capsule.get_radius() * sat_get_scale(*in_pair.xform_b) });
}

void sat_collide_capsule_capsule(const SatPair &in_pair) {
	const OrblitCapsuleShape3D &a = *static_cast<const OrblitCapsuleShape3D *>(in_pair.shape_a);
	const OrblitCapsuleShape3D &b = *static_cast<const OrblitCapsuleShape3D *>(in_pair.shape_b);
	const Vector3 &middle_a = in_pair.xform_a->origin;
	const Vector3 &middle_b = in_pair.xform_b->origin;
	const Vector3 spine_a = sat_get_capsule_spine(a, *in_pair.xform_a);
	const Vector3 spine_b = sat_get_capsule_spine(b, *in_pair.xform_b);

	Vector3 nearest_a;
	Vector3 nearest_b;
	Geometry3D::get_closest_points_between_segments(middle_a + spine_a, middle_a - spine_a, middle_b + spine_b, middle_b - spine_b, nearest_a, nearest_b);
	_touch_spheres(in_pair,
			{ nearest_a, a.get_radius() * sat_get_scale(*in_pair.xform_a) },
			{ nearest_b, b.get_radius() * sat_get_scale(*in_pair.xform_b) });
}
