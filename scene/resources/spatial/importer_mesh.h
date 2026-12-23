/**************************************************************************/
/*  importer_mesh.h                                                       */

#pragma once

#include "core/io/resource.h"
#include "core/variant/typed_array.h"
#include "scene/resources/mesh.h"
#include "scene/resources/navigation_mesh.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/resources/spatial/concave_polygon_shape_spatial.h"
#include "scene/resources/spatial/convex_polygon_shape_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

// The following classes are used by importers instead of ArrayMesh and MeshInstance3D
// so the data is not registered (hence, quality loss), importing happens faster and
// its easier to modify before saving

class ImporterMesh : public Resource {
	ORBLIT_CLASS(ImporterMesh, Resource)

	struct Surface {
		Mesh::PrimitiveType primitive;
		Array arrays;
		struct BlendShape {
			Array arrays;
		};
		Vector<BlendShape> blend_shape_data;
		struct LOD {
			Vector<int> indices;
			float distance = 0.0f;
		};
		Vector<LOD> lods;
		Ref<Material> material;
		String name;
		uint64_t flags = 0;

		Array blend_shape_arrays() const;
		Dictionary lod_dictionary() const;

		struct LODComparator {
			_FORCE_INLINE_ bool operator()(const LOD &l, const LOD &r) const {
				return l.distance < r.distance;
			}
		};
	};
	Vector<Surface> surfaces;
	Vector<String> blend_shapes;
	Mesh::BlendShapeMode blend_shape_mode = Mesh::BLEND_SHAPE_MODE_NORMALIZED;

	Ref<ArrayMesh> mesh;

	Ref<ImporterMesh> shadow_mesh;

	Size2i lightmap_size_hint;

	static void _optimize_surface(Surface &r_surface);
	bool _generate_surface_lods(Surface &r_surface, const PackedInt32Array &in_indices, const LocalVector<Transform3D> &in_bones, float in_min_normal_dot);
	bool _add_shadow_surface(const Surface &in_surface);
	void _append_to_mesh(const Surface &in_surface);

protected:
	void _set_data(const Dictionary &in_data_arg);
	Dictionary _get_data() const;

	void _generate_lods_bind(float in_normal_merge_angle, float in_normal_split_angle, Array in_skin_pose_transform_array);

	static void register_members();

public:
	static Ref<ImporterMesh> merge_importer_meshes(const TypedArray<ImporterMesh> &in_importer_meshes, const TypedArray<Transform3D> &in_relative_transforms, bool in_deduplicate_surfaces = true);

	void add_blend_shape(const String &in_name_arg);
	int get_blend_shape_count() const;
	String get_blend_shape_name(int in_blend_shape) const;

	static String validate_blend_shape_name(const String &in_name_arg);

	void add_surface(Mesh::PrimitiveType in_primitive, const Array &in_arrays, const TypedArray<Array> &in_blend_shapes = TypedArray<Array>(), const Dictionary &in_lods = Dictionary(), const Ref<Material> &in_material = Ref<Material>(), const String &in_surface_name = String(), const uint64_t in_flags_arg = 0);
	int get_surface_count() const;

	void set_blend_shape_mode(Mesh::BlendShapeMode in_blend_shape_mode);
	Mesh::BlendShapeMode get_blend_shape_mode() const;

	Mesh::PrimitiveType get_surface_primitive_type(int in_surface);
	String get_surface_name(int in_surface) const;
	void set_surface_name(int in_surface, const String &in_name_arg);
	Array get_surface_arrays(int in_surface) const;
	Array get_surface_blend_shape_arrays(int in_surface, int in_blend_shape) const;
	int get_surface_lod_count(int in_surface) const;
	Vector<int> get_surface_lod_indices(int in_surface, int in_lod) const;
	float get_surface_lod_size(int in_surface, int in_lod) const;
	Ref<Material> get_surface_material(int in_surface) const;
	uint64_t get_surface_format(int in_surface) const;

	void set_surface_material(int in_surface, const Ref<Material> &in_material);

	void optimize_indices();

	void generate_lods(float in_normal_merge_angle, Array in_skin_pose_transform_array);

	void create_shadow_mesh();
	Ref<ImporterMesh> get_shadow_mesh() const;

	Vector<Face3> get_faces() const;
#ifndef PHYSICS_SPATIAL_DISABLED
	Vector<Ref<Shape3D>> convex_decompose(const Ref<MeshConvexDecompositionSettings> &in_settings) const;
	Ref<ConvexPolygonShape3D> create_convex_shape(bool in_clean = true, bool in_simplify = false) const;
	Ref<ConcavePolygonShape3D> create_trimesh_shape() const;
#endif // PHYSICS_SPATIAL_DISABLED
	Ref<NavigationMesh> create_navigation_mesh();
	Error lightmap_unwrap_cached(const Transform3D &in_base_transform, float in_texel_size, const Vector<uint8_t> &in_src_cache, Vector<uint8_t> &out_dst_cache);

	void set_lightmap_size_hint(const Size2i &in_size_arg);
	Size2i get_lightmap_size_hint() const;

	bool has_mesh() const;
	Ref<ArrayMesh> get_mesh(const Ref<ArrayMesh> &in_base = Ref<ArrayMesh>());
	static Ref<ImporterMesh> from_mesh(const Ref<Mesh> &in_mesh);
	void clear();
};
