/**************************************************************************/
/*  shape_spatial.cpp                                                     */

#include "modules/physics/physics_spatial/shape_spatial.h"

#include "modules/physics/physics_spatial/shape_spatial_queries.h"

// The shared base of the collision shapes, and the shapes that are flat or have no volume. The others live in the
// shape_spatial_*.cpp files.

void OrblitShape3D::configure(const AABB &in_aabb_arg) {
	aabb = in_aabb_arg;
	configured = true;
	for (const KeyValue<OrblitShapeOwner3D *, int> &owner : owners) {
		owner.key->_shape_changed();
	}
}

Vector3 OrblitShape3D::get_support(const Vector3 &in_normal) const {
	Vector3 support;
	int amount;
	FeatureType feature;
	get_supports(in_normal, 1, &support, amount, feature);
	return support;
}

// An owner may add a shape more than once, so each one is counted.
void OrblitShape3D::add_owner(OrblitShapeOwner3D *in_owner) {
	owners[in_owner]++;
}

void OrblitShape3D::remove_owner(OrblitShapeOwner3D *in_owner) {
	HashMap<OrblitShapeOwner3D *, int>::Iterator E = owners.find(in_owner);
	RETURN_IF(!E);
	if (--E->value == 0) {
		owners.remove(E);
	}
}

bool OrblitShape3D::is_owner(OrblitShapeOwner3D *in_owner) const {
	return owners.has(in_owner);
}

const HashMap<OrblitShapeOwner3D *, int> &OrblitShape3D::get_owners() const {
	return owners;
}

OrblitShape3D::~OrblitShape3D() {
	RETURN_IF(owners.size());
}

Plane OrblitWorldBoundaryShape3D::get_plane() const {
	return plane;
}

void OrblitWorldBoundaryShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	// A plane has no end, so any very wide range will do.
	out_min = -1e7;
	out_max_arg = 1e7;
}

Vector3 OrblitWorldBoundaryShape3D::get_support(const Vector3 &in_normal) const {
	return in_normal * 1e15;
}

bool OrblitWorldBoundaryShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	const bool hit = plane.intersects_segment(in_begin, in_end_arg, &out_result);
	if (hit) {
		out_normal = plane.normal;
	}
	return hit;
}

bool OrblitWorldBoundaryShape3D::intersect_point(const Vector3 &in_point) const {
	return plane.distance_to(in_point) < 0;
}

Vector3 OrblitWorldBoundaryShape3D::get_closest_point_to(const Vector3 &in_point) const {
	return plane.is_point_over(in_point) ? plane.project(in_point) : in_point;
}

Vector3 OrblitWorldBoundaryShape3D::get_moment_of_inertia(real_t in_mass) const {
	// Only static bodies can use it.
	return Vector3();
}

void OrblitWorldBoundaryShape3D::_setup(const Plane &in_plane) {
	plane = in_plane;
	configure(AABB(Vector3(-1e15, -1e15, -1e15), Vector3(1e15 * 2, 1e15 * 2, 1e15 * 2)));
}

void OrblitWorldBoundaryShape3D::set_data(const Variant &in_data_arg) {
	_setup(in_data_arg);
}

Variant OrblitWorldBoundaryShape3D::get_data() const {
	return plane;
}

OrblitWorldBoundaryShape3D::OrblitWorldBoundaryShape3D() {
}

real_t OrblitSeparationRayShape3D::get_length() const {
	return length;
}

bool OrblitSeparationRayShape3D::get_slide_on_slope() const {
	return slide_on_slope;
}

void OrblitSeparationRayShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	// A ray is solved on its own path, so nothing should ask.
	out_min = 0;
	out_max_arg = 1;
}

Vector3 OrblitSeparationRayShape3D::get_support(const Vector3 &in_normal) const {
	return in_normal.z > 0 ? Vector3(0, 0, length) : Vector3(0, 0, 0);
}

void OrblitSeparationRayShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	if (Math::abs(in_normal.z) < SHAPE_EDGE_SINE) {
		out_amount = 2;
		out_type_arg = FEATURE_EDGE;
		out_supports[0] = Vector3(0, 0, 0);
		out_supports[1] = Vector3(0, 0, length);
		return;
	}
	out_amount = 1;
	out_type_arg = FEATURE_POINT;
	out_supports[0] = get_support(in_normal);
}

bool OrblitSeparationRayShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	// A line has no surface to hit.
	return false;
}

bool OrblitSeparationRayShape3D::intersect_point(const Vector3 &in_point) const {
	return false;
}

Vector3 OrblitSeparationRayShape3D::get_closest_point_to(const Vector3 &in_point) const {
	return Geometry3D::get_closest_point_to_segment(in_point, Vector3(0, 0, 0), Vector3(0, 0, length));
}

Vector3 OrblitSeparationRayShape3D::get_moment_of_inertia(real_t in_mass) const {
	return Vector3();
}

void OrblitSeparationRayShape3D::_setup(real_t in_length_arg, bool in_slide_on_slope) {
	length = in_length_arg;
	slide_on_slope = in_slide_on_slope;
	configure(AABB(Vector3(0, 0, 0), Vector3(0.1, 0.1, length)));
}

void OrblitSeparationRayShape3D::set_data(const Variant &in_data_arg) {
	Dictionary d = in_data_arg;
	_setup(d["length"], d["slide_on_slope"]);
}

Variant OrblitSeparationRayShape3D::get_data() const {
	Dictionary d;
	d["length"] = length;
	d["slide_on_slope"] = slide_on_slope;
	return d;
}

OrblitSeparationRayShape3D::OrblitSeparationRayShape3D() {}

void OrblitFaceShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	const ShapeSpan span = get_shape_span(vertex, 3, in_transform, in_normal);
	out_min = span.min;
	out_max_arg = span.max;
}

Vector3 OrblitFaceShape3D::get_support(const Vector3 &in_normal) const {
	return vertex[find_farthest_point(vertex, 3, in_normal)];
}

void OrblitFaceShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	if (Math::abs(normal.dot(in_normal)) > SHAPE_FACE_ALIGNMENT) {
		out_amount = 3;
		out_type_arg = FEATURE_FACE;
		for (int i = 0; i < 3; i++) {
			out_supports[i] = vertex[i];
		}
		return;
	}

	const int farthest = find_farthest_point(vertex, 3, in_normal);
	// Only the two edges that meet at the farthest corner can be the support.
	for (int i = 0; i < 3; i++) {
		const int next = (i + 1) % 3;
		if ((i == farthest || next == farthest) && Math::abs((vertex[i] - vertex[next]).normalized().dot(in_normal)) < SHAPE_EDGE_SINE) {
			out_amount = 2;
			out_type_arg = FEATURE_EDGE;
			out_supports[0] = vertex[i];
			out_supports[1] = vertex[next];
			return;
		}
	}

	out_amount = 1;
	out_type_arg = FEATURE_POINT;
	out_supports[0] = vertex[farthest];
}

bool OrblitFaceShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	if (!Geometry3D::segment_intersects_triangle(in_begin, in_end_arg, vertex[0], vertex[1], vertex[2], &out_result)) {
		return false;
	}
	out_normal = Plane(vertex[0], vertex[1], vertex[2]).normal;
	if (out_normal.dot(in_end_arg - in_begin) > 0) {
		if (!backface_collision || !in_hit_back_faces) {
			return false;
		}
		out_normal = -out_normal;
	}
	return true;
}

bool OrblitFaceShape3D::intersect_point(const Vector3 &in_point) const {
	return false;
}

Vector3 OrblitFaceShape3D::get_closest_point_to(const Vector3 &in_point) const {
	return Face3(vertex[0], vertex[1], vertex[2]).get_closest_point_to(in_point);
}

Vector3 OrblitFaceShape3D::get_moment_of_inertia(real_t in_mass) const {
	return Vector3();
}

OrblitFaceShape3D::OrblitFaceShape3D() {
	configure(AABB());
}
