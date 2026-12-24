/**************************************************************************/
/*  mesh_uv_rules.cpp                                                     */

#include "editor/scene/spatial/mesh_uv_rules.h"

#include "core/containers/hashfuncs.h"
#include "core/string/ustring.h"

uint32_t MeshUVOutline::Edge::hash() const {
	const uint32_t first = hash_murmur3_one_32(HashMapHasherDefault::hash(from));
	return hash_fmix32(hash_murmur3_one_32(HashMapHasherDefault::hash(to), first));
}

void MeshUVOutline::_add_edge(const Vector<Vector2> &in_uv, int in_from, int in_to, Vector<Vector2> &out_lines) {
	if (in_from < 0 || in_from >= in_uv.size() || in_to < 0 || in_to >= in_uv.size()) {
		return;
	}
	const Edge edge = { in_uv[in_from], in_uv[in_to] };
	if (!seen.has(edge)) {
		seen.insert(edge);
		out_lines.push_back(edge.from);
		out_lines.push_back(edge.to);
	}
}

void MeshUVOutline::add_surface(const Vector<Vector2> &in_uv, const Vector<int> &in_indices, Vector<Vector2> &out_lines) {
	const bool indexed = !in_indices.is_empty();
	const int corner_count = indexed ? in_indices.size() : in_uv.size();

	// A surface from a file or a script may end mid triangle or point past its vertices.
	for (int first = 0; first + 2 < corner_count; first += 3) {
		for (int side = 0; side < 3; side++) {
			const int from = first + side;
			const int to = first + (side + 1) % 3;
			_add_edge(in_uv, indexed ? in_indices[from] : from, indexed ? in_indices[to] : to, out_lines);
		}
	}
}

String MeshUVRules::get_unwrap_refusal(const Ref<ArrayMesh> &in_mesh) {
	if (in_mesh->get_blend_shape_count() > 0) {
		return TTR("Can't unwrap mesh with blend shapes.");
	}

	for (int surface = 0; surface < in_mesh->get_surface_count(); surface++) {
		if (in_mesh->surface_get_primitive_type(surface) != Mesh::PRIMITIVE_TRIANGLES) {
			return TTR("Only triangles are supported for lightmap unwrap.");
		}
		if (!(in_mesh->surface_get_format(surface) & Mesh::ARRAY_FORMAT_NORMAL)) {
			return TTR("Normals are required for lightmap unwrap.");
		}
	}
	return String();
}
