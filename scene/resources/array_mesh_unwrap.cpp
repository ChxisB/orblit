/**************************************************************************/
/*  array_mesh_unwrap.cpp                                                 */

#include "core/containers/pair.h"
#include "scene/resources/mesh.h"
#include "scene/resources/surface_tool.h"

// Set by the module that can unwrap. Null when the build has no unwrapper.
bool (*array_mesh_lightmap_unwrap_callback)(float in_texel_size, const float *in_vertices, const float *in_normals, int in_vertex_count, const int *in_indices_arg, int in_index_count, const uint8_t *in_cache_data, bool *out_use_cache, uint8_t **out_mesh_cache, int *out_mesh_cache_size, float **out_uv, int **out_vertex, int *out_vertex_count, int **out_index_arg, int *out_index_count, int *out_size_hint_x, int *out_size_hint_y) = nullptr;

namespace {

// One surface as it was before the unwrap, to rebuild it from.
struct UnwrapSurface {
	Ref<Material> material;
	LocalVector<SurfaceTool::Vertex> vertices;
	uint64_t format = 0;
};

// Every surface joined into one set of triangles, which the unwrapper reads.
struct UnwrapInput {
	LocalVector<float> vertices;
	LocalVector<float> normals;
	LocalVector<int> indices;
	// The surface, and the vertex in it, that each joined vertex came from.
	LocalVector<Pair<int, int>> sources;
	LocalVector<UnwrapSurface> surfaces;
};

// What the unwrapper hands back. It frees what the unwrapper allocated.
struct UnwrapResult {
	uint8_t *cache = nullptr;
	int cache_size = 0;
	float *uvs = nullptr;
	int *vertices = nullptr;
	int *indices = nullptr;
	int vertex_count = 0;
	int index_count = 0;
	int size_x = 0;
	int size_y = 0;
	// The buffers point into the cache passed in, so they are not freed.
	bool from_cache = false;

	UnwrapResult() = default;
	// It owns raw buffers, so it is not copied. Declaring this stops moves too.
	UnwrapResult(const UnwrapResult &) = delete;
	UnwrapResult &operator=(const UnwrapResult &) = delete;

	~UnwrapResult() {
		if (cache_size > 0) {
			heap_free(cache);
		}
		if (!from_cache && vertices) {
			heap_free(vertices);
			heap_free(indices);
			heap_free(uvs);
		}
	}
};

// A triangle too small for the unwrapper to give it any texels.
bool _is_sliver(const Vector3 &in_a, const Vector3 &in_b, const Vector3 &in_c) {
	const float smallest = 1.19209290e-7F; // The epsilon xatlas uses.
	return (in_a - in_b).length_squared() < smallest || (in_b - in_c).length_squared() < smallest || (in_c - in_a).length_squared() < smallest;
}

void _join_vertices(const Array &in_arrays, const Transform3D &in_scale, UnwrapInput &io_input) {
	const PackedVector3Array points = in_arrays[Mesh::ARRAY_VERTEX];
	const PackedVector3Array directions = in_arrays[Mesh::ARRAY_NORMAL];
	const Basis normal_basis = in_scale.basis.inverse().transposed();
	const int surface = io_input.surfaces.size();

	for (int i = 0; i < points.size(); i++) {
		const Vector3 point = in_scale.xform(points[i]);
		const Vector3 normal = normal_basis.xform(directions[i]).normalized();
		for (int axis = 0; axis < 3; axis++) {
			io_input.vertices.push_back(point[axis]);
			io_input.normals.push_back(normal[axis]);
		}
		io_input.sources.push_back(Pair<int, int>(surface, i));
	}
}

// Adds the surface's triangles that have an area, numbered from in_base.
Error _add_triangles(const Array &in_arrays, const Transform3D &in_scale, int in_base, LocalVector<int> &io_indices) {
	const PackedVector3Array points = in_arrays[Mesh::ARRAY_VERTEX];
	const PackedInt32Array indices = in_arrays[Mesh::ARRAY_INDEX];
	const int drawn = indices.is_empty() ? points.size() : indices.size();

	for (int first = 0; first + 3 <= drawn; first += 3) {
		int corners[3];
		Vector3 placed[3];
		for (int corner = 0; corner < 3; corner++) {
			const int at = indices.is_empty() ? first + corner : indices[first + corner];
			RETURN_VALUE_IF_BAD_INDEX(at, points.size(), ERR_INVALID_DATA);
			corners[corner] = at;
			placed[corner] = in_scale.xform(points[at]);
		}
		if (_is_sliver(placed[0], placed[1], placed[2])) {
			continue;
		}
		for (int corner : corners) {
			io_indices.push_back(in_base + corner);
		}
	}
	return OK;
}

Error _gather(const ArrayMesh &in_mesh, const Transform3D &in_scale, UnwrapInput &r_input) {
	for (int i = 0; i < in_mesh.get_surface_count(); i++) {
		RETURN_VALUE_IF_MSG(in_mesh.surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES, ERR_UNAVAILABLE, "Only triangles are supported for lightmap unwrap.");
		UnwrapSurface surface;
		surface.format = in_mesh.surface_get_format(i);
		RETURN_VALUE_IF_MSG(!(surface.format & Mesh::ARRAY_FORMAT_NORMAL), ERR_UNAVAILABLE, "Normals are required for lightmap unwrap.");

		const Array arrays = in_mesh.surface_get_arrays(i);
		surface.material = in_mesh.surface_get_material(i);
		SurfaceTool::create_vertex_array_from_arrays(arrays, surface.vertices, &surface.format);

		const int base = r_input.sources.size();
		_join_vertices(arrays, in_scale, r_input);
		const Error error = _add_triangles(arrays, in_scale, base, r_input.indices);
		if (error != OK) {
			return error;
		}
		r_input.surfaces.push_back(surface);
	}
	return OK;
}

void _add_corner(const UnwrapSurface &in_surface, int in_vertex, const Vector2 &in_uv2, SurfaceTool &io_tool) {
	const SurfaceTool::Vertex &vertex = in_surface.vertices[in_vertex];
	if (in_surface.format & Mesh::ARRAY_FORMAT_COLOR) {
		io_tool.set_color(vertex.color);
	}
	if (in_surface.format & Mesh::ARRAY_FORMAT_TEX_UV) {
		io_tool.set_uv(vertex.uv);
	}
	if (in_surface.format & Mesh::ARRAY_FORMAT_NORMAL) {
		io_tool.set_normal(vertex.normal);
	}
	if (in_surface.format & Mesh::ARRAY_FORMAT_TANGENT) {
		io_tool.set_tangent(Plane(vertex.tangent.x, vertex.tangent.y, vertex.tangent.z, vertex.tangent.w));
	}
	if (in_surface.format & Mesh::ARRAY_FORMAT_BONES) {
		io_tool.set_bones(vertex.bones);
	}
	if (in_surface.format & Mesh::ARRAY_FORMAT_WEIGHTS) {
		io_tool.set_weights(vertex.weights);
	}
	io_tool.set_uv2(in_uv2);
	io_tool.add_vertex(vertex.vertex);
}

// Replaces the mesh's surfaces with the unwrapper's triangles and their UV2.
Error _rebuild(const UnwrapInput &in_input, const UnwrapResult &in_result, ArrayMesh *io_mesh) {
	io_mesh->clear_surfaces();

	LocalVector<Ref<SurfaceTool>> tools;
	for (const UnwrapSurface &surface : in_input.surfaces) {
		Ref<SurfaceTool> tool;
		tool.instantiate();
		tool->begin(Mesh::PRIMITIVE_TRIANGLES);
		tool->set_material(surface.material);
		tools.push_back(tool);
	}

	print_verbose("Mesh: Gen indices: " + itos(in_result.index_count));

	for (int first = 0; first < in_result.index_count; first += 3) {
		int joined[3];
		for (int corner = 0; corner < 3; corner++) {
			joined[corner] = in_result.vertices[in_result.indices[first + corner]];
			RETURN_VALUE_IF_BAD_INDEX(joined[corner], (int)in_input.sources.size(), ERR_BUG);
		}
		const int surface = in_input.sources[joined[0]].first;
		RETURN_VALUE_IF(in_input.sources[joined[1]].first != surface || in_input.sources[joined[2]].first != surface, ERR_BUG);

		for (int corner = 0; corner < 3; corner++) {
			const int at = in_result.indices[first + corner];
			const Vector2 uv2(in_result.uvs[at * 2], in_result.uvs[at * 2 + 1]);
			_add_corner(in_input.surfaces[surface], in_input.sources[joined[corner]].second, uv2, **tools[surface]);
		}
	}

	for (uint32_t i = 0; i < tools.size(); i++) {
		tools[i]->index();
		tools[i]->commit(Ref<ArrayMesh>(io_mesh), in_input.surfaces[i].format);
	}
	return OK;
}

} // namespace

Error ArrayMesh::lightmap_unwrap(const Transform3D &in_base_transform, float in_texel_size) {
	Vector<uint8_t> no_cache;
	return lightmap_unwrap_cached(in_base_transform, in_texel_size, no_cache, no_cache, false);
}

Error ArrayMesh::lightmap_unwrap_cached(const Transform3D &in_base_transform, float in_texel_size, const Vector<uint8_t> &in_src_cache, Vector<uint8_t> &out_dst_cache, bool in_generate_cache) {
	RETURN_VALUE_IF_NULL(array_mesh_lightmap_unwrap_callback, ERR_UNCONFIGURED);
	RETURN_VALUE_IF_MSG(blend_shapes.size() != 0, ERR_UNAVAILABLE, "Can't unwrap mesh with blend shapes.");
	RETURN_VALUE_IF_MSG(in_texel_size <= 0.0f, ERR_PARAMETER_RANGE_ERROR, "Texel size must be greater than 0.");

	// Texel density depends on how big the mesh is placed, not where or which way.
	const Basis &basis = in_base_transform.basis;
	Transform3D scale_only;
	scale_only.scale(Vector3(basis.get_column(0).length(), basis.get_column(1).length(), basis.get_column(2).length()));

	UnwrapInput input;
	Error error = _gather(*this, scale_only, input);
	if (error != OK) {
		return error;
	}

	UnwrapResult result;
	// Asks for a new cache on the way in. Says whether one was used on the way out.
	result.from_cache = in_generate_cache;
	const bool unwrapped = array_mesh_lightmap_unwrap_callback(in_texel_size, input.vertices.ptr(), input.normals.ptr(), input.vertices.size() / 3, input.indices.ptr(), input.indices.size(), in_src_cache.ptr(), &result.from_cache, &result.cache, &result.cache_size, &result.uvs, &result.vertices, &result.vertex_count, &result.indices, &result.index_count, &result.size_x, &result.size_y);
	if (!unwrapped) {
		return ERR_CANT_CREATE;
	}

	error = _rebuild(input, result, this);
	if (error != OK) {
		return error;
	}

	set_lightmap_size_hint(Size2(result.size_x, result.size_y));
	if (result.cache_size > 0) {
		out_dst_cache.resize(result.cache_size);
		memcpy(out_dst_cache.ptrw(), result.cache, result.cache_size);
	}
	return OK;
}
