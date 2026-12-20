/**************************************************************************/
/*  shape_spatial.cpp                                                          */

#include "shape_spatial.h"

#include "core/config/project_settings.h"
#include "core/containers/sort_array.h"
#include "core/io/image.h"
#include "core/math/convex_hull.h"
#include "core/math/geometry_spatial.h"

// OrblitHeightMapShape3D is based on Bullet btHeightfieldTerrainShape.

/*
Bullet Continuous Collision Detection and Physics Library
Copyright (c) 2003-2009 Erwin Coumans  http://bulletphysics.org

This software is provided 'as-is', without any express or implied warranty.
In no event will the authors be held liable for any damages arising from the use of this software.
Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it freely,
subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/

const double edge_support_threshold = 0.99999998;
const double edge_support_threshold_lower = Math::sqrt(1.0 - edge_support_threshold * edge_support_threshold);
// For a unit normal vector n, the horizontality condition
//     sqrt(n.x * n.x + n.z * n.z) > edge_support_threshold
// is equivalent to the condition
//     abs(n.y) < edge_support_threshold_lower,
// which is cheaper to test.
const double face_support_threshold = 0.9998;

const double cylinder_edge_support_threshold = 0.999998;
const double cylinder_edge_support_threshold_lower = Math::sqrt(1.0 - cylinder_edge_support_threshold * cylinder_edge_support_threshold);
const double cylinder_face_support_threshold = 0.999;

void OrblitShape3D::configure(const AABB &in_aabb_arg) {
	aabb = in_aabb_arg;
	configured = true;
	for (const KeyValue<OrblitShapeOwner3D *, int> &E : owners) {
		OrblitShapeOwner3D *co = E.key;
		co->_shape_changed();
	}
}

Vector3 OrblitShape3D::get_support(const Vector3 &in_normal) const {
	Vector3 res;
	int amnt;
	FeatureType type;
	get_supports(in_normal, 1, &res, amnt, type);
	return res;
}

void OrblitShape3D::add_owner(OrblitShapeOwner3D *in_owner) {
	HashMap<OrblitShapeOwner3D *, int>::Iterator E = owners.find(in_owner);
	if (E) {
		E->value++;
	} else {
		owners[in_owner] = 1;
	}
}

void OrblitShape3D::remove_owner(OrblitShapeOwner3D *in_owner) {
	HashMap<OrblitShapeOwner3D *, int>::Iterator E = owners.find(in_owner);
	RETURN_IF(!E);
	E->value--;
	if (E->value == 0) {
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
	// gibberish, a plane is infinity
	out_min = -1e7;
	out_max_arg = 1e7;
}

Vector3 OrblitWorldBoundaryShape3D::get_support(const Vector3 &in_normal) const {
	return in_normal * 1e15;
}

bool OrblitWorldBoundaryShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	bool inters = plane.intersects_segment(in_begin, in_end_arg, &out_result);
	if (inters) {
		out_normal = plane.normal;
	}
	return inters;
}

bool OrblitWorldBoundaryShape3D::intersect_point(const Vector3 &in_point) const {
	return plane.distance_to(in_point) < 0;
}

Vector3 OrblitWorldBoundaryShape3D::get_closest_point_to(const Vector3 &in_point) const {
	if (plane.is_point_over(in_point)) {
		return plane.project(in_point);
	} else {
		return in_point;
	}
}

Vector3 OrblitWorldBoundaryShape3D::get_moment_of_inertia(real_t in_mass) const {
	return Vector3(); // not applicable.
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

//

real_t OrblitSeparationRayShape3D::get_length() const {
	return length;
}

bool OrblitSeparationRayShape3D::get_slide_on_slope() const {
	return slide_on_slope;
}

void OrblitSeparationRayShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	// don't think this will be even used
	out_min = 0;
	out_max_arg = 1;
}

Vector3 OrblitSeparationRayShape3D::get_support(const Vector3 &in_normal) const {
	if (in_normal.z > 0) {
		return Vector3(0, 0, length);
	} else {
		return Vector3(0, 0, 0);
	}
}

void OrblitSeparationRayShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	if (Math::abs(in_normal.z) < edge_support_threshold_lower) {
		out_amount = 2;
		out_type_arg = FEATURE_EDGE;
		out_supports[0] = Vector3(0, 0, 0);
		out_supports[1] = Vector3(0, 0, length);
	} else if (in_normal.z > 0) {
		out_amount = 1;
		out_type_arg = FEATURE_POINT;
		*out_supports = Vector3(0, 0, length);
	} else {
		out_amount = 1;
		out_type_arg = FEATURE_POINT;
		*out_supports = Vector3(0, 0, 0);
	}
}

bool OrblitSeparationRayShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	return false; //simply not possible
}

bool OrblitSeparationRayShape3D::intersect_point(const Vector3 &in_point) const {
	return false; //simply not possible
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

/********** SPHERE *************/

real_t OrblitSphereShape3D::get_radius() const {
	return radius;
}

void OrblitSphereShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	real_t d = in_normal.dot(in_transform.origin);

	// figure out scale at point
	Vector3 local_normal = in_transform.basis.xform_inv(in_normal);
	real_t scale = local_normal.length();

	out_min = d - (radius)*scale;
	out_max_arg = d + (radius)*scale;
}

Vector3 OrblitSphereShape3D::get_support(const Vector3 &in_normal) const {
	return in_normal * radius;
}

void OrblitSphereShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	*out_supports = in_normal * radius;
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
	Vector3 p = in_point;
	real_t l = p.length();
	if (l < radius) {
		return in_point;
	}
	return (p / l) * radius;
}

Vector3 OrblitSphereShape3D::get_moment_of_inertia(real_t in_mass) const {
	real_t s = 0.4 * in_mass * radius * radius;
	return Vector3(s, s, s);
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

/********** BOX *************/

void OrblitBoxShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	// no matter the angle, the box is mirrored anyway
	Vector3 local_normal = in_transform.basis.xform_inv(in_normal);

	real_t length = local_normal.abs().dot(half_extents);
	real_t distance = in_normal.dot(in_transform.origin);

	out_min = distance - length;
	out_max_arg = distance + length;
}

Vector3 OrblitBoxShape3D::get_support(const Vector3 &in_normal) const {
	Vector3 point(
			(in_normal.x < 0) ? -half_extents.x : half_extents.x,
			(in_normal.y < 0) ? -half_extents.y : half_extents.y,
			(in_normal.z < 0) ? -half_extents.z : half_extents.z);

	return point;
}

void OrblitBoxShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	static const int next[3] = { 1, 2, 0 };
	static const int next2[3] = { 2, 0, 1 };

	for (int i = 0; i < 3; i++) {
		Vector3 axis;
		axis[i] = 1.0;
		real_t dot = in_normal.dot(axis);
		if (Math::abs(dot) > face_support_threshold) {
			//Vector3 axis_b;

			bool neg = dot < 0;
			out_amount = 4;
			out_type_arg = FEATURE_FACE;

			Vector3 point;
			point[i] = half_extents[i];

			int i_n = next[i];
			int i_n2 = next2[i];

			static const real_t sign[4][2] = {
				{ -1.0, 1.0 },
				{ 1.0, 1.0 },
				{ 1.0, -1.0 },
				{ -1.0, -1.0 },
			};

			for (int j = 0; j < 4; j++) {
				point[i_n] = sign[j][0] * half_extents[i_n];
				point[i_n2] = sign[j][1] * half_extents[i_n2];
				out_supports[j] = neg ? -point : point;
			}

			if (neg) {
				SWAP(out_supports[1], out_supports[2]);
				SWAP(out_supports[0], out_supports[3]);
			}

			return;
		}

		out_amount = 0;
	}

	for (int i = 0; i < 3; i++) {
		Vector3 axis;
		axis[i] = 1.0;

		if (Math::abs(in_normal.dot(axis)) < edge_support_threshold_lower) {
			out_amount = 2;
			out_type_arg = FEATURE_EDGE;

			int i_n = next[i];
			int i_n2 = next2[i];

			Vector3 point = half_extents;

			if (in_normal[i_n] < 0) {
				point[i_n] = -point[i_n];
			}
			if (in_normal[i_n2] < 0) {
				point[i_n2] = -point[i_n2];
			}

			out_supports[0] = point;
			point[i] = -point[i];
			out_supports[1] = point;
			return;
		}
	}
	/* USE POINT */

	Vector3 point(
			(in_normal.x < 0) ? -half_extents.x : half_extents.x,
			(in_normal.y < 0) ? -half_extents.y : half_extents.y,
			(in_normal.z < 0) ? -half_extents.z : half_extents.z);

	out_amount = 1;
	out_type_arg = FEATURE_POINT;
	out_supports[0] = point;
}

bool OrblitBoxShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	AABB aabb_ext(-half_extents, half_extents * 2.0);

	return aabb_ext.intersects_segment(in_begin, in_end_arg, &out_result, &out_normal);
}

bool OrblitBoxShape3D::intersect_point(const Vector3 &in_point) const {
	return (Math::abs(in_point.x) < half_extents.x && Math::abs(in_point.y) < half_extents.y && Math::abs(in_point.z) < half_extents.z);
}

Vector3 OrblitBoxShape3D::get_closest_point_to(const Vector3 &in_point) const {
	int outside = 0;
	Vector3 min_point;

	for (int i = 0; i < 3; i++) {
		if (Math::abs(in_point[i]) > half_extents[i]) {
			outside++;
			if (outside == 1) {
				//use plane if only one side matches
				Vector3 n;
				n[i] = SIGN(in_point[i]);

				Plane p(n, half_extents[i]);
				min_point = p.project(in_point);
			}
		}
	}

	if (!outside) {
		return in_point; //it's inside, don't do anything else
	}

	if (outside == 1) { //if only above one plane, this plane clearly wins
		return min_point;
	}

	//check segments
	real_t min_distance = 1e20;
	const Vector3 closest_vertex = half_extents * in_point.sign();
	for (int i = 0; i < 3; i++) {
		Vector3 segment_b = closest_vertex;
		segment_b[i] = -segment_b[i]; //edge

		const Vector3 closest_edge = Geometry3D::get_closest_point_to_segment(in_point, closest_vertex, segment_b);

		const real_t d = in_point.distance_to(closest_edge);
		if (d < min_distance) {
			min_point = closest_edge;
			min_distance = d;
		}
	}

	return min_point;
}

Vector3 OrblitBoxShape3D::get_moment_of_inertia(real_t in_mass) const {
	real_t lx = half_extents.x;
	real_t ly = half_extents.y;
	real_t lz = half_extents.z;

	return Vector3((in_mass / 3.0) * (ly * ly + lz * lz), (in_mass / 3.0) * (lx * lx + lz * lz), (in_mass / 3.0) * (lx * lx + ly * ly));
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

/********** CAPSULE *************/

void OrblitCapsuleShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	Vector3 n = in_transform.basis.xform_inv(in_normal).normalized();
	real_t h = height * 0.5 - radius;

	n *= radius;
	n.y += (n.y > 0) ? h : -h;

	out_max_arg = in_normal.dot(in_transform.xform(n));
	out_min = in_normal.dot(in_transform.xform(-n));
}

Vector3 OrblitCapsuleShape3D::get_support(const Vector3 &in_normal) const {
	Vector3 n = in_normal;

	real_t h = height * 0.5 - radius;

	n *= radius;
	n.y += (n.y > 0) ? h : -h;
	return n;
}

void OrblitCapsuleShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	Vector3 n = in_normal;

	real_t d = n.y;
	real_t h = height * 0.5 - radius; // half-height of the cylinder part

	if (h > 0 && Math::abs(d) < edge_support_threshold_lower) {
		// make it flat
		n.y = 0.0;
		n.normalize();
		n *= radius;

		out_amount = 2;
		out_type_arg = FEATURE_EDGE;
		out_supports[0] = n;
		out_supports[0].y += h;
		out_supports[1] = n;
		out_supports[1].y -= h;
	} else {
		n *= radius;
		n.y += (d > 0) ? h : -h;
		out_amount = 1;
		out_type_arg = FEATURE_POINT;
		*out_supports = n;
	}
}

bool OrblitCapsuleShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	Vector3 norm = (in_end_arg - in_begin).normalized();
	real_t min_d = 1e20;

	Vector3 res, n;
	bool collision = false;

	Vector3 auxres, auxn;
	bool collided;

	// test against cylinder and spheres :-|

	collided = Geometry3D::segment_intersects_cylinder(in_begin, in_end_arg, height - radius * 2.0, radius, &auxres, &auxn, 1);

	if (collided) {
		real_t d = norm.dot(auxres);
		if (d < min_d) {
			min_d = d;
			res = auxres;
			n = auxn;
			collision = true;
		}
	}

	collided = Geometry3D::segment_intersects_sphere(in_begin, in_end_arg, Vector3(0, height * 0.5 - radius, 0), radius, &auxres, &auxn);

	if (collided) {
		real_t d = norm.dot(auxres);
		if (d < min_d) {
			min_d = d;
			res = auxres;
			n = auxn;
			collision = true;
		}
	}

	collided = Geometry3D::segment_intersects_sphere(in_begin, in_end_arg, Vector3(0, height * -0.5 + radius, 0), radius, &auxres, &auxn);

	if (collided) {
		real_t d = norm.dot(auxres);

		if (d < min_d) {
			min_d = d;
			res = auxres;
			n = auxn;
			collision = true;
		}
	}

	if (collision) {
		out_result = res;
		out_normal = n;
	}
	return collision;
}

bool OrblitCapsuleShape3D::intersect_point(const Vector3 &in_point) const {
	if (Math::abs(in_point.y) < height * 0.5 - radius) {
		return Vector3(in_point.x, 0, in_point.z).length() < radius;
	} else {
		Vector3 p = in_point;
		p.y = Math::abs(p.y) - height * 0.5 + radius;
		return p.length() < radius;
	}
}

Vector3 OrblitCapsuleShape3D::get_closest_point_to(const Vector3 &in_point) const {
	const Vector3 segment_a = Vector3(0, -height * 0.5 + radius, 0);
	const Vector3 segment_b = Vector3(0, height * 0.5 - radius, 0);

	const Vector3 p = Geometry3D::get_closest_point_to_segment(in_point, segment_a, segment_b);

	if (p.distance_to(in_point) < radius) {
		return in_point;
	}

	return p + (in_point - p).normalized() * radius;
}

Vector3 OrblitCapsuleShape3D::get_moment_of_inertia(real_t in_mass) const {
	// use bad AABB approximation
	Vector3 extents = get_aabb().size * 0.5;

	return Vector3(
			(in_mass / 3.0) * (extents.y * extents.y + extents.z * extents.z),
			(in_mass / 3.0) * (extents.x * extents.x + extents.z * extents.z),
			(in_mass / 3.0) * (extents.x * extents.x + extents.y * extents.y));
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

/********** CYLINDER *************/

void OrblitCylinderShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	Vector3 cylinder_axis = in_transform.basis.get_column(1).normalized();
	real_t axis_dot = cylinder_axis.dot(in_normal);

	Vector3 local_normal = in_transform.basis.xform_inv(in_normal);
	real_t scale = local_normal.length();
	real_t scaled_radius = radius * scale;
	real_t scaled_height = height * scale;

	real_t length;
	if (Math::abs(axis_dot) > 1.0) {
		length = scaled_height * 0.5;
	} else {
		length = Math::abs(axis_dot * scaled_height * 0.5) + scaled_radius * Math::sqrt(1.0 - axis_dot * axis_dot);
	}

	real_t distance = in_normal.dot(in_transform.origin);

	out_min = distance - length;
	out_max_arg = distance + length;
}

Vector3 OrblitCylinderShape3D::get_support(const Vector3 &in_normal) const {
	Vector3 n = in_normal;
	real_t h = (n.y > 0) ? height : -height;
	real_t s = Math::sqrt(n.x * n.x + n.z * n.z);
	if (Math::is_zero_approx(s)) {
		n.x = radius;
		n.y = h * 0.5;
		n.z = 0.0;
	} else {
		real_t d = radius / s;
		n.x = n.x * d;
		n.y = h * 0.5;
		n.z = n.z * d;
	}

	return n;
}

void OrblitCylinderShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	real_t d = in_normal.y;
	if (Math::abs(d) > cylinder_face_support_threshold) {
		real_t h = (d > 0) ? height : -height;

		Vector3 n = in_normal;
		n.x = 0.0;
		n.z = 0.0;
		n.y = h * 0.5;

		out_amount = 3;
		out_type_arg = FEATURE_CIRCLE;
		out_supports[0] = n;
		out_supports[1] = n;
		out_supports[1].x += radius;
		out_supports[2] = n;
		out_supports[2].z += radius;
	} else if (Math::abs(d) < cylinder_edge_support_threshold_lower) {
		// make it flat
		Vector3 n = in_normal;
		n.y = 0.0;
		n.normalize();
		n *= radius;

		out_amount = 2;
		out_type_arg = FEATURE_EDGE;
		out_supports[0] = n;
		out_supports[0].y += height * 0.5;
		out_supports[1] = n;
		out_supports[1].y -= height * 0.5;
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
	if (Math::abs(in_point.y) < height * 0.5) {
		return Vector3(in_point.x, 0, in_point.z).length() < radius;
	}
	return false;
}

Vector3 OrblitCylinderShape3D::get_closest_point_to(const Vector3 &in_point) const {
	if (Math::abs(in_point.y) > height * 0.5) {
		// Project point to top disk.
		real_t dir = in_point.y > 0.0 ? 1.0 : -1.0;
		Vector3 circle_pos(0.0, dir * height * 0.5, 0.0);
		Plane circle_plane(Vector3(0.0, dir, 0.0), circle_pos);
		Vector3 proj_point = circle_plane.project(in_point);

		// Clip position.
		Vector3 delta_point_1 = proj_point - circle_pos;
		real_t dist_point_1 = delta_point_1.length_squared();
		if (!Math::is_zero_approx(dist_point_1)) {
			dist_point_1 = Math::sqrt(dist_point_1);
			proj_point = circle_pos + delta_point_1 * MIN(dist_point_1, radius) / dist_point_1;
		}

		return proj_point;
	} else {
		const Vector3 segment_a = Vector3(0, -height * 0.5, 0);
		const Vector3 segment_b = Vector3(0, height * 0.5, 0);

		const Vector3 p = Geometry3D::get_closest_point_to_segment(in_point, segment_a, segment_b);

		if (p.distance_to(in_point) < radius) {
			return in_point;
		}

		return p + (in_point - p).normalized() * radius;
	}
}

Vector3 OrblitCylinderShape3D::get_moment_of_inertia(real_t in_mass) const {
	// use bad AABB approximation
	Vector3 extents = get_aabb().size * 0.5;

	return Vector3(
			(in_mass / 3.0) * (extents.y * extents.y + extents.z * extents.z),
			(in_mass / 3.0) * (extents.x * extents.x + extents.z * extents.z),
			(in_mass / 3.0) * (extents.x * extents.x + extents.y * extents.y));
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

/********** CONVEX POLYGON *************/

void OrblitConvexPolygonShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	uint32_t vertex_count = mesh.vertices.size();
	if (vertex_count == 0) {
		return;
	}

	const Vector3 *vrts = &mesh.vertices[0];

	if (vertex_count > 3 * extreme_vertices.size()) {
		// For a large mesh, two calls to get_support() is faster than a full
		// scan over all vertices.

		Vector3 n = in_transform.basis.xform_inv(in_normal).normalized();
		out_min = in_normal.dot(in_transform.xform(get_support(-n)));
		out_max_arg = in_normal.dot(in_transform.xform(get_support(n)));
	} else {
		for (uint32_t i = 0; i < vertex_count; i++) {
			real_t d = in_normal.dot(in_transform.xform(vrts[i]));

			if (i == 0 || d > out_max_arg) {
				out_max_arg = d;
			}
			if (i == 0 || d < out_min) {
				out_min = d;
			}
		}
	}
}

Vector3 OrblitConvexPolygonShape3D::get_support(const Vector3 &in_normal) const {
	// Skip if there are no vertices in the mesh
	if (mesh.vertices.is_empty()) {
		return Vector3();
	}

	// Get the array of vertices
	const Vector3 *const vertices_array = mesh.vertices.ptr();

	// Start with an initial assumption of the first extreme vertex.
	int best_vertex = extreme_vertices[0];
	real_t max_support = in_normal.dot(vertices_array[best_vertex]);

	// Check the remaining extreme vertices for a better vertex.
	for (const int &vert : extreme_vertices) {
		real_t s = in_normal.dot(vertices_array[vert]);
		if (s > max_support) {
			best_vertex = vert;
			max_support = s;
		}
	}

	// If we checked all vertices in the mesh then we're done.
	if (extreme_vertices.size() == mesh.vertices.size()) {
		return vertices_array[best_vertex];
	}

	// Move along the surface until we reach the true support vertex.
	int last_vertex = -1;
	while (true) {
		int next_vertex = -1;

		// Iterate over all the neighbors checking for a better vertex.
		for (const int &vert : vertex_neighbors[best_vertex]) {
			if (vert != last_vertex) {
				real_t s = in_normal.dot(vertices_array[vert]);
				if (s > max_support) {
					next_vertex = vert;
					max_support = s;
					break;
				}
			}
		}

		// No better vertex found, we have the best
		if (next_vertex == -1) {
			return vertices_array[best_vertex];
		}

		// Move to the better vertex and try again
		last_vertex = best_vertex;
		best_vertex = next_vertex;
	}
}

void OrblitConvexPolygonShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	const Geometry3D::MeshData::Face *faces = mesh.faces.ptr();
	int fc = mesh.faces.size();

	const Geometry3D::MeshData::Edge *edges = mesh.edges.ptr();
	int ec = mesh.edges.size();

	const Vector3 *vertices = mesh.vertices.ptr();
	int vc = mesh.vertices.size();

	out_amount = 0;
	RETURN_IF_MSG(vc == 0, "Convex polygon shape has no vertices.");

	//find vertex first
	real_t max = 0;
	int vtx = 0;

	for (int i = 0; i < vc; i++) {
		real_t d = in_normal.dot(vertices[i]);

		if (i == 0 || d > max) {
			max = d;
			vtx = i;
		}
	}

	for (int i = 0; i < fc; i++) {
		if (faces[i].plane.normal.dot(in_normal) > face_support_threshold) {
			int ic = faces[i].indices.size();
			const int *ind = faces[i].indices.ptr();

			bool valid = false;
			for (int j = 0; j < ic; j++) {
				if (ind[j] == vtx) {
					valid = true;
					break;
				}
			}

			if (!valid) {
				continue;
			}

			int m = MIN(in_max, ic);
			for (int j = 0; j < m; j++) {
				out_supports[j] = vertices[ind[j]];
			}
			out_amount = m;
			out_type_arg = FEATURE_FACE;
			return;
		}
	}

	for (int i = 0; i < ec; i++) {
		real_t dot = (vertices[edges[i].vertex_a] - vertices[edges[i].vertex_b]).normalized().dot(in_normal);
		dot = Math::abs(dot);
		if (dot < edge_support_threshold_lower && (edges[i].vertex_a == vtx || edges[i].vertex_b == vtx)) {
			out_amount = 2;
			out_type_arg = FEATURE_EDGE;
			out_supports[0] = vertices[edges[i].vertex_a];
			out_supports[1] = vertices[edges[i].vertex_b];
			return;
		}
	}

	out_supports[0] = vertices[vtx];
	out_amount = 1;
	out_type_arg = FEATURE_POINT;
}

bool OrblitConvexPolygonShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	const Geometry3D::MeshData::Face *faces = mesh.faces.ptr();
	int fc = mesh.faces.size();

	const Vector3 *vertices = mesh.vertices.ptr();

	Vector3 n = in_end_arg - in_begin;
	real_t min = 1e20;
	bool col = false;

	for (int i = 0; i < fc; i++) {
		if (faces[i].plane.normal.dot(n) > 0) {
			continue; //opposing face
		}

		int ic = faces[i].indices.size();
		const int *ind = faces[i].indices.ptr();

		for (int j = 1; j < ic - 1; j++) {
			Face3 f(vertices[ind[0]], vertices[ind[j]], vertices[ind[j + 1]]);
			Vector3 result;
			if (f.intersects_segment(in_begin, in_end_arg, &result)) {
				real_t d = n.dot(result);
				if (d < min) {
					min = d;
					out_result = result;
					out_normal = faces[i].plane.normal;
					col = true;
				}

				break;
			}
		}
	}

	return col;
}

bool OrblitConvexPolygonShape3D::intersect_point(const Vector3 &in_point) const {
	const Geometry3D::MeshData::Face *faces = mesh.faces.ptr();
	int fc = mesh.faces.size();

	for (int i = 0; i < fc; i++) {
		if (faces[i].plane.distance_to(in_point) >= 0) {
			return false;
		}
	}

	return true;
}

Vector3 OrblitConvexPolygonShape3D::get_closest_point_to(const Vector3 &in_point) const {
	const Geometry3D::MeshData::Face *faces = mesh.faces.ptr();
	int fc = mesh.faces.size();
	const Vector3 *vertices = mesh.vertices.ptr();

	bool all_inside = true;
	for (int i = 0; i < fc; i++) {
		if (!faces[i].plane.is_point_over(in_point)) {
			continue;
		}

		all_inside = false;
		bool is_inside = true;
		int ic = faces[i].indices.size();
		const int *indices = faces[i].indices.ptr();

		for (int j = 0; j < ic; j++) {
			Vector3 a = vertices[indices[j]];
			Vector3 b = vertices[indices[(j + 1) % ic]];
			Vector3 n = (a - b).cross(faces[i].plane.normal).normalized();
			if (Plane(n, a).is_point_over(in_point)) {
				is_inside = false;
				break;
			}
		}

		if (is_inside) {
			return faces[i].plane.project(in_point);
		}
	}

	if (all_inside) {
		return in_point;
	}

	real_t min_distance = 1e20;
	Vector3 min_point;

	//check edges
	const Geometry3D::MeshData::Edge *edges = mesh.edges.ptr();
	int ec = mesh.edges.size();
	for (int i = 0; i < ec; i++) {
		const Vector3 segment_a = vertices[edges[i].vertex_a];
		const Vector3 segment_b = vertices[edges[i].vertex_b];

		Vector3 closest = Geometry3D::get_closest_point_to_segment(in_point, segment_a, segment_b);
		real_t d = closest.distance_to(in_point);
		if (d < min_distance) {
			min_distance = d;
			min_point = closest;
		}
	}

	return min_point;
}

Vector3 OrblitConvexPolygonShape3D::get_moment_of_inertia(real_t in_mass) const {
	// use bad AABB approximation
	Vector3 extents = get_aabb().size * 0.5;

	return Vector3(
			(in_mass / 3.0) * (extents.y * extents.y + extents.z * extents.z),
			(in_mass / 3.0) * (extents.x * extents.x + extents.z * extents.z),
			(in_mass / 3.0) * (extents.x * extents.x + extents.y * extents.y));
}

void OrblitConvexPolygonShape3D::_setup(const Vector<Vector3> &in_vertices) {
	Error err = ConvexHullComputer::convex_hull(in_vertices, mesh);
	if (err != OK) {
		PRINT_ERROR("Failed to build convex hull");
	}
	extreme_vertices.resize(0);
	vertex_neighbors.resize(0);

	AABB _aabb;

	for (uint32_t i = 0; i < mesh.vertices.size(); i++) {
		if (i == 0) {
			_aabb.position = mesh.vertices[i];
		} else {
			_aabb.expand_to(mesh.vertices[i]);
		}
	}

	configure(_aabb);

	// Pre-compute the extreme vertices in 26 directions.  This will be used
	// to speed up get_support() by letting us quickly get a good guess for
	// the support vertex.

	for (int x = -1; x < 2; x++) {
		for (int y = -1; y < 2; y++) {
			for (int z = -1; z < 2; z++) {
				if (x != 0 || y != 0 || z != 0) {
					Vector3 dir(x, y, z);
					dir.normalize();
					real_t max_support = 0.0;
					int best_vertex = -1;
					for (uint32_t i = 0; i < mesh.vertices.size(); i++) {
						real_t s = dir.dot(mesh.vertices[i]);
						if (best_vertex == -1 || s > max_support) {
							best_vertex = i;
							max_support = s;
						}
					}
					if (!extreme_vertices.has(best_vertex)) {
						extreme_vertices.push_back(best_vertex);
					}
				}
			}
		}
	}

	// Record all the neighbors of each vertex.  This is used in get_support().

	if (extreme_vertices.size() < mesh.vertices.size()) {
		vertex_neighbors.resize(mesh.vertices.size());
		for (Geometry3D::MeshData::Edge &edge : mesh.edges) {
			vertex_neighbors[edge.vertex_a].push_back(edge.vertex_b);
			vertex_neighbors[edge.vertex_b].push_back(edge.vertex_a);
		}
	}
}

void OrblitConvexPolygonShape3D::set_data(const Variant &in_data_arg) {
	_setup(in_data_arg);
}

Variant OrblitConvexPolygonShape3D::get_data() const {
	Vector<Vector3> vertices;
	vertices.resize(mesh.vertices.size());
	for (uint32_t i = 0; i < mesh.vertices.size(); i++) {
		vertices.write[i] = mesh.vertices[i];
	}
	return vertices;
}

OrblitConvexPolygonShape3D::OrblitConvexPolygonShape3D() {
}

/********** FACE POLYGON *************/

void OrblitFaceShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	for (int i = 0; i < 3; i++) {
		Vector3 v = in_transform.xform(vertex[i]);
		real_t d = in_normal.dot(v);

		if (i == 0 || d > out_max_arg) {
			out_max_arg = d;
		}

		if (i == 0 || d < out_min) {
			out_min = d;
		}
	}
}

Vector3 OrblitFaceShape3D::get_support(const Vector3 &in_normal) const {
	int vert_support_idx = -1;
	real_t support_max = 0;

	for (int i = 0; i < 3; i++) {
		real_t d = in_normal.dot(vertex[i]);

		if (i == 0 || d > support_max) {
			support_max = d;
			vert_support_idx = i;
		}
	}

	return vertex[vert_support_idx];
}

void OrblitFaceShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	Vector3 n = in_normal;

	/** TEST FACE AS SUPPORT **/
	if (Math::abs(normal.dot(n)) > face_support_threshold) {
		out_amount = 3;
		out_type_arg = FEATURE_FACE;
		for (int i = 0; i < 3; i++) {
			out_supports[i] = vertex[i];
		}
		return;
	}

	/** FIND SUPPORT VERTEX **/

	int vert_support_idx = -1;
	real_t support_max = 0;

	for (int i = 0; i < 3; i++) {
		real_t d = n.dot(vertex[i]);

		if (i == 0 || d > support_max) {
			support_max = d;
			vert_support_idx = i;
		}
	}

	/** TEST EDGES AS SUPPORT **/

	for (int i = 0; i < 3; i++) {
		int nx = (i + 1) % 3;
		if (i != vert_support_idx && nx != vert_support_idx) {
			continue;
		}

		// check if edge is valid as a support
		real_t dot = (vertex[i] - vertex[nx]).normalized().dot(n);
		dot = Math::abs(dot);
		if (dot < edge_support_threshold_lower) {
			out_amount = 2;
			out_type_arg = FEATURE_EDGE;
			out_supports[0] = vertex[i];
			out_supports[1] = vertex[nx];
			return;
		}
	}

	out_amount = 1;
	out_type_arg = FEATURE_POINT;
	out_supports[0] = vertex[vert_support_idx];
}

bool OrblitFaceShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	bool c = Geometry3D::segment_intersects_triangle(in_begin, in_end_arg, vertex[0], vertex[1], vertex[2], &out_result);
	if (c) {
		out_normal = Plane(vertex[0], vertex[1], vertex[2]).normal;
		if (out_normal.dot(in_end_arg - in_begin) > 0) {
			if (backface_collision && in_hit_back_faces) {
				out_normal = -out_normal;
			} else {
				c = false;
			}
		}
	}

	return c;
}

bool OrblitFaceShape3D::intersect_point(const Vector3 &in_point) const {
	return false; //face is flat
}

Vector3 OrblitFaceShape3D::get_closest_point_to(const Vector3 &in_point) const {
	return Face3(vertex[0], vertex[1], vertex[2]).get_closest_point_to(in_point);
}

Vector3 OrblitFaceShape3D::get_moment_of_inertia(real_t in_mass) const {
	return Vector3(); // Sorry, but i don't think anyone cares, FaceShape!
}

OrblitFaceShape3D::OrblitFaceShape3D() {
	configure(AABB());
}

Vector<Vector3> OrblitConcavePolygonShape3D::get_faces() const {
	Vector<Vector3> rfaces;
	rfaces.resize(faces.size() * 3);

	for (int i = 0; i < faces.size(); i++) {
		Face f = faces.get(i);

		for (int j = 0; j < 3; j++) {
			rfaces.set(i * 3 + j, vertices.get(f.indices[j]));
		}
	}

	return rfaces;
}

void OrblitConcavePolygonShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	int count = vertices.size();
	if (count == 0) {
		out_min = 0;
		out_max_arg = 0;
		return;
	}
	const Vector3 *vptr = vertices.ptr();

	for (int i = 0; i < count; i++) {
		real_t d = in_normal.dot(in_transform.xform(vptr[i]));

		if (i == 0 || d > out_max_arg) {
			out_max_arg = d;
		}
		if (i == 0 || d < out_min) {
			out_min = d;
		}
	}
}

Vector3 OrblitConcavePolygonShape3D::get_support(const Vector3 &in_normal) const {
	int count = vertices.size();
	if (count == 0) {
		return Vector3();
	}

	const Vector3 *vptr = vertices.ptr();

	Vector3 n = in_normal;

	int vert_support_idx = -1;
	real_t support_max = 0;

	for (int i = 0; i < count; i++) {
		real_t d = n.dot(vptr[i]);

		if (i == 0 || d > support_max) {
			support_max = d;
			vert_support_idx = i;
		}
	}

	return vptr[vert_support_idx];
}

void OrblitConcavePolygonShape3D::_cull_segment(int in_idx_arg, _SegmentCullParams *in_params) const {
	const BVH *params_bvh = &in_params->bvh[in_idx_arg];

	if (!params_bvh->aabb.intersects_segment(in_params->from, in_params->to)) {
		return;
	}

	if (params_bvh->face_index >= 0) {
		const Face *f = &in_params->faces[params_bvh->face_index];
		OrblitFaceShape3D *face = in_params->face;
		face->normal = f->normal;
		face->vertex[0] = in_params->vertices[f->indices[0]];
		face->vertex[1] = in_params->vertices[f->indices[1]];
		face->vertex[2] = in_params->vertices[f->indices[2]];

		Vector3 res;
		Vector3 normal;
		int face_index = params_bvh->face_index;
		if (face->intersect_segment(in_params->from, in_params->to, res, normal, face_index, true)) {
			real_t d = in_params->dir.dot(res) - in_params->dir.dot(in_params->from);
			if ((d > 0) && (d < in_params->min_d)) {
				in_params->min_d = d;
				in_params->result = res;
				in_params->normal = normal;
				in_params->face_index = face_index;
				in_params->collisions++;
			}
		}
	} else {
		if (params_bvh->left >= 0) {
			_cull_segment(params_bvh->left, in_params);
		}
		if (params_bvh->right >= 0) {
			_cull_segment(params_bvh->right, in_params);
		}
	}
}

bool OrblitConcavePolygonShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	if (faces.is_empty()) {
		return false;
	}

	// unlock data
	const Face *fr = faces.ptr();
	const Vector3 *vr = vertices.ptr();
	const BVH *br = bvh.ptr();

	OrblitFaceShape3D face;
	face.backface_collision = backface_collision && in_hit_back_faces;

	_SegmentCullParams params;
	params.from = in_begin;
	params.to = in_end_arg;
	params.dir = (in_end_arg - in_begin).normalized();

	params.faces = fr;
	params.vertices = vr;
	params.bvh = br;

	params.face = &face;

	// cull
	_cull_segment(0, &params);

	if (params.collisions > 0) {
		out_result = params.result;
		out_normal = params.normal;
		out_face_index = params.face_index;
		return true;
	} else {
		return false;
	}
}

bool OrblitConcavePolygonShape3D::intersect_point(const Vector3 &in_point) const {
	return false; //face is flat
}

Vector3 OrblitConcavePolygonShape3D::get_closest_point_to(const Vector3 &in_point) const {
	return Vector3();
}

bool OrblitConcavePolygonShape3D::_cull(int in_idx_arg, _CullParams *in_params) const {
	const BVH *params_bvh = &in_params->bvh[in_idx_arg];

	if (!in_params->aabb.intersects(params_bvh->aabb)) {
		return false;
	}

	if (params_bvh->face_index >= 0) {
		const Face *f = &in_params->faces[params_bvh->face_index];
		OrblitFaceShape3D *face = in_params->face;
		face->normal = f->normal;
		face->vertex[0] = in_params->vertices[f->indices[0]];
		face->vertex[1] = in_params->vertices[f->indices[1]];
		face->vertex[2] = in_params->vertices[f->indices[2]];
		face->active_features = f->active_features;
		if (in_params->callback(in_params->userdata, face)) {
			return true;
		}
	} else {
		if (params_bvh->left >= 0) {
			if (_cull(params_bvh->left, in_params)) {
				return true;
			}
		}

		if (params_bvh->right >= 0) {
			if (_cull(params_bvh->right, in_params)) {
				return true;
			}
		}
	}

	return false;
}

void OrblitConcavePolygonShape3D::cull(const AABB &in_local_aabb, QueryCallback in_callback, void *in_userdata, bool in_invert_backface_collision) const {
	// make matrix local to concave
	if (faces.is_empty()) {
		return;
	}

	AABB local_aabb = in_local_aabb;

	// unlock data
	const Face *fr = faces.ptr();
	const Vector3 *vr = vertices.ptr();
	const BVH *br = bvh.ptr();

	OrblitFaceShape3D face; // use this to send in the callback
	face.backface_collision = backface_collision;
	face.invert_backface_collision = in_invert_backface_collision;

	_CullParams params;
	params.aabb = local_aabb;
	params.face = &face;
	params.faces = fr;
	params.vertices = vr;
	params.bvh = br;
	params.callback = in_callback;
	params.userdata = in_userdata;

	// cull
	_cull(0, &params);
}

Vector3 OrblitConcavePolygonShape3D::get_moment_of_inertia(real_t in_mass) const {
	// use bad AABB approximation
	Vector3 extents = get_aabb().size * 0.5;

	return Vector3(
			(in_mass / 3.0) * (extents.y * extents.y + extents.z * extents.z),
			(in_mass / 3.0) * (extents.x * extents.x + extents.z * extents.z),
			(in_mass / 3.0) * (extents.x * extents.x + extents.y * extents.y));
}

struct _Volume_BVH_Element {
	AABB aabb;
	Vector3 center;
	int face_index = 0;
};

struct _Volume_BVH_CompareX {
	_FORCE_INLINE_ bool operator()(const _Volume_BVH_Element &a, const _Volume_BVH_Element &b) const {
		return a.center.x < b.center.x;
	}
};

struct _Volume_BVH_CompareY {
	_FORCE_INLINE_ bool operator()(const _Volume_BVH_Element &a, const _Volume_BVH_Element &b) const {
		return a.center.y < b.center.y;
	}
};

struct _Volume_BVH_CompareZ {
	_FORCE_INLINE_ bool operator()(const _Volume_BVH_Element &a, const _Volume_BVH_Element &b) const {
		return a.center.z < b.center.z;
	}
};

struct _Volume_BVH {
	AABB aabb;
	_Volume_BVH *left = nullptr;
	_Volume_BVH *right = nullptr;

	int face_index = 0;
};

_Volume_BVH *_volume_build_bvh(_Volume_BVH_Element *in_elements, int in_size_arg, int &count) {
	_Volume_BVH *bvh = heap_new(_Volume_BVH);

	if (in_size_arg == 1) {
		//leaf
		bvh->aabb = in_elements[0].aabb;
		bvh->left = nullptr;
		bvh->right = nullptr;
		bvh->face_index = in_elements->face_index;
		count++;
		return bvh;
	} else {
		bvh->face_index = -1;
	}

	AABB aabb;
	for (int i = 0; i < in_size_arg; i++) {
		if (i == 0) {
			aabb = in_elements[i].aabb;
		} else {
			aabb.merge_with(in_elements[i].aabb);
		}
	}
	bvh->aabb = aabb;
	switch (aabb.get_longest_axis_index()) {
		case 0: {
			SortArray<_Volume_BVH_Element, _Volume_BVH_CompareX> sort_x;
			sort_x.sort(in_elements, in_size_arg);

		} break;
		case 1: {
			SortArray<_Volume_BVH_Element, _Volume_BVH_CompareY> sort_y;
			sort_y.sort(in_elements, in_size_arg);
		} break;
		case 2: {
			SortArray<_Volume_BVH_Element, _Volume_BVH_CompareZ> sort_z;
			sort_z.sort(in_elements, in_size_arg);
		} break;
	}

	int split = in_size_arg / 2;
	bvh->left = _volume_build_bvh(in_elements, split, count);
	bvh->right = _volume_build_bvh(&in_elements[split], in_size_arg - split, count);

	//printf("branch at %p - %i: %i\n",bvh,count,bvh->face_index);
	count++;
	return bvh;
}

void OrblitConcavePolygonShape3D::_fill_bvh(_Volume_BVH *in_bvh_tree, BVH *in_bvh_array, int &in_idx_arg) {
	int idx = in_idx_arg;

	in_bvh_array[idx].aabb = in_bvh_tree->aabb;
	in_bvh_array[idx].face_index = in_bvh_tree->face_index;
	//printf("%p - %i: %i(%p)  -- %p:%p\n",%in_bvh_array[idx],in_idx_arg,in_bvh_array[i]->face_index,&in_bvh_tree->face_index,in_bvh_tree->left,in_bvh_tree->right);

	if (in_bvh_tree->left) {
		in_bvh_array[idx].left = ++in_idx_arg;
		_fill_bvh(in_bvh_tree->left, in_bvh_array, in_idx_arg);

	} else {
		in_bvh_array[in_idx_arg].left = -1;
	}

	if (in_bvh_tree->right) {
		in_bvh_array[idx].right = ++in_idx_arg;
		_fill_bvh(in_bvh_tree->right, in_bvh_array, in_idx_arg);

	} else {
		in_bvh_array[in_idx_arg].right = -1;
	}

	heap_delete(in_bvh_tree);
}

namespace {

// One edge of one face. Its ends are vertex numbers, ordered so that the same edge of the next face reads the same.
struct SeamEdge {
	uint64_t key = 0; // Hash of both ends. Most comparisons end here and never read a vertex.
	int from = 0;
	int to = 0;
	int slot = 0; // Face number times three, plus the edge number.
};

struct SeamEdgeOrder {
	const Vector3 *vertices = nullptr;

	bool operator()(const SeamEdge &in_a_arg, const SeamEdge &in_b_arg) const {
		if (in_a_arg.key != in_b_arg.key) {
			return in_a_arg.key < in_b_arg.key;
		}
		const Vector3 &a_from = vertices[in_a_arg.from];
		const Vector3 &b_from = vertices[in_b_arg.from];
		if (a_from != b_from) {
			return a_from < b_from;
		}
		return vertices[in_a_arg.to] < vertices[in_b_arg.to];
	}

	bool same_edge(const SeamEdge &in_a_arg, const SeamEdge &in_b_arg) const {
		return in_a_arg.key == in_b_arg.key && vertices[in_a_arg.from] == vertices[in_b_arg.from] && vertices[in_a_arg.to] == vertices[in_b_arg.to];
	}
};

} // namespace

OrblitSeamRule3D OrblitSeamRule3D::from_settings() {
	OrblitSeamRule3D rule;
	rule.enabled = GET_PROJECT_SETTING("physics/spatial/collisions/internal_edge_removal");
	rule.flat_cos = Math::cos(real_t(GET_PROJECT_SETTING("physics/spatial/collisions/active_edge_threshold")));
	return rule;
}

bool OrblitSeamRule3D::is_real_edge(const Vector3 &in_normal_a, const Vector3 &in_normal_b, const Vector3 &in_on_edge, const Vector3 &in_far_b) const {
	constexpr real_t FOLDED_COS = -0.99;
	const real_t cos_angle = in_normal_a.dot(in_normal_b);
	if (cos_angle < FOLDED_COS) {
		return true;
	}
	const bool convex = (in_far_b - in_on_edge).dot(in_normal_a) < 0.0;
	return convex && cos_angle < flat_cos;
}

void OrblitConcavePolygonShape3D::_find_seams() {
	const OrblitSeamRule3D rule = OrblitSeamRule3D::from_settings();
	if (!rule.enabled) {
		return;
	}
	const Vector3 *vertex = vertices.ptr();
	LocalVector<SeamEdge> edges;
	edges.reserve(faces.size() * 3);
	for (int face = 0; face < faces.size(); face++) {
		for (int edge = 0; edge < 3; edge++) {
			SeamEdge found;
			found.from = faces[face].indices[edge];
			found.to = faces[face].indices[(edge + 1) % 3];
			found.slot = face * 3 + edge;
			if (vertex[found.to] < vertex[found.from]) {
				SWAP(found.from, found.to);
			}
			found.key = (uint64_t(vertex[found.from].hash()) << 32) | vertex[found.to].hash();
			edges.push_back(found);
		}
	}

	SortArray<SeamEdge, SeamEdgeOrder> sorter;
	sorter.compare.vertices = vertex;
	sorter.sort(edges.ptr(), edges.size());

	// shortcut: only an edge of exactly two faces can be a seam, and the match is on exact vertex positions, so a
	// mesh that is not welded keeps every edge, weld it in the importer if that shows.
	Face *face_data = faces.ptrw();
	bool found_seam = false;
	uint32_t at = 0;
	while (at < edges.size()) {
		uint32_t end = at + 1;
		while (end < edges.size() && sorter.compare.same_edge(edges[at], edges[end])) {
			end++;
		}
		if (end - at == 2) {
			const SeamEdge &a = edges[at];
			const SeamEdge &b = edges[at + 1];
			const Face &face_a = face_data[a.slot / 3];
			const Face &face_b = face_data[b.slot / 3];
			const Vector3 &far_b = vertex[face_b.indices[(b.slot % 3 + 2) % 3]];
			if (!rule.is_real_edge(face_a.normal, face_b.normal, vertex[a.from], far_b)) {
				face_data[a.slot / 3].active_features &= uint8_t(~(1 << (a.slot % 3)));
				face_data[b.slot / 3].active_features &= uint8_t(~(1 << (b.slot % 3)));
				found_seam = true;
			}
		}
		at = end;
	}

	// Without a seam every corner keeps a real edge.
	if (found_seam) {
		_find_seam_corners();
	}
}

// A corner is a seam when no real edge of any face touches it. One face can see only its own two edges at a corner,
// and the real edge may belong to its neighbor. Corners are matched by hash. A clash only keeps a corner real.
void OrblitConcavePolygonShape3D::_find_seam_corners() {
	const Vector3 *vertex = vertices.ptr();
	Vector<uint32_t> real_corners;
	for (const Face &face : faces) {
		for (int edge = 0; edge < 3; edge++) {
			if (face.active_features & (1 << edge)) {
				real_corners.push_back(vertex[face.indices[edge]].hash());
				real_corners.push_back(vertex[face.indices[(edge + 1) % 3]].hash());
			}
		}
	}
	real_corners.sort();

	Face *face_data = faces.ptrw();
	for (int face = 0; face < faces.size(); face++) {
		for (int corner = 0; corner < 3; corner++) {
			const uint32_t hash = vertex[face_data[face].indices[corner]].hash();
			const int found = real_corners.bsearch(hash, true);
			if (found == real_corners.size() || real_corners[found] != hash) {
				face_data[face].active_features &= uint8_t(~(1 << (3 + corner)));
			}
		}
	}
}

void OrblitConcavePolygonShape3D::_setup(const Vector<Vector3> &in_faces, bool in_backface_collision) {
	int src_face_count = in_faces.size();
	if (src_face_count == 0) {
		configure(AABB());
		return;
	}
	RETURN_IF(src_face_count % 3);
	src_face_count /= 3;

	const Vector3 *facesr = in_faces.ptr();

	Vector<_Volume_BVH_Element> bvh_array;
	bvh_array.resize(src_face_count);

	_Volume_BVH_Element *bvh_arrayw = bvh_array.ptrw();

	faces.resize(src_face_count);
	Face *facesw = faces.ptrw();

	vertices.resize(src_face_count * 3);

	Vector3 *verticesw = vertices.ptrw();

	AABB _aabb;

	for (int i = 0; i < src_face_count; i++) {
		Face3 face(facesr[i * 3 + 0], facesr[i * 3 + 1], facesr[i * 3 + 2]);

		bvh_arrayw[i].aabb = face.get_aabb();
		bvh_arrayw[i].center = bvh_arrayw[i].aabb.get_center();
		bvh_arrayw[i].face_index = i;
		facesw[i].indices[0] = i * 3 + 0;
		facesw[i].indices[1] = i * 3 + 1;
		facesw[i].indices[2] = i * 3 + 2;
		facesw[i].normal = face.get_plane().normal;
		verticesw[i * 3 + 0] = face.vertex[0];
		verticesw[i * 3 + 1] = face.vertex[1];
		verticesw[i * 3 + 2] = face.vertex[2];
		if (i == 0) {
			_aabb = bvh_arrayw[i].aabb;
		} else {
			_aabb.merge_with(bvh_arrayw[i].aabb);
		}
	}

	int count = 0;
	_Volume_BVH *bvh_tree = _volume_build_bvh(bvh_arrayw, src_face_count, count);

	bvh.resize(count + 1);

	BVH *bvh_arrayw2 = bvh.ptrw();

	int idx = 0;
	_fill_bvh(bvh_tree, bvh_arrayw2, idx);

	backface_collision = in_backface_collision;
	_find_seams();

	configure(_aabb); // this type of shape has no margin
}

void OrblitConcavePolygonShape3D::set_data(const Variant &in_data_arg) {
	Dictionary d = in_data_arg;
	RETURN_IF(!d.has("faces"));

	_setup(d["faces"], d["backface_collision"]);
}

Variant OrblitConcavePolygonShape3D::get_data() const {
	Dictionary d;
	d["faces"] = get_faces();
	d["backface_collision"] = backface_collision;

	return d;
}

OrblitConcavePolygonShape3D::OrblitConcavePolygonShape3D() {
}

/* HEIGHT MAP SHAPE */

Vector<real_t> OrblitHeightMapShape3D::get_heights() const {
	return heights;
}

int OrblitHeightMapShape3D::get_width() const {
	return width;
}

int OrblitHeightMapShape3D::get_depth() const {
	return depth;
}

void OrblitHeightMapShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	//not very useful, but not very used either
	in_transform.xform(get_aabb()).project_range_in_plane(Plane(in_normal), out_min, out_max_arg);
}

Vector3 OrblitHeightMapShape3D::get_support(const Vector3 &in_normal) const {
	//not very useful, but not very used either
	return get_aabb().get_support(in_normal);
}

struct _HeightmapSegmentCullParams {
	Vector3 from;
	Vector3 to;
	Vector3 dir;

	Vector3 result;
	Vector3 normal;

	const OrblitHeightMapShape3D *heightmap = nullptr;
	OrblitFaceShape3D *face = nullptr;
};

struct _HeightmapGridCullState {
	real_t length = 0.0;
	real_t length_flat = 0.0;

	real_t dist = 0.0;
	real_t prev_dist = 0.0;

	int x = 0;
	int z = 0;
};

_FORCE_INLINE_ bool _heightmap_face_cull_segment(_HeightmapSegmentCullParams &in_params) {
	Vector3 res;
	Vector3 normal;
	int fi = -1;
	if (in_params.face->intersect_segment(in_params.from, in_params.to, res, normal, fi, true)) {
		in_params.result = res;
		in_params.normal = normal;

		return true;
	}

	return false;
}

// A hole in the map is stored as a NaN height. Its triangles have no surface to hit,
// and a normal made from them would only print a warning.
_FORCE_INLINE_ bool _heightmap_triangle_cull_segment(_HeightmapSegmentCullParams &in_params) {
	const Vector3 *vertex = in_params.face->vertex;
	if (!vertex[0].is_finite() || !vertex[1].is_finite() || !vertex[2].is_finite()) {
		return false;
	}
	in_params.face->normal = Plane(vertex[0], vertex[1], vertex[2]).normal;
	return _heightmap_face_cull_segment(in_params);
}

_FORCE_INLINE_ bool _heightmap_cell_cull_segment(_HeightmapSegmentCullParams &in_params, const _HeightmapGridCullState &in_state_arg) {
	// First triangle.
	in_params.heightmap->_get_point(in_state_arg.x, in_state_arg.z, in_params.face->vertex[0]);
	in_params.heightmap->_get_point(in_state_arg.x + 1, in_state_arg.z, in_params.face->vertex[1]);
	in_params.heightmap->_get_point(in_state_arg.x, in_state_arg.z + 1, in_params.face->vertex[2]);
	if (_heightmap_triangle_cull_segment(in_params)) {
		return true;
	}

	// Second triangle.
	in_params.face->vertex[0] = in_params.face->vertex[1];
	in_params.heightmap->_get_point(in_state_arg.x + 1, in_state_arg.z + 1, in_params.face->vertex[1]);
	return _heightmap_triangle_cull_segment(in_params);
}

_FORCE_INLINE_ bool _heightmap_chunk_cull_segment(_HeightmapSegmentCullParams &in_params, const _HeightmapGridCullState &in_state_arg) {
	const OrblitHeightMapShape3D::Range &chunk = in_params.heightmap->_get_bounds_chunk(in_state_arg.x, in_state_arg.z);

	Vector3 enter_pos;
	Vector3 exit_pos;

	if (in_state_arg.length_flat > CMP_EPSILON) {
		real_t flat_to_3d = in_state_arg.length / in_state_arg.length_flat;
		real_t enter_param = in_state_arg.prev_dist * flat_to_3d;
		real_t exit_param = in_state_arg.dist * flat_to_3d;
		enter_pos = in_params.from + in_params.dir * enter_param;
		exit_pos = in_params.from + in_params.dir * exit_param;
	} else {
		// Consider the ray vertical.
		// (though we shouldn't reach this often because there is an early check up-front)
		enter_pos = in_params.from;
		exit_pos = in_params.to;
	}

	// Transform positions to heightmap space.
	enter_pos *= OrblitHeightMapShape3D::BOUNDS_CHUNK_SIZE;
	exit_pos *= OrblitHeightMapShape3D::BOUNDS_CHUNK_SIZE;

	// We did enter the flat projection of the AABB,
	// but we have to check if we intersect it on the vertical axis.
	if ((enter_pos.y > chunk.max) && (exit_pos.y > chunk.max)) {
		return false;
	}
	if ((enter_pos.y < chunk.min) && (exit_pos.y < chunk.min)) {
		return false;
	}

	return in_params.heightmap->_intersect_grid_segment(_heightmap_cell_cull_segment, enter_pos, exit_pos, in_params.heightmap->width, in_params.heightmap->depth, in_params.heightmap->local_origin, in_params.result, in_params.normal);
}

template <typename ProcessFunction>
bool OrblitHeightMapShape3D::_intersect_grid_segment(ProcessFunction &in_process, const Vector3 &in_begin, const Vector3 &in_end_arg, int in_width_arg, int in_depth, const Vector3 &offset, Vector3 &out_point, Vector3 &out_normal) const {
	Vector3 delta = (in_end_arg - in_begin);
	real_t length = delta.length();

	if (length < CMP_EPSILON) {
		return false;
	}

	Vector3 local_begin = in_begin + offset;

	OrblitFaceShape3D face;
	face.backface_collision = false;

	_HeightmapSegmentCullParams params;
	params.from = in_begin;
	params.to = in_end_arg;
	params.dir = delta / length;
	params.heightmap = this;
	params.face = &face;

	_HeightmapGridCullState state;

	// Perform grid query from projected ray.
	Vector2 ray_dir_flat(delta.x, delta.z);
	state.length = length;
	state.length_flat = ray_dir_flat.length();

	if (state.length_flat < CMP_EPSILON) {
		ray_dir_flat = Vector2();
	} else {
		ray_dir_flat /= state.length_flat;
	}

	const int x_step = (ray_dir_flat.x > CMP_EPSILON) ? 1 : ((ray_dir_flat.x < -CMP_EPSILON) ? -1 : 0);
	const int z_step = (ray_dir_flat.y > CMP_EPSILON) ? 1 : ((ray_dir_flat.y < -CMP_EPSILON) ? -1 : 0);

	const real_t infinite = 1e20;
	const real_t delta_x = (x_step != 0) ? 1.f / Math::abs(ray_dir_flat.x) : infinite;
	const real_t delta_z = (z_step != 0) ? 1.f / Math::abs(ray_dir_flat.y) : infinite;

	real_t cross_x; // At which value of `param` we will cross a x-axis lane?
	real_t cross_z; // At which value of `param` we will cross a z-axis lane?

	// X initialization.
	if (x_step != 0) {
		if (x_step == 1) {
			cross_x = (Math::ceil(local_begin.x) - local_begin.x) * delta_x;
		} else {
			cross_x = (local_begin.x - Math::floor(local_begin.x)) * delta_x;
		}
	} else {
		cross_x = infinite; // Will never cross on X.
	}

	// Z initialization.
	if (z_step != 0) {
		if (z_step == 1) {
			cross_z = (Math::ceil(local_begin.z) - local_begin.z) * delta_z;
		} else {
			cross_z = (local_begin.z - Math::floor(local_begin.z)) * delta_z;
		}
	} else {
		cross_z = infinite; // Will never cross on Z.
	}

	int x = Math::floor(local_begin.x);
	int z = Math::floor(local_begin.z);

	// Workaround cases where the ray starts at an integer position.
	if (Math::is_zero_approx(cross_x)) {
		cross_x += delta_x;
		// If going backwards, we should ignore the position we would get by the above flooring,
		// because the ray is not heading in that direction.
		if (x_step == -1) {
			x -= 1;
		}
	}

	if (Math::is_zero_approx(cross_z)) {
		cross_z += delta_z;
		if (z_step == -1) {
			z -= 1;
		}
	}

	// Start inside the grid.
	int x_start = MAX(MIN(x, in_width_arg - 2), 0);
	int z_start = MAX(MIN(z, in_depth - 2), 0);

	// Adjust initial cross values.
	cross_x += delta_x * x_step * (x_start - x);
	cross_z += delta_z * z_step * (z_start - z);

	x = x_start;
	z = z_start;

	while (true) {
		state.prev_dist = state.dist;
		state.x = x;
		state.z = z;

		if (cross_x < cross_z) {
			// X lane.
			x += x_step;
			// Assign before advancing the param,
			// to be in sync with the initialization step.
			state.dist = cross_x;
			cross_x += delta_x;
		} else {
			// Z lane.
			z += z_step;
			state.dist = cross_z;
			cross_z += delta_z;
		}

		if (state.dist > state.length_flat) {
			state.dist = state.length_flat;
			if (in_process(params, state)) {
				out_point = params.result;
				out_normal = params.normal;
				return true;
			}
			break;
		}

		if (in_process(params, state)) {
			out_point = params.result;
			out_normal = params.normal;
			return true;
		}

		// Stop when outside the grid.
		if ((x < 0) || (z < 0) || (x >= in_width_arg - 1) || (z >= in_depth - 1)) {
			break;
		}
	}

	return false;
}

bool OrblitHeightMapShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_point, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	if (heights.is_empty()) {
		return false;
	}

	Vector3 local_begin = in_begin + local_origin;
	Vector3 local_end = in_end_arg + local_origin;

	// Quantize the ray begin/end.
	int begin_x = Math::floor(local_begin.x);
	int begin_z = Math::floor(local_begin.z);
	int end_x = Math::floor(local_end.x);
	int end_z = Math::floor(local_end.z);

	if ((begin_x == end_x) && (begin_z == end_z)) {
		// Simple case for rays that don't traverse the grid horizontally.
		// Just perform a test on the given cell.
		OrblitFaceShape3D face;
		face.backface_collision = in_hit_back_faces;

		_HeightmapSegmentCullParams params;
		params.from = in_begin;
		params.to = in_end_arg;
		params.dir = (in_end_arg - in_begin).normalized();

		params.heightmap = this;
		params.face = &face;

		_HeightmapGridCullState state;
		state.x = MAX(MIN(begin_x, width - 2), 0);
		state.z = MAX(MIN(begin_z, depth - 2), 0);
		if (_heightmap_cell_cull_segment(params, state)) {
			out_point = params.result;
			out_normal = params.normal;
			return true;
		}
	} else if (bounds_grid.is_empty()) {
		// Process all cells intersecting the flat projection of the ray.
		return _intersect_grid_segment(_heightmap_cell_cull_segment, in_begin, in_end_arg, width, depth, local_origin, out_point, out_normal);
	} else {
		Vector3 ray_diff = (in_end_arg - in_begin);
		real_t length_flat_sqr = ray_diff.x * ray_diff.x + ray_diff.z * ray_diff.z;
		if (length_flat_sqr < BOUNDS_CHUNK_SIZE * BOUNDS_CHUNK_SIZE) {
			// Don't use chunks, the ray is too short in the plane.
			return _intersect_grid_segment(_heightmap_cell_cull_segment, in_begin, in_end_arg, width, depth, local_origin, out_point, out_normal);
		} else {
			// The ray is long, run raycast on a higher-level grid.
			Vector3 bounds_from = in_begin / BOUNDS_CHUNK_SIZE;
			Vector3 bounds_to = in_end_arg / BOUNDS_CHUNK_SIZE;
			Vector3 bounds_offset = local_origin / BOUNDS_CHUNK_SIZE;
			// Plus 1 here to width and depth of the chunk because _intersect_grid_segment() is used by cell level as well,
			// and in _intersect_grid_segment() the loop will exit 1 early because for cell point triangle lookup, it dose x + 1, z + 1 etc for the vertex.
			int bounds_width = bounds_grid_width + 1;
			int bounds_depth = bounds_grid_depth + 1;
			return _intersect_grid_segment(_heightmap_chunk_cull_segment, bounds_from, bounds_to, bounds_width, bounds_depth, bounds_offset, out_point, out_normal);
		}
	}

	return false;
}

bool OrblitHeightMapShape3D::intersect_point(const Vector3 &in_point) const {
	return false;
}

Vector3 OrblitHeightMapShape3D::get_closest_point_to(const Vector3 &in_point) const {
	return Vector3();
}

void OrblitHeightMapShape3D::_get_cell(const Vector3 &in_point, int &out_x_arg, int &out_y_arg, int &out_z) const {
	const AABB &shape_aabb = get_aabb();

	Vector3 pos_local = shape_aabb.position + local_origin;

	Vector3 clamped_point(in_point);
	clamped_point = in_point.clamp(pos_local, pos_local + shape_aabb.size);

	out_x_arg = (clamped_point.x < 0.0) ? (clamped_point.x - 0.5) : (clamped_point.x + 0.5);
	out_y_arg = (clamped_point.y < 0.0) ? (clamped_point.y - 0.5) : (clamped_point.y + 0.5);
	out_z = (clamped_point.z < 0.0) ? (clamped_point.z - 0.5) : (clamped_point.z + 0.5);
}

// A hole in the map is stored as a NaN height. Its triangles have no surface to test.
static bool _cull_height_map_triangle(OrblitFaceShape3D &out_face, const Vector3 &in_a_arg, const Vector3 &in_b_arg, const Vector3 &in_c, OrblitConcaveShape3D::QueryCallback in_callback, void *in_userdata) {
	if (!in_a_arg.is_finite() || !in_b_arg.is_finite() || !in_c.is_finite()) {
		return false;
	}
	out_face.vertex[0] = in_a_arg;
	out_face.vertex[1] = in_b_arg;
	out_face.vertex[2] = in_c;
	out_face.normal = Plane(in_a_arg, in_b_arg, in_c).normal;
	return in_callback(in_userdata, &out_face);
}

void OrblitHeightMapShape3D::cull(const AABB &in_local_aabb, QueryCallback in_callback, void *in_userdata, bool in_invert_backface_collision) const {
	if (heights.is_empty()) {
		return;
	}

	AABB local_aabb = in_local_aabb;
	local_aabb.position += local_origin;

	// Quantize the aabb, and adjust the start/end ranges.
	int aabb_min[3];
	int aabb_max[3];
	_get_cell(local_aabb.position, aabb_min[0], aabb_min[1], aabb_min[2]);
	_get_cell(local_aabb.position + local_aabb.size, aabb_max[0], aabb_max[1], aabb_max[2]);

	// Expand the min/max quantized values.
	// This is to catch the case where the input aabb falls between grid points.
	for (int i = 0; i < 3; ++i) {
		aabb_min[i]--;
		aabb_max[i]++;
	}

	int start_x = MAX(0, aabb_min[0]);
	int end_x = MIN(width - 1, aabb_max[0]);
	int start_z = MAX(0, aabb_min[2]);
	int end_z = MIN(depth - 1, aabb_max[2]);

	OrblitFaceShape3D face;
	face.backface_collision = !in_invert_backface_collision;
	face.invert_backface_collision = in_invert_backface_collision;

	for (int z = start_z; z < end_z; z++) {
		for (int x = start_x; x < end_x; x++) {
			Vector3 p00;
			Vector3 p10;
			Vector3 p01;
			Vector3 p11;
			_get_point(x, z, p00);
			_get_point(x + 1, z, p10);
			_get_point(x, z + 1, p01);
			_get_point(x + 1, z + 1, p11);
			face.active_features = _get_face_features(x, z, false);
			if (_cull_height_map_triangle(face, p00, p10, p01, in_callback, in_userdata)) {
				return;
			}
			face.active_features = _get_face_features(x, z, true);
			if (_cull_height_map_triangle(face, p10, p11, p01, in_callback, in_userdata)) {
				return;
			}
		}
	}
}

Vector3 OrblitHeightMapShape3D::get_moment_of_inertia(real_t in_mass) const {
	// use bad AABB approximation
	Vector3 extents = get_aabb().size * 0.5;

	return Vector3(
			(in_mass / 3.0) * (extents.y * extents.y + extents.z * extents.z),
			(in_mass / 3.0) * (extents.x * extents.x + extents.z * extents.z),
			(in_mass / 3.0) * (extents.x * extents.x + extents.y * extents.y));
}

namespace {

constexpr uint8_t FEATURE_EDGE_X = 1 << 0;
constexpr uint8_t FEATURE_EDGE_Z = 1 << 1;
constexpr uint8_t FEATURE_DIAGONAL = 1 << 2;
constexpr uint8_t FEATURE_CORNER = 1 << 3;

struct FeatureSource {
	int dx;
	int dz;
	uint8_t bit;
};

// Where each of the six feature bits of a face comes from: three edges in order, then three corners.
constexpr FeatureSource LOWER_FEATURES[6] = { { 0, 0, FEATURE_EDGE_X }, { 0, 0, FEATURE_DIAGONAL }, { 0, 0, FEATURE_EDGE_Z }, { 0, 0, FEATURE_CORNER }, { 1, 0, FEATURE_CORNER }, { 0, 1, FEATURE_CORNER } };
constexpr FeatureSource UPPER_FEATURES[6] = { { 1, 0, FEATURE_EDGE_Z }, { 0, 1, FEATURE_EDGE_X }, { 0, 0, FEATURE_DIAGONAL }, { 1, 0, FEATURE_CORNER }, { 1, 1, FEATURE_CORNER }, { 0, 1, FEATURE_CORNER } };

// The edges and diagonals that meet at a point, as offsets of the point that stores them.
constexpr FeatureSource POINT_EDGES[6] = { { 0, 0, FEATURE_EDGE_X }, { -1, 0, FEATURE_EDGE_X }, { 0, 0, FEATURE_EDGE_Z }, { 0, -1, FEATURE_EDGE_Z }, { -1, 0, FEATURE_DIAGONAL }, { 0, -1, FEATURE_DIAGONAL } };

} // namespace

// The lower triangle of a cell is p00, p10, p01 and the upper one is p10, p11, p01, as in cull.
OrblitHeightMapShape3D::Triangle OrblitHeightMapShape3D::_get_triangle(int in_x_arg, int in_z, bool in_upper) const {
	Triangle triangle;
	if (in_x_arg < 0 || in_z < 0 || in_x_arg >= width - 1 || in_z >= depth - 1) {
		return triangle;
	}
	constexpr int LOWER[3][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 } };
	constexpr int UPPER[3][2] = { { 1, 0 }, { 1, 1 }, { 0, 1 } };
	const int (*corners)[2] = in_upper ? UPPER : LOWER;
	triangle.valid = true;
	for (int i = 0; i < 3; i++) {
		_get_point(in_x_arg + corners[i][0], in_z + corners[i][1], triangle.vertex[i]);
		triangle.valid = triangle.valid && triangle.vertex[i].is_finite();
	}
	if (triangle.valid) {
		triangle.normal = Plane(triangle.vertex[0], triangle.vertex[1], triangle.vertex[2]).normal;
	}
	return triangle;
}

void OrblitHeightMapShape3D::_fill_row(int in_z, CellRow &out_row_arg) const {
	out_row_arg.lower.resize(width + 1);
	out_row_arg.upper.resize(width + 1);
	for (int x = 0; x < width; x++) {
		out_row_arg.lower[x + 1] = _get_triangle(x, in_z, false);
		out_row_arg.upper[x + 1] = _get_triangle(x, in_z, true);
	}
}

uint8_t OrblitHeightMapShape3D::_get_edge_bits(int in_x_arg, const CellRow &in_row_arg, const CellRow &in_below, const OrblitSeamRule3D &in_rule) const {
	// An edge next to a hole or the rim of the grid is always real.
	const auto is_real_grid_edge = [&in_rule](const Triangle &in_a_arg, const Triangle &in_b_arg, const Vector3 &in_on_edge, const Vector3 &in_far_b) {
		return !in_a_arg.valid || !in_b_arg.valid || in_rule.is_real_edge(in_a_arg.normal, in_b_arg.normal, in_on_edge, in_far_b);
	};
	const Triangle &lower = in_row_arg.lower[in_x_arg + 1];
	const Triangle &upper = in_row_arg.upper[in_x_arg + 1];
	const Triangle &under = in_below.upper[in_x_arg + 1];
	const Triangle &left = in_row_arg.upper[in_x_arg];
	uint8_t bits = 0;
	if (is_real_grid_edge(lower, under, lower.vertex[0], under.vertex[0])) {
		bits |= FEATURE_EDGE_X;
	}
	if (is_real_grid_edge(lower, left, lower.vertex[0], left.vertex[2])) {
		bits |= FEATURE_EDGE_Z;
	}
	if (is_real_grid_edge(lower, upper, lower.vertex[1], upper.vertex[1])) {
		bits |= FEATURE_DIAGONAL;
	}
	return bits;
}

// A point off the grid counts as real, so the rim of the map keeps its corners.
bool OrblitHeightMapShape3D::_has_real_feature(int in_x_arg, int in_z, uint8_t in_bit) const {
	if (in_x_arg < 0 || in_z < 0 || in_x_arg >= width || in_z >= depth) {
		return true;
	}
	return (real_features[in_z * width + in_x_arg] & in_bit) != 0;
}

void OrblitHeightMapShape3D::_find_seams() {
	const OrblitSeamRule3D rule = OrblitSeamRule3D::from_settings();
	real_features.resize(width * depth);
	if (!rule.enabled) {
		real_features.fill(0xFF);
		return;
	}
	uint8_t *bits = real_features.ptrw();
	// Each triangle is built once. The row under the first row is off the grid, so it stays invalid.
	CellRow rows[2];
	rows[1].lower.resize(width + 1);
	rows[1].upper.resize(width + 1);
	for (int z = 0; z < depth; z++) {
		CellRow &row = rows[z % 2];
		_fill_row(z, row);
		for (int x = 0; x < width; x++) {
			bits[z * width + x] = _get_edge_bits(x, row, rows[(z + 1) % 2], rule);
		}
	}
	// A corner is a seam when no real edge touches it.
	for (int z = 0; z < depth; z++) {
		for (int x = 0; x < width; x++) {
			for (const FeatureSource &edge : POINT_EDGES) {
				if (_has_real_feature(x + edge.dx, z + edge.dz, edge.bit)) {
					bits[z * width + x] |= FEATURE_CORNER;
					break;
				}
			}
		}
	}
}

uint8_t OrblitHeightMapShape3D::_get_face_features(int in_x_arg, int in_z, bool in_upper) const {
	const FeatureSource *sources = in_upper ? UPPER_FEATURES : LOWER_FEATURES;
	uint8_t features = 0;
	for (int i = 0; i < 6; i++) {
		const uint8_t stored = real_features[(in_z + sources[i].dz) * width + in_x_arg + sources[i].dx];
		if ((stored & sources[i].bit) != 0) {
			features |= uint8_t(1 << i);
		}
	}
	return features;
}

void OrblitHeightMapShape3D::_build_accelerator() {
	bounds_grid.clear();

	bounds_grid_width = width / BOUNDS_CHUNK_SIZE;
	bounds_grid_depth = depth / BOUNDS_CHUNK_SIZE;

	if (width % BOUNDS_CHUNK_SIZE > 0) {
		++bounds_grid_width; // In case terrain size isn't dividable by chunk size.
	}

	if (depth % BOUNDS_CHUNK_SIZE > 0) {
		++bounds_grid_depth;
	}

	uint32_t bound_grid_size = (uint32_t)(bounds_grid_width * bounds_grid_depth);

	if (bound_grid_size < 2) {
		// Grid is empty or just one chunk.
		return;
	}

	bounds_grid.resize(bound_grid_size);

	// Compute min and max height for all chunks.
	for (int cz = 0; cz < bounds_grid_depth; ++cz) {
		int z0 = cz * BOUNDS_CHUNK_SIZE;

		for (int cx = 0; cx < bounds_grid_width; ++cx) {
			int x0 = cx * BOUNDS_CHUNK_SIZE;

			Range r;

			r.min = _get_height(x0, z0);
			r.max = r.min;

			// Compute min and max height for this chunk.
			// We have to include one extra cell to account for neighbors.
			// Here is why:
			// Say we have a flat terrain, and a plateau that fits a chunk perfectly.
			//
			//   Left        Right
			// 0---0---0---1---1---1
			// |   |   |   |   |   |
			// 0---0---0---1---1---1
			// |   |   |   |   |   |
			// 0---0---0---1---1---1
			//           x
			//
			// If the AABB for the Left chunk did not share vertices with the Right,
			// then we would fail collision tests at x due to a gap.
			//
			int z_max = MIN(z0 + BOUNDS_CHUNK_SIZE + 1, depth);
			int x_max = MIN(x0 + BOUNDS_CHUNK_SIZE + 1, width);
			for (int z = z0; z < z_max; ++z) {
				for (int x = x0; x < x_max; ++x) {
					real_t height = _get_height(x, z);
					if (height < r.min) {
						r.min = height;
					} else if (height > r.max) {
						r.max = height;
					}
				}
			}

			bounds_grid[cx + cz * bounds_grid_width] = r;
		}
	}
}

void OrblitHeightMapShape3D::_setup(const Vector<real_t> &in_heights, int in_width_arg, int in_depth, real_t in_min_height, real_t in_max_height) {
	heights = in_heights;
	width = in_width_arg;
	depth = in_depth;

	// Initialize aabb.
	AABB aabb_new;
	aabb_new.position = Vector3(0.0, in_min_height, 0.0);
	aabb_new.size = Vector3(in_width_arg - 1, in_max_height - in_min_height, in_depth - 1);

	// Initialize origin as the aabb center.
	local_origin = aabb_new.position + 0.5 * aabb_new.size;
	local_origin.y = 0.0;

	aabb_new.position -= local_origin;

	_build_accelerator();
	_find_seams();

	configure(aabb_new);
}

void OrblitHeightMapShape3D::set_data(const Variant &in_data_arg) {
	RETURN_IF(in_data_arg.get_type() != Variant::DICTIONARY);

	Dictionary d = in_data_arg;
	RETURN_IF(!d.has("width"));
	RETURN_IF(!d.has("depth"));
	RETURN_IF(!d.has("heights"));

	int width_new = d["width"];
	int depth_new = d["depth"];

	RETURN_IF(width_new <= 0.0);
	RETURN_IF(depth_new <= 0.0);

	Variant heights_variant = d["heights"];
	Vector<real_t> heights_buffer;
#ifdef REAL_T_IS_DOUBLE
	if (heights_variant.get_type() == Variant::PACKED_FLOAT64_ARRAY) {
#else
	if (heights_variant.get_type() == Variant::PACKED_FLOAT32_ARRAY) {
#endif
		// Ready-to-use heights can be passed.
		heights_buffer = heights_variant;
	} else if (heights_variant.get_type() == Variant::OBJECT) {
		// If an image is passed, we have to convert it.
		// This would be expensive to do with a script, so it's nice to have it here.
		Ref<Image> image = heights_variant;
		RETURN_IF(image.is_null());
		RETURN_IF(image->get_format() != Image::FORMAT_RF);

		PackedByteArray im_data = image->get_data();
		heights_buffer.resize(image->get_width() * image->get_height());

		real_t *w = heights_buffer.ptrw();
		real_t *rp = (real_t *)im_data.ptr();
		for (int i = 0; i < heights_buffer.size(); ++i) {
			w[i] = rp[i];
		}
	} else {
#ifdef REAL_T_IS_DOUBLE
		RETURN_AFTER_ERROR_MSG("Expected PackedFloat64Array or float Image.");
#else
		RETURN_AFTER_ERROR_MSG("Expected PackedFloat32Array or float Image.");
#endif
	}

	// Compute min and max heights or use precomputed values.
	real_t min_height = 0.0;
	real_t max_height = 0.0;
	if (d.has("min_height") && d.has("max_height")) {
		min_height = d["min_height"];
		max_height = d["max_height"];
	} else {
		// Read the new heights. The member still holds the previous ones. Holes are NaN and do not count.
		min_height = Math::INF;
		max_height = -Math::INF;
		for (int i = 0; i < heights_buffer.size(); ++i) {
			const real_t h = heights_buffer[i];
			if (Math::is_finite(h)) {
				min_height = MIN(min_height, h);
				max_height = MAX(max_height, h);
			}
		}
		if (min_height > max_height) {
			min_height = 0.0;
			max_height = 0.0;
		}
	}

	RETURN_IF(min_height > max_height);

	RETURN_IF(heights_buffer.size() != (width_new * depth_new));

	// If specified, min and max height will be used as precomputed values.
	_setup(heights_buffer, width_new, depth_new, min_height, max_height);
}

Variant OrblitHeightMapShape3D::get_data() const {
	Dictionary d;
	d["width"] = width;
	d["depth"] = depth;

	const AABB &shape_aabb = get_aabb();
	d["min_height"] = shape_aabb.position.y;
	d["max_height"] = shape_aabb.position.y + shape_aabb.size.y;

	d["heights"] = heights;

	return d;
}

OrblitHeightMapShape3D::OrblitHeightMapShape3D() {
}
