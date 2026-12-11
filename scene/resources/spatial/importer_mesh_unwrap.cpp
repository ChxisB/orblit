/**************************************************************************/
/*  importer_mesh_unwrap.cpp                                              */

// Lightmap UV unwrapping: the surfaces are flattened for the unwrapper, then rebuilt from its output.

#include "scene/resources/spatial/importer_mesh.h"
#include "scene/resources/surface_tool.h"

extern bool (*array_mesh_lightmap_unwrap_callback)(float in_texel_size, const float *in_vertices, const float *in_normals, int in_vertex_count, const int *in_indices_arg, int in_index_count, const uint8_t *in_cache_data, bool *out_use_cache, uint8_t **out_mesh_cache, int *out_mesh_cache_size, float **out_uv, int **out_vertex, int *out_vertex_count, int **out_index_arg, int *out_index_count, int *out_size_hint_x, int *out_size_hint_y);

namespace {

struct SourceSurface final {
	Ref<Material> material;
	LocalVector<SurfaceTool::Vertex> vertices;
	uint64_t format = 0;
	String name;
};

// Every surface in one flat, scaled list, as the unwrapper takes it.
struct UnwrapInput final {
	LocalVector<float> positions;
	LocalVector<float> normals;
	LocalVector<int> indices;
	// For each flat vertex, its surface and its number within that surface.
	LocalVector<Pair<int, int>> origin;
	Vector<SourceSurface> surfaces;
};

// The buffers the unwrapper hands back. They are only ours to free when it did not read them from the cache.
struct UnwrapOutput final {
	bool use_cache = true;
	uint8_t *cache = nullptr;
	int cache_size = 0;
	float *uvs = nullptr;
	int *vertices = nullptr;
	int *indices = nullptr;
	int vertex_count = 0;
	int index_count = 0;
	int width = 0;
	int height = 0;
	bool succeeded = false;

	UnwrapOutput() = default;
	UnwrapOutput(const UnwrapOutput &) = delete;
	UnwrapOutput &operator=(const UnwrapOutput &) = delete;

	~UnwrapOutput() {
		if (!succeeded) {
			return;
		}
		if (cache_size > 0) {
			heap_free(cache);
		}
		if (!use_cache) {
			heap_free(vertices);
			heap_free(indices);
			heap_free(uvs);
		}
	}
};

// Slivers have no area to give texels to.
bool is_sliver(const Vector3 &p0, const Vector3 &p1, const Vector3 &p2) {
	constexpr float epsilon = 1.19209290e-7F; // Taken from xatlas.h
	return (p0 - p1).length_squared() < epsilon || (p1 - p2).length_squared() < epsilon || (p2 - p0).length_squared() < epsilon;
}

void append_vector(LocalVector<float> &values, const Vector3 &vector) {
	values.push_back(vector.x);
	values.push_back(vector.y);
	values.push_back(vector.z);
}

// Adds one surface's vertices and solid triangles to the flat input.
Error append_to_input(const Array &arrays, const Transform3D &scale_only, UnwrapInput &r_input) {
	const PackedVector3Array rvertices = arrays[Mesh::ARRAY_VERTEX];
	const PackedVector3Array rnormals = arrays[Mesh::ARRAY_NORMAL];
	const PackedInt32Array rindices = arrays[Mesh::ARRAY_INDEX];
	const Basis normal_basis = scale_only.basis.inverse().transposed();
	const int surface = r_input.surfaces.size();
	const int first_vertex = r_input.origin.size();

	for (int i = 0; i < rvertices.size(); i++) {
		append_vector(r_input.positions, scale_only.xform(rvertices[i]));
		append_vector(r_input.normals, normal_basis.xform(rnormals[i]).normalized());
		r_input.origin.push_back(Pair<int, int>(surface, i));
	}

	const bool indexed = !rindices.is_empty();
	const int triangle_count = (indexed ? rindices.size() : rvertices.size()) / 3;
	for (int j = 0; j < triangle_count; j++) {
		int corners[3] = { j * 3, j * 3 + 1, j * 3 + 2 };
		if (indexed) {
			RETURN_VALUE_IF_BAD_INDEX(rindices[j * 3 + 0], rvertices.size(), ERR_INVALID_DATA);
			RETURN_VALUE_IF_BAD_INDEX(rindices[j * 3 + 1], rvertices.size(), ERR_INVALID_DATA);
			RETURN_VALUE_IF_BAD_INDEX(rindices[j * 3 + 2], rvertices.size(), ERR_INVALID_DATA);
			for (int &corner : corners) {
				corner = rindices[corner];
			}
		}
		if (is_sliver(scale_only.xform(rvertices[corners[0]]), scale_only.xform(rvertices[corners[1]]), scale_only.xform(rvertices[corners[2]]))) {
			continue;
		}
		for (const int corner : corners) {
			r_input.indices.push_back(first_vertex + corner);
		}
	}
	return OK;
}

Ref<SurfaceTool> begin_rebuild(const SourceSurface &source) {
	static constexpr uint32_t custom_shifts[RenderingSystemEnums::ARRAY_CUSTOM_COUNT] = { Mesh::ARRAY_FORMAT_CUSTOM0_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM1_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM2_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM3_SHIFT };
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->set_skin_weight_count((source.format & Mesh::ARRAY_FLAG_USE_8_BONE_WEIGHTS) ? SurfaceTool::SKIN_8_WEIGHTS : SurfaceTool::SKIN_4_WEIGHTS);
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	tool->set_material(source.material);
	tool->set_meta("name", source.name);
	for (int channel = 0; channel < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; channel++) {
		tool->set_custom_format(channel, (SurfaceTool::CustomFormat)((source.format >> custom_shifts[channel]) & RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK));
	}
	return tool;
}

// Sets the attributes the source surface has, then adds the vertex with its lightmap UV.
void emit_vertex(SurfaceTool &tool, const SourceSurface &source, const SurfaceTool::Vertex &vertex, const Vector2 &lightmap_uv) {
	const uint64_t format = source.format;
	if (format & Mesh::ARRAY_FORMAT_COLOR) {
		tool.set_color(vertex.color);
	}
	if (format & Mesh::ARRAY_FORMAT_TEX_UV) {
		tool.set_uv(vertex.uv);
	}
	if (format & Mesh::ARRAY_FORMAT_NORMAL) {
		tool.set_normal(vertex.normal);
	}
	if (format & Mesh::ARRAY_FORMAT_TANGENT) {
		tool.set_tangent(Plane(vertex.tangent.x, vertex.tangent.y, vertex.tangent.z, vertex.tangent.w));
	}
	if (format & Mesh::ARRAY_FORMAT_BONES) {
		tool.set_bones(vertex.bones);
	}
	if (format & Mesh::ARRAY_FORMAT_WEIGHTS) {
		tool.set_weights(vertex.weights);
	}
	const uint32_t custom_shifts[RenderingSystemEnums::ARRAY_CUSTOM_COUNT] = { Mesh::ARRAY_FORMAT_CUSTOM0_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM1_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM2_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM3_SHIFT };
	for (int channel = 0; channel < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; channel++) {
		if ((format >> custom_shifts[channel]) & RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK) {
			tool.set_custom(channel, vertex.custom[channel]);
		}
	}
	tool.set_uv2(lightmap_uv);
	tool.add_vertex(vertex.vertex);
}

// Sorts the unwrapped triangles back into one tool per source surface.
Error rebuild_triangles(const UnwrapInput &input, const UnwrapOutput &output, const LocalVector<Ref<SurfaceTool>> &tools) {
	const LocalVector<Pair<int, int>> &uv_indices = input.origin;
	const int *gen_vertices = output.vertices;
	const int *gen_indices = output.indices;
	for (int i = 0; i < output.index_count; i += 3) {
		RETURN_VALUE_IF_BAD_INDEX(gen_vertices[gen_indices[i + 0]], (int)uv_indices.size(), ERR_BUG);
		RETURN_VALUE_IF_BAD_INDEX(gen_vertices[gen_indices[i + 1]], (int)uv_indices.size(), ERR_BUG);
		RETURN_VALUE_IF_BAD_INDEX(gen_vertices[gen_indices[i + 2]], (int)uv_indices.size(), ERR_BUG);

		RETURN_VALUE_IF(uv_indices[gen_vertices[gen_indices[i + 0]]].first != uv_indices[gen_vertices[gen_indices[i + 1]]].first || uv_indices[gen_vertices[gen_indices[i + 0]]].first != uv_indices[gen_vertices[gen_indices[i + 2]]].first, ERR_BUG);

		const int surface = uv_indices[gen_vertices[gen_indices[i + 0]]].first;
		const SourceSurface &source = input.surfaces[surface];
		for (int corner = i; corner < i + 3; corner++) {
			const int generated = gen_indices[corner];
			const SurfaceTool::Vertex &vertex = source.vertices[uv_indices[gen_vertices[generated]].second];
			emit_vertex(**tools[surface], source, vertex, Vector2(output.uvs[generated * 2], output.uvs[generated * 2 + 1]));
		}
	}
	return OK;
}

} // namespace

Error ImporterMesh::lightmap_unwrap_cached(const Transform3D &in_base_transform, float in_texel_size, const Vector<uint8_t> &in_src_cache, Vector<uint8_t> &out_dst_cache) {
	RETURN_VALUE_IF_NULL(array_mesh_lightmap_unwrap_callback, ERR_UNCONFIGURED);
	RETURN_VALUE_IF_MSG(blend_shapes.size() != 0, ERR_UNAVAILABLE, "Can't unwrap mesh with blend shapes.");

	// Texel density depends on the scale alone, so rotation and translation are dropped.
	const Basis basis = in_base_transform.get_basis();
	Transform3D scale_only;
	scale_only.scale(Vector3(basis.get_column(0).length(), basis.get_column(1).length(), basis.get_column(2).length()));

	UnwrapInput input;
	for (int i = 0; i < get_surface_count(); i++) {
		SourceSurface source;
		const Surface &s = surfaces[i];
		RETURN_VALUE_IF_MSG(s.primitive != Mesh::PRIMITIVE_TRIANGLES, ERR_UNAVAILABLE, "Only triangles are supported for lightmap unwrap.");
		const Array arrays = get_surface_arrays(i);
		source.material = get_surface_material(i);
		source.name = get_surface_name(i);
		SurfaceTool::create_vertex_array_from_arrays(arrays, source.vertices, &source.format);

		// A surface without normals cannot be unwrapped, and does not survive the rebuild.
		if (PackedVector3Array(arrays[Mesh::ARRAY_NORMAL]).is_empty()) {
			continue;
		}
		const Error error = append_to_input(arrays, scale_only, input);
		if (error != OK) {
			return error;
		}
		input.surfaces.push_back(source);
	}

	UnwrapOutput output;
	output.succeeded = array_mesh_lightmap_unwrap_callback(in_texel_size, input.positions.ptr(), input.normals.ptr(), input.positions.size() / 3, input.indices.ptr(), input.indices.size(), in_src_cache.ptr(), &output.use_cache, &output.cache, &output.cache_size, &output.uvs, &output.vertices, &output.vertex_count, &output.indices, &output.index_count, &output.width, &output.height);
	if (!output.succeeded) {
		return ERR_CANT_CREATE;
	}

	LocalVector<Ref<SurfaceTool>> tools;
	for (const SourceSurface &source : input.surfaces) {
		tools.push_back(begin_rebuild(source));
	}
	clear();
	print_verbose("Mesh: Gen indices: " + itos(output.index_count));
	const Error rebuilt = rebuild_triangles(input, output, tools);
	if (rebuilt != OK) {
		return rebuilt;
	}

	for (uint32_t i = 0; i < tools.size(); i++) {
		SurfaceTool &tool = **tools[i];
		tool.index();
		const Array arrays = tool.commit_to_arrays();
		uint64_t format = input.surfaces[i].format & ~uint64_t(RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS);
		if (tool.get_skin_weight_count() == SurfaceTool::SKIN_8_WEIGHTS) {
			format |= RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS;
		}
		add_surface(tool.get_primitive_type(), arrays, Array(), Dictionary(), tool.get_material(), tool.get_meta("name"), format);
	}
	set_lightmap_size_hint(Size2(output.width, output.height));

	if (output.cache_size > 0) {
		out_dst_cache.resize(output.cache_size);
		memcpy(out_dst_cache.ptrw(), output.cache, output.cache_size);
	}
	return OK;
}
