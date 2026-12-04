/**************************************************************************/
/*  mesh.h                                                                */

#pragma once

#include "core/io/resource.h"
#include "core/math/face3.h"
#include "core/math/triangle_mesh.h"
#include "core/variant/typed_array.h"
#include "scene/resources/material.h"
#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/rendering_system_types.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/resources/spatial/shape_spatial.h"

class ConcavePolygonShape3D;
class ConvexPolygonShape3D;
class Shape3D;
#endif // PHYSICS_SPATIAL_DISABLED
class MeshConvexDecompositionSettings;

class Mesh : public Resource {
	ORBLIT_CLASS(Mesh, Resource);

	mutable Ref<TriangleMesh> triangle_mesh; //cached
	mutable Vector<Ref<TriangleMesh>> surface_triangle_meshes; //cached
	mutable Vector<Vector3> debug_lines;
	Size2i lightmap_size_hint;

	Vector<Vector3> _get_faces() const;

public:
	enum PrimitiveType {
		PRIMITIVE_POINTS = RenderingSystemEnums::PRIMITIVE_POINTS,
		PRIMITIVE_LINES = RenderingSystemEnums::PRIMITIVE_LINES,
		PRIMITIVE_LINE_STRIP = RenderingSystemEnums::PRIMITIVE_LINE_STRIP,
		PRIMITIVE_TRIANGLES = RenderingSystemEnums::PRIMITIVE_TRIANGLES,
		PRIMITIVE_TRIANGLE_STRIP = RenderingSystemEnums::PRIMITIVE_TRIANGLE_STRIP,
		PRIMITIVE_MAX = RenderingSystemEnums::PRIMITIVE_MAX,
	};

private:
	// The indices a surface draws, or its vertices when it has no indices.
	int _drawn_length(int in_surface) const;
	int _count_face_points() const;
	// Writes the corner positions of a triangle surface's faces. Returns false
	// when the surface's arrays cannot be read.
	[[nodiscard]] bool _write_face_points(int in_surface, PrimitiveType in_primitive, int in_length, const Array &in_arrays, Vector3 *out_points, int &r_written) const;

protected:
	static void register_members();

	ORBLIT_VIRTUAL0RC_REQUIRED(int, _get_surface_count)
	ORBLIT_VIRTUAL1RC_REQUIRED(int, _surface_get_array_len, int)
	ORBLIT_VIRTUAL1RC_REQUIRED(int, _surface_get_array_index_len, int)
	ORBLIT_VIRTUAL1RC_REQUIRED(Array, _surface_get_arrays, int)
	ORBLIT_VIRTUAL1RC_REQUIRED(TypedArray<Array>, _surface_get_blend_shape_arrays, int)
	ORBLIT_VIRTUAL1RC_REQUIRED(Dictionary, _surface_get_lods, int)
	ORBLIT_VIRTUAL1RC_REQUIRED(uint32_t, _surface_get_format, int)
	ORBLIT_VIRTUAL1RC_REQUIRED(uint32_t, _surface_get_primitive_type, int)
	ORBLIT_VIRTUAL2_REQUIRED(_surface_set_material, int, Ref<Material>)
	ORBLIT_VIRTUAL1RC_REQUIRED(Ref<Material>, _surface_get_material, int)
	ORBLIT_VIRTUAL0RC_REQUIRED(int, _get_blend_shape_count)
	ORBLIT_VIRTUAL1RC_REQUIRED(StringName, _get_blend_shape_name, int)
	ORBLIT_VIRTUAL2_REQUIRED(_set_blend_shape_name, int, StringName)
	ORBLIT_VIRTUAL0RC_REQUIRED(AABB, _get_aabb)

public:
	enum {
		NO_INDEX_ARRAY = RenderingSystemEnums::NO_INDEX_ARRAY,
		ARRAY_WEIGHTS_SIZE = RenderingSystemEnums::ARRAY_WEIGHTS_SIZE
	};

	enum BlendShapeMode {
		BLEND_SHAPE_MODE_NORMALIZED = RenderingSystemEnums::BLEND_SHAPE_MODE_NORMALIZED,
		BLEND_SHAPE_MODE_RELATIVE = RenderingSystemEnums::BLEND_SHAPE_MODE_RELATIVE,
	};

	enum ArrayType {
		ARRAY_VERTEX = RenderingSystemEnums::ARRAY_VERTEX,
		ARRAY_NORMAL = RenderingSystemEnums::ARRAY_NORMAL,
		ARRAY_TANGENT = RenderingSystemEnums::ARRAY_TANGENT,
		ARRAY_COLOR = RenderingSystemEnums::ARRAY_COLOR,
		ARRAY_TEX_UV = RenderingSystemEnums::ARRAY_TEX_UV,
		ARRAY_TEX_UV2 = RenderingSystemEnums::ARRAY_TEX_UV2,
		ARRAY_CUSTOM0 = RenderingSystemEnums::ARRAY_CUSTOM0,
		ARRAY_CUSTOM1 = RenderingSystemEnums::ARRAY_CUSTOM1,
		ARRAY_CUSTOM2 = RenderingSystemEnums::ARRAY_CUSTOM2,
		ARRAY_CUSTOM3 = RenderingSystemEnums::ARRAY_CUSTOM3,
		ARRAY_BONES = RenderingSystemEnums::ARRAY_BONES,
		ARRAY_WEIGHTS = RenderingSystemEnums::ARRAY_WEIGHTS,
		ARRAY_INDEX = RenderingSystemEnums::ARRAY_INDEX,
		ARRAY_MAX = RenderingSystemEnums::ARRAY_MAX

	};

	enum ArrayCustomFormat {
		ARRAY_CUSTOM_RGBA8_UNORM = RenderingSystemEnums::ARRAY_CUSTOM_RGBA8_UNORM,
		ARRAY_CUSTOM_RGBA8_SNORM = RenderingSystemEnums::ARRAY_CUSTOM_RGBA8_SNORM,
		ARRAY_CUSTOM_RG_HALF = RenderingSystemEnums::ARRAY_CUSTOM_RG_HALF,
		ARRAY_CUSTOM_RGBA_HALF = RenderingSystemEnums::ARRAY_CUSTOM_RGBA_HALF,
		ARRAY_CUSTOM_R_FLOAT = RenderingSystemEnums::ARRAY_CUSTOM_R_FLOAT,
		ARRAY_CUSTOM_RG_FLOAT = RenderingSystemEnums::ARRAY_CUSTOM_RG_FLOAT,
		ARRAY_CUSTOM_RGB_FLOAT = RenderingSystemEnums::ARRAY_CUSTOM_RGB_FLOAT,
		ARRAY_CUSTOM_RGBA_FLOAT = RenderingSystemEnums::ARRAY_CUSTOM_RGBA_FLOAT,
		ARRAY_CUSTOM_MAX = RenderingSystemEnums::ARRAY_CUSTOM_MAX
	};

	enum ArrayFormat : uint64_t {
		ARRAY_FORMAT_VERTEX = RenderingSystemEnums::ARRAY_FORMAT_VERTEX,
		ARRAY_FORMAT_NORMAL = RenderingSystemEnums::ARRAY_FORMAT_NORMAL,
		ARRAY_FORMAT_TANGENT = RenderingSystemEnums::ARRAY_FORMAT_TANGENT,
		ARRAY_FORMAT_COLOR = RenderingSystemEnums::ARRAY_FORMAT_COLOR,
		ARRAY_FORMAT_TEX_UV = RenderingSystemEnums::ARRAY_FORMAT_TEX_UV,
		ARRAY_FORMAT_TEX_UV2 = RenderingSystemEnums::ARRAY_FORMAT_TEX_UV2,
		ARRAY_FORMAT_CUSTOM0 = RenderingSystemEnums::ARRAY_FORMAT_CUSTOM0,
		ARRAY_FORMAT_CUSTOM1 = RenderingSystemEnums::ARRAY_FORMAT_CUSTOM1,
		ARRAY_FORMAT_CUSTOM2 = RenderingSystemEnums::ARRAY_FORMAT_CUSTOM2,
		ARRAY_FORMAT_CUSTOM3 = RenderingSystemEnums::ARRAY_FORMAT_CUSTOM3,
		ARRAY_FORMAT_BONES = RenderingSystemEnums::ARRAY_FORMAT_BONES,
		ARRAY_FORMAT_WEIGHTS = RenderingSystemEnums::ARRAY_FORMAT_WEIGHTS,
		ARRAY_FORMAT_INDEX = RenderingSystemEnums::ARRAY_FORMAT_INDEX,

		ARRAY_FORMAT_BLEND_SHAPE_MASK = RenderingSystemEnums::ARRAY_FORMAT_BLEND_SHAPE_MASK,

		ARRAY_FORMAT_CUSTOM_BASE = RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_BASE,
		ARRAY_FORMAT_CUSTOM_BITS = RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_BITS,
		ARRAY_FORMAT_CUSTOM0_SHIFT = RenderingSystemEnums::ARRAY_FORMAT_CUSTOM0_SHIFT,
		ARRAY_FORMAT_CUSTOM1_SHIFT = RenderingSystemEnums::ARRAY_FORMAT_CUSTOM1_SHIFT,
		ARRAY_FORMAT_CUSTOM2_SHIFT = RenderingSystemEnums::ARRAY_FORMAT_CUSTOM2_SHIFT,
		ARRAY_FORMAT_CUSTOM3_SHIFT = RenderingSystemEnums::ARRAY_FORMAT_CUSTOM3_SHIFT,

		ARRAY_FORMAT_CUSTOM_MASK = RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK,
		ARRAY_COMPRESS_FLAGS_BASE = RenderingSystemEnums::ARRAY_COMPRESS_FLAGS_BASE,

		ARRAY_FLAG_USE_2D_VERTICES = RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES,
		ARRAY_FLAG_USE_DYNAMIC_UPDATE = RenderingSystemEnums::ARRAY_FLAG_USE_DYNAMIC_UPDATE,
		ARRAY_FLAG_USE_8_BONE_WEIGHTS = RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS,

		ARRAY_FLAG_USES_EMPTY_VERTEX_ARRAY = RenderingSystemEnums::ARRAY_FLAG_USES_EMPTY_VERTEX_ARRAY,
		ARRAY_FLAG_COMPRESS_ATTRIBUTES = RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES,
		ARRAY_FLAG_USE_STORAGE_BUFFER = RenderingSystemEnums::ARRAY_FLAG_USE_STORAGE_BUFFER,

		ARRAY_FLAG_FORMAT_VERSION_BASE = RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_BASE,
		ARRAY_FLAG_FORMAT_VERSION_SHIFT = RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_SHIFT,
		ARRAY_FLAG_FORMAT_VERSION_1 = RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_1,
		ARRAY_FLAG_FORMAT_VERSION_2 = (uint64_t)RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_2,
		ARRAY_FLAG_FORMAT_CURRENT_VERSION = (uint64_t)RenderingSystemEnums::ARRAY_FLAG_FORMAT_CURRENT_VERSION,
		ARRAY_FLAG_FORMAT_VERSION_MASK = RenderingSystemEnums::ARRAY_FLAG_FORMAT_VERSION_MASK,
	};

	virtual int get_surface_count() const;
	virtual int surface_get_array_len(int in_idx_arg) const;
	virtual int surface_get_array_index_len(int in_idx_arg) const;
	virtual Array surface_get_arrays(int in_surface) const;
	virtual TypedArray<Array> surface_get_blend_shape_arrays(int in_surface) const;
	virtual Dictionary surface_get_lods(int in_surface) const;
	virtual BitField<ArrayFormat> surface_get_format(int in_idx_arg) const;
	virtual PrimitiveType surface_get_primitive_type(int in_idx_arg) const;
	virtual void surface_set_material(int in_idx_arg, const Ref<Material> &in_material);
	virtual Ref<Material> surface_get_material(int in_idx_arg) const;
	virtual int get_blend_shape_count() const;
	virtual StringName get_blend_shape_name(int in_index) const;
	virtual void set_blend_shape_name(int in_index, const StringName &in_name_arg);
	virtual AABB get_aabb() const;

	Vector<Face3> get_faces() const;
	Vector<Face3> get_surface_faces(int in_surface) const;
	Ref<TriangleMesh> generate_triangle_mesh() const;
	Ref<TriangleMesh> generate_surface_triangle_mesh(int in_surface) const;
	void generate_debug_mesh_lines(Vector<Vector3> &out_lines);
	void generate_debug_mesh_indices(Vector<Vector3> &out_points_arg);

	Ref<Mesh> create_outline(float in_margin) const;

	void set_lightmap_size_hint(const Size2i &in_size_arg);
	Size2i get_lightmap_size_hint() const;
	void clear_cache() const;

#ifndef PHYSICS_SPATIAL_DISABLED
	typedef Vector<Vector<Vector3>> (*ConvexDecompositionFunc)(const real_t *in_vertices, int in_vertex_count, const uint32_t *in_triangles, int in_triangle_count, const Ref<MeshConvexDecompositionSettings> &in_settings, Vector<Vector<uint32_t>> *out_convex_indices);

	static ConvexDecompositionFunc convex_decomposition_function;

	Vector<Ref<Shape3D>> convex_decompose(const Ref<MeshConvexDecompositionSettings> &in_settings) const;
	Ref<ConvexPolygonShape3D> create_convex_shape(bool in_clean = true, bool in_simplify = false) const;
	Ref<ConcavePolygonShape3D> create_trimesh_shape() const;
#endif // PHYSICS_SPATIAL_DISABLED

	virtual int get_builtin_bind_pose_count() const;
	virtual Transform3D get_builtin_bind_pose(int in_index) const;

	virtual Ref<Resource> create_placeholder() const;

	Mesh();
};

class MeshConvexDecompositionSettings : public RefCounted {
	ORBLIT_CLASS(MeshConvexDecompositionSettings, RefCounted);

public:
	enum Mode : int {
		CONVEX_DECOMPOSITION_MODE_VOXEL = 0,
		CONVEX_DECOMPOSITION_MODE_TETRAHEDRON = 1
	};

private:
	Mode mode = CONVEX_DECOMPOSITION_MODE_VOXEL;

	/// Maximum concavity. [Range: 0.0 -> 1.0]
	real_t max_concavity = 1.0;
	/// Controls the bias toward clipping along symmetry planes. [Range: 0.0 -> 1.0]
	real_t symmetry_planes_clipping_bias = 0.05;
	/// Controls the bias toward clipping along revolution axes. [Range: 0.0 -> 1.0]
	real_t revolution_axes_clipping_bias = 0.05;
	real_t min_volume_per_convex_hull = 0.0001;
	/// Maximum number of voxels generated during the voxelization stage.
	uint32_t resolution = 10'000;
	uint32_t max_num_vertices_per_convex_hull = 32;
	/// Controls the granularity of the search for the "best" clipping plane.
	/// [Range: 1 -> 16]
	uint32_t plane_downsampling = 4;
	/// Controls the precision of the convex-hull generation process during the
	/// clipping plane selection stage.
	/// [Range: 1 -> 16]
	uint32_t convex_hull_downsampling = 4;
	/// enable/disable normalizing the mesh before applying the convex decomposition.
	bool normalize_mesh = false;

	bool convex_hull_approximation = true;
	/// This is the maximum number of convex hulls to produce from the merge operation.
	uint32_t max_convex_hulls = 1;
	bool project_hull_vertices = true;

protected:
	static void register_members();

public:
	void set_max_concavity(real_t in_max_concavity);
	real_t get_max_concavity() const;

	void set_symmetry_planes_clipping_bias(real_t in_symmetry_planes_clipping_bias);
	real_t get_symmetry_planes_clipping_bias() const;

	void set_revolution_axes_clipping_bias(real_t in_revolution_axes_clipping_bias);
	real_t get_revolution_axes_clipping_bias() const;

	void set_min_volume_per_convex_hull(real_t in_min_volume_per_convex_hull);
	real_t get_min_volume_per_convex_hull() const;

	void set_resolution(uint32_t in_resolution);
	uint32_t get_resolution() const;

	void set_max_num_vertices_per_convex_hull(uint32_t in_max_num_vertices_per_convex_hull);
	uint32_t get_max_num_vertices_per_convex_hull() const;

	void set_plane_downsampling(uint32_t in_plane_downsampling);
	uint32_t get_plane_downsampling() const;

	void set_convex_hull_downsampling(uint32_t in_convex_hull_downsampling);
	uint32_t get_convex_hull_downsampling() const;

	void set_normalize_mesh(bool in_normalize_mesh);
	bool get_normalize_mesh() const;

	void set_mode(Mode in_mode);
	Mode get_mode() const;

	void set_convex_hull_approximation(bool in_convex_hull_approximation);
	bool get_convex_hull_approximation() const;

	void set_max_convex_hulls(uint32_t in_max_convex_hulls);
	uint32_t get_max_convex_hulls() const;

	void set_project_hull_vertices(bool in_project_hull_vertices);
	bool get_project_hull_vertices() const;
};

DECLARE_VARIANT_ENUM(MeshConvexDecompositionSettings::Mode);

class ArrayMesh : public Mesh {
	ORBLIT_CLASS(ArrayMesh, Mesh);
	RES_BASE_EXTENSION("mesh");

	PackedStringArray _get_blend_shape_names() const;
	void _set_blend_shape_names(const PackedStringArray &in_names);

	Array _get_surfaces() const;
	void _set_surfaces(const Array &in_data_arg);
	Ref<ArrayMesh> shadow_mesh;

private:
	struct Surface {
		uint64_t format = 0;
		int array_length = 0;
		int index_array_length = 0;
		PrimitiveType primitive = PrimitiveType::PRIMITIVE_MAX;

		String name;
		AABB aabb;
		Ref<Material> material;
		bool is_2d = false;
	};
	Vector<Surface> surfaces;
	mutable RID mesh;
	AABB aabb;
	BlendShapeMode blend_shape_mode = BLEND_SHAPE_MODE_RELATIVE;
	Vector<StringName> blend_shapes;
	AABB custom_aabb;

	_FORCE_INLINE_ void _create_if_empty() const;
	void _recompute_aabb();
	// A new surface entry with what the surface data says about it.
	static Surface _describe(const RenderingSystemTypes::SurfaceData &in_data);
	StringName _numbered_blend_shape_name(const StringName &in_wanted) const;

protected:
	virtual bool _is_generated() const { return false; }

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	virtual void reset_state() override;

	static void register_members();

public:
	void add_surface_from_arrays(PrimitiveType in_primitive, const Array &in_arrays, const TypedArray<Array> &in_blend_shapes = TypedArray<Array>(), const Dictionary &in_lods = Dictionary(), BitField<ArrayFormat> in_flags_arg = 0);

	void add_surface(BitField<ArrayFormat> in_format_arg, PrimitiveType in_primitive, const Vector<uint8_t> &in_array, const Vector<uint8_t> &in_attribute_array, const Vector<uint8_t> &in_skin_array, int in_vertex_count, const Vector<uint8_t> &in_index_array, int in_index_count, const AABB &in_aabb_arg, const Vector<uint8_t> &in_blend_shape_data = Vector<uint8_t>(), const Vector<AABB> &in_bone_aabbs = Vector<AABB>(), const Vector<RenderingSystemTypes::SurfaceData::LOD> &in_lods = Vector<RenderingSystemTypes::SurfaceData::LOD>(), const Vector4 in_uv_scale = Vector4());

	Array surface_get_arrays(int in_surface) const override;
	TypedArray<Array> surface_get_blend_shape_arrays(int in_surface) const override;
	Dictionary surface_get_lods(int in_surface) const override;

	void add_blend_shape(const StringName &in_name_arg);
	int get_blend_shape_count() const override;
	StringName get_blend_shape_name(int in_index) const override;
	void set_blend_shape_name(int in_index, const StringName &in_name_arg) override;
	void clear_blend_shapes();

	void set_blend_shape_mode(BlendShapeMode in_mode);
	BlendShapeMode get_blend_shape_mode() const;

	void surface_update_vertex_region(int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg);
	void surface_update_attribute_region(int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg);
	void surface_update_skin_region(int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg);

	int get_surface_count() const override;

	void surface_remove(int in_surface);
	void clear_surfaces();

	void surface_set_custom_aabb(int in_idx_arg, const AABB &in_aabb_arg); //only recognized by driver

	int surface_get_array_len(int in_idx_arg) const override;
	int surface_get_array_index_len(int in_idx_arg) const override;
	BitField<ArrayFormat> surface_get_format(int in_idx_arg) const override;
	PrimitiveType surface_get_primitive_type(int in_idx_arg) const override;

	virtual void surface_set_material(int in_idx_arg, const Ref<Material> &in_material) override;
	virtual Ref<Material> surface_get_material(int in_idx_arg) const override;

	int surface_find_by_name(const String &in_name_arg) const;
	void surface_set_name(int in_idx_arg, const String &in_name_arg);
	String surface_get_name(int in_idx_arg) const;

	void set_custom_aabb(const AABB &in_custom);
	AABB get_custom_aabb() const;

	AABB get_aabb() const override;
	virtual RID get_rid() const override;

	void regen_normal_maps();

	Error lightmap_unwrap(const Transform3D &in_base_transform = Transform3D(), float in_texel_size = 0.05);
	Error lightmap_unwrap_cached(const Transform3D &in_base_transform, float in_texel_size, const Vector<uint8_t> &in_src_cache, Vector<uint8_t> &out_dst_cache, bool in_generate_cache = true);

	virtual void reload_from_file() override;

	void set_shadow_mesh(const Ref<ArrayMesh> &in_mesh);
	Ref<ArrayMesh> get_shadow_mesh() const;

	ArrayMesh();

	~ArrayMesh();
};

DECLARE_VARIANT_ENUM(Mesh::ArrayType);
DECLARE_VARIANT_BITFIELD(Mesh::ArrayFormat);
DECLARE_VARIANT_ENUM(Mesh::ArrayCustomFormat);
DECLARE_VARIANT_ENUM(Mesh::PrimitiveType);
DECLARE_VARIANT_ENUM(Mesh::BlendShapeMode);

class PlaceholderMesh : public Mesh {
	ORBLIT_CLASS(PlaceholderMesh, Mesh);

	RID rid;
	AABB aabb;

protected:
	static void register_members();

public:
	virtual int get_surface_count() const override { return 0; }
	virtual int surface_get_array_len(int in_idx_arg) const override { return 0; }
	virtual int surface_get_array_index_len(int in_idx_arg) const override { return 0; }
	virtual Array surface_get_arrays(int in_surface) const override { return Array(); }
	virtual TypedArray<Array> surface_get_blend_shape_arrays(int in_surface) const override { return TypedArray<Array>(); }
	virtual Dictionary surface_get_lods(int in_surface) const override { return Dictionary(); }
	virtual BitField<ArrayFormat> surface_get_format(int in_idx_arg) const override { return 0; }
	virtual PrimitiveType surface_get_primitive_type(int in_idx_arg) const override { return PRIMITIVE_TRIANGLES; }
	virtual void surface_set_material(int in_idx_arg, const Ref<Material> &in_material) override {}
	virtual Ref<Material> surface_get_material(int in_idx_arg) const override { return Ref<Material>(); }
	virtual int get_blend_shape_count() const override { return 0; }
	virtual StringName get_blend_shape_name(int in_index) const override { return StringName(); }
	virtual void set_blend_shape_name(int in_index, const StringName &in_name_arg) override {}
	virtual RID get_rid() const override { return rid; }
	virtual AABB get_aabb() const override { return aabb; }
	void set_aabb(const AABB &in_aabb_arg) { aabb = in_aabb_arg; }

	virtual int get_builtin_bind_pose_count() const override { return 0; }
	virtual Transform3D get_builtin_bind_pose(int in_index) const override { return Transform3D(); }

	PlaceholderMesh();
	~PlaceholderMesh();
};
