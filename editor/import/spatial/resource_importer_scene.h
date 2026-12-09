/**************************************************************************/
/*  resource_importer_scene.h                                             */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/local_vector.h"
#include "core/error/error_macros.h"
#include "core/io/resource_importer.h"
#include "core/variant/dictionary.h"
#include "scene/resources/animation.h"
#include "scene/resources/mesh.h"
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/spatial/capsule_shape_spatial.h"
#include "scene/resources/spatial/cylinder_shape_spatial.h"
#include "scene/resources/spatial/importer_mesh.h"
#include "scene/resources/spatial/sphere_shape_spatial.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"

class AnimationPlayer;
class ImporterMesh;
class Material;

class EditorSceneFormatImporter : public RefCounted {
	ORBLIT_CLASS(EditorSceneFormatImporter, RefCounted);

	List<ResourceImporter::ImportOption> *current_option_list = nullptr;

protected:
	static void register_members();

	Entity *import_scene_wrapper(const String &in_path, uint32_t in_flags_arg, const Dictionary &in_options);
	Ref<Animation> import_animation_wrapper(const String &in_path, uint32_t in_flags_arg, const Dictionary &in_options);

	ORBLIT_VIRTUAL0RC_REQUIRED(Vector<String>, _get_extensions)
	ORBLIT_VIRTUAL3R_REQUIRED(Object *, _import_scene, String, uint32_t, Dictionary)
	ORBLIT_VIRTUAL1(_get_import_options, String)
	ORBLIT_VIRTUAL3RC(Variant, _get_option_visibility, String, bool, String)

public:
	enum ImportFlags {
		IMPORT_SCENE = 1,
		IMPORT_ANIMATION = 2,
		IMPORT_FAIL_ON_MISSING_DEPENDENCIES = 4,
		IMPORT_GENERATE_TANGENT_ARRAYS = 8,
		IMPORT_USE_NAMED_SKIN_BINDS = 16,
		IMPORT_DISCARD_MESHES_AND_MATERIALS = 32, //used for optimizing animation import
		IMPORT_FORCE_DISABLE_MESH_COMPRESSION = 64,
	};

	void add_import_option(const String &in_name_arg, const Variant &in_default_value);
	void add_import_option_advanced(Variant::Type in_type_arg, const String &in_name_arg, const Variant &in_default_value, PropertyHint in_hint = PROPERTY_HINT_NONE, const String &in_hint_string = String(), int in_usage_flags = PROPERTY_USAGE_DEFAULT);
	virtual void get_extensions(List<String> *out_extensions) const;
	virtual Entity *import_scene(const String &in_path, uint32_t in_flags_arg, const HashMap<StringName, Variant> &in_options, List<String> *out_missing_deps, Error *out_err = nullptr);
	virtual void get_import_options(const String &in_path, List<ResourceImporter::ImportOption> *out_options);
	virtual Variant get_option_visibility(const String &in_path, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options);
	virtual void handle_compatibility_options(HashMap<StringName, Variant> &in_import_params) const {}
};

DECLARE_VARIANT_BITFIELD(EditorSceneFormatImporter::ImportFlags)

class EditorScenePostImport : public RefCounted {
	ORBLIT_CLASS(EditorScenePostImport, RefCounted);

	String source_file;

protected:
	static void register_members();

	ORBLIT_VIRTUAL1R(Object *, _post_import, Entity *)

public:
	String get_source_file() const;
	virtual Entity *post_import(Entity *in_scene_arg);
	virtual void init(const String &in_source_file);
};

class EditorScenePostImportPlugin : public RefCounted {
	ORBLIT_CLASS(EditorScenePostImportPlugin, RefCounted);

public:
	enum InternalImportCategory {
		INTERNAL_IMPORT_CATEGORY_NODE,
		INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE,
		INTERNAL_IMPORT_CATEGORY_MESH,
		INTERNAL_IMPORT_CATEGORY_MATERIAL,
		INTERNAL_IMPORT_CATEGORY_ANIMATION,
		INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE,
		INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE,
		INTERNAL_IMPORT_CATEGORY_MAX
	};

private:
	mutable const HashMap<StringName, Variant> *current_options = nullptr;
	mutable const Dictionary *current_options_dict = nullptr;
	List<ResourceImporter::ImportOption> *current_option_list = nullptr;

protected:
	ORBLIT_VIRTUAL1(_get_internal_import_options, int)
	ORBLIT_VIRTUAL3RC(Variant, _get_internal_option_visibility, int, bool, String)
	ORBLIT_VIRTUAL2RC(Variant, _get_internal_option_update_view_required, int, String)
	ORBLIT_VIRTUAL4(_internal_process, int, Entity *, Entity *, Ref<Resource>)
	ORBLIT_VIRTUAL1(_get_import_options, String)
	ORBLIT_VIRTUAL3RC(Variant, _get_option_visibility, String, bool, String)
	ORBLIT_VIRTUAL1(_pre_process, Entity *)
	ORBLIT_VIRTUAL1(_post_process, Entity *)

	static void register_members();

public:
	Variant get_option_value(const StringName &in_name_arg) const;
	void add_import_option(const String &in_name_arg, const Variant &in_default_value);
	void add_import_option_advanced(Variant::Type in_type_arg, const String &in_name_arg, const Variant &in_default_value, PropertyHint in_hint = PROPERTY_HINT_NONE, const String &in_hint_string = String(), int in_usage_flags = PROPERTY_USAGE_DEFAULT);

	virtual void get_internal_import_options(InternalImportCategory in_category, List<ResourceImporter::ImportOption> *out_options);
	virtual Variant get_internal_option_visibility(InternalImportCategory in_category, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options) const;
	virtual Variant get_internal_option_update_view_required(InternalImportCategory in_category, const String &in_option, const HashMap<StringName, Variant> &in_options) const;

	virtual void internal_process(InternalImportCategory in_category, Entity *in_base_scene, Entity *in_node_arg, Ref<Resource> in_resource, const Dictionary &in_options);

	virtual void get_import_options(const String &in_path, List<ResourceImporter::ImportOption> *out_options);
	virtual Variant get_option_visibility(const String &in_path, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options) const;

	virtual void pre_process(Entity *in_scene_arg, const HashMap<StringName, Variant> &in_options);
	virtual void post_process(Entity *in_scene_arg, const HashMap<StringName, Variant> &in_options);
};

DECLARE_VARIANT_ENUM(EditorScenePostImportPlugin::InternalImportCategory)

class ResourceImporterScene : public ResourceImporter {
	ORBLIT_CLASS(ResourceImporterScene, ResourceImporter);

public:
	struct MeshJob final {
		Ref<ImporterMesh> mesh;
		Array skin_pose_transforms;
		String save_to_file;
		float normal_merge_angle = 20.0f;
		bool generate_lods = false;
		bool create_shadow_mesh = false;
	};

	// LODs, the shadow mesh and index order read and write only their own mesh, so meshes run on the worker pool.
	// Index order writes into the surface arrays, so jobs run one at a time when two meshes share an array.
	static void process_mesh_jobs(LocalVector<MeshJob> &in_jobs);
	[[nodiscard]] static bool jobs_share_arrays(const LocalVector<MeshJob> &in_jobs);

private:
	static Vector<Ref<EditorSceneFormatImporter>> scene_importers;
	static Vector<Ref<EditorScenePostImportPlugin>> post_importer_plugins;

	enum LightBakeMode {
		LIGHT_BAKE_DISABLED,
		LIGHT_BAKE_STATIC,
		LIGHT_BAKE_STATIC_LIGHTMAPS,
		LIGHT_BAKE_DYNAMIC,
	};

	enum MeshPhysicsMode {
		MESH_PHYSICS_DISABLED,
		MESH_PHYSICS_MESH_AND_STATIC_COLLIDER,
		MESH_PHYSICS_RIGID_BODY_AND_MESH,
		MESH_PHYSICS_STATIC_COLLIDER_ONLY,
		MESH_PHYSICS_AREA_ONLY,
	};

	enum NavMeshMode {
		NAVMESH_DISABLED,
		NAVMESH_MESH_AND_NAVMESH,
		NAVMESH_NAVMESH_ONLY,
	};

	enum OccluderMode {
		OCCLUDER_DISABLED,
		OCCLUDER_MESH_AND_OCCLUDER,
		OCCLUDER_OCCLUDER_ONLY,
	};

	enum MeshOverride {
		MESH_OVERRIDE_DEFAULT,
		MESH_OVERRIDE_ENABLE,
		MESH_OVERRIDE_DISABLE,
	};

	enum BodyType {
		BODY_TYPE_STATIC,
		BODY_TYPE_DYNAMIC,
		BODY_TYPE_AREA
	};

	enum ShapeType {
		SHAPE_TYPE_DECOMPOSE_CONVEX,
		SHAPE_TYPE_SIMPLE_CONVEX,
		SHAPE_TYPE_TRIMESH,
		SHAPE_TYPE_BOX,
		SHAPE_TYPE_SPHERE,
		SHAPE_TYPE_CYLINDER,
		SHAPE_TYPE_CAPSULE,
		SHAPE_TYPE_AUTOMATIC,
	};

	static Error _check_resource_save_paths(ResourceUID::ID in_source_id, const String &in_hash_suffix, const Dictionary &in_data_arg);
	Array _get_skinned_pose_transforms(ImporterMeshInstance3D *in_src_mesh_node);
	void _replace_owner(Entity *in_node_arg, Entity *in_scene_arg, Entity *in_new_owner);
	struct MeshGenerateOptions final {
		Dictionary mesh_data;
		Vector<uint8_t> src_lightmap_cache;
		LightBakeMode light_bake_mode = LIGHT_BAKE_DISABLED;
		float lightmap_texel_size = 0.2f;
		bool generate_lods = false;
		bool create_shadow_meshes = false;
	};
	struct MeshJobs final {
		LocalVector<MeshJob> list;
		// A shared mesh gets one job, from the first node that holds it.
		HashSet<const ImporterMesh *> meshes;
		Vector<Vector<uint8_t>> lightmap_caches;
	};
	static void _process_mesh_job(void *in_jobs, uint32_t in_index);
	static void _apply_mesh_override(const Dictionary &in_mesh_settings, const String &in_key, bool &out_value_arg);
	void _collect_mesh_jobs(Entity *in_node_arg, const MeshGenerateOptions &in_options, MeshJobs &out_jobs);
	void _apply_mesh_settings(ImporterMeshInstance3D *in_node_arg, Dictionary &out_mesh_settings, MeshJob &out_job, bool &out_bake_lightmaps);
	void _add_mesh_job(ImporterMeshInstance3D *in_node_arg, const MeshGenerateOptions &in_options, MeshJobs &out_jobs);
	static void _unwrap_lightmap(ImporterMeshInstance3D *in_node_arg, const MeshGenerateOptions &in_options, Vector<Vector<uint8_t>> &out_lightmap_caches);
	static void _save_meshes(const LocalVector<MeshJob> &in_jobs);
	Entity *_generate_meshes(Entity *in_node_arg, LightBakeMode in_light_bake_mode);
	void _add_shapes(Entity *in_node_arg, const Vector<Ref<Shape3D>> &in_shapes);
	void _copy_meta(Object *in_src_object, Object *in_dst_object);
	Entity *_replace_node_with_type_and_script(Entity *in_node_arg, String in_node_type, Ref<Script> in_script);

	enum AnimationImportTracks {
		ANIMATION_IMPORT_TRACKS_IF_PRESENT,
		ANIMATION_IMPORT_TRACKS_IF_PRESENT_FOR_ALL,
		ANIMATION_IMPORT_TRACKS_NEVER,
	};
	enum TrackChannel {
		TRACK_CHANNEL_POSITION,
		TRACK_CHANNEL_ROTATION,
		TRACK_CHANNEL_SCALE,
		TRACK_CHANNEL_BLEND_SHAPE,
		TRACK_CHANNEL_MAX
	};

	void _optimize_track_usage(AnimationPlayer *in_player, AnimationImportTracks *in_track_actions);

	String _scene_import_type = "Prefab";

public:
	static const String material_extension[3];

	static void add_post_importer_plugin(const Ref<EditorScenePostImportPlugin> &in_plugin, bool in_first_priority = false);
	static void remove_post_importer_plugin(const Ref<EditorScenePostImportPlugin> &in_plugin);

	const Vector<Ref<EditorSceneFormatImporter>> &get_scene_importers() const { return scene_importers; }
	static void add_scene_importer(Ref<EditorSceneFormatImporter> in_importer, bool in_first_priority = false);
	static void remove_scene_importer(Ref<EditorSceneFormatImporter> in_importer);
	static void get_scene_importer_extensions(List<String> *in_extensions);

	static void clean_up_importer_plugins();

	String get_scene_import_type() const { return _scene_import_type; }
	void set_scene_import_type(const String &in_type_arg) { _scene_import_type = in_type_arg; }

	virtual String get_importer_name() const override;
	virtual String get_visible_name() const override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual String get_save_extension() const override;
	virtual String get_resource_type() const override;
	virtual int get_format_version() const override;

	virtual int get_preset_count() const override;
	virtual String get_preset_name(int in_idx_arg) const override;

	enum InternalImportCategory {
		INTERNAL_IMPORT_CATEGORY_NODE = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_NODE,
		INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE,
		INTERNAL_IMPORT_CATEGORY_MESH = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_MESH,
		INTERNAL_IMPORT_CATEGORY_MATERIAL = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_MATERIAL,
		INTERNAL_IMPORT_CATEGORY_ANIMATION = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_ANIMATION,
		INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE,
		INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE,
		INTERNAL_IMPORT_CATEGORY_MAX = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_MAX
	};

	void get_internal_import_options(InternalImportCategory in_category, List<ImportOption> *out_options) const;
	bool get_internal_option_visibility(InternalImportCategory in_category, const String &in_option, const HashMap<StringName, Variant> &in_options) const;
	bool get_internal_option_update_view_required(InternalImportCategory in_category, const String &in_option, const HashMap<StringName, Variant> &in_options) const;

	virtual void get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset = 0) const override;
	virtual bool get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const override;
	virtual void handle_compatibility_options(HashMap<StringName, Variant> &in_import_params) const override;
	// Import scenes *after* everything else (such as textures).
	virtual int get_import_order() const override { return ResourceImporter::IMPORT_ORDER_SCENE; }

	void _pre_fix_global(Entity *in_scene_arg, const HashMap<StringName, Variant> &in_options) const;
	Entity *_pre_fix_node(Entity *in_node_arg, Entity *in_root, HashMap<Ref<ImporterMesh>, Vector<Ref<Shape3D>>> &out_collision_map, Pair<PackedVector3Array, PackedInt32Array> *out_occluder_arrays, List<Pair<EntityPath, Entity *>> &out_node_renames, const HashMap<StringName, Variant> &in_options);
	Entity *_pre_fix_animations(Entity *in_node_arg, Entity *in_root, const Dictionary &in_node_data, const Dictionary &in_animation_data, float in_animation_fps);
	Entity *_post_fix_node(Entity *in_node_arg, Entity *in_root, HashMap<Ref<ImporterMesh>, Vector<Ref<Shape3D>>> &collision_map, Pair<PackedVector3Array, PackedInt32Array> &out_occluder_arrays, HashSet<Ref<ImporterMesh>> &out_scanned_meshes, const Dictionary &in_node_data, const Dictionary &in_material_data, const Dictionary &in_animation_data, float in_animation_fps, float in_applied_root_scale, const String &in_source_file, const HashMap<StringName, Variant> &in_options);
	Entity *_post_fix_animations(Entity *in_node_arg, Entity *in_root, const Dictionary &in_node_data, const Dictionary &in_animation_data, float in_animation_fps, bool in_remove_immutable_tracks);

	Ref<Animation> _save_animation_to_file(Ref<Animation> anim, bool in_save_to_file, const String &in_save_to_path, bool in_keep_custom_tracks);
	void _create_slices(AnimationPlayer *ap, Ref<Animation> anim, const Array &in_clips, bool in_bake_all);
	void _optimize_animations(AnimationPlayer *anim, float in_max_vel_error, float in_max_ang_error, int in_prc_error);
	void _compress_animations(AnimationPlayer *anim, int in_page_size_kb);

	Error _save_scene_as_mesh_library(const String &in_source_file, const String &in_save_path, Entity *in_orblit_scene, const HashMap<StringName, Variant> &in_options, int in_flags_arg);
	Error _save_scene_as_single_mesh(const String &in_source_file, const String &in_save_path, Entity *in_orblit_scene, const HashMap<StringName, Variant> &in_options, int in_flags_arg);

	Entity *pre_import(const String &in_source_file, const HashMap<StringName, Variant> &in_options);
	virtual Error import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files = nullptr, Variant *out_metadata = nullptr) override;

	virtual bool has_advanced_options() const override;
	virtual void show_advanced_options(const String &in_path) override;

	ResourceImporterScene(const String &in_scene_import_type = "Prefab");

	template <typename M>
	static Vector<Ref<Shape3D>> get_collision_shapes(const Ref<ImporterMesh> &in_mesh, const M &in_options, float in_applied_root_scale);

	template <typename M>
	static Transform3D get_collision_shapes_transform(const M &in_options);
};

template <typename M>
Vector<Ref<Shape3D>> ResourceImporterScene::get_collision_shapes(const Ref<ImporterMesh> &in_mesh, const M &in_options, float in_applied_root_scale) {
	RETURN_VALUE_IF(in_mesh.is_null(), Vector<Ref<Shape3D>>());

	ShapeType generate_shape_type = SHAPE_TYPE_AUTOMATIC;
	if (in_options.has(CACHED_NAME("physics/shape_type"))) {
		generate_shape_type = (ShapeType)in_options[CACHED_NAME("physics/shape_type")].operator int();
	}

	if (generate_shape_type == SHAPE_TYPE_AUTOMATIC) {
		BodyType body_type = BODY_TYPE_STATIC;
		if (in_options.has(CACHED_NAME("physics/body_type"))) {
			body_type = (BodyType)in_options[CACHED_NAME("physics/body_type")].operator int();
		}

		generate_shape_type = body_type == BODY_TYPE_DYNAMIC ? SHAPE_TYPE_DECOMPOSE_CONVEX : SHAPE_TYPE_TRIMESH;
	}

	if (generate_shape_type == SHAPE_TYPE_DECOMPOSE_CONVEX) {
		Ref<MeshConvexDecompositionSettings> decomposition_settings = Ref<MeshConvexDecompositionSettings>();
		decomposition_settings.instantiate();
		bool advanced = false;
		if (in_options.has(CACHED_NAME("decomposition/advanced"))) {
			advanced = in_options[CACHED_NAME("decomposition/advanced")];
		}

		if (advanced) {
			if (in_options.has(CACHED_NAME("decomposition/max_concavity"))) {
				decomposition_settings->set_max_concavity(in_options[CACHED_NAME("decomposition/max_concavity")]);
			}

			if (in_options.has(CACHED_NAME("decomposition/symmetry_planes_clipping_bias"))) {
				decomposition_settings->set_symmetry_planes_clipping_bias(in_options[CACHED_NAME("decomposition/symmetry_planes_clipping_bias")]);
			}

			if (in_options.has(CACHED_NAME("decomposition/revolution_axes_clipping_bias"))) {
				decomposition_settings->set_revolution_axes_clipping_bias(in_options[CACHED_NAME("decomposition/revolution_axes_clipping_bias")]);
			}

			if (in_options.has(CACHED_NAME("decomposition/min_volume_per_convex_hull"))) {
				decomposition_settings->set_min_volume_per_convex_hull(in_options[CACHED_NAME("decomposition/min_volume_per_convex_hull")]);
			}

			if (in_options.has(CACHED_NAME("decomposition/resolution"))) {
				decomposition_settings->set_resolution(in_options[CACHED_NAME("decomposition/resolution")]);
			}

			if (in_options.has(CACHED_NAME("decomposition/max_num_vertices_per_convex_hull"))) {
				decomposition_settings->set_max_num_vertices_per_convex_hull(in_options[CACHED_NAME("decomposition/max_num_vertices_per_convex_hull")]);
			}

			if (in_options.has(CACHED_NAME("decomposition/plane_downsampling"))) {
				decomposition_settings->set_plane_downsampling(in_options[CACHED_NAME("decomposition/plane_downsampling")]);
			}

			if (in_options.has(CACHED_NAME("decomposition/convexhull_downsampling"))) {
				decomposition_settings->set_convex_hull_downsampling(in_options[CACHED_NAME("decomposition/convexhull_downsampling")]);
			}

			if (in_options.has(CACHED_NAME("decomposition/normalize_mesh"))) {
				decomposition_settings->set_normalize_mesh(in_options[CACHED_NAME("decomposition/normalize_mesh")]);
			}

			if (in_options.has(CACHED_NAME("decomposition/mode"))) {
				decomposition_settings->set_mode((MeshConvexDecompositionSettings::Mode)in_options[CACHED_NAME("decomposition/mode")].operator int());
			}

			if (in_options.has(CACHED_NAME("decomposition/convexhull_approximation"))) {
				decomposition_settings->set_convex_hull_approximation(in_options[CACHED_NAME("decomposition/convexhull_approximation")]);
			}

			if (in_options.has(CACHED_NAME("decomposition/max_convex_hulls"))) {
				decomposition_settings->set_max_convex_hulls(MAX(1, (int)in_options[CACHED_NAME("decomposition/max_convex_hulls")]));
			}

			if (in_options.has(CACHED_NAME("decomposition/project_hull_vertices"))) {
				decomposition_settings->set_project_hull_vertices(in_options[CACHED_NAME("decomposition/project_hull_vertices")]);
			}
		} else {
			int precision_level = 5;
			if (in_options.has(CACHED_NAME("decomposition/precision"))) {
				precision_level = in_options[CACHED_NAME("decomposition/precision")];
			}

			const real_t precision = real_t(precision_level - 1) / 9.0;

			decomposition_settings->set_max_concavity(Math::lerp(real_t(1.0), real_t(0.001), precision));
			decomposition_settings->set_min_volume_per_convex_hull(Math::lerp(real_t(0.01), real_t(0.0001), precision));
			decomposition_settings->set_resolution(Math::lerp(10'000, 100'000, precision));
			decomposition_settings->set_max_num_vertices_per_convex_hull(Math::lerp(32, 64, precision));
			decomposition_settings->set_plane_downsampling(Math::lerp(3, 16, precision));
			decomposition_settings->set_convex_hull_downsampling(Math::lerp(3, 16, precision));
			decomposition_settings->set_max_convex_hulls(Math::lerp(1, 32, precision));
		}

		return in_mesh->convex_decompose(decomposition_settings);
	} else if (generate_shape_type == SHAPE_TYPE_SIMPLE_CONVEX) {
		Vector<Ref<Shape3D>> shapes;
		shapes.push_back(in_mesh->create_convex_shape(true, /*Passing false, otherwise VHACD will be used to simplify (Decompose) the Mesh.*/ false));
		return shapes;
	} else if (generate_shape_type == SHAPE_TYPE_TRIMESH) {
		Vector<Ref<Shape3D>> shapes;
		shapes.push_back(in_mesh->create_trimesh_shape());
		return shapes;
	} else if (generate_shape_type == SHAPE_TYPE_BOX) {
		Ref<BoxShape3D> box;
		box.instantiate();
		if (in_options.has(CACHED_NAME("primitive/size"))) {
			box->set_size(in_options[CACHED_NAME("primitive/size")].operator Vector3() * in_applied_root_scale);
		} else {
			box->set_size(Vector3(2, 2, 2) * in_applied_root_scale);
		}

		Vector<Ref<Shape3D>> shapes;
		shapes.push_back(box);
		return shapes;

	} else if (generate_shape_type == SHAPE_TYPE_SPHERE) {
		Ref<SphereShape3D> sphere;
		sphere.instantiate();
		if (in_options.has(CACHED_NAME("primitive/radius"))) {
			sphere->set_radius(in_options[CACHED_NAME("primitive/radius")].operator float() * in_applied_root_scale);
		} else {
			sphere->set_radius(1.0f * in_applied_root_scale);
		}

		Vector<Ref<Shape3D>> shapes;
		shapes.push_back(sphere);
		return shapes;
	} else if (generate_shape_type == SHAPE_TYPE_CYLINDER) {
		Ref<CylinderShape3D> cylinder;
		cylinder.instantiate();
		if (in_options.has(CACHED_NAME("primitive/height"))) {
			cylinder->set_height(in_options[CACHED_NAME("primitive/height")].operator float() * in_applied_root_scale);
		} else {
			cylinder->set_height(1.0f * in_applied_root_scale);
		}
		if (in_options.has(CACHED_NAME("primitive/radius"))) {
			cylinder->set_radius(in_options[CACHED_NAME("primitive/radius")].operator float() * in_applied_root_scale);
		} else {
			cylinder->set_radius(1.0f * in_applied_root_scale);
		}

		Vector<Ref<Shape3D>> shapes;
		shapes.push_back(cylinder);
		return shapes;
	} else if (generate_shape_type == SHAPE_TYPE_CAPSULE) {
		Ref<CapsuleShape3D> capsule;
		capsule.instantiate();
		if (in_options.has(CACHED_NAME("primitive/height"))) {
			capsule->set_height(in_options[CACHED_NAME("primitive/height")].operator float() * in_applied_root_scale);
		} else {
			capsule->set_height(1.0f * in_applied_root_scale);
		}
		if (in_options.has(CACHED_NAME("primitive/radius"))) {
			capsule->set_radius(in_options[CACHED_NAME("primitive/radius")].operator float() * in_applied_root_scale);
		} else {
			capsule->set_radius(1.0f * in_applied_root_scale);
		}

		Vector<Ref<Shape3D>> shapes;
		shapes.push_back(capsule);
		return shapes;
	}
	return Vector<Ref<Shape3D>>();
}

template <typename M>
Transform3D ResourceImporterScene::get_collision_shapes_transform(const M &in_options) {
	Transform3D transform;

	ShapeType generate_shape_type = SHAPE_TYPE_AUTOMATIC;
	if (in_options.has(CACHED_NAME("physics/shape_type"))) {
		generate_shape_type = (ShapeType)in_options[CACHED_NAME("physics/shape_type")].operator int();
	}

	if (generate_shape_type == SHAPE_TYPE_AUTOMATIC) {
		BodyType body_type = BODY_TYPE_STATIC;
		if (in_options.has(CACHED_NAME("physics/body_type"))) {
			body_type = (BodyType)in_options[CACHED_NAME("physics/body_type")].operator int();
		}

		generate_shape_type = body_type == BODY_TYPE_DYNAMIC ? SHAPE_TYPE_DECOMPOSE_CONVEX : SHAPE_TYPE_TRIMESH;
	}

	if (generate_shape_type == SHAPE_TYPE_BOX ||
			generate_shape_type == SHAPE_TYPE_SPHERE ||
			generate_shape_type == SHAPE_TYPE_CYLINDER ||
			generate_shape_type == SHAPE_TYPE_CAPSULE) {
		if (in_options.has(CACHED_NAME("primitive/position"))) {
			transform.origin = in_options[CACHED_NAME("primitive/position")];
		}

		if (in_options.has(CACHED_NAME("primitive/rotation"))) {
			transform.basis = Basis::from_euler(in_options[CACHED_NAME("primitive/rotation")].operator Vector3() * (Math::PI / 180.0));
		}
	}
	return transform;
}
