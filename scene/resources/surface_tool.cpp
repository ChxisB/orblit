/**************************************************************************/
/*  surface_tool.cpp                                                      */

#include "surface_tool.h"

#include "core/containers/a_hash_map.h"
#include "core/object/class_registry.h"

#define EQ_VERTEX_DIST 0.00001

SurfaceTool::OptimizeVertexCacheFunc SurfaceTool::optimize_vertex_cache_func = nullptr;
SurfaceTool::OptimizeVertexFetchRemapFunc SurfaceTool::optimize_vertex_fetch_remap_func = nullptr;
SurfaceTool::SimplifyFunc SurfaceTool::simplify_func = nullptr;
SurfaceTool::SimplifyWithAttribFunc SurfaceTool::simplify_with_attrib_func = nullptr;
SurfaceTool::SimplifyScaleFunc SurfaceTool::simplify_scale_func = nullptr;
SurfaceTool::GenerateRemapFunc SurfaceTool::generate_remap_func = nullptr;
SurfaceTool::RemapVertexFunc SurfaceTool::remap_vertex_func = nullptr;
SurfaceTool::RemapIndexFunc SurfaceTool::remap_index_func = nullptr;
SurfaceTool::GenerateTangentsFunc SurfaceTool::generate_tangents_func = nullptr;

void SurfaceTool::strip_mesh_arrays(PackedVector3Array &out_vertices, PackedInt32Array &out_indices) {
	RETURN_IF_MSG(!generate_remap_func || !remap_vertex_func || !remap_index_func, "Meshoptimizer library is not initialized.");

	Vector<uint32_t> remap;
	remap.resize(out_vertices.size());
	uint32_t new_vertex_count = generate_remap_func(remap.ptrw(), (unsigned int *)out_indices.ptr(), out_indices.size(), out_vertices.ptr(), out_vertices.size(), sizeof(Vector3));
	remap_vertex_func(out_vertices.ptrw(), out_vertices.ptr(), out_vertices.size(), sizeof(Vector3), remap.ptr());
	out_vertices.resize(new_vertex_count);
	remap_index_func((unsigned int *)out_indices.ptrw(), (unsigned int *)out_indices.ptr(), out_indices.size(), remap.ptr());

	AHashMap<const int *, bool, TriangleHasher, TriangleHasher> found_triangles;
	int *idx_ptr = out_indices.ptrw();

	int filtered_indices_count = 0;
	for (int i = 0; i < out_indices.size() / 3; i++) {
		const int *tri = idx_ptr + (i * 3);

		if (tri[0] == tri[1] || tri[1] == tri[2] || tri[2] == tri[0]) {
			continue;
		}

		if (found_triangles.has(tri)) {
			continue;
		}

		if (i != filtered_indices_count) {
			memcpy(idx_ptr + (filtered_indices_count * 3), tri, sizeof(int) * 3);
		}

		found_triangles.insert_new(tri, true);
		filtered_indices_count++;
	}
	out_indices.resize(filtered_indices_count * 3);
}

bool SurfaceTool::Vertex::operator==(const Vertex &in_vertex) const {
	if (vertex != in_vertex.vertex) {
		return false;
	}

	if (uv != in_vertex.uv) {
		return false;
	}

	if (uv2 != in_vertex.uv2) {
		return false;
	}

	if (normal != in_vertex.normal) {
		return false;
	}

	if (tangent != in_vertex.tangent) {
		return false;
	}

	if (color != in_vertex.color) {
		return false;
	}

	if (bones.size() != in_vertex.bones.size()) {
		return false;
	}

	for (int i = 0; i < bones.size(); i++) {
		if (bones[i] != in_vertex.bones[i]) {
			return false;
		}
	}

	for (int i = 0; i < weights.size(); i++) {
		if (weights[i] != in_vertex.weights[i]) {
			return false;
		}
	}

	for (int i = 0; i < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; i++) {
		if (custom[i] != in_vertex.custom[i]) {
			return false;
		}
	}

	if (smooth_group != in_vertex.smooth_group) {
		return false;
	}

	return true;
}

uint32_t SurfaceTool::VertexHasher::hash(const Vertex &in_vtx) {
	uint32_t h = hash_djb2_buffer((const uint8_t *)in_vtx.bones.ptr(), in_vtx.bones.size() * sizeof(int));
	h = hash_djb2_buffer((const uint8_t *)in_vtx.weights.ptr(), in_vtx.weights.size() * sizeof(float), h);

	// Each member is hashed alone. With double precision the members leave padding between them, and its bytes are not set.
	h = hash_murmur3_one_32(in_vtx.smooth_group, h);
	h = hash_murmur3_buffer(&in_vtx.color, sizeof(in_vtx.color), h);
	h = hash_murmur3_buffer(&in_vtx.normal, sizeof(in_vtx.normal), h);
	h = hash_murmur3_buffer(&in_vtx.tangent, sizeof(in_vtx.tangent), h);
	h = hash_murmur3_buffer(&in_vtx.uv, sizeof(in_vtx.uv), h);
	h = hash_murmur3_buffer(&in_vtx.uv2, sizeof(in_vtx.uv2), h);
	h = hash_murmur3_buffer(in_vtx.custom, sizeof(in_vtx.custom), h);
	h = hash_murmur3_buffer(&in_vtx.vertex, sizeof(in_vtx.vertex), h);
	return h;
}

bool SurfaceTool::SmoothGroupVertex::operator==(const SmoothGroupVertex &in_vertex) const {
	if (vertex != in_vertex.vertex) {
		return false;
	}

	if (smooth_group != in_vertex.smooth_group) {
		return false;
	}

	return true;
}

uint32_t SurfaceTool::SmoothGroupVertexHasher::hash(const SmoothGroupVertex &in_vtx) {
	uint32_t h = HashMapHasherDefault::hash(in_vtx.vertex);
	h = hash_murmur3_one_32(in_vtx.smooth_group, h);
	h = hash_fmix32(h);
	return h;
}

uint32_t SurfaceTool::TriangleHasher::hash(const int *in_triangle) {
	int t0 = in_triangle[0];
	int t1 = in_triangle[1];
	int t2 = in_triangle[2];

	if (t0 > t1) {
		SWAP(t0, t1);
	}
	if (t1 > t2) {
		SWAP(t1, t2);
	}
	if (t0 > t1) {
		SWAP(t0, t1);
	}

	return (t0 * 73856093) ^ (t1 * 19349663) ^ (t2 * 83492791);
}

bool SurfaceTool::TriangleHasher::compare(const int *in_lhs, const int *in_rhs) {
	int r0 = in_rhs[0];
	int r1 = in_rhs[1];
	int r2 = in_rhs[2];

	if (r0 > r1) {
		SWAP(r0, r1);
	}
	if (r1 > r2) {
		SWAP(r1, r2);
	}
	if (r0 > r1) {
		SWAP(r0, r1);
	}

	int l0 = in_lhs[0];
	int l1 = in_lhs[1];
	int l2 = in_lhs[2];

	if (l0 > l1) {
		SWAP(l0, l1);
	}
	if (l1 > l2) {
		SWAP(l1, l2);
	}
	if (l0 > l1) {
		SWAP(l0, l1);
	}

	return l0 == r0 && l1 == r1 && l2 == r2;
}

void SurfaceTool::begin(Mesh::PrimitiveType in_primitive) {
	clear();

	primitive = in_primitive;
	begun = true;
	first = true;
}

void SurfaceTool::add_vertex(const Vector3 &in_vertex) {
	RETURN_IF(!begun);

	Vertex vtx;
	vtx.vertex = in_vertex;
	vtx.color = last_color;
	vtx.normal = last_normal;
	vtx.uv = last_uv;
	vtx.uv2 = last_uv2;
	vtx.weights = last_weights;
	vtx.bones = last_bones;
	vtx.tangent = last_tangent;
	vtx.smooth_group = last_smooth_group;

	for (int i = 0; i < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; i++) {
		vtx.custom[i] = last_custom[i];
	}

	const int expected_vertices = skin_weights == SKIN_8_WEIGHTS ? 8 : 4;

	if ((format & Mesh::ARRAY_FORMAT_WEIGHTS || format & Mesh::ARRAY_FORMAT_BONES) && (vtx.weights.size() != expected_vertices || vtx.bones.size() != expected_vertices)) {
		//ensure vertices are the expected amount
		RETURN_IF(vtx.weights.size() != vtx.bones.size());
		if (vtx.weights.size() < expected_vertices) {
			//less than required, fill
			for (int i = vtx.weights.size(); i < expected_vertices; i++) {
				vtx.weights.push_back(0);
				vtx.bones.push_back(0);
			}
		} else if (vtx.weights.size() > expected_vertices) {
			//more than required, sort, cap and normalize.
			Vector<WeightSort> weights;
			for (int i = 0; i < vtx.weights.size(); i++) {
				WeightSort ws;
				ws.index = vtx.bones[i];
				ws.weight = vtx.weights[i];
				weights.push_back(ws);
			}

			//sort
			weights.sort();
			//cap
			weights.resize(expected_vertices);
			//renormalize
			float total = 0.0;
			for (int i = 0; i < expected_vertices; i++) {
				total += weights[i].weight;
			}

			vtx.weights.resize(expected_vertices);
			vtx.bones.resize(expected_vertices);

			for (int i = 0; i < expected_vertices; i++) {
				if (total > 0) {
					vtx.weights.write[i] = weights[i].weight / total;
				} else {
					vtx.weights.write[i] = 0;
				}
				vtx.bones.write[i] = weights[i].index;
			}
		}
	}

	vertex_array.push_back(vtx);
	first = false;

	format |= Mesh::ARRAY_FORMAT_VERTEX;
}

void SurfaceTool::set_color(Color in_color) {
	RETURN_IF(!begun);

	RETURN_IF(!first && !(format & Mesh::ARRAY_FORMAT_COLOR));

	format |= Mesh::ARRAY_FORMAT_COLOR;
	last_color = in_color;
}

void SurfaceTool::set_normal(const Vector3 &in_normal) {
	RETURN_IF(!begun);

	RETURN_IF(!first && !(format & Mesh::ARRAY_FORMAT_NORMAL));

	format |= Mesh::ARRAY_FORMAT_NORMAL;
	last_normal = in_normal;
}

void SurfaceTool::set_tangent(const Plane &in_tangent_arg) {
	RETURN_IF(!begun);
	RETURN_IF(!first && !(format & Mesh::ARRAY_FORMAT_TANGENT));

	format |= Mesh::ARRAY_FORMAT_TANGENT;
	last_tangent = Vector4(in_tangent_arg.normal.x, in_tangent_arg.normal.y, in_tangent_arg.normal.z, in_tangent_arg.d);
}

void SurfaceTool::set_uv(const Vector2 &in_uv) {
	RETURN_IF(!begun);
	RETURN_IF(!first && !(format & Mesh::ARRAY_FORMAT_TEX_UV));

	format |= Mesh::ARRAY_FORMAT_TEX_UV;
	last_uv = in_uv;
}

void SurfaceTool::set_uv2(const Vector2 &in_uv2) {
	RETURN_IF(!begun);
	RETURN_IF(!first && !(format & Mesh::ARRAY_FORMAT_TEX_UV2));

	format |= Mesh::ARRAY_FORMAT_TEX_UV2;
	last_uv2 = in_uv2;
}

void SurfaceTool::set_custom(int in_channel_index, const Color &in_custom) {
	RETURN_IF_BAD_INDEX(in_channel_index, RenderingSystemEnums::ARRAY_CUSTOM_COUNT);
	RETURN_IF(!begun);
	RETURN_IF(last_custom_format[in_channel_index] == CUSTOM_MAX);
	static const uint32_t mask[RenderingSystemEnums::ARRAY_CUSTOM_COUNT] = { Mesh::ARRAY_FORMAT_CUSTOM0, Mesh::ARRAY_FORMAT_CUSTOM1, Mesh::ARRAY_FORMAT_CUSTOM2, Mesh::ARRAY_FORMAT_CUSTOM3 };
	RETURN_IF(!first && !(format & mask[in_channel_index]));

	if (first) {
		format |= mask[in_channel_index];
	}
	last_custom[in_channel_index] = in_custom;
}

void SurfaceTool::set_bones(const Vector<int> &in_bones) {
	RETURN_IF(!begun);
	RETURN_IF(!first && !(format & Mesh::ARRAY_FORMAT_BONES));

	format |= Mesh::ARRAY_FORMAT_BONES;
	if (skin_weights == SKIN_8_WEIGHTS) {
		format |= Mesh::ARRAY_FLAG_USE_8_BONE_WEIGHTS;
	}
	last_bones = in_bones;
}

void SurfaceTool::set_weights(const Vector<float> &in_weights) {
	RETURN_IF(!begun);
	RETURN_IF(!first && !(format & Mesh::ARRAY_FORMAT_WEIGHTS));

	format |= Mesh::ARRAY_FORMAT_WEIGHTS;
	if (skin_weights == SKIN_8_WEIGHTS) {
		format |= Mesh::ARRAY_FLAG_USE_8_BONE_WEIGHTS;
	}
	last_weights = in_weights;
}

void SurfaceTool::set_smooth_group(uint32_t in_group_arg) {
	last_smooth_group = in_group_arg;
}

void SurfaceTool::_add_triangle_fan(const Vector<Vector3> &in_vertices, const Vector<Vector2> &in_uvs, const Vector<Color> &in_colors, const Vector<Vector2> &in_uv2s, const Vector<Vector3> &in_normals, const TypedArray<Plane> &in_tangents_arg) {
	add_triangle_fan(in_vertices, in_uvs, in_colors, in_uv2s, in_normals, Variant(in_tangents_arg));
}

void SurfaceTool::add_triangle_fan(const Vector<Vector3> &in_vertices, const Vector<Vector2> &in_uvs, const Vector<Color> &in_colors, const Vector<Vector2> &in_uv2s, const Vector<Vector3> &in_normals, const Vector<Plane> &in_tangents_arg) {
	RETURN_IF(!begun);
	RETURN_IF(primitive != Mesh::PRIMITIVE_TRIANGLES);
	RETURN_IF(in_vertices.size() < 3);

#define ADD_POINT(n) \
	{ \
		if (in_colors.size() > n) \
			set_color(in_colors[n]); \
		if (in_uvs.size() > n) \
			set_uv(in_uvs[n]); \
		if (in_uv2s.size() > n) \
			set_uv2(in_uv2s[n]); \
		if (in_normals.size() > n) \
			set_normal(in_normals[n]); \
		if (in_tangents_arg.size() > n) \
			set_tangent(in_tangents_arg[n]); \
		add_vertex(in_vertices[n]); \
	}

	for (int i = 0; i < in_vertices.size() - 2; i++) {
		ADD_POINT(0);
		ADD_POINT(i + 1);
		ADD_POINT(i + 2);
	}

#undef ADD_POINT
}

void SurfaceTool::add_index(int in_index) {
	RETURN_IF(!begun);
	RETURN_IF(in_index < 0);

	format |= Mesh::ARRAY_FORMAT_INDEX;
	index_array.push_back(in_index);
}

Array SurfaceTool::commit_to_arrays() {
	int varr_len = vertex_array.size();

	Array a;
	a.resize(Mesh::ARRAY_MAX);

	for (int i = 0; i < Mesh::ARRAY_MAX; i++) {
		if (!(format & (1ULL << i))) {
			continue; //not in format
		}

		switch (i) {
			case Mesh::ARRAY_VERTEX:
			case Mesh::ARRAY_NORMAL: {
				Vector<Vector3> array;
				array.resize(varr_len);
				Vector3 *w = array.ptrw();

				for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
					const Vertex &v = vertex_array[idx];

					switch (i) {
						case Mesh::ARRAY_VERTEX: {
							w[idx] = v.vertex;
						} break;
						case Mesh::ARRAY_NORMAL: {
							w[idx] = v.normal;
						} break;
					}
				}

				a[i] = array;

			} break;

			case Mesh::ARRAY_TEX_UV:
			case Mesh::ARRAY_TEX_UV2: {
				Vector<Vector2> array;
				array.resize(varr_len);
				Vector2 *w = array.ptrw();

				for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
					const Vertex &v = vertex_array[idx];

					switch (i) {
						case Mesh::ARRAY_TEX_UV: {
							w[idx] = v.uv;
						} break;
						case Mesh::ARRAY_TEX_UV2: {
							w[idx] = v.uv2;
						} break;
					}
				}

				a[i] = array;
			} break;
			case Mesh::ARRAY_TANGENT: {
				Vector<float> array;
				array.resize(varr_len * 4);
				float *w = array.ptrw();

				for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
					const Vertex &v = vertex_array[idx];

					w[idx * 4 + 0] = v.tangent.x;
					w[idx * 4 + 1] = v.tangent.y;
					w[idx * 4 + 2] = v.tangent.z;
					w[idx * 4 + 3] = v.tangent.w;
				}

				a[i] = array;

			} break;
			case Mesh::ARRAY_COLOR: {
				Vector<Color> array;
				array.resize(varr_len);
				Color *w = array.ptrw();

				for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
					const Vertex &v = vertex_array[idx];

					w[idx] = v.color;
				}

				a[i] = array;
			} break;
			case Mesh::ARRAY_CUSTOM0:
			case Mesh::ARRAY_CUSTOM1:
			case Mesh::ARRAY_CUSTOM2:
			case Mesh::ARRAY_CUSTOM3: {
				int fmt = i - Mesh::ARRAY_CUSTOM0;
				switch (last_custom_format[fmt]) {
					case CUSTOM_RGBA8_UNORM: {
						Vector<uint8_t> array;
						array.resize(varr_len * 4);
						uint8_t *w = array.ptrw();

						for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
							const Vertex &v = vertex_array[idx];

							const Color &c = v.custom[fmt];
							w[idx * 4 + 0] = CLAMP(int32_t(c.r * 255.0), 0, 255);
							w[idx * 4 + 1] = CLAMP(int32_t(c.g * 255.0), 0, 255);
							w[idx * 4 + 2] = CLAMP(int32_t(c.b * 255.0), 0, 255);
							w[idx * 4 + 3] = CLAMP(int32_t(c.a * 255.0), 0, 255);
						}

						a[i] = array;
					} break;
					case CUSTOM_RGBA8_SNORM: {
						Vector<uint8_t> array;
						array.resize(varr_len * 4);
						uint8_t *w = array.ptrw();

						for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
							const Vertex &v = vertex_array[idx];

							const Color &c = v.custom[fmt];
							w[idx * 4 + 0] = uint8_t(int8_t(CLAMP(int32_t(c.r * 127.0), -128, 127)));
							w[idx * 4 + 1] = uint8_t(int8_t(CLAMP(int32_t(c.g * 127.0), -128, 127)));
							w[idx * 4 + 2] = uint8_t(int8_t(CLAMP(int32_t(c.b * 127.0), -128, 127)));
							w[idx * 4 + 3] = uint8_t(int8_t(CLAMP(int32_t(c.a * 127.0), -128, 127)));
						}

						a[i] = array;
					} break;
					case CUSTOM_RG_HALF: {
						Vector<uint8_t> array;
						array.resize(varr_len * 4);
						uint16_t *w = (uint16_t *)array.ptrw();

						for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
							const Vertex &v = vertex_array[idx];

							const Color &c = v.custom[fmt];
							w[idx * 2 + 0] = Math::make_half_float(c.r);
							w[idx * 2 + 1] = Math::make_half_float(c.g);
						}

						a[i] = array;
					} break;
					case CUSTOM_RGBA_HALF: {
						Vector<uint8_t> array;
						array.resize(varr_len * 8);
						uint16_t *w = (uint16_t *)array.ptrw();

						for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
							const Vertex &v = vertex_array[idx];

							const Color &c = v.custom[fmt];
							w[idx * 4 + 0] = Math::make_half_float(c.r);
							w[idx * 4 + 1] = Math::make_half_float(c.g);
							w[idx * 4 + 2] = Math::make_half_float(c.b);
							w[idx * 4 + 3] = Math::make_half_float(c.a);
						}

						a[i] = array;
					} break;
					case CUSTOM_R_FLOAT: {
						Vector<float> array;
						array.resize(varr_len);
						float *w = (float *)array.ptrw();

						for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
							const Vertex &v = vertex_array[idx];

							const Color &c = v.custom[fmt];
							w[idx] = c.r;
						}

						a[i] = array;
					} break;
					case CUSTOM_RG_FLOAT: {
						Vector<float> array;
						array.resize(varr_len * 2);
						float *w = (float *)array.ptrw();

						for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
							const Vertex &v = vertex_array[idx];

							const Color &c = v.custom[fmt];
							w[idx * 2 + 0] = c.r;
							w[idx * 2 + 1] = c.g;
						}

						a[i] = array;
					} break;
					case CUSTOM_RGB_FLOAT: {
						Vector<float> array;
						array.resize(varr_len * 3);
						float *w = (float *)array.ptrw();

						for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
							const Vertex &v = vertex_array[idx];

							const Color &c = v.custom[fmt];
							w[idx * 3 + 0] = c.r;
							w[idx * 3 + 1] = c.g;
							w[idx * 3 + 2] = c.b;
						}

						a[i] = array;
					} break;
					case CUSTOM_RGBA_FLOAT: {
						Vector<float> array;
						array.resize(varr_len * 4);
						float *w = (float *)array.ptrw();

						for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
							const Vertex &v = vertex_array[idx];

							const Color &c = v.custom[fmt];
							w[idx * 4 + 0] = c.r;
							w[idx * 4 + 1] = c.g;
							w[idx * 4 + 2] = c.b;
							w[idx * 4 + 3] = c.a;
						}

						a[i] = array;
					} break;
					default: {
					} //unreachable but compiler warning anyway
				}
			} break;
			case Mesh::ARRAY_BONES: {
				int count = skin_weights == SKIN_8_WEIGHTS ? 8 : 4;
				Vector<int> array;
				array.resize_initialized(varr_len * count);
				int *w = array.ptrw();

				for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
					const Vertex &v = vertex_array[idx];

					if (v.bones.size() != count) {
						PRINT_ERROR_ONCE(vformat("Invalid bones size %d vs count %d", v.bones.size(), count));
						continue;
					}

					for (int j = 0; j < count; j++) {
						w[idx * count + j] = v.bones[j];
					}
				}

				a[i] = array;

			} break;
			case Mesh::ARRAY_WEIGHTS: {
				Vector<float> array;
				int count = skin_weights == SKIN_8_WEIGHTS ? 8 : 4;

				array.resize_initialized(varr_len * count);
				float *w = array.ptrw();

				for (uint32_t idx = 0; idx < vertex_array.size(); idx++) {
					const Vertex &v = vertex_array[idx];

					if (v.weights.size() != count) {
						PRINT_ERROR_ONCE(vformat("Invalid weight size %d vs count %d", v.weights.size(), count));
						continue;
					}

					for (int j = 0; j < count; j++) {
						w[idx * count + j] = v.weights[j];
					}
				}

				a[i] = array;

			} break;
			case Mesh::ARRAY_INDEX: {
				CONTINUE_IF(index_array.is_empty());

				Vector<int> array;
				array.resize(index_array.size());
				int *w = array.ptrw();

				for (uint32_t idx = 0; idx < index_array.size(); idx++) {
					w[idx] = index_array[idx];
				}

				a[i] = array;
			} break;

			default: {
			}
		}
	}

	return a;
}

Ref<ArrayMesh> SurfaceTool::commit(const Ref<ArrayMesh> &in_existing, uint64_t in_compress_flags) {
	Ref<ArrayMesh> mesh;
	if (in_existing.is_valid()) {
		mesh = in_existing;
	} else {
		mesh.instantiate();
	}

	int varr_len = vertex_array.size();

	if (varr_len == 0) {
		return mesh;
	}

	int surface = mesh->get_surface_count();

	Array a = commit_to_arrays();

	uint64_t compress_flags = (in_compress_flags >> RenderingSystemEnums::ARRAY_COMPRESS_FLAGS_BASE) << RenderingSystemEnums::ARRAY_COMPRESS_FLAGS_BASE;
	static const uint64_t shift[RenderingSystemEnums::ARRAY_CUSTOM_COUNT] = { Mesh::ARRAY_FORMAT_CUSTOM0_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM1_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM2_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM3_SHIFT };
	for (int i = 0; i < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; i++) {
		if (last_custom_format[i] != CUSTOM_MAX) {
			compress_flags |= uint64_t(last_custom_format[i]) << shift[i];
		}
	}

	mesh->add_surface_from_arrays(primitive, a, Array(), Dictionary(), compress_flags);

	if (material.is_valid()) {
		mesh->surface_set_material(surface, material);
	}

	return mesh;
}

void SurfaceTool::index() {
	if (index_array.size()) {
		return; //already indexed
	}

	AHashMap<Vertex &, int, VertexHasher> indices(vertex_array.size());

	uint32_t new_size = 0;
	for (Vertex &vertex : vertex_array) {
		int *idxptr = indices.getptr(vertex);
		int idx;
		if (!idxptr) {
			idx = indices.size();
			vertex_array[new_size] = vertex;
			indices.insert_new(vertex_array[new_size], idx);
			new_size++;
		} else {
			idx = *idxptr;
		}

		index_array.push_back(idx);
	}

	vertex_array.resize(new_size);
	format |= Mesh::ARRAY_FORMAT_INDEX;
}

void SurfaceTool::deindex() {
	if (index_array.is_empty()) {
		return; //nothing to deindex
	}

	LocalVector<Vertex> old_vertex_array(vertex_array);
	vertex_array.clear();
	for (const int &index : index_array) {
		RETURN_IF(uint32_t(index) >= old_vertex_array.size());
		vertex_array.push_back(old_vertex_array[index]);
	}
	format &= ~Mesh::ARRAY_FORMAT_INDEX;
	index_array.clear();
}

void SurfaceTool::_create_list(const Ref<Mesh> &in_existing, int in_surface, LocalVector<Vertex> *out_vertex, LocalVector<int> *out_index_arg, uint64_t &lformat) {
	RETURN_IF_MSG(in_existing.is_null(), "First argument in SurfaceTool::_create_list() must be a valid object of type Mesh");

	Array arr = in_existing->surface_get_arrays(in_surface);
	RETURN_IF(arr.size() != RenderingSystemEnums::ARRAY_MAX);
	_create_list_from_arrays(arr, out_vertex, out_index_arg, lformat);
}

const uint32_t SurfaceTool::custom_mask[RenderingSystemEnums::ARRAY_CUSTOM_COUNT] = { Mesh::ARRAY_FORMAT_CUSTOM0, Mesh::ARRAY_FORMAT_CUSTOM1, Mesh::ARRAY_FORMAT_CUSTOM2, Mesh::ARRAY_FORMAT_CUSTOM3 };
const uint32_t SurfaceTool::custom_shift[RenderingSystemEnums::ARRAY_CUSTOM_COUNT] = { Mesh::ARRAY_FORMAT_CUSTOM0_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM1_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM2_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM3_SHIFT };

void SurfaceTool::create_vertex_array_from_arrays(const Array &in_arrays, LocalVector<SurfaceTool::Vertex> &ret, uint64_t *out_format) {
	RETURN_IF_BAD_INDEX(RenderingSystemEnums::ARRAY_WEIGHTS, in_arrays.size());

	ret.clear();

	Vector<Vector3> varr = in_arrays[RenderingSystemEnums::ARRAY_VERTEX];
	Vector<Vector3> narr = in_arrays[RenderingSystemEnums::ARRAY_NORMAL];
	Vector<float> tarr = in_arrays[RenderingSystemEnums::ARRAY_TANGENT];
	Vector<Color> carr = in_arrays[RenderingSystemEnums::ARRAY_COLOR];
	Vector<Vector2> uvarr = in_arrays[RenderingSystemEnums::ARRAY_TEX_UV];
	Vector<Vector2> uv2arr = in_arrays[RenderingSystemEnums::ARRAY_TEX_UV2];
	Vector<int> barr = in_arrays[RenderingSystemEnums::ARRAY_BONES];
	Vector<float> warr = in_arrays[RenderingSystemEnums::ARRAY_WEIGHTS];
	Vector<float> custom_float[RenderingSystemEnums::ARRAY_CUSTOM_COUNT];

	int vc = varr.size();
	if (vc == 0) {
		if (out_format) {
			*out_format = 0;
		}
		return;
	}

	uint64_t lformat = 0;
	if (varr.size()) {
		lformat |= RenderingSystemEnums::ARRAY_FORMAT_VERTEX;
	}
	if (narr.size()) {
		lformat |= RenderingSystemEnums::ARRAY_FORMAT_NORMAL;
	}
	if (tarr.size()) {
		lformat |= RenderingSystemEnums::ARRAY_FORMAT_TANGENT;
	}
	if (carr.size()) {
		lformat |= RenderingSystemEnums::ARRAY_FORMAT_COLOR;
	}
	if (uvarr.size()) {
		lformat |= RenderingSystemEnums::ARRAY_FORMAT_TEX_UV;
	}
	if (uv2arr.size()) {
		lformat |= RenderingSystemEnums::ARRAY_FORMAT_TEX_UV2;
	}
	int wcount = 0;
	if (barr.size() && warr.size()) {
		lformat |= RenderingSystemEnums::ARRAY_FORMAT_BONES;
		lformat |= RenderingSystemEnums::ARRAY_FORMAT_WEIGHTS;

		wcount = barr.size() / varr.size();
		if (wcount == 8) {
			lformat |= RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS;
		}
	}

	if (warr.size()) {
		lformat |= RenderingSystemEnums::ARRAY_FORMAT_WEIGHTS;
	}

	for (int i = 0; i < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; i++) {
		CONTINUE_IF_MSG(in_arrays[RenderingSystemEnums::ARRAY_CUSTOM0 + i].get_type() == Variant::PACKED_BYTE_ARRAY, "Extracting Byte/Half formats is not supported");
		if (in_arrays[RenderingSystemEnums::ARRAY_CUSTOM0 + i].get_type() == Variant::PACKED_FLOAT32_ARRAY) {
			lformat |= custom_mask[i];
			custom_float[i] = in_arrays[RenderingSystemEnums::ARRAY_CUSTOM0 + i];
			int fmt = custom_float[i].size() / varr.size();
			if (fmt == 1) {
				lformat |= CUSTOM_R_FLOAT << custom_shift[i];
			} else if (fmt == 2) {
				lformat |= CUSTOM_RG_FLOAT << custom_shift[i];
			} else if (fmt == 3) {
				lformat |= CUSTOM_RGB_FLOAT << custom_shift[i];
			} else if (fmt == 4) {
				lformat |= CUSTOM_RGBA_FLOAT << custom_shift[i];
			}
		}
	}

	for (int i = 0; i < vc; i++) {
		Vertex v;
		if (lformat & RenderingSystemEnums::ARRAY_FORMAT_VERTEX) {
			v.vertex = varr[i];
		}
		if (lformat & RenderingSystemEnums::ARRAY_FORMAT_NORMAL) {
			v.normal = narr[i];
		}
		if (lformat & RenderingSystemEnums::ARRAY_FORMAT_TANGENT) {
			v.tangent = Vector4(tarr[i * 4 + 0], tarr[i * 4 + 1], tarr[i * 4 + 2], tarr[i * 4 + 3]);
		}
		if (lformat & RenderingSystemEnums::ARRAY_FORMAT_COLOR) {
			v.color = carr[i];
		}
		if (lformat & RenderingSystemEnums::ARRAY_FORMAT_TEX_UV) {
			v.uv = uvarr[i];
		}
		if (lformat & RenderingSystemEnums::ARRAY_FORMAT_TEX_UV2) {
			v.uv2 = uv2arr[i];
		}
		if (lformat & RenderingSystemEnums::ARRAY_FORMAT_BONES) {
			Vector<int> b;
			b.resize(wcount);
			for (int j = 0; j < wcount; j++) {
				b.write[j] = barr[i * wcount + j];
			}
			v.bones = b;
		}
		if (lformat & RenderingSystemEnums::ARRAY_FORMAT_WEIGHTS) {
			Vector<float> w;
			w.resize(wcount);
			for (int j = 0; j < wcount; j++) {
				w.write[j] = warr[i * wcount + j];
			}
			v.weights = w;
		}

		for (int j = 0; j < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; j++) {
			if (lformat & custom_mask[j]) {
				int cc = custom_float[j].size() / varr.size();
				for (int k = 0; k < cc; k++) {
					v.custom[j][k] = custom_float[j][i * cc + k];
				}
			}
		}

		ret.push_back(v);
	}

	if (out_format) {
		*out_format = lformat;
	}
}

void SurfaceTool::_create_list_from_arrays(Array arr, LocalVector<Vertex> *out_vertex, LocalVector<int> *out_index_arg, uint64_t &lformat) {
	create_vertex_array_from_arrays(arr, *out_vertex, &lformat);
	RETURN_IF(out_vertex->size() == 0);

	//indices
	out_index_arg->clear();

	Vector<int> idx = arr[RenderingSystemEnums::ARRAY_INDEX];
	int is = idx.size();
	if (is) {
		lformat |= RenderingSystemEnums::ARRAY_FORMAT_INDEX;
		const int *iarr = idx.ptr();
		for (int i = 0; i < is; i++) {
			out_index_arg->push_back(iarr[i]);
		}
	}
}

void SurfaceTool::create_from_arrays(const Array &in_arrays, Mesh::PrimitiveType in_primitive_type) {
	clear();
	primitive = in_primitive_type;
	_create_list_from_arrays(in_arrays, &vertex_array, &index_array, format);

	for (int j = 0; j < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; j++) {
		if (format & custom_mask[j]) {
			last_custom_format[j] = (CustomFormat)((format >> custom_shift[j]) & RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK);
		}
	}
}

void SurfaceTool::create_from_triangle_arrays(const Array &in_arrays) {
	create_from_arrays(in_arrays, Mesh::PRIMITIVE_TRIANGLES);
}

void SurfaceTool::create_from(const Ref<Mesh> &in_existing, int in_surface) {
	RETURN_IF_MSG(in_existing.is_null(), "First argument in SurfaceTool::create_from() must be a valid object of type Mesh");

	clear();
	primitive = in_existing->surface_get_primitive_type(in_surface);
	_create_list(in_existing, in_surface, &vertex_array, &index_array, format);
	material = in_existing->surface_get_material(in_surface);

	for (int j = 0; j < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; j++) {
		if (format & custom_mask[j]) {
			last_custom_format[j] = (CustomFormat)((format >> custom_shift[j]) & RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK);
		}
	}
}

void SurfaceTool::create_from_blend_shape(const Ref<Mesh> &in_existing, int in_surface, const String &in_blend_shape_name) {
	RETURN_IF_MSG(in_existing.is_null(), "First argument in SurfaceTool::create_from_blend_shape() must be a valid object of type Mesh");

	clear();
	primitive = in_existing->surface_get_primitive_type(in_surface);
	Array arr = in_existing->surface_get_blend_shape_arrays(in_surface);
	int32_t shape_idx = -1;
	for (int32_t i = 0; i < in_existing->get_blend_shape_count(); i++) {
		String name = in_existing->get_blend_shape_name(i);
		if (name == in_blend_shape_name) {
			shape_idx = i;
			break;
		}
	}
	RETURN_IF(shape_idx == -1);
	RETURN_IF(shape_idx >= arr.size());
	Array blendshape_mesh_arrays = arr[shape_idx];
	RETURN_IF(blendshape_mesh_arrays.size() != RenderingSystemEnums::ARRAY_MAX);

	Array source_mesh_arrays = in_existing->surface_get_arrays(in_surface);
	RETURN_IF(source_mesh_arrays.size() != RenderingSystemEnums::ARRAY_MAX);

	// Copy BlendShape vertex data over while keeping e.g. bones, weights, index from existing mesh intact.
	source_mesh_arrays[RenderingSystemEnums::ARRAY_VERTEX] = blendshape_mesh_arrays[RenderingSystemEnums::ARRAY_VERTEX];
	source_mesh_arrays[RenderingSystemEnums::ARRAY_NORMAL] = blendshape_mesh_arrays[RenderingSystemEnums::ARRAY_NORMAL];
	source_mesh_arrays[RenderingSystemEnums::ARRAY_TANGENT] = blendshape_mesh_arrays[RenderingSystemEnums::ARRAY_TANGENT];

	_create_list_from_arrays(source_mesh_arrays, &vertex_array, &index_array, format);

	material = in_existing->surface_get_material(in_surface);
	format = in_existing->surface_get_format(in_surface);

	for (int j = 0; j < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; j++) {
		if (format & custom_mask[j]) {
			last_custom_format[j] = (CustomFormat)((format >> custom_shift[j]) & RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK);
		}
	}
}

void SurfaceTool::append_from(const Ref<Mesh> &in_existing, int in_surface, const Transform3D &in_xform) {
	RETURN_IF_MSG(in_existing.is_null(), "First argument in SurfaceTool::append_from() must be a valid object of type Mesh");

	if (vertex_array.is_empty()) {
		primitive = in_existing->surface_get_primitive_type(in_surface);
		format = 0;
	}

	uint64_t nformat = 0;
	LocalVector<Vertex> nvertices;
	LocalVector<int> nindices;
	_create_list(in_existing, in_surface, &nvertices, &nindices, nformat);
	format |= nformat;

	for (int j = 0; j < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; j++) {
		if (format & custom_mask[j]) {
			CustomFormat new_format = (CustomFormat)((format >> custom_shift[j]) & RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK);
			last_custom_format[j] = new_format;
		}
	}
	int vfrom = vertex_array.size();
	float flip = in_xform.basis.determinant() < 0 ? -1.0f : 1.0f;

	for (Vertex &v : nvertices) {
		v.vertex = in_xform.xform(v.vertex);
		if (nformat & RenderingSystemEnums::ARRAY_FORMAT_NORMAL) {
			v.normal = in_xform.basis.xform(v.normal);
		}
		if (nformat & RenderingSystemEnums::ARRAY_FORMAT_TANGENT) {
			Vector3 tangent = in_xform.basis.xform(Vector3(v.tangent.x, v.tangent.y, v.tangent.z));
			v.tangent = Vector4(tangent.x, tangent.y, tangent.z, v.tangent.w * flip);
		}

		vertex_array.push_back(v);
	}

	for (const int &index : nindices) {
		int dst_index = index + vfrom;
		index_array.push_back(dst_index);
	}
	if (index_array.size() % 3) {
		PRINT_WARNING("SurfaceTool: Index array not a multiple of 3.");
	}
}

struct TangentVertex {
	float position[3];
	float normal[3];
	float uv[2];
};

static void _propagate_tangents_or_split(LocalVector<SurfaceTool::Vertex> &out_vertex_array, LocalVector<int> &out_index_array, const float *in_tangents_arg, bool in_split) {
	// Seed each vertex with one of its corner tangents; the loop below fixes any mismatches.
	for (size_t i = 0; i < out_index_array.size(); i++) {
		Vector4 tangent(in_tangents_arg[i * 4 + 0], in_tangents_arg[i * 4 + 1], in_tangents_arg[i * 4 + 2], in_tangents_arg[i * 4 + 3]);
		out_vertex_array[out_index_array[i]].tangent = Vector4(in_tangents_arg[i * 4 + 0], in_tangents_arg[i * 4 + 1], in_tangents_arg[i * 4 + 2], in_tangents_arg[i * 4 + 3]);
	}

	if (!in_split) {
		return;
	}

	LocalVector<uint32_t> splits;
	splits.resize(out_vertex_array.size());
	memset(splits.ptr(), -1, splits.size() * sizeof(uint32_t)); // ~0u means "no split copy"

	for (size_t i = 0; i < out_index_array.size(); i++) {
		// Walk the chain of split copies looking for a vertex whose tangent matches.
		Vector4 tangent(in_tangents_arg[i * 4 + 0], in_tangents_arg[i * 4 + 1], in_tangents_arg[i * 4 + 2], in_tangents_arg[i * 4 + 3]);
		uint32_t v = out_index_array[i];
		while (v != ~0u && out_vertex_array[v].tangent != tangent) {
			v = splits[v];
		}

		// No match in chain: append a new split copy with the target tangent and chain it.
		if (v == ~0u) {
			v = out_vertex_array.size();
			out_vertex_array.push_back(out_vertex_array[out_index_array[i]]);
			out_vertex_array[v].tangent = tangent;
			splits.push_back(splits[out_index_array[i]]);
			splits[out_index_array[i]] = v;
		}

		out_index_array[i] = int(v);
	}
}

void SurfaceTool::_generate_tangents_bind() {
	generate_tangents(/*split*/ false);
}

void SurfaceTool::generate_tangents(bool in_split) {
	RETURN_IF_MSG(!generate_tangents_func, "Meshoptimizer library is not initialized.");
	RETURN_IF_MSG(!(format & Mesh::ARRAY_FORMAT_TEX_UV), "UVs are required to generate tangents.");
	RETURN_IF(!(format & Mesh::ARRAY_FORMAT_NORMAL));
	RETURN_IF(primitive != Mesh::PRIMITIVE_TRIANGLES);

	if (vertex_array.is_empty()) {
		format |= Mesh::ARRAY_FORMAT_TANGENT;
		return;
	}

	size_t corner_count = index_array.size() > 0 ? index_array.size() : vertex_array.size();
	RETURN_IF(corner_count % 3 != 0);

	// We can't operate on SurfaceTool::Vertex directly because in double-precision builds, vectors use double components
	// So we convert the inputs to single precision floats before generating tangents.
	LocalVector<TangentVertex> tangent_vertices;
	tangent_vertices.resize(vertex_array.size());

	for (size_t i = 0; i < vertex_array.size(); i++) {
		const Vertex &vertex = vertex_array[i];
		TangentVertex &tangent_vertex = tangent_vertices[i];

		tangent_vertex.position[0] = vertex.vertex.x;
		tangent_vertex.position[1] = vertex.vertex.y;
		tangent_vertex.position[2] = vertex.vertex.z;
		tangent_vertex.normal[0] = vertex.normal.x;
		tangent_vertex.normal[1] = vertex.normal.y;
		tangent_vertex.normal[2] = vertex.normal.z;
		tangent_vertex.uv[0] = vertex.uv.x;
		tangent_vertex.uv[1] = vertex.uv.y;
	}

	const TangentVertex *vertices = tangent_vertices.ptr();

	LocalVector<float> tangents;
	tangents.resize(corner_count * 4);

	generate_tangents_func(tangents.ptr(),
			index_array.size() > 0 ? reinterpret_cast<const unsigned int *>(index_array.ptr()) : nullptr, corner_count,
			vertices->position, tangent_vertices.size(), sizeof(TangentVertex),
			vertices->normal, sizeof(TangentVertex),
			vertices->uv, sizeof(TangentVertex), 0);

	if (index_array.size() > 0) {
		_propagate_tangents_or_split(vertex_array, index_array, tangents.ptr(), in_split);
	} else {
		for (size_t i = 0; i < corner_count; i++) {
			Vector4 tangent(tangents[i * 4 + 0], tangents[i * 4 + 1], tangents[i * 4 + 2], tangents[i * 4 + 3]);
			vertex_array[i].tangent = tangent;
		}
	}

	format |= Mesh::ARRAY_FORMAT_TANGENT;
}

void SurfaceTool::generate_normals(bool in_flip) {
	RETURN_IF(primitive != Mesh::PRIMITIVE_TRIANGLES);

	bool was_indexed = index_array.size();

	deindex();

	RETURN_IF((vertex_array.size() % 3) != 0);

	AHashMap<SmoothGroupVertex, Vector3, SmoothGroupVertexHasher> smooth_hash(vertex_array.size());

	for (uint32_t vi = 0; vi < vertex_array.size(); vi += 3) {
		Vertex *v = &vertex_array[vi];

		Vector3 normal;
		if (!in_flip) {
			normal = Plane(v[0].vertex, v[1].vertex, v[2].vertex).normal;
		} else {
			normal = Plane(v[2].vertex, v[1].vertex, v[0].vertex).normal;
		}

		for (int i = 0; i < 3; i++) {
			// Add face normal to smooth vertex influence if vertex is member of a smoothing group
			if (v[i].smooth_group != UINT32_MAX) {
				Vector3 *lv = smooth_hash.getptr(v[i]);
				if (!lv) {
					smooth_hash.insert_new(v[i], normal);
				} else {
					(*lv) += normal;
				}
			} else {
				v[i].normal = normal;
			}
		}
	}

	for (Vertex &vertex : vertex_array) {
		if (vertex.smooth_group != UINT32_MAX) {
			Vector3 *lv = smooth_hash.getptr(vertex);
			if (!lv) {
				vertex.normal = Vector3();
			} else {
				vertex.normal = lv->normalized();
			}
		}
	}

	format |= Mesh::ARRAY_FORMAT_NORMAL;

	if (was_indexed) {
		index();
	}
}

void SurfaceTool::set_material(const Ref<Material> &in_material) {
	material = in_material;
}

Ref<Material> SurfaceTool::get_material() const {
	return material;
}

void SurfaceTool::clear() {
	begun = false;
	primitive = Mesh::PRIMITIVE_LINES;
	format = 0;
	last_bones.clear();
	last_weights.clear();
	index_array.clear();
	vertex_array.clear();
	material.unref();
	last_smooth_group = 0;
	for (int i = 0; i < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; i++) {
		last_custom_format[i] = CUSTOM_MAX;
	}
	skin_weights = SKIN_4_WEIGHTS;
}

void SurfaceTool::set_skin_weight_count(SkinWeightCount in_weights) {
	RETURN_IF(begun);
	skin_weights = in_weights;
}
SurfaceTool::SkinWeightCount SurfaceTool::get_skin_weight_count() const {
	return skin_weights;
}

void SurfaceTool::set_custom_format(int in_channel_index, CustomFormat in_format_arg) {
	RETURN_IF_BAD_INDEX(in_channel_index, RenderingSystemEnums::ARRAY_CUSTOM_COUNT);
	RETURN_IF(!begun);
	RETURN_IF_BAD_INDEX(in_format_arg, CUSTOM_MAX + 1);
	last_custom_format[in_channel_index] = in_format_arg;
}

Mesh::PrimitiveType SurfaceTool::get_primitive_type() const {
	return primitive;
}
SurfaceTool::CustomFormat SurfaceTool::get_custom_format(int in_channel_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_channel_index, RenderingSystemEnums::ARRAY_CUSTOM_COUNT, CUSTOM_MAX);
	return last_custom_format[in_channel_index];
}
void SurfaceTool::optimize_indices_for_cache() {
	RETURN_IF_NULL(optimize_vertex_cache_func);
	RETURN_IF(index_array.is_empty());
	RETURN_IF(primitive != Mesh::PRIMITIVE_TRIANGLES);
	RETURN_IF(index_array.size() % 3 != 0);

	LocalVector<int> old_index_array(index_array);
	memset(index_array.ptr(), 0, index_array.size() * sizeof(int));
	optimize_vertex_cache_func((unsigned int *)index_array.ptr(), (unsigned int *)old_index_array.ptr(), old_index_array.size(), vertex_array.size());
}

AABB SurfaceTool::get_aabb() const {
	RETURN_VALUE_IF(vertex_array.is_empty(), AABB());

	AABB aabb;
	for (uint32_t i = 0; i < vertex_array.size(); i++) {
		if (i == 0) {
			aabb.position = vertex_array[i].vertex;
		} else {
			aabb.expand_to(vertex_array[i].vertex);
		}
	}

	return aabb;
}

void SurfaceTool::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_skin_weight_count", "count"), &SurfaceTool::set_skin_weight_count);
	ClassRegistry::bind_method(D_METHOD("get_skin_weight_count"), &SurfaceTool::get_skin_weight_count);

	ClassRegistry::bind_method(D_METHOD("set_custom_format", "channel_index", "format"), &SurfaceTool::set_custom_format);
	ClassRegistry::bind_method(D_METHOD("get_custom_format", "channel_index"), &SurfaceTool::get_custom_format);

	ClassRegistry::bind_method(D_METHOD("begin", "primitive"), &SurfaceTool::begin);

	ClassRegistry::bind_method(D_METHOD("add_vertex", "vertex"), &SurfaceTool::add_vertex);
	ClassRegistry::bind_method(D_METHOD("set_color", "color"), &SurfaceTool::set_color);
	ClassRegistry::bind_method(D_METHOD("set_normal", "normal"), &SurfaceTool::set_normal);
	ClassRegistry::bind_method(D_METHOD("set_tangent", "tangent"), &SurfaceTool::set_tangent);
	ClassRegistry::bind_method(D_METHOD("set_uv", "uv"), &SurfaceTool::set_uv);
	ClassRegistry::bind_method(D_METHOD("set_uv2", "uv2"), &SurfaceTool::set_uv2);
	ClassRegistry::bind_method(D_METHOD("set_bones", "bones"), &SurfaceTool::set_bones);
	ClassRegistry::bind_method(D_METHOD("set_weights", "weights"), &SurfaceTool::set_weights);
	ClassRegistry::bind_method(D_METHOD("set_custom", "channel_index", "custom_color"), &SurfaceTool::set_custom);
	ClassRegistry::bind_method(D_METHOD("set_smooth_group", "index"), &SurfaceTool::set_smooth_group);

	ClassRegistry::bind_method(D_METHOD("add_triangle_fan", "vertices", "uvs", "colors", "uv2s", "normals", "tangents"), &SurfaceTool::_add_triangle_fan, DEFVAL(Vector<Vector2>()), DEFVAL(Vector<Color>()), DEFVAL(Vector<Vector2>()), DEFVAL(Vector<Vector3>()), DEFVAL(TypedArray<Plane>()));

	ClassRegistry::bind_method(D_METHOD("add_index", "index"), &SurfaceTool::add_index);

	ClassRegistry::bind_method(D_METHOD("index"), &SurfaceTool::index);
	ClassRegistry::bind_method(D_METHOD("deindex"), &SurfaceTool::deindex);
	ClassRegistry::bind_method(D_METHOD("generate_normals", "flip"), &SurfaceTool::generate_normals, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("generate_tangents"), &SurfaceTool::_generate_tangents_bind);

	ClassRegistry::bind_method(D_METHOD("optimize_indices_for_cache"), &SurfaceTool::optimize_indices_for_cache);

	ClassRegistry::bind_method(D_METHOD("get_aabb"), &SurfaceTool::get_aabb);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &SurfaceTool::set_material);
	ClassRegistry::bind_method(D_METHOD("get_primitive_type"), &SurfaceTool::get_primitive_type);

	ClassRegistry::bind_method(D_METHOD("clear"), &SurfaceTool::clear);

	ClassRegistry::bind_method(D_METHOD("create_from", "existing", "surface"), &SurfaceTool::create_from);
	ClassRegistry::bind_method(D_METHOD("create_from_arrays", "arrays", "primitive_type"), &SurfaceTool::create_from_arrays, DEFVAL(Mesh::PRIMITIVE_TRIANGLES));
	ClassRegistry::bind_method(D_METHOD("create_from_blend_shape", "existing", "surface", "blend_shape"), &SurfaceTool::create_from_blend_shape);
	ClassRegistry::bind_method(D_METHOD("append_from", "existing", "surface", "transform"), &SurfaceTool::append_from);
	ClassRegistry::bind_method(D_METHOD("commit", "existing", "flags"), &SurfaceTool::commit, DEFVAL(Variant()), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("commit_to_arrays"), &SurfaceTool::commit_to_arrays);

	BIND_ENUM_VALUE(CUSTOM_RGBA8_UNORM);
	BIND_ENUM_VALUE(CUSTOM_RGBA8_SNORM);
	BIND_ENUM_VALUE(CUSTOM_RG_HALF);
	BIND_ENUM_VALUE(CUSTOM_RGBA_HALF);
	BIND_ENUM_VALUE(CUSTOM_R_FLOAT);
	BIND_ENUM_VALUE(CUSTOM_RG_FLOAT);
	BIND_ENUM_VALUE(CUSTOM_RGB_FLOAT);
	BIND_ENUM_VALUE(CUSTOM_RGBA_FLOAT);
	BIND_ENUM_VALUE(CUSTOM_MAX);
	BIND_ENUM_VALUE(SKIN_4_WEIGHTS);
	BIND_ENUM_VALUE(SKIN_8_WEIGHTS);
}

SurfaceTool::SurfaceTool() {
	for (int i = 0; i < RenderingSystemEnums::ARRAY_CUSTOM_COUNT; i++) {
		last_custom_format[i] = CUSTOM_MAX;
	}
}
