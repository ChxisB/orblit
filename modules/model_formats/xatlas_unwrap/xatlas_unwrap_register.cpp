/**************************************************************************/
/*  xatlas_unwrap_register.cpp                                            */

#include "xatlas_unwrap_register.h"

#include "core/crypto/crypto_core.h"
#include "core/error/error_macros.h"
#include "core/os/memory.h"

#include <xatlas.h>

#include <cstring>

extern bool (*array_mesh_lightmap_unwrap_callback)(float in_texel_size, const float *in_vertices, const float *in_normals, int in_vertex_count, const int *in_indices_arg, int in_index_count, const uint8_t *in_cache_data, bool *out_use_cache, uint8_t **out_mesh_cache, int *out_mesh_cache_size, float **out_uv, int **out_vertex, int *out_vertex_count, int **out_index_arg, int *out_index_count, int *out_size_hint_x, int *out_size_hint_y);

bool xatlas_mesh_lightmap_unwrap_callback(float in_texel_size, const float *in_vertices, const float *in_normals, int in_vertex_count, const int *in_indices_arg, int in_index_count, const uint8_t *in_cache_data, bool *out_use_cache, uint8_t **out_mesh_cache, int *out_mesh_cache_size, float **out_uv, int **out_vertex, int *out_vertex_count, int **out_index_arg, int *out_index_count, int *out_size_hint_x, int *out_size_hint_y) {
	CryptoCore::MD5Context ctx;
	ctx.start();

	ctx.update((unsigned char *)&in_texel_size, sizeof(float));
	ctx.update((unsigned char *)in_indices_arg, sizeof(int) * in_index_count);
	ctx.update((unsigned char *)in_vertices, sizeof(float) * in_vertex_count * 3);
	ctx.update((unsigned char *)in_normals, sizeof(float) * in_vertex_count * 3);

	unsigned char hash[16];
	ctx.finish(hash);

	bool cached = false;
	unsigned int cache_idx = 0;

	*out_mesh_cache = nullptr;
	*out_mesh_cache_size = 0;

	if (in_cache_data) {
		//Check if hash is in cache data
		int *cache_data = (int *)in_cache_data;
		int n_entries = cache_data[0];
		unsigned int read_idx = 1;
		for (int i = 0; i < n_entries; ++i) {
			if (memcmp(&cache_data[read_idx], hash, 16) == 0) {
				cached = true;
				cache_idx = read_idx;
				break;
			}

			read_idx += 4; // hash
			read_idx += 2; // size hint

			int vertex_count = cache_data[read_idx];
			read_idx += 1; // vertex count
			read_idx += vertex_count; // vertex
			read_idx += vertex_count * 2; // uvs

			int index_count = cache_data[read_idx];
			read_idx += 1; // index count
			read_idx += index_count; // indices
		}
	}

	if (cached) {
		int *cache_data = (int *)in_cache_data;

		cache_idx += 4;

		// Load size
		*out_size_hint_x = cache_data[cache_idx];
		*out_size_hint_y = cache_data[cache_idx + 1];
		cache_idx += 2;

		// Load vertices
		*out_vertex_count = cache_data[cache_idx];
		cache_idx++;
		*out_vertex = &cache_data[cache_idx];
		cache_idx += *out_vertex_count;

		// Load UVs
		*out_uv = (float *)&cache_data[cache_idx];
		cache_idx += *out_vertex_count * 2;

		// Load indices
		*out_index_count = cache_data[cache_idx];
		cache_idx++;
		*out_index_arg = &cache_data[cache_idx];
	} else {
		// set up input mesh
		xatlas::MeshDecl input_mesh;
		input_mesh.indexData = in_indices_arg;
		input_mesh.indexCount = in_index_count;
		input_mesh.indexFormat = xatlas::IndexFormat::UInt32;

		input_mesh.vertexCount = in_vertex_count;
		input_mesh.vertexPositionData = in_vertices;
		input_mesh.vertexPositionStride = sizeof(float) * 3;
		input_mesh.vertexNormalData = in_normals;
		input_mesh.vertexNormalStride = sizeof(uint32_t) * 3;
		input_mesh.vertexUvData = nullptr;
		input_mesh.vertexUvStride = 0;

		xatlas::ChartOptions chart_options;
		chart_options.fixWinding = true;

		RETURN_VALUE_IF_MSG(in_texel_size <= 0.0f, false, "Texel size must be greater than 0.");

		xatlas::PackOptions pack_options;
		pack_options.padding = 1;
		pack_options.maxChartSize = 4094; // Lightmap atlassing needs 2 for padding between meshes, so 4096-2
		pack_options.blockAlign = true;
		pack_options.texelsPerUnit = 1.0 / in_texel_size;

		xatlas::Atlas *atlas = xatlas::Create();

		xatlas::AddMeshError err = xatlas::AddMesh(atlas, input_mesh, 1);
		RETURN_VALUE_IF_MSG(err != xatlas::AddMeshError::Success, false, xatlas::StringForEnum(err));

		xatlas::Generate(atlas, chart_options, pack_options);

		*out_size_hint_x = atlas->width;
		*out_size_hint_y = atlas->height;

		float w = *out_size_hint_x;
		float h = *out_size_hint_y;

		if (w == 0 || h == 0) {
			xatlas::Destroy(atlas);
			return false; //could not bake because there is no area
		}

		const xatlas::Mesh &output = atlas->meshes[0];

		*out_vertex = (int *)heap_alloc(sizeof(int) * output.vertexCount);
		RETURN_VALUE_IF_NULL_MSG(*out_vertex, false, "Out of memory.");
		*out_uv = (float *)heap_alloc(sizeof(float) * output.vertexCount * 2);
		RETURN_VALUE_IF_NULL_MSG(*out_uv, false, "Out of memory.");
		*out_index_arg = (int *)heap_alloc(sizeof(int) * output.indexCount);
		RETURN_VALUE_IF_NULL_MSG(*out_index_arg, false, "Out of memory.");

		float max_x = 0;
		float max_y = 0;
		for (uint32_t i = 0; i < output.vertexCount; i++) {
			(*out_vertex)[i] = output.vertexArray[i].xref;
			(*out_uv)[i * 2 + 0] = output.vertexArray[i].uv[0] / w;
			(*out_uv)[i * 2 + 1] = output.vertexArray[i].uv[1] / h;
			max_x = MAX(max_x, output.vertexArray[i].uv[0]);
			max_y = MAX(max_y, output.vertexArray[i].uv[1]);
		}

		*out_vertex_count = output.vertexCount;

		for (uint32_t i = 0; i < output.indexCount; i++) {
			(*out_index_arg)[i] = output.indexArray[i];
		}

		*out_index_count = output.indexCount;

		xatlas::Destroy(atlas);
	}

	if (*out_use_cache) {
		// Build cache data for current mesh

		unsigned int new_cache_size = 4 + 2 + 1 + *out_vertex_count + (*out_vertex_count * 2) + 1 + *out_index_count; // hash + size hint + vertex_count + vertices + uvs + index_count + indices
		new_cache_size *= sizeof(int);
		int *new_cache_data = (int *)heap_alloc(new_cache_size);
		unsigned int new_cache_idx = 0;

		// hash
		memcpy(&new_cache_data[new_cache_idx], hash, 16);
		new_cache_idx += 4;

		// size hint
		new_cache_data[new_cache_idx] = *out_size_hint_x;
		new_cache_data[new_cache_idx + 1] = *out_size_hint_y;
		new_cache_idx += 2;

		// vertex count
		new_cache_data[new_cache_idx] = *out_vertex_count;
		new_cache_idx++;

		// vertices
		memcpy(&new_cache_data[new_cache_idx], *out_vertex, sizeof(int) * (*out_vertex_count));
		new_cache_idx += *out_vertex_count;

		// uvs
		memcpy(&new_cache_data[new_cache_idx], *out_uv, sizeof(float) * (*out_vertex_count) * 2);
		new_cache_idx += *out_vertex_count * 2;

		// index count
		new_cache_data[new_cache_idx] = *out_index_count;
		new_cache_idx++;

		// indices
		memcpy(&new_cache_data[new_cache_idx], *out_index_arg, sizeof(int) * (*out_index_count));

		// Return cache data to the caller
		*out_mesh_cache = (uint8_t *)new_cache_data;
		*out_mesh_cache_size = new_cache_size;
	}

	*out_use_cache = cached; // Return whether cache was used.

	return true;
}

void initialize_xatlas_unwrap_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	array_mesh_lightmap_unwrap_callback = xatlas_mesh_lightmap_unwrap_callback;
}

void uninitialize_xatlas_unwrap_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
