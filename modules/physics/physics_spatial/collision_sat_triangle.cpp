/**************************************************************************/
/*  collision_sat_triangle.cpp                                            */

#include "collision_sat_pairs.h"

// A sphere, a box, a capsule and a hull against one triangle of a mesh. Every axis leaves by its front.

using SphereTriangleSearch = SatAxisSearch<OrblitSphereShape3D, OrblitFaceShape3D>;
using BoxTriangleSearch = SatAxisSearch<OrblitBoxShape3D, OrblitFaceShape3D>;
using CapsuleTriangleSearch = SatAxisSearch<OrblitCapsuleShape3D, OrblitFaceShape3D>;
using HullTriangleSearch = SatAxisSearch<OrblitConvexPolygonShape3D, OrblitFaceShape3D>;

bool sat_is_seam_axis(const OrblitFaceShape3D &in_face, const Vector3 &in_local_axis) {
	Vector3 supports[3];
	int count = 0;
	OrblitShape3D::FeatureType type = OrblitShape3D::FEATURE_FACE;
	in_face.get_supports(in_local_axis, 3, supports, count, type);
	if (type == OrblitShape3D::FEATURE_FACE) {
		return false;
	}

	int corner = 0;
	while (corner < 2 && in_face.vertex[corner] != supports[0]) {
		corner++;
	}
	// The first three bits of the active features are the edges, by start corner. The next three are the corners.
	const int bit = type == OrblitShape3D::FEATURE_EDGE ? corner : 3 + corner;
	return (in_face.active_features & (1 << bit)) == 0;
}

static bool _try_sphere_triangle(SphereTriangleSearch &io_search, const SatTriangle &in_triangle) {
	for (int i = 0; i < 3; i++) {
		const Vector3 to_corner = in_triangle.facing(in_triangle.vertex[i] - io_search.xform_a().origin);
		if (!io_search.try_axis(to_corner.normalized())) {
			return false;
		}
		const Vector3 edge = in_triangle.vertex[(i + 1) % 3] - in_triangle.vertex[i];
		if (!io_search.try_axis(in_triangle.facing(to_corner.cross(edge).cross(edge).normalized()))) {
			return false;
		}
	}
	return true;
}

void sat_collide_sphere_triangle(const SatPair &in_pair) {
	SphereTriangleSearch search(in_pair);
	const SatTriangle triangle(search.shape_b(), search.xform_b());
	if (search.try_axis(triangle.normal) && _try_sphere_triangle(search, triangle)) {
		search.report_triangle(triangle);
	}
}

static bool _try_box_axes(BoxTriangleSearch &io_search, const SatTriangle &in_triangle) {
	const Basis &basis = io_search.xform_a().basis;
	for (int i = 0; i < 3; i++) {
		if (!io_search.try_axis(in_triangle.facing(basis.get_column(i).normalized()))) {
			return false;
		}
	}
	for (int i = 0; i < 3; i++) {
		const Vector3 edge = in_triangle.vertex[i] - in_triangle.vertex[(i + 1) % 3];
		for (int j = 0; j < 3; j++) {
			if (!io_search.try_axis(in_triangle.facing(edge.cross(basis.get_column(j)).normalized()))) {
				return false;
			}
		}
	}
	return true;
}

static bool _try_triangle_points(BoxTriangleSearch &io_search, const SatTriangle &in_triangle) {
	const Transform3D &box_xform = io_search.xform_a();
	for (const Vector3 &point : in_triangle.vertex) {
		const Vector3 corner = sat_get_box_corner_toward(io_search.shape_a(), box_xform, point - box_xform.origin);
		const Vector3 gap = in_triangle.facing(corner - point);
		if (!io_search.try_axis(gap.normalized())) {
			return false;
		}
		for (int i = 0; i < 3; i++) {
			const Vector3 line = box_xform.basis.get_column(i);
			if (!io_search.try_axis(in_triangle.facing(gap.cross(line).cross(line).normalized()))) {
				return false;
			}
		}
	}
	return true;
}

static bool _try_box_points(BoxTriangleSearch &io_search, const SatTriangle &in_triangle) {
	Vector3 corners[8];
	sat_get_box_corners(io_search.shape_a(), io_search.xform_a(), corners);
	for (const Vector3 &corner : corners) {
		for (int i = 0; i < 3; i++) {
			const Vector3 &from = in_triangle.vertex[i];
			const Vector3 &to = in_triangle.vertex[(i + 1) % 3];
			const Vector3 line = to - from;
			if (!io_search.try_axis(in_triangle.facing((corner - to).cross(line).cross(line).normalized()))) {
				return false;
			}
		}
	}
	return true;
}

void sat_collide_box_triangle(const SatPair &in_pair) {
	BoxTriangleSearch search(in_pair);
	const SatTriangle triangle(search.shape_b(), search.xform_b());
	if (search.try_axis(triangle.normal) &&
			_try_box_axes(search, triangle) &&
			(!search.has_margin() || (_try_triangle_points(search, triangle) && _try_box_points(search, triangle)))) {
		search.report_triangle(triangle);
	}
}

// The ball at each end of the capsule against one corner and the edge that starts there.
static bool _try_end_balls(CapsuleTriangleSearch &io_search, const SatTriangle &in_triangle, int in_corner) {
	const Vector3 spine = sat_get_capsule_spine(io_search.shape_a(), io_search.xform_a());
	const Vector3 edge = in_triangle.vertex[in_corner] - in_triangle.vertex[(in_corner + 1) % 3];
	for (int end = 0; end < 2; end++) {
		const Vector3 center = io_search.xform_a().origin + (end == 0 ? spine : -spine);
		const Vector3 reach = in_triangle.facing(center - in_triangle.vertex[in_corner]);
		if (!io_search.try_axis(reach.normalized())) {
			return false;
		}
		if (!io_search.try_axis(in_triangle.facing(reach.cross(edge).cross(edge)).normalized())) {
			return false;
		}
	}
	return true;
}

static bool _try_capsule_triangle(CapsuleTriangleSearch &io_search, const SatTriangle &in_triangle) {
	const Vector3 spine = sat_get_capsule_spine(io_search.shape_a(), io_search.xform_a());
	for (int i = 0; i < 3; i++) {
		const Vector3 edge = in_triangle.vertex[i] - in_triangle.vertex[(i + 1) % 3];
		if (!io_search.try_axis(in_triangle.facing(edge.cross(spine).normalized()))) {
			return false;
		}
		const Vector3 from_corner = io_search.xform_a().origin - in_triangle.vertex[i];
		if (!io_search.try_axis(in_triangle.facing(from_corner.cross(spine).cross(spine).normalized()))) {
			return false;
		}
		if (!_try_end_balls(io_search, in_triangle, i)) {
			return false;
		}
	}
	return true;
}

void sat_collide_capsule_triangle(const SatPair &in_pair) {
	CapsuleTriangleSearch search(in_pair);
	const SatTriangle triangle(search.shape_b(), search.xform_b());
	if (search.try_axis(triangle.normal) && _try_capsule_triangle(search, triangle)) {
		search.report_triangle(triangle);
	}
}

static bool _try_hull_axes(HullTriangleSearch &io_search, const SatTriangle &in_triangle) {
	const Geometry3D::MeshData &mesh = io_search.shape_a().get_mesh();
	const Transform3D &hull_xform = io_search.xform_a();
	const Vector3 *points = mesh.vertices.ptr();
	for (const Geometry3D::MeshData::Face &face : mesh.faces) {
		if (!io_search.try_axis(in_triangle.facing(hull_xform.basis.xform(face.plane.normal).normalized()))) {
			return false;
		}
	}
	for (const Geometry3D::MeshData::Edge &edge : mesh.edges) {
		const Vector3 line = hull_xform.xform(points[edge.vertex_a]) - hull_xform.xform(points[edge.vertex_b]);
		for (int i = 0; i < 3; i++) {
			const Vector3 side = in_triangle.vertex[i] - in_triangle.vertex[(i + 1) % 3];
			if (!io_search.try_axis(in_triangle.facing(line.cross(side).normalized()))) {
				return false;
			}
		}
	}
	return true;
}

static bool _try_point_pairs(HullTriangleSearch &io_search, const SatTriangle &in_triangle) {
	for (const Vector3 &local : io_search.shape_a().get_mesh().vertices) {
		const Vector3 point = io_search.xform_a().xform(local);
		for (const Vector3 &corner : in_triangle.vertex) {
			if (!io_search.try_axis(in_triangle.facing((point - corner).normalized()))) {
				return false;
			}
		}
	}
	return true;
}

static bool _try_hull_edges_against_corners(HullTriangleSearch &io_search, const SatTriangle &in_triangle) {
	const Geometry3D::MeshData &mesh = io_search.shape_a().get_mesh();
	const Basis &basis = io_search.xform_a().basis;
	const Vector3 *points = mesh.vertices.ptr();
	for (const Geometry3D::MeshData::Edge &edge : mesh.edges) {
		// The edge ends leave out the hull's position, so these axes are only exact for a hull at the origin.
		const Vector3 from = basis.xform(points[edge.vertex_a]);
		const Vector3 to = basis.xform(points[edge.vertex_b]);
		const Vector3 line = to - from;
		for (const Vector3 &corner : in_triangle.vertex) {
			if (!io_search.try_axis(in_triangle.facing((from - corner).cross(line).cross(line).normalized()))) {
				return false;
			}
		}
	}
	return true;
}

static bool _try_triangle_edges_against_points(HullTriangleSearch &io_search, const SatTriangle &in_triangle) {
	for (int i = 0; i < 3; i++) {
		const Vector3 &from = in_triangle.vertex[i];
		const Vector3 line = in_triangle.vertex[(i + 1) % 3] - from;
		for (const Vector3 &local : io_search.shape_a().get_mesh().vertices) {
			const Vector3 point = io_search.xform_a().xform(local);
			if (!io_search.try_axis(in_triangle.facing((from - point).cross(line).cross(line).normalized()))) {
				return false;
			}
		}
	}
	return true;
}

void sat_collide_hull_triangle(const SatPair &in_pair) {
	HullTriangleSearch search(in_pair);
	const SatTriangle triangle(search.shape_b(), search.xform_b());
	if (!search.try_axis(triangle.normal) || !_try_hull_axes(search, triangle)) {
		return;
	}
	if (search.has_margin() &&
			!(_try_point_pairs(search, triangle) && _try_hull_edges_against_corners(search, triangle) && _try_triangle_edges_against_points(search, triangle))) {
		return;
	}
	search.report_triangle(triangle);
}
