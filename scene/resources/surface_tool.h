/**************************************************************************/
/*  surface_tool.h                                                        */

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/vector4.h"
#include "scene/resources/mesh.h"
#include "systems/rendering/rendering_system_enums.h"

class SurfaceTool : public RefCounted {
	ORBLIT_CLASS(SurfaceTool, RefCounted);

	static const uint32_t custom_mask[RenderingSystemEnums::ARRAY_CUSTOM_COUNT];
	static const uint32_t custom_shift[RenderingSystemEnums::ARRAY_CUSTOM_COUNT];

public:
	struct Vertex {
		uint32_t smooth_group = 0;

		Color color;
		Vector3 normal;
		Vector4 tangent; // xyz tangent, w orientation.
		Vector2 uv;
		Vector2 uv2;
		Color custom[RenderingSystemEnums::ARRAY_CUSTOM_COUNT];

		Vector3 vertex;

		Vector<int> bones;
		Vector<float> weights;

		bool operator==(const Vertex &in_vertex) const;
	};

	enum CustomFormat {
		CUSTOM_RGBA8_UNORM = RenderingSystemEnums::ARRAY_CUSTOM_RGBA8_UNORM,
		CUSTOM_RGBA8_SNORM = RenderingSystemEnums::ARRAY_CUSTOM_RGBA8_SNORM,
		CUSTOM_RG_HALF = RenderingSystemEnums::ARRAY_CUSTOM_RG_HALF,
		CUSTOM_RGBA_HALF = RenderingSystemEnums::ARRAY_CUSTOM_RGBA_HALF,
		CUSTOM_R_FLOAT = RenderingSystemEnums::ARRAY_CUSTOM_R_FLOAT,
		CUSTOM_RG_FLOAT = RenderingSystemEnums::ARRAY_CUSTOM_RG_FLOAT,
		CUSTOM_RGB_FLOAT = RenderingSystemEnums::ARRAY_CUSTOM_RGB_FLOAT,
		CUSTOM_RGBA_FLOAT = RenderingSystemEnums::ARRAY_CUSTOM_RGBA_FLOAT,
		CUSTOM_MAX = RenderingSystemEnums::ARRAY_CUSTOM_MAX
	};

	enum SkinWeightCount {
		SKIN_4_WEIGHTS,
		SKIN_8_WEIGHTS
	};

	enum {
		/* Do not move vertices that are located on the topological border (vertices on triangle edges that don't have a paired triangle). Useful for simplifying portions of the larger mesh. */
		SIMPLIFY_LOCK_BORDER = 1 << 0, // From meshopt_SimplifyLockBorder
		/* Improve simplification performance assuming input indices are a sparse subset of the mesh. Note that error becomes relative to subset extents. */
		SIMPLIFY_SPARSE = 1 << 1, // From meshopt_SimplifySparse
		/* Treat error limit and resulting error as absolute instead of relative to mesh extents. */
		SIMPLIFY_ERROR_ABSOLUTE = 1 << 2, // From meshopt_SimplifyErrorAbsolute
		/* Remove disconnected parts of the mesh during simplification incrementally, regardless of the topological restrictions inside components. */
		SIMPLIFY_PRUNE = 1 << 3, // From meshopt_SimplifyPrune
		/* Produce more regular triangle sizes and shapes during simplification, at some cost to geometric quality. */
		SIMPLIFY_REGULARIZE = 1 << 4, // From meshopt_SimplifyRegularize
		/* Allow collapses across attribute discontinuities, except for vertices that are tagged with 0x02 in vertex_lock. */
		SIMPLIFY_PERMISSIVE = 1 << 5, // From meshopt_SimplifyPermissive
		/* Produce tangents compatible with MikkTSpace (same weighting and fallbacks) at the cost of reduced quality. Not recommended unless normal maps are baked. */
		TANGENT_COMPATIBLE = 1 << 0, // From meshopt_TangentCompatible
	};

	typedef void (*OptimizeVertexCacheFunc)(unsigned int *destination, const unsigned int *indices, size_t index_count, size_t vertex_count);
	static OptimizeVertexCacheFunc optimize_vertex_cache_func;
	typedef size_t (*OptimizeVertexFetchRemapFunc)(unsigned int *destination, const unsigned int *indices, size_t index_count, size_t vertex_count);
	static OptimizeVertexFetchRemapFunc optimize_vertex_fetch_remap_func;
	typedef size_t (*SimplifyFunc)(unsigned int *destination, const unsigned int *indices, size_t index_count, const float *vertex_positions, size_t vertex_count, size_t vertex_positions_stride, size_t target_index_count, float target_error, unsigned int options, float *out_error_arg);
	static SimplifyFunc simplify_func;
	typedef size_t (*SimplifyWithAttribFunc)(unsigned int *destination, const unsigned int *indices, size_t index_count, const float *vertex_data, size_t vertex_count, size_t vertex_stride, const float *attributes, size_t attribute_stride, const float *attribute_weights, size_t attribute_count, const unsigned char *vertex_lock, size_t target_index_count, float target_error, unsigned int options, float *result_error);
	static SimplifyWithAttribFunc simplify_with_attrib_func;
	typedef float (*SimplifyScaleFunc)(const float *vertex_positions, size_t vertex_count, size_t vertex_positions_stride);
	static SimplifyScaleFunc simplify_scale_func;
	typedef size_t (*GenerateRemapFunc)(unsigned int *destination, const unsigned int *indices, size_t index_count, const void *vertices, size_t vertex_count, size_t vertex_size);
	static GenerateRemapFunc generate_remap_func;
	typedef void (*RemapVertexFunc)(void *destination, const void *vertices, size_t vertex_count, size_t vertex_size, const unsigned int *remap);
	static RemapVertexFunc remap_vertex_func;
	typedef void (*RemapIndexFunc)(unsigned int *destination, const unsigned int *indices, size_t index_count, const unsigned int *remap);
	static RemapIndexFunc remap_index_func;
	typedef void (*GenerateTangentsFunc)(float *result, const unsigned int *indices, size_t index_count, const float *vertex_positions, size_t vertex_count, size_t vertex_positions_stride, const float *vertex_normals, size_t vertex_normals_stride, const float *vertex_uvs, size_t vertex_uvs_stride, unsigned int options);
	static GenerateTangentsFunc generate_tangents_func;
	static void strip_mesh_arrays(PackedVector3Array &out_vertices, PackedInt32Array &out_indices);

private:
	struct VertexHasher {
		static _FORCE_INLINE_ uint32_t hash(const Vertex &in_vtx);
	};

	struct SmoothGroupVertex {
		Vector3 vertex;
		uint32_t smooth_group = 0;
		bool operator==(const SmoothGroupVertex &in_vertex) const;

		SmoothGroupVertex(const Vertex &in_vertex) {
			vertex = in_vertex.vertex;
			smooth_group = in_vertex.smooth_group;
		}
	};

	struct SmoothGroupVertexHasher {
		static _FORCE_INLINE_ uint32_t hash(const SmoothGroupVertex &in_vtx);
	};

	struct TriangleHasher {
		static _FORCE_INLINE_ uint32_t hash(const int *in_triangle);
		static _FORCE_INLINE_ bool compare(const int *in_lhs, const int *in_rhs);
	};

	struct WeightSort {
		int index = 0;
		float weight = 0.0;
		bool operator<(const WeightSort &in_right_arg) const {
			return weight < in_right_arg.weight;
		}
	};

	bool begun = false;
	bool first = false;
	Mesh::PrimitiveType primitive = Mesh::PRIMITIVE_LINES;
	uint64_t format = 0;
	Ref<Material> material;
	//arrays
	LocalVector<Vertex> vertex_array;
	LocalVector<int> index_array;

	//memory
	Color last_color;
	Vector3 last_normal;
	Vector2 last_uv;
	Vector2 last_uv2;
	Vector<int> last_bones;
	Vector<float> last_weights;
	Vector4 last_tangent;
	uint32_t last_smooth_group = 0;

	SkinWeightCount skin_weights = SKIN_4_WEIGHTS;

	Color last_custom[RenderingSystemEnums::ARRAY_CUSTOM_COUNT];

	CustomFormat last_custom_format[RenderingSystemEnums::ARRAY_CUSTOM_COUNT];

	void _create_list_from_arrays(Array arr, LocalVector<Vertex> *out_vertex, LocalVector<int> *out_index_arg, uint64_t &lformat);
	void _create_list(const Ref<Mesh> &in_existing, int in_surface, LocalVector<Vertex> *out_vertex, LocalVector<int> *out_index_arg, uint64_t &lformat);

	void _add_triangle_fan(const Vector<Vector3> &in_vertices, const Vector<Vector2> &in_uvs = Vector<Vector2>(), const Vector<Color> &in_colors = Vector<Color>(), const Vector<Vector2> &in_uv2s = Vector<Vector2>(), const Vector<Vector3> &in_normals = Vector<Vector3>(), const TypedArray<Plane> &in_tangents_arg = TypedArray<Plane>());

	void _generate_tangents_bind();

protected:
	static void register_members();

public:
	void set_skin_weight_count(SkinWeightCount in_weights);
	SkinWeightCount get_skin_weight_count() const;

	void set_custom_format(int in_channel_index, CustomFormat in_format_arg);
	CustomFormat get_custom_format(int in_channel_index) const;

	Mesh::PrimitiveType get_primitive_type() const;

	void begin(Mesh::PrimitiveType in_primitive);

	void set_color(Color in_color);
	void set_normal(const Vector3 &in_normal);
	void set_tangent(const Plane &in_tangent_arg);
	void set_uv(const Vector2 &in_uv);
	void set_uv2(const Vector2 &in_uv2);
	void set_custom(int in_channel_index, const Color &in_custom);
	void set_bones(const Vector<int> &in_bones);
	void set_weights(const Vector<float> &in_weights);
	void set_smooth_group(uint32_t in_group_arg);

	void add_vertex(const Vector3 &in_vertex);

	void add_triangle_fan(const Vector<Vector3> &in_vertices, const Vector<Vector2> &in_uvs = Vector<Vector2>(), const Vector<Color> &in_colors = Vector<Color>(), const Vector<Vector2> &in_uv2s = Vector<Vector2>(), const Vector<Vector3> &in_normals = Vector<Vector3>(), const Vector<Plane> &in_tangents_arg = Vector<Plane>());

	void add_index(int in_index);

	void index();
	void deindex();
	void generate_normals(bool in_flip = false);
	void generate_tangents(bool in_split = false);

	void optimize_indices_for_cache();
	AABB get_aabb() const;

	void set_material(const Ref<Material> &in_material);
	Ref<Material> get_material() const;

	void clear();

	LocalVector<Vertex> &get_vertex_array() {
		return vertex_array;
	}

	void create_from_triangle_arrays(const Array &in_arrays);
	void create_from_arrays(const Array &in_arrays, Mesh::PrimitiveType in_primitive_type = Mesh::PRIMITIVE_TRIANGLES);
	static void create_vertex_array_from_arrays(const Array &in_arrays, LocalVector<Vertex> &ret, uint64_t *out_format = nullptr);
	Array commit_to_arrays();
	void create_from(const Ref<Mesh> &in_existing, int in_surface);
	void create_from_blend_shape(const Ref<Mesh> &in_existing, int in_surface, const String &in_blend_shape_name);
	void append_from(const Ref<Mesh> &in_existing, int in_surface, const Transform3D &in_xform);
	Ref<ArrayMesh> commit(const Ref<ArrayMesh> &in_existing = Ref<ArrayMesh>(), uint64_t in_compress_flags = 0);

	SurfaceTool();
};

DECLARE_VARIANT_ENUM(SurfaceTool::CustomFormat)
DECLARE_VARIANT_ENUM(SurfaceTool::SkinWeightCount)
