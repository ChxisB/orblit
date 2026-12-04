/**************************************************************************/
/*  geometry_spatial.cpp                                                       */

#include "geometry_spatial.h"

#include "core/containers/hash_map.h"

void Geometry3D::get_closest_points_between_segments(const Vector3 &in_p0, const Vector3 &in_p1, const Vector3 &in_q0, const Vector3 &in_q1, Vector3 &out_ps, Vector3 &out_qt) {
	// Based on David Eberly's Computation of Distance Between Line Segments algorithm.

	Vector3 p = in_p1 - in_p0;
	Vector3 q = in_q1 - in_q0;
	Vector3 r = in_p0 - in_q0;

	real_t a = p.dot(p);
	real_t b = p.dot(q);
	real_t c = q.dot(q);
	real_t d = p.dot(r);
	real_t e = q.dot(r);

	real_t s = 0.0f;
	real_t t = 0.0f;

	real_t det = a * c - b * b;
	if (det > CMP_EPSILON) {
		// Non-parallel segments
		real_t bte = b * e;
		real_t ctd = c * d;

		if (bte <= ctd) {
			// s <= 0.0f
			if (e <= 0.0f) {
				// t <= 0.0f
				s = (-d >= a ? 1 : (-d > 0.0f ? -d / a : 0.0f));
				t = 0.0f;
			} else if (e < c) {
				// 0.0f < t < 1
				s = 0.0f;
				t = e / c;
			} else {
				// t >= 1
				s = (b - d >= a ? 1 : (b - d > 0.0f ? (b - d) / a : 0.0f));
				t = 1;
			}
		} else {
			// s > 0.0f
			s = bte - ctd;
			if (s >= det) {
				// s >= 1
				if (b + e <= 0.0f) {
					// t <= 0.0f
					s = (-d <= 0.0f ? 0.0f : (-d < a ? -d / a : 1));
					t = 0.0f;
				} else if (b + e < c) {
					// 0.0f < t < 1
					s = 1;
					t = (b + e) / c;
				} else {
					// t >= 1
					s = (b - d <= 0.0f ? 0.0f : (b - d < a ? (b - d) / a : 1));
					t = 1;
				}
			} else {
				// 0.0f < s < 1
				real_t ate = a * e;
				real_t btd = b * d;

				if (ate <= btd) {
					// t <= 0.0f
					s = (-d <= 0.0f ? 0.0f : (-d >= a ? 1 : -d / a));
					t = 0.0f;
				} else {
					// t > 0.0f
					t = ate - btd;
					if (t >= det) {
						// t >= 1
						s = (b - d <= 0.0f ? 0.0f : (b - d >= a ? 1 : (b - d) / a));
						t = 1;
					} else {
						// 0.0f < t < 1
						s /= det;
						t /= det;
					}
				}
			}
		}
	} else {
		// Parallel segments
		if (e <= 0.0f) {
			s = (-d <= 0.0f ? 0.0f : (-d >= a ? 1 : -d / a));
			t = 0.0f;
		} else if (e >= c) {
			s = (b - d <= 0.0f ? 0.0f : (b - d >= a ? 1 : (b - d) / a));
			t = 1;
		} else {
			s = 0.0f;
			t = e / c;
		}
	}

	out_ps = (1 - s) * in_p0 + s * in_p1;
	out_qt = (1 - t) * in_q0 + t * in_q1;
}

real_t Geometry3D::get_closest_distance_between_segments(const Vector3 &in_p0, const Vector3 &in_p1, const Vector3 &in_q0, const Vector3 &in_q1) {
	Vector3 ps;
	Vector3 qt;
	get_closest_points_between_segments(in_p0, in_p1, in_q0, in_q1, ps, qt);
	Vector3 st = qt - ps;
	return st.length();
}

void Geometry3D::MeshData::optimize_vertices() {
	HashMap<int, int> vtx_remap;

	for (MeshData::Face &face : faces) {
		for (int &index : face.indices) {
			if (!vtx_remap.has(index)) {
				int ni = vtx_remap.size();
				vtx_remap[index] = ni;
			}
			index = vtx_remap[index];
		}
	}

	for (MeshData::Edge &edge : edges) {
		int a = edge.vertex_a;
		int b = edge.vertex_b;

		if (!vtx_remap.has(a)) {
			int ni = vtx_remap.size();
			vtx_remap[a] = ni;
		}
		if (!vtx_remap.has(b)) {
			int ni = vtx_remap.size();
			vtx_remap[b] = ni;
		}

		edge.vertex_a = vtx_remap[a];
		edge.vertex_b = vtx_remap[b];
	}

	LocalVector<Vector3> new_vertices;
	new_vertices.resize(vtx_remap.size());

	for (uint32_t i = 0; i < vertices.size(); i++) {
		if (vtx_remap.has(i)) {
			new_vertices[vtx_remap[i]] = vertices[i];
		}
	}
	vertices = new_vertices;
}

struct _FaceClassify {
	struct _Link {
		int face = -1;
		int edge = -1;
		void clear() {
			face = -1;
			edge = -1;
		}
	};
	bool valid = false;
	int group = -1;
	_Link links[3];
	Face3 face;
};

/*** GEOMETRY WRAPPER ***/

enum _CellFlags {
	_CELL_SOLID = 1,
	_CELL_EXTERIOR = 2,
	_CELL_STEP_MASK = 0x1C,
	_CELL_STEP_NONE = 0 << 2,
	_CELL_STEP_Y_POS = 1 << 2,
	_CELL_STEP_Y_NEG = 2 << 2,
	_CELL_STEP_X_POS = 3 << 2,
	_CELL_STEP_X_NEG = 4 << 2,
	_CELL_STEP_Z_POS = 5 << 2,
	_CELL_STEP_Z_NEG = 6 << 2,
	_CELL_STEP_DONE = 7 << 2,
	_CELL_PREV_MASK = 0xE0,
	_CELL_PREV_NONE = 0 << 5,
	_CELL_PREV_Y_POS = 1 << 5,
	_CELL_PREV_Y_NEG = 2 << 5,
	_CELL_PREV_X_POS = 3 << 5,
	_CELL_PREV_X_NEG = 4 << 5,
	_CELL_PREV_Z_POS = 5 << 5,
	_CELL_PREV_Z_NEG = 6 << 5,
	_CELL_PREV_FIRST = 7 << 5,
};

static inline void _plot_face(uint8_t ***in_cell_status, int in_x_arg, int in_y_arg, int in_z, int in_len_x, int in_len_y, int in_len_z, const Vector3 &in_voxelsize, const Face3 &in_face) {
	AABB aabb(Vector3(in_x_arg, in_y_arg, in_z), Vector3(in_len_x, in_len_y, in_len_z));
	aabb.position = aabb.position * in_voxelsize;
	aabb.size = aabb.size * in_voxelsize;

	if (!in_face.intersects_aabb(aabb)) {
		return;
	}

	if (in_len_x == 1 && in_len_y == 1 && in_len_z == 1) {
		in_cell_status[in_x_arg][in_y_arg][in_z] = _CELL_SOLID;
		return;
	}

	int div_x = in_len_x > 1 ? 2 : 1;
	int div_y = in_len_y > 1 ? 2 : 1;
	int div_z = in_len_z > 1 ? 2 : 1;

#define SPLIT_DIV(m_i, m_div, m_v, m_len_v, m_new_v, m_new_len_v) \
	if (m_div == 1) { \
		m_new_v = m_v; \
		m_new_len_v = 1; \
	} else if (m_i == 0) { \
		m_new_v = m_v; \
		m_new_len_v = m_len_v / 2; \
	} else { \
		m_new_v = m_v + m_len_v / 2; \
		m_new_len_v = m_len_v - m_len_v / 2; \
	}

	int new_x;
	int new_len_x;
	int new_y;
	int new_len_y;
	int new_z;
	int new_len_z;

	for (int i = 0; i < div_x; i++) {
		SPLIT_DIV(i, div_x, in_x_arg, in_len_x, new_x, new_len_x);

		for (int j = 0; j < div_y; j++) {
			SPLIT_DIV(j, div_y, in_y_arg, in_len_y, new_y, new_len_y);

			for (int k = 0; k < div_z; k++) {
				SPLIT_DIV(k, div_z, in_z, in_len_z, new_z, new_len_z);

				_plot_face(in_cell_status, new_x, new_y, new_z, new_len_x, new_len_y, new_len_z, in_voxelsize, in_face);
			}
		}
	}

#undef SPLIT_DIV
}

static inline void _mark_outside(uint8_t ***in_cell_status, int in_x_arg, int in_y_arg, int in_z, int in_len_x, int in_len_y, int in_len_z) {
	if (in_cell_status[in_x_arg][in_y_arg][in_z] & 3) {
		return; // Nothing to do, already used and/or visited.
	}

	in_cell_status[in_x_arg][in_y_arg][in_z] = _CELL_PREV_FIRST;

	while (true) {
		uint8_t &c = in_cell_status[in_x_arg][in_y_arg][in_z];

		if ((c & _CELL_STEP_MASK) == _CELL_STEP_NONE) {
			// Haven't been in here, mark as outside.
			in_cell_status[in_x_arg][in_y_arg][in_z] |= _CELL_EXTERIOR;
		}

		if ((c & _CELL_STEP_MASK) != _CELL_STEP_DONE) {
			// If not done, increase step.
			c += 1 << 2;
		}

		if ((c & _CELL_STEP_MASK) == _CELL_STEP_DONE) {
			// Go back.
			switch (c & _CELL_PREV_MASK) {
				case _CELL_PREV_FIRST: {
					return;
				} break;
				case _CELL_PREV_Y_POS: {
					in_y_arg++;
					RETURN_IF(in_y_arg >= in_len_y);
				} break;
				case _CELL_PREV_Y_NEG: {
					in_y_arg--;
					RETURN_IF(in_y_arg < 0);
				} break;
				case _CELL_PREV_X_POS: {
					in_x_arg++;
					RETURN_IF(in_x_arg >= in_len_x);
				} break;
				case _CELL_PREV_X_NEG: {
					in_x_arg--;
					RETURN_IF(in_x_arg < 0);
				} break;
				case _CELL_PREV_Z_POS: {
					in_z++;
					RETURN_IF(in_z >= in_len_z);
				} break;
				case _CELL_PREV_Z_NEG: {
					in_z--;
					RETURN_IF(in_z < 0);
				} break;
				default: {
					RETURN_AFTER_ERROR();
				}
			}
			continue;
		}

		int next_x = in_x_arg, next_y = in_y_arg, next_z = in_z;
		uint8_t prev = 0;

		switch (c & _CELL_STEP_MASK) {
			case _CELL_STEP_Y_POS: {
				next_y++;
				prev = _CELL_PREV_Y_NEG;
			} break;
			case _CELL_STEP_Y_NEG: {
				next_y--;
				prev = _CELL_PREV_Y_POS;
			} break;
			case _CELL_STEP_X_POS: {
				next_x++;
				prev = _CELL_PREV_X_NEG;
			} break;
			case _CELL_STEP_X_NEG: {
				next_x--;
				prev = _CELL_PREV_X_POS;
			} break;
			case _CELL_STEP_Z_POS: {
				next_z++;
				prev = _CELL_PREV_Z_NEG;
			} break;
			case _CELL_STEP_Z_NEG: {
				next_z--;
				prev = _CELL_PREV_Z_POS;
			} break;
			default:
				RETURN_AFTER_ERROR();
		}

		if (next_x < 0 || next_x >= in_len_x) {
			continue;
		}
		if (next_y < 0 || next_y >= in_len_y) {
			continue;
		}
		if (next_z < 0 || next_z >= in_len_z) {
			continue;
		}

		if (in_cell_status[next_x][next_y][next_z] & 3) {
			continue;
		}

		in_x_arg = next_x;
		in_y_arg = next_y;
		in_z = next_z;
		in_cell_status[in_x_arg][in_y_arg][in_z] |= prev;
	}
}

static inline void _build_faces(uint8_t ***in_cell_status, int in_x_arg, int in_y_arg, int in_z, int in_len_x, int in_len_y, int in_len_z, Vector<Face3> &out_faces) {
	RETURN_IF_BAD_INDEX(in_x_arg, in_len_x);
	RETURN_IF_BAD_INDEX(in_y_arg, in_len_y);
	RETURN_IF_BAD_INDEX(in_z, in_len_z);

	if (in_cell_status[in_x_arg][in_y_arg][in_z] & _CELL_EXTERIOR) {
		return;
	}

#define vert(m_idx) Vector3(((m_idx) & 4) >> 2, ((m_idx) & 2) >> 1, (m_idx) & 1)

	static const uint8_t indices[6][4] = {
		{ 7, 6, 4, 5 },
		{ 7, 3, 2, 6 },
		{ 7, 5, 1, 3 },
		{ 0, 2, 3, 1 },
		{ 0, 1, 5, 4 },
		{ 0, 4, 6, 2 },

	};

	for (int i = 0; i < 6; i++) {
		Vector3 face_points[4];
		int disp_x = in_x_arg + ((i % 3) == 0 ? ((i < 3) ? 1 : -1) : 0);
		int disp_y = in_y_arg + (((i - 1) % 3) == 0 ? ((i < 3) ? 1 : -1) : 0);
		int disp_z = in_z + (((i - 2) % 3) == 0 ? ((i < 3) ? 1 : -1) : 0);

		bool plot = false;

		if (disp_x < 0 || disp_x >= in_len_x) {
			plot = true;
		}
		if (disp_y < 0 || disp_y >= in_len_y) {
			plot = true;
		}
		if (disp_z < 0 || disp_z >= in_len_z) {
			plot = true;
		}

		if (!plot && (in_cell_status[disp_x][disp_y][disp_z] & _CELL_EXTERIOR)) {
			plot = true;
		}

		if (!plot) {
			continue;
		}

		for (int j = 0; j < 4; j++) {
			face_points[j] = vert(indices[i][j]) + Vector3(in_x_arg, in_y_arg, in_z);
		}

		out_faces.push_back(
				Face3(
						face_points[0],
						face_points[1],
						face_points[2]));

		out_faces.push_back(
				Face3(
						face_points[2],
						face_points[3],
						face_points[0]));
	}
}

Vector<Face3> Geometry3D::wrap_geometry(const Vector<Face3> &in_array, real_t *out_error_arg) {
	int face_count = in_array.size();
	const Face3 *faces = in_array.ptr();
	constexpr double min_size = 1.0;
	constexpr int max_length = 20;

	AABB global_aabb;

	for (int i = 0; i < face_count; i++) {
		if (i == 0) {
			global_aabb = faces[i].get_aabb();
		} else {
			global_aabb.merge_with(faces[i].get_aabb());
		}
	}

	global_aabb.grow_by(0.01f); // Avoid numerical error.

	// Determine amount of cells in grid axis.
	int div_x, div_y, div_z;

	if (global_aabb.size.x / min_size < max_length) {
		div_x = (int)(global_aabb.size.x / min_size) + 1;
	} else {
		div_x = max_length;
	}

	if (global_aabb.size.y / min_size < max_length) {
		div_y = (int)(global_aabb.size.y / min_size) + 1;
	} else {
		div_y = max_length;
	}

	if (global_aabb.size.z / min_size < max_length) {
		div_z = (int)(global_aabb.size.z / min_size) + 1;
	} else {
		div_z = max_length;
	}

	Vector3 voxelsize = global_aabb.size;
	voxelsize.x /= div_x;
	voxelsize.y /= div_y;
	voxelsize.z /= div_z;

	// Create and initialize cells to zero.

	uint8_t ***cell_status = heap_new_array(uint8_t **, div_x);
	for (int i = 0; i < div_x; i++) {
		cell_status[i] = heap_new_array(uint8_t *, div_y);

		for (int j = 0; j < div_y; j++) {
			cell_status[i][j] = heap_new_array(uint8_t, div_z);

			for (int k = 0; k < div_z; k++) {
				cell_status[i][j][k] = 0;
			}
		}
	}

	// Plot faces into cells.

	for (int i = 0; i < face_count; i++) {
		Face3 f = faces[i];
		for (int j = 0; j < 3; j++) {
			f.vertex[j] -= global_aabb.position;
		}
		_plot_face(cell_status, 0, 0, 0, div_x, div_y, div_z, voxelsize, f);
	}

	// Determine which cells connect to the outside by traversing the outside and recursively flood-fill marking.

	for (int i = 0; i < div_x; i++) {
		for (int j = 0; j < div_y; j++) {
			_mark_outside(cell_status, i, j, 0, div_x, div_y, div_z);
			_mark_outside(cell_status, i, j, div_z - 1, div_x, div_y, div_z);
		}
	}

	for (int i = 0; i < div_z; i++) {
		for (int j = 0; j < div_y; j++) {
			_mark_outside(cell_status, 0, j, i, div_x, div_y, div_z);
			_mark_outside(cell_status, div_x - 1, j, i, div_x, div_y, div_z);
		}
	}

	for (int i = 0; i < div_x; i++) {
		for (int j = 0; j < div_z; j++) {
			_mark_outside(cell_status, i, 0, j, div_x, div_y, div_z);
			_mark_outside(cell_status, i, div_y - 1, j, div_x, div_y, div_z);
		}
	}

	// Build faces for the inside-outside cell divisors.

	Vector<Face3> wrapped_faces;

	for (int i = 0; i < div_x; i++) {
		for (int j = 0; j < div_y; j++) {
			for (int k = 0; k < div_z; k++) {
				_build_faces(cell_status, i, j, k, div_x, div_y, div_z, wrapped_faces);
			}
		}
	}

	// Transform face vertices to global coords.

	int wrapped_faces_count = wrapped_faces.size();
	Face3 *wrapped_faces_ptr = wrapped_faces.ptrw();

	for (int i = 0; i < wrapped_faces_count; i++) {
		for (int j = 0; j < 3; j++) {
			Vector3 &v = wrapped_faces_ptr[i].vertex[j];
			v = v * voxelsize;
			v += global_aabb.position;
		}
	}

	// clean up grid

	for (int i = 0; i < div_x; i++) {
		for (int j = 0; j < div_y; j++) {
			heap_delete_array(cell_status[i][j]);
		}

		heap_delete_array(cell_status[i]);
	}

	heap_delete_array(cell_status);
	if (out_error_arg) {
		*out_error_arg = voxelsize.length();
	}

	return wrapped_faces;
}

Geometry3D::MeshData Geometry3D::build_convex_mesh(const Vector<Plane> &in_planes) {
	MeshData mesh;

#define SUBPLANE_SIZE 1024.0

	real_t subplane_size = 1024.0; // Should compute this from the actual plane.
	for (int i = 0; i < in_planes.size(); i++) {
		Plane p = in_planes[i];

		Vector3 ref = Vector3(0.0, 1.0, 0.0);

		if (Math::abs(p.normal.dot(ref)) > 0.95f) {
			ref = Vector3(0.0, 0.0, 1.0); // Change axis.
		}

		Vector3 right = p.normal.cross(ref).normalized();
		Vector3 up = p.normal.cross(right).normalized();

		Vector3 center = p.get_center();

		// make a quad clockwise
		LocalVector<Vector3> vertices = {
			center - up * subplane_size + right * subplane_size,
			center - up * subplane_size - right * subplane_size,
			center + up * subplane_size - right * subplane_size,
			center + up * subplane_size + right * subplane_size
		};

		for (int j = 0; j < in_planes.size(); j++) {
			if (j == i) {
				continue;
			}

			LocalVector<Vector3> new_vertices;
			Plane clip = in_planes[j];

			if (clip.normal.dot(p.normal) > 0.95f) {
				continue;
			}

			if (vertices.size() < 3) {
				break;
			}

			for (uint32_t k = 0; k < vertices.size(); k++) {
				int k_n = (k + 1) % vertices.size();

				Vector3 edge0_A = vertices[k];
				Vector3 edge1_A = vertices[k_n];

				real_t dist0 = clip.distance_to(edge0_A);
				real_t dist1 = clip.distance_to(edge1_A);

				if (dist0 <= 0) { // Behind plane.

					new_vertices.push_back(vertices[k]);
				}

				// Check for different sides and non coplanar.
				if ((dist0 * dist1) < 0) {
					// Calculate intersection.
					Vector3 rel = edge1_A - edge0_A;

					real_t den = clip.normal.dot(rel);
					if (Math::is_zero_approx(den)) {
						continue; // Point too short.
					}

					real_t dist = -(clip.normal.dot(edge0_A) - clip.d) / den;
					Vector3 inters = edge0_A + rel * dist;
					new_vertices.push_back(inters);
				}
			}

			vertices = new_vertices;
		}

		if (vertices.size() < 3) {
			continue;
		}

		// Result is a clockwise face.

		MeshData::Face face;

		// Add face indices.
		for (const Vector3 &vertex : vertices) {
			int idx = -1;
			for (uint32_t k = 0; k < mesh.vertices.size(); k++) {
				if (mesh.vertices[k].distance_to(vertex) < 0.001f) {
					idx = k;
					break;
				}
			}

			if (idx == -1) {
				idx = mesh.vertices.size();
				mesh.vertices.push_back(vertex);
			}

			face.indices.push_back(idx);
		}
		face.plane = p;
		mesh.faces.push_back(face);

		// Add edge.

		for (uint32_t j = 0; j < face.indices.size(); j++) {
			int a = face.indices[j];
			int b = face.indices[(j + 1) % face.indices.size()];

			bool found = false;
			int found_idx = -1;
			for (uint32_t k = 0; k < mesh.edges.size(); k++) {
				if (mesh.edges[k].vertex_a == a && mesh.edges[k].vertex_b == b) {
					found = true;
					found_idx = k;
					break;
				}
				if (mesh.edges[k].vertex_b == a && mesh.edges[k].vertex_a == b) {
					found = true;
					found_idx = k;
					break;
				}
			}

			if (found) {
				mesh.edges[found_idx].face_b = j;
				continue;
			}
			MeshData::Edge edge;
			edge.vertex_a = a;
			edge.vertex_b = b;
			edge.face_a = j;
			edge.face_b = -1;
			mesh.edges.push_back(edge);
		}
	}

	return mesh;
}

Vector<Plane> Geometry3D::build_box_planes(const Vector3 &in_extents) {
	Vector<Plane> planes = {
		Plane(Vector3(1, 0, 0), in_extents.x),
		Plane(Vector3(-1, 0, 0), in_extents.x),
		Plane(Vector3(0, 1, 0), in_extents.y),
		Plane(Vector3(0, -1, 0), in_extents.y),
		Plane(Vector3(0, 0, 1), in_extents.z),
		Plane(Vector3(0, 0, -1), in_extents.z)
	};

	return planes;
}

Vector<Plane> Geometry3D::build_cylinder_planes(real_t in_radius, real_t in_height_arg, int in_sides, Vector3::Axis in_axis) {
	RETURN_VALUE_IF_BAD_INDEX(in_axis, 3, Vector<Plane>());

	Vector<Plane> planes;

	const double sides_step = Math::TAU / in_sides;
	for (int i = 0; i < in_sides; i++) {
		Vector3 normal;
		normal[(in_axis + 1) % 3] = Math::cos(i * sides_step);
		normal[(in_axis + 2) % 3] = Math::sin(i * sides_step);

		planes.push_back(Plane(normal, in_radius));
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

	Vector3 axis_neg;
	axis_neg[(in_axis + 1) % 3] = 1.0;
	axis_neg[(in_axis + 2) % 3] = 1.0;
	axis_neg[in_axis] = -1.0;

	const double lon_step = Math::TAU / in_lons;
	for (int i = 0; i < in_lons; i++) {
		Vector3 normal;
		normal[(in_axis + 1) % 3] = Math::cos(i * lon_step);
		normal[(in_axis + 2) % 3] = Math::sin(i * lon_step);

		planes.push_back(Plane(normal, in_radius));

		for (int j = 1; j <= in_lats; j++) {
			Vector3 plane_normal = normal.lerp(axis, j / (real_t)in_lats).normalized();
			planes.push_back(Plane(plane_normal, in_radius));
			planes.push_back(Plane(plane_normal * axis_neg, in_radius));
		}
	}

	return planes;
}

Vector<Plane> Geometry3D::build_capsule_planes(real_t in_radius, real_t in_height_arg, int in_sides, int in_lats, Vector3::Axis in_axis) {
	RETURN_VALUE_IF_BAD_INDEX(in_axis, 3, Vector<Plane>());

	Vector<Plane> planes;

	Vector3 axis;
	axis[in_axis] = 1.0;

	Vector3 axis_neg;
	axis_neg[(in_axis + 1) % 3] = 1.0;
	axis_neg[(in_axis + 2) % 3] = 1.0;
	axis_neg[in_axis] = -1.0;

	const double sides_step = Math::TAU / in_sides;
	for (int i = 0; i < in_sides; i++) {
		Vector3 normal;
		normal[(in_axis + 1) % 3] = Math::cos(i * sides_step);
		normal[(in_axis + 2) % 3] = Math::sin(i * sides_step);

		planes.push_back(Plane(normal, in_radius));

		for (int j = 1; j <= in_lats; j++) {
			Vector3 plane_normal = normal.lerp(axis, j / (real_t)in_lats).normalized();
			Vector3 position = axis * in_height_arg * 0.5f + plane_normal * in_radius;
			planes.push_back(Plane(plane_normal, position));
			planes.push_back(Plane(plane_normal * axis_neg, position * axis_neg));
		}
	}

	return planes;
}

Vector<Vector3> Geometry3D::compute_convex_mesh_points(const Plane *in_planes, int in_plane_count) {
	Vector<Vector3> points;

	// Iterate through every unique combination of any three planes.
	for (int i = in_plane_count - 1; i >= 0; i--) {
		for (int j = i - 1; j >= 0; j--) {
			for (int k = j - 1; k >= 0; k--) {
				// Find the point where these planes all cross over (if they
				// do at all).
				Vector3 convex_shape_point;
				if (in_planes[i].intersect_3(in_planes[j], in_planes[k], &convex_shape_point)) {
					// See if any *other* plane excludes this point because it's
					// on the wrong side.
					bool excluded = false;
					for (int n = 0; n < in_plane_count; n++) {
						if (n != i && n != j && n != k) {
							real_t dp = in_planes[n].normal.dot(convex_shape_point);
							if (dp - in_planes[n].d > (real_t)CMP_EPSILON) {
								excluded = true;
								break;
							}
						}
					}

					// Only add the point if it passed all tests.
					if (!excluded) {
						points.push_back(convex_shape_point);
					}
				}
			}
		}
	}

	return points;
}

#define square(m_s) ((m_s) * (m_s))
#define BIG_VAL 1e20

/* dt of 1d function using squared distance */
static void edt(float *in_f, int in_stride_arg, int in_n) {
	float *d = (float *)alloca(sizeof(float) * in_n + sizeof(int) * in_n + sizeof(float) * (in_n + 1));
	int *v = reinterpret_cast<int *>(&(d[in_n]));
	float *z = reinterpret_cast<float *>(&v[in_n]);

	int k = 0;
	v[0] = 0;
	z[0] = -BIG_VAL;
	z[1] = +BIG_VAL;
	for (int q = 1; q <= in_n - 1; q++) {
		float s = ((in_f[q * in_stride_arg] + square(q)) - (in_f[v[k] * in_stride_arg] + square(v[k]))) / (2 * q - 2 * v[k]);
		while (s <= z[k]) {
			k--;
			s = ((in_f[q * in_stride_arg] + square(q)) - (in_f[v[k] * in_stride_arg] + square(v[k]))) / (2 * q - 2 * v[k]);
		}
		k++;
		v[k] = q;

		z[k] = s;
		z[k + 1] = +BIG_VAL;
	}

	k = 0;
	for (int q = 0; q <= in_n - 1; q++) {
		while (z[k + 1] < q) {
			k++;
		}
		d[q] = square(q - v[k]) + in_f[v[k] * in_stride_arg];
	}

	for (int i = 0; i < in_n; i++) {
		in_f[i * in_stride_arg] = d[i];
	}
}

#undef square

Vector<uint32_t> Geometry3D::generate_edf(const Vector<bool> &in_voxels, const Vector3i &in_size_arg, bool in_negative) {
	uint32_t float_count = in_size_arg.x * in_size_arg.y * in_size_arg.z;

	RETURN_VALUE_IF((uint32_t)in_voxels.size() != float_count, Vector<uint32_t>());

	float *work_memory = heap_new_array(float, float_count);
	for (uint32_t i = 0; i < float_count; i++) {
		work_memory[i] = BIG_VAL;
	}

	uint32_t y_mult = in_size_arg.x;
	uint32_t z_mult = y_mult * in_size_arg.y;

	//plot solid cells
	{
		const bool *voxr = in_voxels.ptr();
		for (uint32_t i = 0; i < float_count; i++) {
			bool plot = voxr[i];
			if (in_negative) {
				plot = !plot;
			}
			if (plot) {
				work_memory[i] = 0;
			}
		}
	}

	//process in each direction

	//xy->z

	for (int i = 0; i < in_size_arg.x; i++) {
		for (int j = 0; j < in_size_arg.y; j++) {
			edt(&work_memory[i + j * y_mult], z_mult, in_size_arg.z);
		}
	}

	//xz->y

	for (int i = 0; i < in_size_arg.x; i++) {
		for (int j = 0; j < in_size_arg.z; j++) {
			edt(&work_memory[i + j * z_mult], y_mult, in_size_arg.y);
		}
	}

	//yz->x
	for (int i = 0; i < in_size_arg.y; i++) {
		for (int j = 0; j < in_size_arg.z; j++) {
			edt(&work_memory[i * y_mult + j * z_mult], 1, in_size_arg.x);
		}
	}

	Vector<uint32_t> ret;
	ret.resize(float_count);
	{
		uint32_t *w = ret.ptrw();
		for (uint32_t i = 0; i < float_count; i++) {
			w[i] = uint32_t(Math::sqrt(work_memory[i]));
		}
	}

	heap_delete_array(work_memory);

	return ret;
}

#undef BIG_VAL

Vector<int8_t> Geometry3D::generate_sdf8(const Vector<uint32_t> &in_positive, const Vector<uint32_t> &in_negative) {
	RETURN_VALUE_IF(in_positive.size() != in_negative.size(), Vector<int8_t>());
	Vector<int8_t> sdf8;
	int s = in_positive.size();
	sdf8.resize(s);

	const uint32_t *rpos = in_positive.ptr();
	const uint32_t *rneg = in_negative.ptr();
	int8_t *wsdf = sdf8.ptrw();
	for (int i = 0; i < s; i++) {
		int32_t diff = int32_t(rpos[i]) - int32_t(rneg[i]);
		wsdf[i] = CLAMP(diff, -128, 127);
	}
	return sdf8;
}
