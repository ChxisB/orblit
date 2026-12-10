/**************************************************************************/
/*  shape_spatial_hull.cpp                                                */

#include "core/math/convex_hull.h"

#include "modules/physics/physics_spatial/shape_spatial.h"
#include "modules/physics/physics_spatial/shape_spatial_queries.h"

// The convex polygon shape, built as the hull of a cloud of points.

namespace {

// Walks the hull from neighbor to better neighbor until none reaches further. The hull is convex, so that vertex is the
// furthest of all.
int climb_to_hull_support(const Vector3 *in_points, const LocalVector<LocalVector<int>> &in_neighbors, const Vector3 &in_direction, int in_start) {
	int current = in_start;
	int previous = -1;
	real_t reach = in_direction.dot(in_points[current]);
	while (true) {
		int better = current;
		for (const int &neighbor : in_neighbors[current]) {
			if (neighbor == previous) {
				continue;
			}
			const real_t candidate = in_direction.dot(in_points[neighbor]);
			if (candidate > reach) {
				better = neighbor;
				reach = candidate;
				break;
			}
		}
		if (better == current) {
			return current;
		}
		previous = current;
		current = better;
	}
}

// The first face that looks along the direction and holds the vertex, or null.
const Geometry3D::MeshData::Face *find_hull_support_face(const Geometry3D::MeshData &in_mesh, const Vector3 &in_direction, int in_vertex) {
	for (const Geometry3D::MeshData::Face &face : in_mesh.faces) {
		if (face.plane.normal.dot(in_direction) > SHAPE_FACE_ALIGNMENT && face.indices.has(in_vertex)) {
			return &face;
		}
	}
	return nullptr;
}

// The first edge through the vertex that is square to the direction, or null.
const Geometry3D::MeshData::Edge *find_hull_support_edge(const Geometry3D::MeshData &in_mesh, const Vector3 &in_direction, int in_vertex) {
	for (const Geometry3D::MeshData::Edge &edge : in_mesh.edges) {
		if (edge.vertex_a != in_vertex && edge.vertex_b != in_vertex) {
			continue;
		}
		const Vector3 along = (in_mesh.vertices[edge.vertex_a] - in_mesh.vertices[edge.vertex_b]).normalized();
		if (Math::abs(along.dot(in_direction)) < SHAPE_EDGE_SINE) {
			return &edge;
		}
	}
	return nullptr;
}

// Cuts the face into a fan of triangles and reports where the segment first crosses one of them.
bool intersect_hull_face(const Geometry3D::MeshData &in_mesh, const Geometry3D::MeshData::Face &in_face, const Vector3 &in_begin, const Vector3 &in_end, Vector3 &out_point) {
	const int *corners = in_face.indices.ptr();
	const int count = in_face.indices.size();
	for (int i = 1; i < count - 1; i++) {
		const Face3 triangle(in_mesh.vertices[corners[0]], in_mesh.vertices[corners[i]], in_mesh.vertices[corners[i + 1]]);
		if (triangle.intersects_segment(in_begin, in_end, &out_point)) {
			return true;
		}
	}
	return false;
}

// Whether the point is over the face itself and not only over its plane.
bool is_over_hull_face(const Geometry3D::MeshData &in_mesh, const Geometry3D::MeshData::Face &in_face, const Vector3 &in_point) {
	const int count = in_face.indices.size();
	for (int i = 0; i < count; i++) {
		const Vector3 from = in_mesh.vertices[in_face.indices[i]];
		const Vector3 to = in_mesh.vertices[in_face.indices[(i + 1) % count]];
		// The plane through this side of the face, facing outward.
		const Plane side((from - to).cross(in_face.plane.normal).normalized(), from);
		if (side.is_point_over(in_point)) {
			return false;
		}
	}
	return true;
}

// The box around the points.
AABB get_hull_bounds(const LocalVector<Vector3> &in_points) {
	AABB bounds;
	for (uint32_t i = 0; i < in_points.size(); i++) {
		if (i == 0) {
			bounds.position = in_points[i];
		} else {
			bounds.expand_to(in_points[i]);
		}
	}
	return bounds;
}

// The vertices that lie furthest toward the faces, edges and corners of a cube. A search for any other direction can
// start at one of them.
void find_hull_extremes(const LocalVector<Vector3> &in_points, LocalVector<int> &out_extremes) {
	for (int cell = 0; cell < 27; cell++) {
		// The middle cell has no direction.
		if (cell == 13) {
			continue;
		}
		const Vector3 direction = Vector3(cell / 9 - 1, cell / 3 % 3 - 1, cell % 3 - 1).normalized();
		const int farthest = find_farthest_point(in_points.ptr(), in_points.size(), direction);
		if (!out_extremes.has(farthest)) {
			out_extremes.push_back(farthest);
		}
	}
}

} // namespace

void OrblitConvexPolygonShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	const uint32_t count = mesh.vertices.size();
	if (count == 0) {
		return;
	}
	// On a large mesh two support searches cost less than looking at every vertex.
	if (count > 3 * extreme_vertices.size()) {
		const Vector3 local = in_transform.basis.xform_inv(in_normal).normalized();
		out_min = in_normal.dot(in_transform.xform(get_support(-local)));
		out_max_arg = in_normal.dot(in_transform.xform(get_support(local)));
		return;
	}
	const ShapeSpan span = get_shape_span(mesh.vertices.ptr(), count, in_transform, in_normal);
	out_min = span.min;
	out_max_arg = span.max;
}

Vector3 OrblitConvexPolygonShape3D::get_support(const Vector3 &in_normal) const {
	if (mesh.vertices.is_empty()) {
		return Vector3();
	}
	const Vector3 *points = mesh.vertices.ptr();
	int best = extreme_vertices[0];
	real_t reach = in_normal.dot(points[best]);
	for (const int &extreme : extreme_vertices) {
		const real_t candidate = in_normal.dot(points[extreme]);
		if (candidate > reach) {
			best = extreme;
			reach = candidate;
		}
	}

	// When every vertex is an extreme one, there is nothing left to search.
	if (extreme_vertices.size() == mesh.vertices.size()) {
		return points[best];
	}
	return points[climb_to_hull_support(points, vertex_neighbors, in_normal, best)];
}

void OrblitConvexPolygonShape3D::get_supports(const Vector3 &in_normal, int in_max, Vector3 *out_supports, int &out_amount, FeatureType &out_type_arg) const {
	const int vc = mesh.vertices.size();
	out_amount = 0;
	RETURN_IF_MSG(vc == 0, "Convex polygon shape has no vertices.");

	const int farthest = find_farthest_point(mesh.vertices.ptr(), vc, in_normal);
	const Geometry3D::MeshData::Face *face = find_hull_support_face(mesh, in_normal, farthest);
	if (face) {
		const int count = MIN(in_max, (int)face->indices.size());
		for (int i = 0; i < count; i++) {
			out_supports[i] = mesh.vertices[face->indices[i]];
		}
		out_amount = count;
		out_type_arg = FEATURE_FACE;
		return;
	}

	const Geometry3D::MeshData::Edge *edge = find_hull_support_edge(mesh, in_normal, farthest);
	if (edge) {
		out_amount = 2;
		out_type_arg = FEATURE_EDGE;
		out_supports[0] = mesh.vertices[edge->vertex_a];
		out_supports[1] = mesh.vertices[edge->vertex_b];
		return;
	}

	out_supports[0] = mesh.vertices[farthest];
	out_amount = 1;
	out_type_arg = FEATURE_POINT;
}

bool OrblitConvexPolygonShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	ShapeFirstHit first{ in_end_arg - in_begin };
	for (const Geometry3D::MeshData::Face &face : mesh.faces) {
		// A face that looks away from the start cannot be entered.
		if (face.plane.normal.dot(first.direction) > 0) {
			continue;
		}
		Vector3 point;
		if (intersect_hull_face(mesh, face, in_begin, in_end_arg, point)) {
			first.offer(point, face.plane.normal);
		}
	}
	return first.report(out_result, out_normal);
}

bool OrblitConvexPolygonShape3D::intersect_point(const Vector3 &in_point) const {
	for (const Geometry3D::MeshData::Face &face : mesh.faces) {
		if (face.plane.distance_to(in_point) >= 0) {
			return false;
		}
	}
	return true;
}

Vector3 OrblitConvexPolygonShape3D::get_closest_point_to(const Vector3 &in_point) const {
	bool inside = true;
	for (const Geometry3D::MeshData::Face &face : mesh.faces) {
		if (!face.plane.is_point_over(in_point)) {
			continue;
		}
		inside = false;
		if (is_over_hull_face(mesh, face, in_point)) {
			return face.plane.project(in_point);
		}
	}
	if (inside) {
		return in_point;
	}

	// Outside and over no face, so the answer is on an edge.
	ShapeNearest nearest{ in_point };
	for (const Geometry3D::MeshData::Edge &edge : mesh.edges) {
		nearest.offer(Geometry3D::get_closest_point_to_segment(in_point, mesh.vertices[edge.vertex_a], mesh.vertices[edge.vertex_b]));
	}
	return nearest.point;
}

Vector3 OrblitConvexPolygonShape3D::get_moment_of_inertia(real_t in_mass) const {
	// The bounding box stands in for the hull.
	return get_box_shape_inertia(get_aabb().size * 0.5, in_mass);
}

void OrblitConvexPolygonShape3D::_setup(const Vector<Vector3> &in_vertices) {
	if (ConvexHullComputer::convex_hull(in_vertices, mesh) != OK) {
		PRINT_ERROR("Failed to build convex hull");
	}
	extreme_vertices.resize(0);
	vertex_neighbors.resize(0);
	configure(get_hull_bounds(mesh.vertices));
	find_hull_extremes(mesh.vertices, extreme_vertices);

	// The neighbors of each vertex are only needed to climb to vertices that are not extreme ones.
	if (extreme_vertices.size() < mesh.vertices.size()) {
		vertex_neighbors.resize(mesh.vertices.size());
		for (const Geometry3D::MeshData::Edge &edge : mesh.edges) {
			vertex_neighbors[edge.vertex_a].push_back(edge.vertex_b);
			vertex_neighbors[edge.vertex_b].push_back(edge.vertex_a);
		}
	}
}

void OrblitConvexPolygonShape3D::set_data(const Variant &in_data_arg) {
	_setup(in_data_arg);
}

Variant OrblitConvexPolygonShape3D::get_data() const {
	return Vector<Vector3>(mesh.vertices);
}

OrblitConvexPolygonShape3D::OrblitConvexPolygonShape3D() {
}
