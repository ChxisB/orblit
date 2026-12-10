/**************************************************************************/
/*  collision_sat_box.cpp                                                 */

#include "collision_sat_pairs.h"

// A box against a box, a capsule and a hull.

using BoxBoxSearch = SatAxisSearch<OrblitBoxShape3D, OrblitBoxShape3D>;
using BoxCapsuleSearch = SatAxisSearch<OrblitBoxShape3D, OrblitCapsuleShape3D>;
using BoxHullSearch = SatAxisSearch<OrblitBoxShape3D, OrblitConvexPolygonShape3D>;

static bool _try_box_edge_crosses(BoxBoxSearch &io_search) {
	for (int i = 0; i < 3; i++) {
		const Vector3 line = io_search.xform_a().basis.get_column(i);
		for (int j = 0; j < 3; j++) {
			const Vector3 axis = line.cross(io_search.xform_b().basis.get_column(j));
			if (!Math::is_zero_approx(axis.length_squared()) && !io_search.try_axis(axis.normalized())) {
				return false;
			}
		}
	}
	return true;
}

// Rounded boxes can meet corner to corner or corner to edge, which no face or edge axis covers.
static bool _try_box_corner_axes(BoxBoxSearch &io_search) {
	const Transform3D &xform_a = io_search.xform_a();
	const Transform3D &xform_b = io_search.xform_b();
	const Vector3 offset = xform_b.origin - xform_a.origin;
	const Vector3 gap = sat_get_box_corner_toward(io_search.shape_a(), xform_a, offset) - sat_get_box_corner_toward(io_search.shape_b(), xform_b, -offset);
	if (!io_search.try_axis(gap.normalized())) {
		return false;
	}
	for (int i = 0; i < 3; i++) {
		const Vector3 line_a = xform_a.basis.get_column(i);
		const Vector3 line_b = xform_b.basis.get_column(i);
		if (!io_search.try_axis(gap.cross(line_a).cross(line_a).normalized()) || !io_search.try_axis(gap.cross(line_b).cross(line_b).normalized())) {
			return false;
		}
	}
	return true;
}

void sat_collide_box_box(const SatPair &in_pair) {
	BoxBoxSearch search(in_pair);
	if (search.try_cached_axis() &&
			search.try_basis_axes(search.xform_a().basis) &&
			search.try_basis_axes(search.xform_b().basis) &&
			_try_box_edge_crosses(search) &&
			(!search.has_margin() || _try_box_corner_axes(search))) {
		search.report();
	}
}

static bool _try_corners_against_side(BoxCapsuleSearch &io_search, const Vector3 &in_spine_axis) {
	Vector3 corners[8];
	sat_get_box_corners(io_search.shape_a(), io_search.xform_a(), corners);
	for (const Vector3 &corner : corners) {
		if (!io_search.try_axis(Plane(in_spine_axis).project(corner - io_search.xform_b().origin).normalized())) {
			return false;
		}
	}
	return true;
}

// The ball at each end of the capsule against the nearest corner and the edges there.
static bool _try_capsule_ends(BoxCapsuleSearch &io_search) {
	const Transform3D &box_xform = io_search.xform_a();
	const Vector3 spine = sat_get_capsule_spine(io_search.shape_b(), io_search.xform_b());
	for (int end = 0; end < 2; end++) {
		const Vector3 center = io_search.xform_b().origin + (end == 0 ? spine : -spine);
		const Vector3 corner = sat_get_box_corner_toward(io_search.shape_a(), box_xform, center - box_xform.origin);
		const Vector3 reach = (center - corner).normalized();
		if (!io_search.try_axis(reach)) {
			return false;
		}
		for (int i = 0; i < 3; i++) {
			const Vector3 line = box_xform.basis.get_column(i);
			if (!io_search.try_axis(reach.cross(line).cross(line).normalized())) {
				return false;
			}
		}
	}
	return true;
}

void sat_collide_box_capsule(const SatPair &in_pair) {
	BoxCapsuleSearch search(in_pair);
	const Basis &box_basis = search.xform_a().basis;
	const Vector3 spine_axis = search.xform_b().basis.get_column(1).normalized();
	if (search.try_cached_axis() &&
			search.try_basis_axes(box_basis) &&
			search.try_basis_crosses(box_basis, spine_axis) &&
			_try_corners_against_side(search, spine_axis) &&
			_try_capsule_ends(search)) {
		search.report();
	}
}

static bool _try_box_hull_edges(BoxHullSearch &io_search) {
	const Geometry3D::MeshData &mesh = io_search.shape_b().get_mesh();
	const Basis &hull_basis = io_search.xform_b().basis;
	const Vector3 *points = mesh.vertices.ptr();
	for (int i = 0; i < 3; i++) {
		const Vector3 line = io_search.xform_a().basis.get_column(i);
		for (const Geometry3D::MeshData::Edge &edge : mesh.edges) {
			const Vector3 hull_line = hull_basis.xform(points[edge.vertex_a]) - hull_basis.xform(points[edge.vertex_b]);
			if (!io_search.try_axis(line.cross(hull_line).normalized())) {
				return false;
			}
		}
	}
	return true;
}

static bool _try_hull_points(BoxHullSearch &io_search) {
	const Transform3D &box_xform = io_search.xform_a();
	for (const Vector3 &local : io_search.shape_b().get_mesh().vertices) {
		const Vector3 point = io_search.xform_b().xform(local);
		const Vector3 gap = sat_get_box_corner_toward(io_search.shape_a(), box_xform, point - box_xform.origin) - point;
		if (!io_search.try_axis(gap.normalized())) {
			return false;
		}
		for (int i = 0; i < 3; i++) {
			const Vector3 line = box_xform.basis.get_column(i);
			if (!io_search.try_axis(gap.cross(line).cross(line).normalized())) {
				return false;
			}
		}
	}
	return true;
}

static bool _try_box_points(BoxHullSearch &io_search) {
	const Geometry3D::MeshData &mesh = io_search.shape_b().get_mesh();
	const Transform3D &hull_xform = io_search.xform_b();
	Vector3 corners[8];
	sat_get_box_corners(io_search.shape_a(), io_search.xform_a(), corners);
	const Vector3 *points = mesh.vertices.ptr();
	for (const Vector3 &corner : corners) {
		for (const Geometry3D::MeshData::Edge &edge : mesh.edges) {
			const Vector3 from = hull_xform.xform(points[edge.vertex_a]);
			const Vector3 to = hull_xform.xform(points[edge.vertex_b]);
			const Vector3 line = to - from;
			if (!io_search.try_axis((corner - to).cross(line).cross(line).normalized())) {
				return false;
			}
		}
	}
	return true;
}

void sat_collide_box_hull(const SatPair &in_pair) {
	BoxHullSearch search(in_pair);
	if (search.try_cached_axis() &&
			search.try_basis_axes(search.xform_a().basis) &&
			search.try_hull_faces(search.shape_b().get_mesh(), search.xform_b()) &&
			_try_box_hull_edges(search) &&
			(!search.has_margin() || (_try_hull_points(search) && _try_box_points(search)))) {
		search.report();
	}
}
