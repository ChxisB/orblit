/**************************************************************************/
/*  importer_mesh_lod.cpp                                                 */

#include "core/io/marshalls.h"
#include "scene/resources/mesh_tools.h"
#include "scene/resources/spatial/importer_mesh.h"
#include "scene/resources/surface_tool.h"

#include <cfloat> // FLT_EPSILON
#include <memory>

namespace {

template <typename T>
Vector<T> _remap_array(Vector<T> in_array, const Vector<uint32_t> &in_remap, uint32_t in_vertex_count) {
	RETURN_VALUE_IF(in_array.size() % in_remap.size() != 0, in_array);
	int num_elements = in_array.size() / in_remap.size();
	uint8_t *data = (uint8_t *)in_array.ptrw();
	MeshTools::remap_vertices(data, Span<uint8_t>(data, in_array.size() * sizeof(T)), sizeof(T) * num_elements, in_remap);
	in_array.resize(in_vertex_count * num_elements);
	return in_array;
}

void _remap_arrays(Array &out_arrays, const Vector<uint32_t> &in_remap, uint32_t in_vertex_count) {
	for (int i = 0; i < out_arrays.size(); i++) {
		if (i == RenderingSystemEnums::ARRAY_INDEX) {
			continue;
		}

		switch (out_arrays[i].get_type()) {
			case Variant::NIL:
				break;
			case Variant::PACKED_VECTOR3_ARRAY:
				out_arrays[i] = _remap_array<Vector3>(out_arrays[i], in_remap, in_vertex_count);
				break;
			case Variant::PACKED_VECTOR2_ARRAY:
				out_arrays[i] = _remap_array<Vector2>(out_arrays[i], in_remap, in_vertex_count);
				break;
			case Variant::PACKED_FLOAT32_ARRAY:
				out_arrays[i] = _remap_array<float>(out_arrays[i], in_remap, in_vertex_count);
				break;
			case Variant::PACKED_INT32_ARRAY:
				out_arrays[i] = _remap_array<int32_t>(out_arrays[i], in_remap, in_vertex_count);
				break;
			case Variant::PACKED_BYTE_ARRAY:
				out_arrays[i] = _remap_array<uint8_t>(out_arrays[i], in_remap, in_vertex_count);
				break;
			case Variant::PACKED_COLOR_ARRAY:
				out_arrays[i] = _remap_array<Color>(out_arrays[i], in_remap, in_vertex_count);
				break;
			default:
				RETURN_AFTER_ERROR_MSG("Unhandled array type.");
		}
	}
}

void optimize_cache_order(Vector<int> &indices, uint32_t vertex_count) {
	uint32_t *data = (uint32_t *)indices.ptrw();
	MeshTools::optimize_vertex_cache(data, Span<uint32_t>(data, indices.size()), vertex_count);
}

void renumber(Vector<int> &indices, const Vector<uint32_t> &remap) {
	uint32_t *data = (uint32_t *)indices.ptrw();
	MeshTools::remap_indices(data, Span<uint32_t>(data, indices.size()), remap);
}

struct SkinWeights final {
	const int *bones = nullptr;
	const float *weights = nullptr;
	// Bone and weight pairs for each vertex.
	int influences = 4;
};

// Puts vertices in their posed place, so that simplification judges the shape as it is seen.
bool pose_vertices(Vector<Vector3> &vertices, const SkinWeights &skin, const LocalVector<Transform3D> &transform_array) {
	const Vector<Vector3> rest = vertices;
	Vector3 *posed = vertices.ptrw();
	for (int vertex = 0; vertex < rest.size(); vertex++) {
		Vector3 sum;
		for (int i = vertex * skin.influences; i < (vertex + 1) * skin.influences; i++) {
			const int bone_idx = skin.bones[i];
			const float weight = skin.weights[i];
			if (weight < FLT_EPSILON) {
				continue;
			}
			RETURN_VALUE_IF_BAD_INDEX(bone_idx, static_cast<int>(transform_array.size()), false);
			sum += transform_array[bone_idx].xform(rest[vertex]) * weight;
		}
		posed[vertex] = sum;
	}
	return true;
}

// A flat normal for each corner, for meshes that come without normals.
Vector<Vector3> make_corner_normals(const Vector<Vector3> &vertices, const PackedInt32Array &indices) {
	Vector<Vector3> normals;
	// Read back by vertex number, so there has to be room for every vertex too.
	normals.resize(MAX(indices.size(), vertices.size()));
	Vector3 *out = normals.ptrw();
	for (int first = 0; first < indices.size(); first += 3) {
		const Vector3 &apex = vertices[indices[first]];
		const Vector3 face_normal = vec3_cross(apex - vertices[indices[first + 2]], apex - vertices[indices[first + 1]]).normalized();
		for (int corner = first; corner < first + 3; corner++) {
			out[corner] = face_normal;
		}
	}
	return normals;
}

// What keeps two vertices at one position apart. A null channel never does.
struct VertexLook final {
	const Vector3 *positions = nullptr;
	const Vector3 *normals = nullptr;
	const Vector2 *uvs = nullptr;
	const Vector2 *uv2s = nullptr;
	const float *tangents = nullptr;
	const Color *colors = nullptr;

	bool looks_same(uint32_t vertex, uint32_t other, float min_normal_dot) const {
		const bool same_uv = !uvs || uvs[vertex].distance_squared_to(uvs[other]) < CMP_EPSILON2;
		const bool same_uv2 = !uv2s || uv2s[vertex].distance_squared_to(uv2s[other]) < CMP_EPSILON2;
		const bool same_handedness = !tangents || (tangents[vertex * 4 + 3] < 0) == (tangents[other * 4 + 3] < 0);
		const bool same_color = !colors || colors[vertex].is_equal_approx(colors[other]);
		return same_uv && same_uv2 && same_handedness && same_color && normals[other].dot(normals[vertex]) > min_normal_dot;
	}
};

// The mesh the simplifier sees: hard seams stay split, everything else is joined.
struct WeldedMesh final {
	LocalVector<Vector3> positions;
	LocalVector<Vector3> normals;
	// The original vertex each welded vertex stands for.
	LocalVector<int> source;
	// The welded vertex each original vertex became.
	LocalVector<int> remap;
};

WeldedMesh weld_mesh(const VertexLook &look, uint32_t vertex_count, float min_normal_dot) {
	WeldedMesh mesh;
	LocalVector<int> merged_counts;
	HashMap<Vector3, LocalVector<int>> at_position;
	for (uint32_t vertex = 0; vertex < vertex_count; vertex++) {
		LocalVector<int> &candidates = at_position[look.positions[vertex]];
		int target = -1;
		for (const int candidate : candidates) {
			if (look.looks_same(vertex, mesh.source[candidate], min_normal_dot)) {
				target = candidate;
				break;
			}
		}
		if (target < 0) {
			target = mesh.positions.size();
			candidates.push_back(target);
			mesh.source.push_back(vertex);
			mesh.positions.push_back(look.positions[vertex]);
			mesh.normals.push_back(look.normals[vertex]);
			merged_counts.push_back(1);
		} else {
			// Sums the representative's normal, not this vertex's, so the average stays the representative's.
			mesh.normals[target] += look.normals[mesh.source[target]];
			merged_counts[target]++;
		}
		mesh.remap.push_back(target);
	}
	for (uint32_t i = 0; i < mesh.normals.size(); i++) {
		mesh.normals[i] /= merged_counts[i];
	}
	return mesh;
}

// Normal in the first three values, color in the last three.
constexpr size_t ATTRIBUTE_COUNT = 6;

LocalVector<float> pack_attributes(const WeldedMesh &mesh, const Color *colors) {
	LocalVector<float> attributes;
	attributes.resize(mesh.positions.size() * ATTRIBUTE_COUNT);
	for (uint32_t i = 0; i < mesh.positions.size(); i++) {
		const Vector3 &normal = mesh.normals[i];
		const Color color = colors ? colors[mesh.source[i]] : Color(0, 0, 0);
		const float values[ATTRIBUTE_COUNT] = { float(normal.x), float(normal.y), float(normal.z), color.r, color.g, color.b };
		memcpy(&attributes[i * ATTRIBUTE_COUNT], values, sizeof(values));
	}
	return attributes;
}

// Hands out one coarser index list after another, each about half the size of the one before.
class LevelBuilder final {
	static constexpr float MAX_MESH_ERROR = 1.0f; // Coarser levels would never be picked by the error threshold.
	static constexpr unsigned MIN_TARGET_INDICES = 12;

	const float *positions;
	const uint32_t vertex_count;
	float *attributes;
	float attribute_weights[ATTRIBUTE_COUNT];
	const bool deformable;
	bool allow_prune = true;
	// One simplifier serves every level, so the mesh is set up once. It is made again only when pruning is dropped.
	std::unique_ptr<MeshTools::MeshSimplifier> simplifier;

	void start_simplifier() {
		// The boundary is always locked, because the mesh may be one material's part of a larger one.
		uint32_t options = allow_prune ? uint32_t(MeshTools::SIMPLIFY_PRUNE) : 0;
		if (deformable) {
			// A regular tessellation still looks right once the mesh bends.
			options |= MeshTools::SIMPLIFY_REGULARIZE;
		}
		const MeshTools::SimplifyMesh input{
			Span<uint32_t>((const uint32_t *)indices.ptr(), indices.size()),
			positions,
			vertex_count,
			attributes,
			Span<float>(attribute_weights, ATTRIBUTE_COUNT),
		};
		simplifier = MeshTools::create_simplifier(input, options, MAX_MESH_ERROR);
	}

public:
	// The latest level, in welded vertex numbers.
	LocalVector<int> indices;
	float error = 0.0f;
	float step_error = 0.0f;

	LevelBuilder(const LocalVector<int> &in_indices, const Vector<float> &in_positions, LocalVector<float> &in_attributes, bool in_colored, bool in_deformable) :
			positions(in_positions.ptr()),
			vertex_count(in_positions.size() / 3),
			attributes(in_attributes.ptr()),
			deformable(in_deformable),
			indices(in_indices) {
		// Color is only weighed when the mesh has it, which spares the simplifier the extra work.
		const float color_weight = in_colored ? 1.0f : 0.0f;
		const float weights[ATTRIBUTE_COUNT] = { 1.0f, 1.0f, 1.0f, color_weight, color_weight, color_weight };
		memcpy(attribute_weights, weights, sizeof(weights));
	}

	// False once no further level is worth keeping.
	[[nodiscard]] bool next() {
		while (indices.size() > MIN_TARGET_INDICES * 2) {
			const uint32_t current_count = indices.size();
			const uint32_t target_count = MAX(((current_count / 3) / 2) * 3, MIN_TARGET_INDICES);
			if (!simplifier) {
				start_simplifier();
			}
			PackedInt32Array coarser;
			coarser.resize(current_count);
			simplifier->simplify_to(target_count);
			step_error = simplifier->get_error();
			const size_t new_count = simplifier->write((uint32_t *)coarser.ptrw());

			// Pruning can jump straight to nothing. Without it one more, slightly lower level may still exist.
			if (new_count == 0 && allow_prune) {
				allow_prune = false;
				simplifier.reset();
				continue;
			}

			// A remade simplifier counts error from the last level, so it can report less than before.
			// Forcing growth keeps the levels in order and limits how often they visibly switch.
			error = MAX(error * 1.5f, step_error);
			coarser.resize(new_count);
			indices = coarser;

			if (new_count == 0 || (new_count >= current_count * 0.75f)) {
				print_verbose("  LOD stop: got " + itos(new_count / 3) + " triangles when asking for " + itos(target_count / 3));
				return false;
			}
			if (error > MAX_MESH_ERROR) {
				print_verbose("  LOD stop: reached " + rtos(error) + " cumulative error (step error " + rtos(step_error) + ")");
				return false;
			}
			return true;
		}
		return false;
	}
};

template <typename T>
const T *channel_or_null(const Vector<T> &channel, int needed) {
	return channel.size() >= needed ? channel.ptr() : nullptr;
}

bool indices_in_range(const PackedInt32Array &indices, int vertex_count) {
	for (const int index : indices) {
		if (uint32_t(index) >= uint32_t(vertex_count)) {
			return false;
		}
	}
	return true;
}

} // namespace

void ImporterMesh::_optimize_surface(Surface &r_surface) {
	const Vector<Vector3> vertices = r_surface.arrays[RenderingSystemEnums::ARRAY_VERTEX];
	PackedInt32Array indices = r_surface.arrays[RenderingSystemEnums::ARRAY_INDEX];
	if (indices.is_empty()) {
		return;
	}
	const uint32_t vertex_count = vertices.size();

	// Cache order comes first, because it settles the order of the triangles.
	optimize_cache_order(indices, vertex_count);
	for (int i = 0; i < r_surface.lods.size(); i++) {
		optimize_cache_order(r_surface.lods.write[i].indices, vertex_count);
	}

	// Vertices are then numbered by first use, coarsest level first. That helps vertex fetch on
	// every GPU and shading on tiled ones.
	PackedInt32Array draw_order;
	for (int i = r_surface.lods.size() - 1; i >= 0; i--) {
		draw_order.append_array(r_surface.lods[i].indices);
	}
	draw_order.append_array(indices);
	Vector<uint32_t> remap;
	remap.resize(vertex_count);
	const Span<uint32_t> order((const uint32_t *)draw_order.ptr(), draw_order.size());
	const uint32_t used_count = MeshTools::optimize_vertex_fetch_remap(remap.ptrw(), order, vertex_count);

	renumber(indices, remap);
	r_surface.arrays[RenderingSystemEnums::ARRAY_INDEX] = indices;
	for (int i = 0; i < r_surface.lods.size(); i++) {
		renumber(r_surface.lods.write[i].indices, remap);
	}
	_remap_arrays(r_surface.arrays, remap, used_count);
	for (int i = 0; i < r_surface.blend_shape_data.size(); i++) {
		_remap_arrays(r_surface.blend_shape_data.write[i].arrays, remap, used_count);
	}
}

void ImporterMesh::optimize_indices() {
	for (int i = 0; i < surfaces.size(); i++) {
		if (surfaces[i].primitive == Mesh::PRIMITIVE_TRIANGLES) {
			_optimize_surface(surfaces.write[i]);
		}
	}
	if (shadow_mesh.is_valid()) {
		shadow_mesh->optimize_indices();
	}
}

bool ImporterMesh::_generate_surface_lods(Surface &r_surface, const PackedInt32Array &in_indices, const LocalVector<Transform3D> &in_bones, float in_min_normal_dot) {
	const Array &arrays = r_surface.arrays;
	Vector<Vector3> vertices = arrays[RenderingSystemEnums::ARRAY_VERTEX];
	const int vertex_count = vertices.size();
	if (!indices_in_range(in_indices, vertex_count)) {
		return true;
	}
	Vector<Vector3> normals = arrays[RenderingSystemEnums::ARRAY_NORMAL];
	const Vector<float> tangents = arrays[RenderingSystemEnums::ARRAY_TANGENT];
	const Vector<Vector2> uvs = arrays[RenderingSystemEnums::ARRAY_TEX_UV];
	const Vector<Vector2> uv2s = arrays[RenderingSystemEnums::ARRAY_TEX_UV2];
	const Vector<int> bones = arrays[RenderingSystemEnums::ARRAY_BONES];
	const Vector<float> weights = arrays[RenderingSystemEnums::ARRAY_WEIGHTS];
	const Vector<Color> colors = arrays[RenderingSystemEnums::ARRAY_COLOR];

	if (normals.is_empty()) {
		normals = make_corner_normals(vertices, in_indices);
	} else if (normals.size() < vertex_count) {
		normals.resize(vertex_count);
	}

	const bool deformable = bones.size() > 0 || blend_shapes.size() > 0;
	const SkinWeights skin{ bones.ptr(), weights.ptr(), r_surface.flags & Mesh::ARRAY_FLAG_USE_8_BONE_WEIGHTS ? 8 : 4 };
	// Skin data too short for every vertex cannot pose the mesh.
	const bool skinned = !bones.is_empty() && bones.size() >= vertex_count * skin.influences && weights.size() >= vertex_count * skin.influences;
	if (skinned && !in_bones.is_empty() && !pose_vertices(vertices, skin, in_bones)) {
		return false;
	}

	const VertexLook look{
		vertices.ptr(),
		normals.ptr(),
		channel_or_null(uvs, vertex_count),
		channel_or_null(uv2s, vertex_count),
		channel_or_null(tangents, vertex_count * 4),
		channel_or_null(colors, vertex_count),
	};
	const WeldedMesh welded = weld_mesh(look, vertex_count, in_min_normal_dot);
	const uint32_t welded_count = welded.positions.size();

	LocalVector<int> welded_indices;
	welded_indices.resize(in_indices.size());
	for (uint32_t i = 0; i < welded_indices.size(); i++) {
		welded_indices[i] = welded.remap[in_indices[i]];
	}

	const Vector<float> positions = vector3_to_float32_array(welded.positions.ptr(), welded_count);
	const float scale = MeshTools::get_simplify_scale(positions.ptr(), welded_count);
	LocalVector<float> attributes = pack_attributes(welded, look.colors);

	print_verbose("LOD Generation: Triangles " + itos(in_indices.size() / 3) + ", vertices " + itos(vertex_count) + " (merged " + itos(welded_count) + ")" + (deformable ? ", deformable" : ""));

	LevelBuilder levels(welded_indices, positions, attributes, look.colors != nullptr, deformable);
	while (levels.next()) {
		// The levels draw from the surface's own vertex array.
		Surface::LOD lod;
		lod.indices.resize(levels.indices.size());
		int *out = lod.indices.ptrw();
		for (uint32_t i = 0; i < levels.indices.size(); i++) {
			out[i] = welded.source[levels.indices[i]];
		}
		lod.distance = MAX(levels.error * scale, CMP_EPSILON2);
		r_surface.lods.push_back(lod);
		print_verbose("  LOD " + itos(r_surface.lods.size()) + ": " + itos(levels.indices.size() / 3) + " triangles, error " + rtos(levels.error) + " (step error " + rtos(levels.step_error) + ")");
	}
	return true;
}

void ImporterMesh::generate_lods(float in_normal_merge_angle, Array in_bone_transform_array) {
	LocalVector<Transform3D> bone_transform_vector;
	for (int i = 0; i < in_bone_transform_array.size(); i++) {
		RETURN_IF(in_bone_transform_array[i].get_type() != Variant::TRANSFORM3D);
		bone_transform_vector.push_back(in_bone_transform_array[i]);
	}

	const float min_normal_dot = Math::cos(Math::deg_to_rad(in_normal_merge_angle));
	for (int i = 0; i < surfaces.size(); i++) {
		if (surfaces[i].primitive != Mesh::PRIMITIVE_TRIANGLES) {
			continue;
		}
		surfaces.write[i].lods.clear();
		const PackedInt32Array indices = surfaces[i].arrays[RenderingSystemEnums::ARRAY_INDEX];
		const unsigned int index_count = indices.size();
		if (index_count == 0) {
			continue;
		}
		RETURN_IF_MSG(index_count % 3 != 0, "ImporterMesh::generate_lods: Indexed triangle meshes MUST have an index array with a size that is a multiple of 3, but got " + itos(index_count) + " indices. Cannot generate LODs for this invalid mesh.");

		if (!_generate_surface_lods(surfaces.write[i], indices, bone_transform_vector, min_normal_dot)) {
			return;
		}
		surfaces.write[i].lods.sort_custom<Surface::LODComparator>();
	}
}

void ImporterMesh::_generate_lods_bind(float in_normal_merge_angle, float in_normal_split_angle, Array in_skin_pose_transform_array) {
	// The split angle stays in the signature for callers that pass it.
	generate_lods(in_normal_merge_angle, in_skin_pose_transform_array);
}
