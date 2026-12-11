/**************************************************************************/
/*  collision_sat_cylinder.cpp                                            */

#include "collision_sat_pairs.h"

// Everything with a cylinder or its end circles.
//
// The separating axes of a cylinder and the contacts on its circles are based on ODE colliders.
// The code is altered from those colliders.

/*
 *	Cylinder-trimesh and Cylinder-box colliders by Alen Ladavac
 *   Ported to ODE by Nguyen Binh
 */

/*************************************************************************
 *                                                                       *
 * Open Dynamics Engine, Copyright (C) 2001-2003 Russell L. Smith.       *
 * All rights reserved.  Email: russ@q12.org   Web: www.q12.org          *
 *                                                                       *
 * This library is free software; you can redistribute it and/or         *
 * modify it under the terms of EITHER:                                  *
 *   (1) The GNU Lesser General Public License as published by the Free  *
 *       Software Foundation; either version 2.1 of the License, or (at  *
 *       your option) any later version. The text of the GNU Lesser      *
 *       General Public License is included with this library in the     *
 *       file LICENSE.TXT.                                               *
 *   (2) The BSD-style license that is included with this library in     *
 *       the file LICENSE-BSD.TXT.                                       *
 *                                                                       *
 * This library is distributed in the hope that it will be useful,       *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the files    *
 * LICENSE.TXT and LICENSE-BSD.TXT for more details.                     *
 *                                                                       *
 *************************************************************************/

static constexpr int MAX_CUT_POINTS = 32;

using CylinderCylinderSearch = SatAxisSearch<OrblitCylinderShape3D, OrblitCylinderShape3D>;
using CylinderHullSearch = SatAxisSearch<OrblitCylinderShape3D, OrblitConvexPolygonShape3D>;
using BoxCylinderSearch = SatAxisSearch<OrblitBoxShape3D, OrblitCylinderShape3D>;
using CylinderTriangleSearch = SatAxisSearch<OrblitCylinderShape3D, OrblitFaceShape3D>;

// A circle feature is its center and the ends of two radii at right angles.
struct SatCircle {
	Vector3 center;
	Vector3 side;
	Vector3 up;
	real_t radius;
	Vector3 normal;

	explicit SatCircle(const SatFeature &in_feature) :
			center(in_feature.points[0]),
			side(in_feature.points[1] - center),
			up(in_feature.points[2] - center),
			radius(side.length()),
			normal(side.cross(up).normalized()) {}

	_FORCE_INLINE_ Plane get_plane() const { return Plane(normal, center); }
};

// Adds the points where the line of the edge enters and leaves the circle, when they are inside the edge.
static int _add_rim_crossings(const SatCircle &in_circle, const SatFeature &in_edge, Vector3 *io_points, int in_count) {
	const Plane plane = in_circle.get_plane();
	const Vector3 start = plane.project(in_edge.points[0]);
	const Vector3 from_center = start - in_circle.center;
	const Vector3 line = plane.project(in_edge.points[1]) - start;

	// Where the distance from the center equals the radius: a t^2 + b t + c = 0.
	const real_t a = line.length_squared();
	const real_t b = 2.0 * from_center.dot(line);
	const real_t c = from_center.length_squared() - in_circle.radius * in_circle.radius;
	real_t root = b * b - 4.0 * a * c;
	if (!(root >= 0)) {
		return in_count;
	}
	root = Math::sqrt(root);

	const Vector3 step = in_edge.points[1] - in_edge.points[0];
	const real_t enter = (-b - root) / (2.0 * a);
	const real_t leave = (-b + root) / (2.0 * a);
	int count = in_count;
	if ((enter > 0.0) && (enter < 1.0)) {
		io_points[count++] = in_edge.points[0] + enter * step;
	}
	// Two points are all an edge can give.
	if (count < 2 && (leave > 0.0) && (leave < 1.0) && !Math::is_equal_approx(enter, leave)) {
		io_points[count++] = in_edge.points[0] + leave * step;
	}
	return count;
}

void sat_touch_edge_circle(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink) {
	const SatCircle circle(in_b);
	const Plane plane = circle.get_plane();

	Vector3 points[2];
	int count = 0;
	for (int i = 0; i < 2; i++) {
		if ((plane.project(in_a.points[i]) - circle.center).length_squared() <= circle.radius * circle.radius) {
			points[count++] = in_a.points[i];
		}
	}
	if (count < 2) {
		count = _add_rim_crossings(circle, in_a, points, count);
	}

	for (int i = 0; i < count; i++) {
		io_sink.emit_onto(plane, points[i]);
	}
}

void sat_touch_face_circle(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink) {
	const SatCircle circle(in_b);

	// First clip the face by the circle as an octagon.
	SatFeature octagon;
	octagon.type = OrblitShape3D::FEATURE_FACE;
	octagon.count = 8;
	const real_t turn = 2.0 * Math::PI / octagon.count;
	for (int i = 0; i < octagon.count; i++) {
		Vector3 point = circle.center;
		point += circle.side * Math::cos(i * turn);
		point += circle.up * Math::sin(i * turn);
		octagon.points[i] = point;
	}
	sat_touch_face_face(in_a, octagon, io_sink);

	// Then cut the face by the plane of the circle.
	const Plane plane = circle.get_plane();
	Vector3 points[MAX_CUT_POINTS];
	int count = 0;
	for (int i = 0; i < in_a.count; i++) {
		const Vector3 &from = in_a.points[i];
		const Vector3 &to = in_a.points[(i + 1) % in_a.count];
		const real_t from_height = plane.distance_to(from);
		const real_t to_height = plane.distance_to(to);

		// Uses the plane's distance from the world origin, so which points count depends on where the cylinder is.
		if (from_height * plane.d >= 0) {
			RETURN_IF(count >= MAX_CUT_POINTS);
			points[count++] = from;
		}
		if (from_height * to_height < 0) {
			RETURN_IF(count >= MAX_CUT_POINTS);
			points[count++] = sat_plane_crossing(plane, from, to);
		}
	}

	for (int i = 0; i < count; i++) {
		io_sink.emit_onto(plane, points[i]);
	}
}

// Two points where the rims cross and the furthest point of each circle toward the other.
static int _add_overlap_points(const SatCircle &in_a, const SatCircle &in_b, Vector3 *out_points) {
	const Vector3 between = in_b.center - in_a.center;
	const Vector3 lift = in_a.normal.dot(between) * in_a.normal; // The part of the offset square to circle A.
	Vector3 toward = between - lift;
	const real_t distance = toward.length();
	if (Math::is_zero_approx(distance)) {
		return 0;
	}
	toward /= distance;
	// One circle lies inside the other.
	if (!((distance > in_a.radius - in_b.radius) && (distance > in_b.radius - in_a.radius))) {
		return 0;
	}

	const real_t radius_a_sq = in_a.radius * in_a.radius;
	const real_t radius_b_sq = in_b.radius * in_b.radius;
	const real_t distance_sq = distance * distance;
	const real_t along = (1.0 + (radius_a_sq - radius_b_sq) / distance_sq) * 0.5;
	const real_t height = Math::sqrt(MAX(radius_a_sq - distance_sq * along * along, 0.0));
	const Vector3 midpoint = in_a.center + along * toward * distance;
	const Vector3 half_chord = height * in_a.normal.cross(toward);

	out_points[0] = midpoint + half_chord;
	out_points[1] = midpoint - half_chord;
	out_points[2] = in_a.center + toward * in_a.radius;
	out_points[3] = in_b.center - toward * in_b.radius - lift;
	return 4;
}

// Three points evenly spaced on the smaller circle, moved into the plane of circle A.
static int _add_inner_points(const SatCircle &in_a, const SatCircle &in_b, Vector3 *out_points) {
	const bool a_is_inner = in_a.radius < in_b.radius;
	const SatCircle &inner = a_is_inner ? in_a : in_b;
	const Vector3 lift = in_a.normal.dot(in_b.center - in_a.center) * in_a.normal;
	for (int i = 0; i < 3; i++) {
		Vector3 point = inner.center;
		point += inner.side * Math::cos(2.0 * Math::PI * i / 3.0);
		point += inner.up * Math::sin(2.0 * Math::PI * i / 3.0);
		out_points[i] = a_is_inner ? point : point - lift;
	}
	return 3;
}

void sat_touch_circle_circle(const SatFeature &in_a, const SatFeature &in_b, SatContactSink &io_sink) {
	const SatCircle a(in_a);
	const SatCircle b(in_b);

	Vector3 points[4];
	int count = _add_overlap_points(a, b, points);
	if (count == 0) {
		count = _add_inner_points(a, b, points);
	}

	const Plane plane_b = b.get_plane();
	for (int i = 0; i < count; i++) {
		io_sink.emit_onto(plane_b, points[i]);
	}
}

static Vector3 _get_nearest_on_cylinder(const OrblitCylinderShape3D &in_cylinder, const Transform3D &in_xform, const Vector3 &in_point) {
	const Vector3 local = in_xform.affine_inverse().xform(in_point);
	Vector3 nearest = local;
	const real_t from_axis = Math::sqrt(local.x * local.x + local.z * local.z);
	if (from_axis > in_cylinder.get_radius()) {
		const real_t shrink = in_cylinder.get_radius() / from_axis;
		nearest.x *= shrink;
		nearest.z *= shrink;
	}
	const real_t half_height = in_cylinder.get_height() / 2;
	nearest.y = MIN(MAX(local.y, -half_height), half_height);
	return in_xform.xform(nearest);
}

void sat_collide_sphere_cylinder(const SatPair &in_pair) {
	const OrblitSphereShape3D &sphere = *static_cast<const OrblitSphereShape3D *>(in_pair.shape_a);
	const OrblitCylinderShape3D &cylinder = *static_cast<const OrblitCylinderShape3D *>(in_pair.shape_b);
	const Vector3 &center = in_pair.xform_a->origin;
	const real_t radius = sphere.get_radius() * sat_get_scale(*in_pair.xform_a);
	sat_touch_sphere_point(in_pair, { center, radius }, _get_nearest_on_cylinder(cylinder, *in_pair.xform_b, center));
}

// Treats the capsule as the one ball on its spine that is nearest to the axis of the cylinder.
void sat_collide_capsule_cylinder(const SatPair &in_pair) {
	const OrblitCapsuleShape3D &capsule = *static_cast<const OrblitCapsuleShape3D *>(in_pair.shape_a);
	const OrblitCylinderShape3D &cylinder = *static_cast<const OrblitCylinderShape3D *>(in_pair.shape_b);
	const Vector3 &middle_a = in_pair.xform_a->origin;
	const Vector3 &middle_b = in_pair.xform_b->origin;
	const Vector3 spine = sat_get_capsule_spine(capsule, *in_pair.xform_a);
	const Vector3 axis = in_pair.xform_b->basis.get_column(1) * (cylinder.get_height() * 0.5);

	Vector3 on_spine;
	Vector3 on_axis;
	Geometry3D::get_closest_points_between_segments(middle_a + spine, middle_a - spine, middle_b + axis, middle_b - axis, on_spine, on_axis);
	const real_t radius = capsule.get_radius() * sat_get_scale(*in_pair.xform_a);
	sat_touch_sphere_point(in_pair, { on_spine, radius }, _get_nearest_on_cylinder(cylinder, *in_pair.xform_b, on_spine));
}

// The caps and the sides of both cylinders.
static bool _try_cylinder_axes(CylinderCylinderSearch &io_search, const Vector3 &in_axis_a, const Vector3 &in_axis_b) {
	const Vector3 between = io_search.xform_b().origin - io_search.xform_a().origin;
	return io_search.try_axis(in_axis_a.normalized()) &&
			io_search.try_axis(in_axis_b.normalized()) &&
			io_search.try_axis(in_axis_a.cross(between).cross(in_axis_a).normalized()) &&
			io_search.try_axis(in_axis_b.cross(between).cross(in_axis_b).normalized());
}

void sat_collide_cylinder_cylinder(const SatPair &in_pair) {
	CylinderCylinderSearch search(in_pair);
	const Vector3 axis_a = search.xform_a().basis.get_column(1);
	const Vector3 axis_b = search.xform_b().basis.get_column(1);
	if (!search.try_cached_axis() || !_try_cylinder_axes(search, axis_a, axis_b)) {
		return;
	}
	// Parallel cylinders are covered by the axes above, and GJK degenerates on them without a margin.
	const bool parallel = Math::is_zero_approx(axis_a.cross(axis_b).cross(axis_b).dot(axis_a));
	if (parallel || search.try_solver_axis()) {
		search.report();
	}
}

void sat_collide_cylinder_hull(const SatPair &in_pair) {
	CylinderHullSearch search(in_pair);
	if (search.try_solver_axis()) {
		search.report();
	}
}

// One end of a cylinder.
struct SatCap {
	Vector3 center;
	Vector3 axis;
};

// The axis square to an edge and to the rim where the line of the edge crosses the plane of the cap.
static bool _get_rim_axis(const Vector3 &in_from, const Vector3 &in_to, const SatCap &in_cap, Vector3 &out_axis) {
	const Vector3 line = (in_to - in_from).normalized();
	const real_t climb = line.dot(in_cap.axis);
	if (Math::is_zero_approx(climb)) {
		return false;
	}
	const real_t rise = (in_cap.center - in_from).dot(in_cap.axis);
	const Vector3 crossing = in_from + line * rise / climb;
	const Vector3 tangent = (in_cap.center - crossing).cross(in_cap.axis);
	out_axis = tangent.cross(line);
	return true;
}

static bool _try_box_cylinder_sides(BoxCylinderSearch &io_search, const Vector3 (&in_corners)[8], const Vector3 &in_axis) {
	for (const Vector3 &corner : in_corners) {
		if (!io_search.try_axis(Plane(in_axis).project(corner - io_search.xform_b().origin).normalized())) {
			return false;
		}
	}
	return true;
}

static bool _try_box_cylinder_rims(BoxCylinderSearch &io_search, const Vector3 (&in_corners)[8], const Vector3 &in_axis) {
	// The twelve edges of a box as pairs of corner indices.
	static constexpr int EDGES[12][2] = { { 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 }, { 0, 2 }, { 1, 3 }, { 4, 6 }, { 5, 7 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
	const Vector3 half_axis = in_axis * (io_search.shape_b().get_height() * 0.5);
	for (int end = 0; end < 2; end++) {
		const SatCap cap = { io_search.xform_b().origin + (end == 0 ? half_axis : -half_axis), in_axis };
		for (const int (&edge)[2] : EDGES) {
			Vector3 axis;
			if (_get_rim_axis(in_corners[edge[0]], in_corners[edge[1]], cap, axis) && !io_search.try_axis(axis.normalized())) {
				return false;
			}
		}
	}
	return true;
}

void sat_collide_box_cylinder(const SatPair &in_pair) {
	BoxCylinderSearch search(in_pair);
	const Basis &box_basis = search.xform_a().basis;
	const Vector3 axis = search.xform_b().basis.get_column(1).normalized();
	if (!search.try_cached_axis() || !search.try_basis_axes(box_basis) || !search.try_axis(axis) || !search.try_basis_crosses(box_basis, axis)) {
		return;
	}
	Vector3 corners[8];
	sat_get_box_corners(search.shape_a(), search.xform_a(), corners);
	if (_try_box_cylinder_sides(search, corners, axis) && _try_box_cylinder_rims(search, corners, axis)) {
		search.report();
	}
}

static bool _try_triangle_against_side(CylinderTriangleSearch &io_search, const SatTriangle &in_triangle, const Vector3 &in_axis) {
	for (int i = 0; i < 3; i++) {
		const Vector3 across = (in_triangle.vertex[i] - in_triangle.vertex[(i + 1) % 3]).cross(in_axis);
		if (!Math::is_zero_approx(across.length_squared()) && !io_search.try_axis(in_triangle.facing(across).normalized())) {
			return false;
		}
	}
	for (const Vector3 &corner : in_triangle.vertex) {
		if (!io_search.try_axis(in_triangle.facing(Plane(in_axis).project(corner - io_search.xform_a().origin).normalized()))) {
			return false;
		}
	}
	return true;
}

static bool _try_triangle_against_rims(CylinderTriangleSearch &io_search, const SatTriangle &in_triangle, const Vector3 &in_axis) {
	const Vector3 half_axis = in_axis * (io_search.shape_a().get_height() * 0.5);
	for (int end = 0; end < 2; end++) {
		const SatCap cap = { io_search.xform_a().origin + (end == 0 ? half_axis : -half_axis), in_axis };
		for (int i = 0; i < 3; i++) {
			Vector3 axis;
			if (_get_rim_axis(in_triangle.vertex[i], in_triangle.vertex[(i + 1) % 3], cap, axis) && !io_search.try_axis(in_triangle.facing(axis).normalized())) {
				return false;
			}
		}
	}
	return true;
}

void sat_collide_cylinder_triangle(const SatPair &in_pair) {
	CylinderTriangleSearch search(in_pair);
	if (!search.try_cached_axis()) {
		return;
	}
	const SatTriangle triangle(search.shape_b(), search.xform_b());
	if (!search.try_axis(triangle.normal)) {
		return;
	}
	const Vector3 axis = triangle.facing(search.xform_a().basis.get_column(1).normalized());
	if (search.try_axis(axis) && _try_triangle_against_side(search, triangle, axis) && _try_triangle_against_rims(search, triangle, axis)) {
		search.report_triangle(triangle);
	}
}
