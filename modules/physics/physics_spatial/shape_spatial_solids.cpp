/**************************************************************************/
/*  shape_spatial_solids.cpp                                              */

#include "modules/physics/physics_spatial/shape_spatial.h"
#include "modules/physics/physics_spatial/shape_spatial_queries.h"

// The sphere, box, capsule and cylinder, which answer every query in closed form.

real_t OrblitSphereShape3D::get_radius() const {
	return radius;
}

void OrblitSphereShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	const real_t center = in_normal.dot(in_transform.origin);
	// The scale of the transform along the normal stretches the radius.
	const real_t scale = in_transform.basis.xform_inv(in_normal).length();
	out_min = center - radius * scale;
	out_max_arg = center + radius * scale;
}

Vector3 OrblitSphereShape3D::get_support(const Vector3 &in_normal) const {
	return in_normal * radius;
}

void OrblitSphereShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	out_supports[0] = get_support(in_normal);
	out_amount = 1;
	out_type_arg = FEATURE_POINT;
}

bool OrblitSphereShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	return Geometry3D::segment_intersects_sphere(in_begin, in_end_arg, Vector3(), radius, &out_result, &out_normal);
}

bool OrblitSphereShape3D::intersect_point(const Vector3 &in_point) const {
	return in_point.length() < radius;
}

Vector3 OrblitSphereShape3D::get_closest_point_to(const Vector3 &in_point) const {
	const real_t distance = in_point.length();
	return distance < radius ? in_point : (in_point / distance) * radius;
}

Vector3 OrblitSphereShape3D::get_moment_of_inertia(real_t in_mass) const {
	const real_t inertia = 0.4 * in_mass * radius * radius;
	return Vector3(inertia, inertia, inertia);
}

void OrblitSphereShape3D::_setup(real_t in_radius) {
	radius = in_radius;
	configure(AABB(Vector3(-radius, -radius, -radius), Vector3(radius * 2.0, radius * 2.0, radius * 2.0)));
}

void OrblitSphereShape3D::set_data(const Variant &in_data_arg) {
	_setup(in_data_arg);
}

Variant OrblitSphereShape3D::get_data() const {
	return radius;
}

OrblitSphereShape3D::OrblitSphereShape3D() {}

namespace {

// The corner of a box that lies furthest along a direction.
Vector3 get_box_shape_corner(const Vector3 &in_half_extents, const Vector3 &in_direction) {
	Vector3 corner = in_half_extents;
	for (int axis = 0; axis < 3; axis++) {
		if (in_direction[axis] < 0) {
			corner[axis] = -corner[axis];
		}
	}
	return corner;
}

// The four corners of the face across an axis. The face on the negative side is its mirror through the center, listed
// backwards so it winds the same way seen from outside.
void write_box_shape_face(const Vector3 &in_half_extents, int in_axis, bool in_negative, Vector3 *out_corners) {
	constexpr real_t WINDING[4][2] = { { -1.0, 1.0 }, { 1.0, 1.0 }, { 1.0, -1.0 }, { -1.0, -1.0 } };
	const int first = (in_axis + 1) % 3;
	const int second = (in_axis + 2) % 3;
	Vector3 corner;
	corner[in_axis] = in_half_extents[in_axis];
	for (int i = 0; i < 4; i++) {
		corner[first] = WINDING[i][0] * in_half_extents[first];
		corner[second] = WINDING[i][1] * in_half_extents[second];
		if (in_negative) {
			out_corners[3 - i] = -corner;
		} else {
			out_corners[i] = corner;
		}
	}
}

} // namespace

void OrblitBoxShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	// A box mirrors itself, so one half length serves both ends.
	const real_t half_length = in_transform.basis.xform_inv(in_normal).abs().dot(half_extents);
	const real_t center = in_normal.dot(in_transform.origin);
	out_min = center - half_length;
	out_max_arg = center + half_length;
}

Vector3 OrblitBoxShape3D::get_support(const Vector3 &in_normal) const {
	return get_box_shape_corner(half_extents, in_normal);
}

void OrblitBoxShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	for (int axis = 0; axis < 3; axis++) {
		if (Math::abs(in_normal[axis]) > SHAPE_FACE_ALIGNMENT) {
			out_amount = 4;
			out_type_arg = FEATURE_FACE;
			write_box_shape_face(half_extents, axis, in_normal[axis] < 0, out_supports);
			return;
		}
	}

	// An edge runs along the axis the direction is square to.
	for (int axis = 0; axis < 3; axis++) {
		if (Math::abs(in_normal[axis]) < SHAPE_EDGE_SINE) {
			Vector3 end = half_extents;
			for (int step = 1; step < 3; step++) {
				const int side = (axis + step) % 3;
				if (in_normal[side] < 0) {
					end[side] = -end[side];
				}
			}
			out_amount = 2;
			out_type_arg = FEATURE_EDGE;
			out_supports[0] = end;
			end[axis] = -end[axis];
			out_supports[1] = end;
			return;
		}
	}

	out_amount = 1;
	out_type_arg = FEATURE_POINT;
	out_supports[0] = get_support(in_normal);
}

bool OrblitBoxShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	return AABB(-half_extents, half_extents * 2.0).intersects_segment(in_begin, in_end_arg, &out_result, &out_normal);
}

bool OrblitBoxShape3D::intersect_point(const Vector3 &in_point) const {
	return Math::abs(in_point.x) < half_extents.x && Math::abs(in_point.y) < half_extents.y && Math::abs(in_point.z) < half_extents.z;
}

Vector3 OrblitBoxShape3D::get_closest_point_to(const Vector3 &in_point) const {
	int outside = 0;
	Vector3 on_face;
	for (int axis = 0; axis < 3; axis++) {
		if (Math::abs(in_point[axis]) > half_extents[axis]) {
			if (++outside == 1) {
				Vector3 side;
				side[axis] = SIGN(in_point[axis]);
				on_face = Plane(side, half_extents[axis]).project(in_point);
			}
		}
	}
	if (outside == 0) {
		return in_point;
	}
	if (outside == 1) {
		return on_face;
	}

	// Past two or three faces the answer is on an edge of the nearest corner.
	ShapeNearest nearest{ in_point, on_face };
	const Vector3 corner = half_extents * in_point.sign();
	for (int axis = 0; axis < 3; axis++) {
		Vector3 other_end = corner;
		other_end[axis] = -other_end[axis];
		nearest.offer(Geometry3D::get_closest_point_to_segment(in_point, corner, other_end));
	}
	return nearest.point;
}

Vector3 OrblitBoxShape3D::get_moment_of_inertia(real_t in_mass) const {
	return get_box_shape_inertia(half_extents, in_mass);
}

void OrblitBoxShape3D::_setup(const Vector3 &in_half_extents) {
	half_extents = in_half_extents.abs();
	configure(AABB(-half_extents, half_extents * 2));
}

void OrblitBoxShape3D::set_data(const Variant &in_data_arg) {
	_setup(in_data_arg);
}

Variant OrblitBoxShape3D::get_data() const {
	return half_extents;
}

OrblitBoxShape3D::OrblitBoxShape3D() {}

void OrblitCapsuleShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	const Vector3 farthest = get_support(in_transform.basis.xform_inv(in_normal).normalized());
	out_max_arg = in_normal.dot(in_transform.xform(farthest));
	out_min = in_normal.dot(in_transform.xform(-farthest));
}

Vector3 OrblitCapsuleShape3D::get_support(const Vector3 &in_normal) const {
	const real_t half_side = height * 0.5 - radius;
	Vector3 point = in_normal * radius;
	point.y += point.y > 0 ? half_side : -half_side;
	return point;
}

void OrblitCapsuleShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	// Half the length of the straight part.
	const real_t half_side = height * 0.5 - radius;
	if (half_side > 0 && Math::abs(in_normal.y) < SHAPE_EDGE_SINE) {
		out_amount = 2;
		out_type_arg = FEATURE_EDGE;
		write_upright_edge(get_side_point(in_normal, radius), half_side, out_supports);
		return;
	}

	Vector3 point = in_normal * radius;
	point.y += (in_normal.y > 0) ? half_side : -half_side;
	out_amount = 1;
	out_type_arg = FEATURE_POINT;
	out_supports[0] = point;
}

bool OrblitCapsuleShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	// The straight part and the two end balls are tested apart, and the first hit wins.
	ShapeFirstHit first{ (in_end_arg - in_begin).normalized() };
	Vector3 point;
	Vector3 normal;
	if (Geometry3D::segment_intersects_cylinder(in_begin, in_end_arg, height - radius * 2.0, radius, &point, &normal, 1)) {
		first.offer(point, normal);
	}
	const Vector3 ball_centers[2] = { Vector3(0, height * 0.5 - radius, 0), Vector3(0, height * -0.5 + radius, 0) };
	for (const Vector3 &center : ball_centers) {
		if (Geometry3D::segment_intersects_sphere(in_begin, in_end_arg, center, radius, &point, &normal)) {
			first.offer(point, normal);
		}
	}
	return first.report(out_result, out_normal);
}

bool OrblitCapsuleShape3D::intersect_point(const Vector3 &in_point) const {
	const bool beside = Math::abs(in_point.y) < height * 0.5 - radius;
	// Past the straight part, the height is measured from the center of the end ball.
	const real_t rise = beside ? 0.0 : Math::abs(in_point.y) - height * 0.5 + radius;
	return Vector3(in_point.x, rise, in_point.z).length() < radius;
}

Vector3 OrblitCapsuleShape3D::get_closest_point_to(const Vector3 &in_point) const {
	return get_closest_near_segment(in_point, Vector3(0, -height * 0.5 + radius, 0), Vector3(0, height * 0.5 - radius, 0), radius);
}

Vector3 OrblitCapsuleShape3D::get_moment_of_inertia(real_t in_mass) const {
	// The bounding box stands in for the capsule, which is close enough.
	return get_box_shape_inertia(get_aabb().size * 0.5, in_mass);
}

void OrblitCapsuleShape3D::_setup(real_t in_height_arg, real_t in_radius) {
	height = in_height_arg;
	radius = in_radius;
	configure(AABB(Vector3(-radius, -height * 0.5, -radius), Vector3(radius * 2, height, radius * 2)));
}

void OrblitCapsuleShape3D::set_data(const Variant &in_data_arg) {
	Dictionary d = in_data_arg;
	RETURN_IF(!d.has("radius"));
	RETURN_IF(!d.has("height"));
	_setup(d["height"], d["radius"]);
}

Variant OrblitCapsuleShape3D::get_data() const {
	Dictionary d;
	d["radius"] = radius;
	d["height"] = height;
	return d;
}

OrblitCapsuleShape3D::OrblitCapsuleShape3D() {}

namespace {

// The closest point of the flat end on the same side as the point.
Vector3 get_closest_on_cylinder_cap(const Vector3 &in_point, real_t in_height, real_t in_radius) {
	const real_t side = in_point.y > 0.0 ? 1.0 : -1.0;
	const Vector3 center(0.0, side * in_height * 0.5, 0.0);
	const Vector3 on_plane = Plane(Vector3(0.0, side, 0.0), center).project(in_point);
	const Vector3 from_center = on_plane - center;
	real_t distance = from_center.length_squared();
	if (Math::is_zero_approx(distance)) {
		return on_plane;
	}
	distance = Math::sqrt(distance);
	return center + from_center * MIN(distance, in_radius) / distance;
}

} // namespace

void OrblitCylinderShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	const real_t axis_dot = in_transform.basis.get_column(1).normalized().dot(in_normal);
	const real_t scale = in_transform.basis.xform_inv(in_normal).length();
	const real_t scaled_radius = radius * scale;
	const real_t scaled_height = height * scale;
	// Rounding can push the dot past one, where the square root has no answer.
	const real_t half_length = Math::abs(axis_dot) > 1.0
			? scaled_height * 0.5
			: Math::abs(axis_dot * scaled_height * 0.5) + scaled_radius * Math::sqrt(1.0 - axis_dot * axis_dot);
	const real_t center = in_normal.dot(in_transform.origin);
	out_min = center - half_length;
	out_max_arg = center + half_length;
}

Vector3 OrblitCylinderShape3D::get_support(const Vector3 &in_normal) const {
	const real_t end_height = in_normal.y > 0 ? height : -height;
	const real_t across = Math::sqrt(in_normal.x * in_normal.x + in_normal.z * in_normal.z);
	if (Math::is_zero_approx(across)) {
		return Vector3(radius, end_height * 0.5, 0.0);
	}
	const real_t to_rim = radius / across;
	return Vector3(in_normal.x * to_rim, end_height * 0.5, in_normal.z * to_rim);
}

void OrblitCylinderShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	const real_t rise = Math::abs(in_normal.y);
	if (rise > SHAPE_CAP_ALIGNMENT) {
		// A circle is given as its center and two points a quarter turn apart.
		const real_t end_height = in_normal.y > 0 ? height : -height;
		const Vector3 center(0.0, end_height * 0.5, 0.0);
		out_amount = 3;
		out_type_arg = FEATURE_CIRCLE;
		out_supports[0] = center;
		out_supports[1] = center + Vector3(radius, 0.0, 0.0);
		out_supports[2] = center + Vector3(0.0, 0.0, radius);
	} else if (rise < SHAPE_CYLINDER_EDGE_SINE) {
		out_amount = 2;
		out_type_arg = FEATURE_EDGE;
		write_upright_edge(get_side_point(in_normal, radius), height * 0.5, out_supports);
	} else {
		out_amount = 1;
		out_type_arg = FEATURE_POINT;
		out_supports[0] = get_support(in_normal);
	}
}

bool OrblitCylinderShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	return Geometry3D::segment_intersects_cylinder(in_begin, in_end_arg, height, radius, &out_result, &out_normal, 1);
}

bool OrblitCylinderShape3D::intersect_point(const Vector3 &in_point) const {
	return Math::abs(in_point.y) < height * 0.5 && Vector3(in_point.x, 0, in_point.z).length() < radius;
}

Vector3 OrblitCylinderShape3D::get_closest_point_to(const Vector3 &in_point) const {
	if (Math::abs(in_point.y) > height * 0.5) {
		return get_closest_on_cylinder_cap(in_point, height, radius);
	}
	return get_closest_near_segment(in_point, Vector3(0, -height * 0.5, 0), Vector3(0, height * 0.5, 0), radius);
}

Vector3 OrblitCylinderShape3D::get_moment_of_inertia(real_t in_mass) const {
	// The bounding box stands in for the cylinder.
	return get_box_shape_inertia(get_aabb().size * 0.5, in_mass);
}

void OrblitCylinderShape3D::_setup(real_t in_height_arg, real_t in_radius) {
	height = in_height_arg;
	radius = in_radius;
	configure(AABB(Vector3(-radius, -height * 0.5, -radius), Vector3(radius * 2.0, height, radius * 2.0)));
}

void OrblitCylinderShape3D::set_data(const Variant &in_data_arg) {
	Dictionary d = in_data_arg;
	RETURN_IF(!d.has("radius"));
	RETURN_IF(!d.has("height"));
	_setup(d["height"], d["radius"]);
}

Variant OrblitCylinderShape3D::get_data() const {
	Dictionary d;
	d["radius"] = radius;
	d["height"] = height;
	return d;
}

OrblitCylinderShape3D::OrblitCylinderShape3D() {}
