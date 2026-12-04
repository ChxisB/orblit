/**************************************************************************/
/*  mesh_outline.cpp                                                      */

#include "core/math/plane.h"
#include "scene/resources/mesh.h"

// Joins two arrays of one kind. Either one being empty drops the kind.
template <typename T>
static Variant _joined(const Variant &in_first, const Variant &in_second) {
	Vector<T> first = in_first;
	const Vector<T> second = in_second;
	if (first.is_empty() || second.is_empty()) {
		return Variant();
	}
	first.append_array(second);
	return first;
}

// Adds one surface's indices after those already gathered, moved past the
// vertices that came before them.
static void _append_indices(Array &io_arrays, const Array &in_surface, int in_vertex_count, int &io_index_offset) {
	Vector<int> indices = in_surface[Mesh::ARRAY_INDEX];
	int *write = indices.ptrw();
	for (int i = 0; i < indices.size(); i++) {
		write[i] += io_index_offset;
	}
	const Variant joined = _joined<int>(io_arrays[Mesh::ARRAY_INDEX], indices);
	io_arrays[Mesh::ARRAY_INDEX] = joined;
	if (joined.get_type() != Variant::NIL) {
		io_index_offset += in_vertex_count;
	}
}

// A kind of data that the surfaces so far or the new one lack is dropped. The
// custom channels keep the first surface's data.
static void _append_surface(Array &io_arrays, const Array &in_surface, int &io_index_offset) {
	int vertex_count = 0;
	for (int kind = 0; kind < io_arrays.size(); kind++) {
		if (io_arrays[kind].get_type() == Variant::NIL || in_surface[kind].get_type() == Variant::NIL) {
			io_arrays[kind] = Variant();
			continue;
		}
		switch (kind) {
			case Mesh::ARRAY_VERTEX:
				vertex_count = Vector<Vector3>(in_surface[kind]).size();
				io_arrays[kind] = _joined<Vector3>(io_arrays[kind], in_surface[kind]);
				break;
			case Mesh::ARRAY_NORMAL:
				io_arrays[kind] = _joined<Vector3>(io_arrays[kind], in_surface[kind]);
				break;
			case Mesh::ARRAY_TANGENT:
			case Mesh::ARRAY_BONES:
			case Mesh::ARRAY_WEIGHTS:
				io_arrays[kind] = _joined<real_t>(io_arrays[kind], in_surface[kind]);
				break;
			case Mesh::ARRAY_COLOR:
				io_arrays[kind] = _joined<Color>(io_arrays[kind], in_surface[kind]);
				break;
			case Mesh::ARRAY_TEX_UV:
			case Mesh::ARRAY_TEX_UV2:
				io_arrays[kind] = _joined<Vector2>(io_arrays[kind], in_surface[kind]);
				break;
			case Mesh::ARRAY_INDEX:
				_append_indices(io_arrays, in_surface, vertex_count, io_index_offset);
				break;
		}
	}
}

// Gathers the triangle surfaces into one set of arrays, laid out like the
// first surface of the mesh. Returns false when a surface cannot be read.
static bool _try_merge_triangles(const Mesh &in_mesh, Array &out_arrays) {
	int index_offset = 0;
	for (int i = 0; i < in_mesh.get_surface_count(); i++) {
		if (in_mesh.surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
			continue;
		}
		const Array surface = in_mesh.surface_get_arrays(i);
		RETURN_VALUE_IF(surface.is_empty(), false);
		if (i == 0) {
			out_arrays = surface;
			index_offset += Vector<Vector3>(surface[Mesh::ARRAY_VERTEX]).size();
		} else {
			_append_surface(out_arrays, surface, index_offset);
		}
	}
	return true;
}

// One normal for each position, blended from the faces around it, so faces
// that share a corner stay joined when pushed out. Empty indices mean the
// vertices are the corners.
static HashMap<Vector3, Vector3> _smooth_normals(const Vector<Vector3> &in_vertices, const Vector<int> &in_indices) {
	const int corner_count = in_indices.is_empty() ? in_vertices.size() : in_indices.size();
	HashMap<Vector3, Vector3> normals;
	for (int first = 0; first < corner_count; first += 3) {
		Vector3 face[3];
		for (int k = 0; k < 3; k++) {
			face[k] = in_vertices[in_indices.is_empty() ? first + k : in_indices[first + k]];
		}
		const Vector3 normal = Plane(face[0], face[1], face[2]).normal;
		for (int k = 0; k < 3; k++) {
			HashMap<Vector3, Vector3>::Iterator found = normals.find(face[k]);
			if (!found) {
				normals[face[k]] = normal;
				continue;
			}
			// A face adds more the further it turns from what is there.
			const float alignment = normal.dot(found->value);
			if (alignment < 1.0) {
				found->value += normal * (1.0 - alignment);
			}
		}
	}
	for (KeyValue<Vector3, Vector3> &pair : normals) {
		pair.value.normalize();
	}
	return normals;
}

static void _push_along(const HashMap<Vector3, Vector3> &in_normals, float in_margin, Vector<Vector3> &io_vertices) {
	Vector3 *points = io_vertices.ptrw();
	for (int i = 0; i < io_vertices.size(); i++) {
		const Vector3 *normal = in_normals.getptr(points[i]);
		CONTINUE_IF(!normal);
		points[i] += *normal * in_margin;
	}
}

// The outline is seen from inside, so every triangle turns the other way.
// Vertices without indices get them to do it.
static void _turn_inside_out(Vector<int> &io_indices, int in_vertex_count) {
	if (io_indices.is_empty()) {
		io_indices.resize(in_vertex_count);
		int *write = io_indices.ptrw();
		for (int i = 0; i < in_vertex_count; i++) {
			write[i] = i;
		}
	}
	int *write = io_indices.ptrw();
	for (int first = 0; first < io_indices.size(); first += 3) {
		SWAP(write[first + 1], write[first + 2]);
	}
}

Ref<Mesh> Mesh::create_outline(float in_margin) const {
	Array arrays;
	if (!_try_merge_triangles(*this, arrays)) {
		return Ref<ArrayMesh>();
	}
	RETURN_VALUE_IF(arrays.size() != ARRAY_MAX, Ref<ArrayMesh>());

	Vector<int> indices = arrays[ARRAY_INDEX];
	Vector<Vector3> vertices = arrays[ARRAY_VERTEX];
	RETURN_VALUE_IF(vertices.is_empty(), Ref<ArrayMesh>());
	RETURN_VALUE_IF((indices.is_empty() ? vertices.size() : indices.size()) % 3 != 0, Ref<ArrayMesh>());
	for (const int index : indices) {
		RETURN_VALUE_IF(index < 0 || index >= vertices.size(), Ref<ArrayMesh>());
	}

	_push_along(_smooth_normals(vertices, indices), in_margin, vertices);
	_turn_inside_out(indices, vertices.size());
	arrays[ARRAY_VERTEX] = vertices;
	arrays[ARRAY_INDEX] = indices;

	Ref<ArrayMesh> outline;
	outline.instantiate();
	outline->add_surface_from_arrays(PRIMITIVE_TRIANGLES, arrays);
	return outline;
}
