/**************************************************************************/
/*  collision_sat_hull.cpp                                                */

#include "collision_sat_pairs.h"

// A sphere, a capsule and a hull against a hull.

using SphereHullSearch = SatAxisSearch<OrblitSphereShape3D, OrblitConvexPolygonShape3D>;
using CapsuleHullSearch = SatAxisSearch<OrblitCapsuleShape3D, OrblitConvexPolygonShape3D>;
using HullHullSearch = SatAxisSearch<OrblitConvexPolygonShape3D, OrblitConvexPolygonShape3D>;

// A hull mesh and where it is.
struct PlacedHull {
	const Geometry3D::MeshData &mesh;
	const Transform3D &xform;
};

static bool _try_edges_toward_center(SphereHullSearch &io_search) {
	const Geometry3D::MeshData &mesh = io_search.shape_b().get_mesh();
	const Transform3D &hull_xform = io_search.xform_b();
	const Vector3 *points = mesh.vertices.ptr();
	for (const Geometry3D::MeshData::Edge &edge : mesh.edges) {
		const Vector3 from = hull_xform.xform(points[edge.vertex_a]);
		const Vector3 to = hull_xform.xform(points[edge.vertex_b]);
		const Vector3 line = to - from;
		const Vector3 from_center = to - io_search.xform_a().origin;
		if (!io_search.try_axis(line.cross(from_center).cross(line).normalized())) {
			return false;
		}
	}
	return true;
}

static bool _try_points_toward_center(SphereHullSearch &io_search) {
	for (const Vector3 &local : io_search.shape_b().get_mesh().vertices) {
		if (!io_search.try_axis((io_search.xform_a().origin - io_search.xform_b().xform(local)).normalized())) {
			return false;
		}
	}
	return true;
}

void sat_collide_sphere_hull(const SatPair &in_pair) {
	SphereHullSearch search(in_pair);
	if (search.try_cached_axis() &&
			search.try_hull_faces(search.shape_b().get_mesh(), search.xform_b()) &&
			_try_edges_toward_center(search) &&
			_try_points_toward_center(search)) {
		search.report();
	}
}

static bool _try_edges_across_spine(CapsuleHullSearch &io_search) {
	const Geometry3D::MeshData &mesh = io_search.shape_b().get_mesh();
	const Basis &hull_basis = io_search.xform_b().basis;
	const Vector3 *points = mesh.vertices.ptr();
	for (const Geometry3D::MeshData::Edge &edge : mesh.edges) {
		const Vector3 line = hull_basis.xform(points[edge.vertex_a]) - hull_basis.xform(points[edge.vertex_b]);
		if (!io_search.try_axis(line.cross(io_search.xform_a().basis.get_column(1)).normalized())) {
			return false;
		}
	}
	return true;
}

static bool _try_end_balls_against_edges(CapsuleHullSearch &io_search) {
	const Geometry3D::MeshData &mesh = io_search.shape_b().get_mesh();
	const Transform3D &hull_xform = io_search.xform_b();
	const Vector3 spine = sat_get_capsule_spine(io_search.shape_a(), io_search.xform_a());
	const Vector3 *points = mesh.vertices.ptr();
	for (int end = 0; end < 2; end++) {
		const Vector3 center = io_search.xform_a().origin + (end == 0 ? spine : -spine);
		for (const Geometry3D::MeshData::Edge &edge : mesh.edges) {
			const Vector3 reach = center - hull_xform.xform(points[edge.vertex_a]);
			const Vector3 line = hull_xform.basis.xform(points[edge.vertex_a]) - hull_xform.basis.xform(points[edge.vertex_b]);
			if (!io_search.try_axis(reach.cross(line).cross(line).normalized())) {
				return false;
			}
		}
	}
	return true;
}

void sat_collide_capsule_hull(const SatPair &in_pair) {
	CapsuleHullSearch search(in_pair);
	if (search.try_cached_axis() &&
			search.try_hull_faces(search.shape_b().get_mesh(), search.xform_b()) &&
			_try_edges_across_spine(search) &&
			_try_end_balls_against_edges(search)) {
		search.report();
	}
}

// A hull edge seen as the arc between the normals of its two faces on the unit sphere.
struct NormalArc {
	Vector3 from;
	Vector3 to;
	Vector3 line; // The edge itself, which is square to the plane of the arc.
};

static _FORCE_INLINE_ NormalArc _get_arc(const PlacedHull &in_hull, const Geometry3D::MeshData::Edge &in_edge) {
	const Vector3 *points = in_hull.mesh.vertices.ptr();
	const Vector3 start = in_hull.xform.xform(points[in_edge.vertex_a]);
	const Vector3 end = in_hull.xform.xform(points[in_edge.vertex_b]);
	const Geometry3D::MeshData::Face *faces = in_hull.mesh.faces.ptr();
	return {
		in_hull.xform.basis.xform(faces[in_edge.face_a].plane.normal).normalized(),
		in_hull.xform.basis.xform(faces[in_edge.face_b].plane.normal).normalized(),
		end - start,
	};
}

// Two edges can separate the hulls only when arc A crosses the arc of B turned inside out.
// This skips the edge pairs that could never give the axis.
static _FORCE_INLINE_ bool _arcs_cross(const NormalArc &in_a, const NormalArc &in_b) {
	const Vector3 plane_a = -in_a.line;
	const Vector3 plane_b = -in_b.line;
	const real_t b_from_side = (-in_b.from).dot(plane_a);
	const real_t b_to_side = (-in_b.to).dot(plane_a);
	const real_t a_from_side = in_a.from.dot(plane_b);
	const real_t a_to_side = in_a.to.dot(plane_b);
	return (b_from_side * b_to_side < 0.0f) && (a_from_side * a_to_side < 0.0f) && (b_from_side * a_to_side > 0.0f);
}

static bool _try_edge_crossings(HullHullSearch &io_search, const PlacedHull &in_a, const PlacedHull &in_b) {
	for (const Geometry3D::MeshData::Edge &edge_a : in_a.mesh.edges) {
		const NormalArc arc_a = _get_arc(in_a, edge_a);
		for (const Geometry3D::MeshData::Edge &edge_b : in_b.mesh.edges) {
			const NormalArc arc_b = _get_arc(in_b, edge_b);
			if (_arcs_cross(arc_a, arc_b) && !io_search.try_axis(arc_a.line.cross(arc_b.line).normalized())) {
				return false;
			}
		}
	}
	return true;
}

static bool _try_point_pairs(HullHullSearch &io_search, const PlacedHull &in_a, const PlacedHull &in_b) {
	for (const Vector3 &local_a : in_a.mesh.vertices) {
		const Vector3 point_a = in_a.xform.xform(local_a);
		for (const Vector3 &local_b : in_b.mesh.vertices) {
			if (!io_search.try_axis((point_a - in_b.xform.xform(local_b)).normalized())) {
				return false;
			}
		}
	}
	return true;
}

static bool _try_edges_against_points(HullHullSearch &io_search, const PlacedHull &in_edges, const PlacedHull &in_points) {
	const Vector3 *ends = in_edges.mesh.vertices.ptr();
	for (const Geometry3D::MeshData::Edge &edge : in_edges.mesh.edges) {
		const Vector3 from = in_edges.xform.xform(ends[edge.vertex_a]);
		const Vector3 to = in_edges.xform.xform(ends[edge.vertex_b]);
		const Vector3 line = to - from;
		for (const Vector3 &local : in_points.mesh.vertices) {
			if (!io_search.try_axis((from - in_points.xform.xform(local)).cross(line).cross(line).normalized())) {
				return false;
			}
		}
	}
	return true;
}

void sat_collide_hull_hull(const SatPair &in_pair) {
	HullHullSearch search(in_pair);
	const PlacedHull a = { search.shape_a().get_mesh(), search.xform_a() };
	const PlacedHull b = { search.shape_b().get_mesh(), search.xform_b() };
	if (!search.try_cached_axis() ||
			!search.try_hull_faces(a.mesh, a.xform) ||
			!search.try_hull_faces(b.mesh, b.xform) ||
			!_try_edge_crossings(search, a, b)) {
		return;
	}
	if (search.has_margin() &&
			!(_try_point_pairs(search, a, b) && _try_edges_against_points(search, a, b) && _try_edges_against_points(search, b, a))) {
		return;
	}
	search.report();
}
