/**************************************************************************/
/*  geometry_spatial_convex.cpp                                           */

#include "core/containers/hash_map.h"
#include "core/math/geometry_spatial.h"

namespace {

// A quad far larger than any shape, lying in the plane, ready to be trimmed.
LocalVector<Vector3> geometry_plane_quad(const Plane &in_plane) {
	constexpr real_t reach = 1024.0;
	const bool nearly_vertical = Math::abs(in_plane.normal.dot(Vector3(0.0, 1.0, 0.0))) > 0.95f;
	const Vector3 reference = nearly_vertical ? Vector3(0.0, 0.0, 1.0) : Vector3(0.0, 1.0, 0.0);
	const Vector3 right = in_plane.normal.cross(reference).normalized();
	const Vector3 up = in_plane.normal.cross(right).normalized();
	const Vector3 center = in_plane.get_center();
	return {
		center - up * reach + right * reach,
		center - up * reach - right * reach,
		center + up * reach - right * reach,
		center + up * reach + right * reach
	};
}

// Keeps the part of a ring of points that lies behind the plane.
void geometry_trim_ring(LocalVector<Vector3> &io_ring, const Plane &in_plane) {
	LocalVector<Vector3> kept;
	for (uint32_t i = 0; i < io_ring.size(); i++) {
		const Vector3 from = io_ring[i];
		const Vector3 to = io_ring[(i + 1) % io_ring.size()];
		const real_t from_height = in_plane.distance_to(from);
		const real_t to_height = in_plane.distance_to(to);
		if (from_height <= 0) {
			kept.push_back(from);
		}
		if (!((from_height * to_height) < 0)) {
			continue;
		}
		const Vector3 along = to - from;
		const real_t climb = in_plane.normal.dot(along);
		if (Math::is_zero_approx(climb)) {
			continue; // The edge is too short to place a crossing on.
		}
		const real_t at = -(in_plane.normal.dot(from) - in_plane.d) / climb;
		kept.push_back(from + along * at);
	}
	io_ring = kept;
}

// The outline of one face of the solid the planes enclose. Faces pointing the
// same way as this one would not trim it, so they are skipped.
LocalVector<Vector3> geometry_face_outline(const Vector<Plane> &in_planes, int in_face) {
	const Plane &face = in_planes[in_face];
	LocalVector<Vector3> ring = geometry_plane_quad(face);
	for (int i = 0; i < in_planes.size() && ring.size() >= 3; i++) {
		if (i != in_face && !(in_planes[i].normal.dot(face.normal) > 0.95f)) {
			geometry_trim_ring(ring, in_planes[i]);
		}
	}
	return ring;
}

// Faces meet at shared corners, so a point close to a known one reuses it.
int geometry_weld_vertex(LocalVector<Vector3> &io_vertices, const Vector3 &in_point) {
	for (uint32_t i = 0; i < io_vertices.size(); i++) {
		if (io_vertices[i].distance_to(in_point) < 0.001f) {
			return int(i);
		}
	}
	io_vertices.push_back(in_point);
	return int(io_vertices.size()) - 1;
}

void geometry_add_face_edges(LocalVector<Geometry3D::MeshData::Edge> &io_edges, const LocalVector<int> &in_indices) {
	for (uint32_t i = 0; i < in_indices.size(); i++) {
		const int from = in_indices[i];
		const int to = in_indices[(i + 1) % in_indices.size()];
		bool shared = false;
		for (Geometry3D::MeshData::Edge &edge : io_edges) {
			if ((edge.vertex_a == from && edge.vertex_b == to) || (edge.vertex_a == to && edge.vertex_b == from)) {
				// The face slots hold the edge's position within the face, not a face index.
				edge.face_b = int(i);
				shared = true;
				break;
			}
		}
		if (!shared) {
			io_edges.push_back({ from, to, int(i), -1 });
		}
	}
}

// A unit vector at an angle around one of the three axes.
Vector3 geometry_around_axis(int in_axis, double in_angle) {
	Vector3 direction;
	direction[(in_axis + 1) % 3] = Math::cos(in_angle);
	direction[(in_axis + 2) % 3] = Math::sin(in_angle);
	return direction;
}

// Multiplying by this reflects a vector through the plane across the axis.
Vector3 geometry_mirror_across(int in_axis) {
	Vector3 mirror(1.0, 1.0, 1.0);
	mirror[in_axis] = -1.0;
	return mirror;
}

// True when a corner where three planes meet is cut off by any other plane.
bool geometry_corner_cut_off(const Plane *in_planes, int in_plane_count, const Vector3i &in_meeting, const Vector3 &in_corner) {
	for (int n = 0; n < in_plane_count; n++) {
		if (n == in_meeting.x || n == in_meeting.y || n == in_meeting.z) {
			continue;
		}
		const real_t height = in_planes[n].normal.dot(in_corner);
		if (height - in_planes[n].d > (real_t)CMP_EPSILON) {
			return true;
		}
	}
	return false;
}

} // namespace

void Geometry3D::MeshData::optimize_vertices() {
	// Vertices are renumbered in the order faces and then edges first use them.
	HashMap<int, int> renumbered;
	const auto renumber = [&renumbered](int in_old) {
		if (!renumbered.has(in_old)) {
			const int next = renumbered.size();
			renumbered[in_old] = next;
		}
		return renumbered[in_old];
	};

	for (Face &face : faces) {
		for (int &index : face.indices) {
			index = renumber(index);
		}
	}
	for (Edge &edge : edges) {
		edge.vertex_a = renumber(edge.vertex_a);
		edge.vertex_b = renumber(edge.vertex_b);
	}

	LocalVector<Vector3> used;
	used.resize(renumbered.size());
	for (uint32_t i = 0; i < vertices.size(); i++) {
		if (renumbered.has(i)) {
			used[renumbered[i]] = vertices[i];
		}
	}
	vertices = used;
}

Geometry3D::MeshData Geometry3D::build_convex_mesh(const Vector<Plane> &in_planes) {
	MeshData mesh;
	for (int i = 0; i < in_planes.size(); i++) {
		const LocalVector<Vector3> outline = geometry_face_outline(in_planes, i);
		if (outline.size() < 3) {
			continue;
		}
		MeshData::Face face;
		face.plane = in_planes[i];
		for (const Vector3 &point : outline) {
			face.indices.push_back(geometry_weld_vertex(mesh.vertices, point));
		}
		geometry_add_face_edges(mesh.edges, face.indices);
		mesh.faces.push_back(face);
	}
	return mesh;
}

Vector<Plane> Geometry3D::build_box_planes(const Vector3 &in_extents) {
	Vector<Plane> planes;
	for (int side = 0; side < 6; side++) {
		const int axis = side / 2;
		Vector3 normal;
		normal[axis] = (side % 2) ? -1 : 1;
		planes.push_back(Plane(normal, in_extents[axis]));
	}
	return planes;
}

Vector<Plane> Geometry3D::build_cylinder_planes(real_t in_radius, real_t in_height_arg, int in_sides, Vector3::Axis in_axis) {
	RETURN_VALUE_IF_BAD_INDEX(in_axis, 3, Vector<Plane>());

	Vector<Plane> planes;
	const double step = Math::TAU / in_sides;
	for (int i = 0; i < in_sides; i++) {
		planes.push_back(Plane(geometry_around_axis(in_axis, i * step), in_radius));
	}

	Vector3 axis;
	axis[in_axis] = 1.0;
	planes.push_back(Plane(axis, in_height_arg * 0.5f));
	planes.push_back(Plane(-axis, in_height_arg * 0.5f));
	return planes;
}

Vector<Plane> Geometry3D::build_sphere_planes(real_t in_radius, int in_lats, int in_lons, Vector3::Axis in_axis) {
	RETURN_VALUE_IF_BAD_INDEX(in_axis, 3, Vector<Plane>());

	Vector<Plane> planes;
	Vector3 axis;
	axis[in_axis] = 1.0;
	const Vector3 mirror = geometry_mirror_across(in_axis);
	const double step = Math::TAU / in_lons;
	for (int i = 0; i < in_lons; i++) {
		const Vector3 side = geometry_around_axis(in_axis, i * step);
		planes.push_back(Plane(side, in_radius));
		for (int ring = 1; ring <= in_lats; ring++) {
			const Vector3 tilted = side.lerp(axis, ring / (real_t)in_lats).normalized();
			planes.push_back(Plane(tilted, in_radius));
			planes.push_back(Plane(tilted * mirror, in_radius));
		}
	}
	return planes;
}

Vector<Plane> Geometry3D::build_capsule_planes(real_t in_radius, real_t in_height_arg, int in_sides, int in_lats, Vector3::Axis in_axis) {
	RETURN_VALUE_IF_BAD_INDEX(in_axis, 3, Vector<Plane>());

	Vector<Plane> planes;
	Vector3 axis;
	axis[in_axis] = 1.0;
	const Vector3 mirror = geometry_mirror_across(in_axis);
	const double step = Math::TAU / in_sides;
	for (int i = 0; i < in_sides; i++) {
		const Vector3 side = geometry_around_axis(in_axis, i * step);
		planes.push_back(Plane(side, in_radius));
		for (int ring = 1; ring <= in_lats; ring++) {
			const Vector3 tilted = side.lerp(axis, ring / (real_t)in_lats).normalized();
			// Each cap is a half sphere centered half the height along the axis.
			const Vector3 point = axis * in_height_arg * 0.5f + tilted * in_radius;
			planes.push_back(Plane(tilted, point));
			planes.push_back(Plane(tilted * mirror, point * mirror));
		}
	}
	return planes;
}

Vector<Vector3> Geometry3D::compute_convex_mesh_points(const Plane *in_planes, int in_plane_count) {
	Vector<Vector3> points;
	// Every corner is where three planes meet, so try each set of three.
	for (int i = in_plane_count - 1; i >= 0; i--) {
		for (int j = i - 1; j >= 0; j--) {
			for (int k = j - 1; k >= 0; k--) {
				Vector3 corner;
				if (in_planes[i].intersect_3(in_planes[j], in_planes[k], &corner) && !geometry_corner_cut_off(in_planes, in_plane_count, Vector3i(i, j, k), corner)) {
					points.push_back(corner);
				}
			}
		}
	}
	return points;
}
