/**************************************************************************/
/*  resource_importer_scene.h                                             */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/local_vector.h"
#include "core/io/resource_importer.h"
#include "core/variant/dictionary.h"
#include "editor/import/spatial/resource_importer_scene_rules.h"
#include "scene/resources/animation.h"
#include "scene/resources/mesh.h"
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/spatial/capsule_shape_spatial.h"
#include "scene/resources/spatial/cylinder_shape_spatial.h"
#include "scene/resources/spatial/importer_mesh.h"
#include "scene/resources/spatial/sphere_shape_spatial.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"

class Skeleton3D;
class Material;
class MeshInstance3D;
class ImporterMesh;
class AnimationPlayer;

class EditorSceneFormatImporter : public RefCounted {
	ORBLIT_CLASS(EditorSceneFormatImporter, RefCounted);

	List<ResourceImporter::ImportOption> *current_option_list = nullptr;

public:
	enum ImportFlags {
		IMPORT_FORCE_DISABLE_MESH_COMPRESSION = 64,
		IMPORT_DISCARD_MESHES_AND_MATERIALS = 32, // Used to keep animation import fast.
		IMPORT_USE_NAMED_SKIN_BINDS = 16,
		IMPORT_GENERATE_TANGENT_ARRAYS = 8,
		IMPORT_FAIL_ON_MISSING_DEPENDENCIES = 4,
		IMPORT_ANIMATION = 2,
		IMPORT_SCENE = 1,
	};

	virtual void get_extensions(List<String> *out_extensions) const;
	virtual Entity *import_scene(const String &in_path, uint32_t in_flags_arg, const HashMap<StringName, Variant> &in_options, List<String> *out_missing_deps, Error *out_err = nullptr);
	virtual void get_import_options(const String &in_path, List<ResourceImporter::ImportOption> *out_options);
	virtual Variant get_option_visibility(const String &in_path, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options);
	virtual void handle_compatibility_options(HashMap<StringName, Variant> &in_import_params) const {}

	void add_import_option(const String &in_name_arg, const Variant &in_default_value);
	void add_import_option_advanced(Variant::Type in_type_arg, const String &in_name_arg, const Variant &in_default_value, PropertyHint in_hint = PROPERTY_HINT_NONE, const String &in_hint_string = String(), int in_usage_flags = PROPERTY_USAGE_DEFAULT);

protected:
	static void register_members();

	ORBLIT_VIRTUAL3RC(Variant, _get_option_visibility, String, bool, String)
	ORBLIT_VIRTUAL1(_get_import_options, String)
	ORBLIT_VIRTUAL3R_REQUIRED(Object *, _import_scene, String, uint32_t, Dictionary)
	ORBLIT_VIRTUAL0RC_REQUIRED(Vector<String>, _get_extensions)
};

DECLARE_VARIANT_BITFIELD(EditorSceneFormatImporter::ImportFlags)

class EditorScenePostImport : public RefCounted {
	ORBLIT_CLASS(EditorScenePostImport, RefCounted);

	String source_file;

public:
	virtual void init(const String &in_source_file);
	virtual Entity *post_import(Entity *in_scene_arg);
	String get_source_file() const;

protected:
	static void register_members();

	ORBLIT_VIRTUAL1R(Object *, _post_import, Entity *)
};

class EditorScenePostImportPlugin : public RefCounted {
	ORBLIT_CLASS(EditorScenePostImportPlugin, RefCounted);

public:
	enum InternalImportCategory {
		INTERNAL_IMPORT_CATEGORY_ANIMATION = 4,
		INTERNAL_IMPORT_CATEGORY_NODE = 0,
		INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE = 6,
		INTERNAL_IMPORT_CATEGORY_MESH = 2,
		INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE = 5,
		INTERNAL_IMPORT_CATEGORY_MATERIAL = 3,
		INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE = 1,
		INTERNAL_IMPORT_CATEGORY_MAX = 7,
	};

private:
	List<ResourceImporter::ImportOption> *current_option_list = nullptr;
	mutable const Dictionary *current_options_dict = nullptr;
	mutable const HashMap<StringName, Variant> *current_options = nullptr;

public:
	Variant get_option_value(const StringName &in_name_arg) const;
	void add_import_option(const String &in_name_arg, const Variant &in_default_value);
	void add_import_option_advanced(Variant::Type in_type_arg, const String &in_name_arg, const Variant &in_default_value, PropertyHint in_hint = PROPERTY_HINT_NONE, const String &in_hint_string = String(), int in_usage_flags = PROPERTY_USAGE_DEFAULT);

	virtual void get_import_options(const String &in_path, List<ResourceImporter::ImportOption> *out_options);
	virtual Variant get_option_visibility(const String &in_path, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options) const;

	virtual void get_internal_import_options(InternalImportCategory in_category, List<ResourceImporter::ImportOption> *out_options);
	virtual Variant get_internal_option_visibility(InternalImportCategory in_category, const String &in_scene_import_type, const String &in_option, const HashMap<StringName, Variant> &in_options) const;
	virtual Variant get_internal_option_update_view_required(InternalImportCategory in_category, const String &in_option, const HashMap<StringName, Variant> &in_options) const;

	virtual void internal_process(InternalImportCategory in_category, Entity *in_base_scene, Entity *in_node_arg, Ref<Resource> in_resource, const Dictionary &in_options);
	virtual void pre_process(Entity *in_scene_arg, const HashMap<StringName, Variant> &in_options);
	virtual void post_process(Entity *in_scene_arg, const HashMap<StringName, Variant> &in_options);

protected:
	static void register_members();

	ORBLIT_VIRTUAL1(_post_process, Entity *)
	ORBLIT_VIRTUAL1(_pre_process, Entity *)
	ORBLIT_VIRTUAL3RC(Variant, _get_option_visibility, String, bool, String)
	ORBLIT_VIRTUAL1(_get_import_options, String)
	ORBLIT_VIRTUAL4(_internal_process, int, Entity *, Entity *, Ref<Resource>)
	ORBLIT_VIRTUAL2RC(Variant, _get_internal_option_update_view_required, int, String)
	ORBLIT_VIRTUAL3RC(Variant, _get_internal_option_visibility, int, bool, String)
	ORBLIT_VIRTUAL1(_get_internal_import_options, int)
};

DECLARE_VARIANT_ENUM(EditorScenePostImportPlugin::InternalImportCategory)

class ResourceImporterScene : public ResourceImporter {
	ORBLIT_CLASS(ResourceImporterScene, ResourceImporter);

public:
	// One mesh to prepare for saving. The jobs are run by process_mesh_jobs().
	struct MeshJob final {
		Ref<ImporterMesh> mesh;
		Array skin_pose_transforms;
		String save_to_file;
		float normal_merge_angle = 20.0f;
		bool generate_lods = false;
		bool create_shadow_mesh = false;
	};

	enum InternalImportCategory {
		INTERNAL_IMPORT_CATEGORY_MATERIAL = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_MATERIAL,
		INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_SKELETON_3D_NODE,
		INTERNAL_IMPORT_CATEGORY_NODE = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_NODE,
		INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_ANIMATION_NODE,
		INTERNAL_IMPORT_CATEGORY_MESH = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_MESH,
		INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_MESH_3D_NODE,
		INTERNAL_IMPORT_CATEGORY_ANIMATION = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_ANIMATION,
		INTERNAL_IMPORT_CATEGORY_MAX = EditorScenePostImportPlugin::INTERNAL_IMPORT_CATEGORY_MAX,
	};

	static const String material_extension[3];

	ResourceImporterScene(const String &in_scene_import_type = "Prefab");

	// Meshes only touch their own data, so the LODs, shadow meshes and index order are made on the
	// worker pool. Index order writes into the surface arrays, so a shared array makes the jobs run in turn.
	static void process_mesh_jobs(LocalVector<MeshJob> &in_jobs);
	[[nodiscard]] static bool jobs_share_arrays(const LocalVector<MeshJob> &in_jobs);

	static void add_scene_importer(Ref<EditorSceneFormatImporter> in_importer, bool in_first_priority = false);
	static void remove_scene_importer(Ref<EditorSceneFormatImporter> in_importer);
	static void get_scene_importer_extensions(List<String> *in_extensions);
	const Vector<Ref<EditorSceneFormatImporter>> &get_scene_importers() const { return scene_importers; }

	static void add_post_importer_plugin(const Ref<EditorScenePostImportPlugin> &in_plugin, bool in_first_priority = false);
	static void remove_post_importer_plugin(const Ref<EditorScenePostImportPlugin> &in_plugin);
	static void clean_up_importer_plugins();

	String get_scene_import_type() const { return _scene_import_type; }
	void set_scene_import_type(const String &in_type_arg) { _scene_import_type = in_type_arg; }

	virtual int get_preset_count() const override;
	virtual String get_preset_name(int in_idx_arg) const override;
	virtual int get_format_version() const override;
	virtual String get_resource_type() const override;
	virtual String get_save_extension() const override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual String get_visible_name() const override;
	virtual String get_importer_name() const override;

	// Scenes are imported after everything else, such as textures.
	virtual int get_import_order() const override { return ResourceImporter::IMPORT_ORDER_SCENE; }
	virtual bool has_advanced_options() const override;
	virtual void show_advanced_options(const String &in_path) override;

	virtual void get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset = 0) const override;
	virtual bool get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const override;
	virtual void handle_compatibility_options(HashMap<StringName, Variant> &in_import_params) const override;

	void get_internal_import_options(InternalImportCategory in_category, List<ImportOption> *out_options) const;
	bool get_internal_option_visibility(InternalImportCategory in_category, const String &in_option, const HashMap<StringName, Variant> &in_options) const;
	bool get_internal_option_update_view_required(InternalImportCategory in_category, const String &in_option, const HashMap<StringName, Variant> &in_options) const;

	Entity *pre_import(const String &in_source_file, const HashMap<StringName, Variant> &in_options);
	virtual Error import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files = nullptr, Variant *out_metadata = nullptr) override;

	// Kept public with their signature for the callers that run one step on its own.
	Entity *_post_fix_animations(Entity *in_node_arg, Entity *in_root, const Dictionary &in_node_data, const Dictionary &in_animation_data, float in_animation_fps, bool in_remove_immutable_tracks);
	Ref<Animation> _save_animation_to_file(Ref<Animation> anim, bool in_save_to_file, const String &in_save_to_path, bool in_keep_custom_tracks);
	void _create_slices(AnimationPlayer *ap, Ref<Animation> anim, const Array &in_clips, bool in_bake_all);
	void _optimize_animations(AnimationPlayer *anim, float in_max_vel_error, float in_max_ang_error, int in_prc_error);
	void _compress_animations(AnimationPlayer *anim, int in_page_size_kb);

	Error _save_scene_as_mesh_library(const String &in_source_file, const String &in_save_path, Entity *in_orblit_scene, const HashMap<StringName, Variant> &in_options, int in_flags_arg);
	Error _save_scene_as_single_mesh(const String &in_source_file, const String &in_save_path, Entity *in_orblit_scene, const HashMap<StringName, Variant> &in_options, int in_flags_arg);

	// The settings of a node or resource are read through this, whatever container holds them.
	struct OptionLookup final {
		const void *source = nullptr;
		bool (*has)(const void *, const StringName &) = nullptr;
		Variant (*get)(const void *, const StringName &) = nullptr;

		[[nodiscard]] bool contains(const StringName &in_key) const { return has(source, in_key); }
		[[nodiscard]] Variant value(const StringName &in_key) const { return get(source, in_key); }
	};

	template <typename M>
	static Vector<Ref<Shape3D>> get_collision_shapes(const Ref<ImporterMesh> &in_mesh, const M &in_options, float in_applied_root_scale) {
		return _build_collision_shapes(_make_lookup(in_options), in_mesh, in_applied_root_scale);
	}

	template <typename M>
	static Transform3D get_collision_shapes_transform(const M &in_options) {
		return _get_collision_transform(_make_lookup(in_options));
	}

private:
	static Vector<Ref<EditorSceneFormatImporter>> scene_importers;
	static Vector<Ref<EditorScenePostImportPlugin>> post_importer_plugins;

	String _scene_import_type = "Prefab";

	// What one pre fix walk needs to know. The occluder arrays are null when the walk only previews.
	struct PreFixState final {
		Entity *root = nullptr;
		HashMap<Ref<ImporterMesh>, Vector<Ref<Shape3D>>> *collision_map = nullptr;
		Pair<PackedVector3Array, PackedInt32Array> *occluder_arrays = nullptr;
		List<Pair<EntityPath, Entity *>> *renames = nullptr;
		const HashMap<StringName, Variant> *options = nullptr;
	};

	struct PostFixState final {
		Entity *root = nullptr;
		HashMap<Ref<ImporterMesh>, Vector<Ref<Shape3D>>> *collision_map = nullptr;
		Pair<PackedVector3Array, PackedInt32Array> *occluder_arrays = nullptr;
		HashSet<Ref<ImporterMesh>> scanned_meshes;
		Dictionary node_data;
		Dictionary material_data;
		Dictionary animation_data;
		String source_file;
		float animation_fps = 30.0f;
		float applied_root_scale = 1.0f;
		const HashMap<StringName, Variant> *options = nullptr;
	};

	struct MeshGenerateOptions final {
		Dictionary mesh_data;
		Vector<uint8_t> src_lightmap_cache;
		SceneImportRules::LightBake light_bake_mode = SceneImportRules::LightBake::DISABLED;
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

	template <typename M>
	static OptionLookup _make_lookup(const M &in_options) {
		OptionLookup lookup;
		lookup.source = &in_options;
		lookup.has = [](const void *in_source, const StringName &in_key) { return static_cast<const M *>(in_source)->has(in_key); };
		lookup.get = [](const void *in_source, const StringName &in_key) -> Variant { return (*static_cast<const M *>(in_source))[in_key]; };
		return lookup;
	}

	static Vector<Ref<Shape3D>> _build_collision_shapes(const OptionLookup &in_options, const Ref<ImporterMesh> &in_mesh, float in_applied_root_scale);
	static Transform3D _get_collision_transform(const OptionLookup &in_options);
	static void _append_mesh_shapes(const Ref<ImporterMesh> &in_mesh, Vector<Ref<Shape3D>> &out_shapes, bool in_convex);
	// Shapes that an earlier node made for the same mesh are reused. A mesh that is not remembered is made again.
	static Vector<Ref<Shape3D>> _get_mesh_shapes(const Ref<ImporterMesh> &in_mesh, bool in_convex, bool in_remember, HashMap<Ref<ImporterMesh>, Vector<Ref<Shape3D>>> &io_map);
	static void _add_shapes(Entity *in_node_arg, const Vector<Ref<Shape3D>> &in_shapes);
	static void _copy_meta(Object *in_src_object, Object *in_dst_object);

	[[nodiscard]] static Ref<EditorSceneFormatImporter> _find_scene_importer(const String &in_source_file);
	[[nodiscard]] static Error _check_resource_save_paths(ResourceUID::ID in_source_id, const String &in_hash_suffix, const Dictionary &in_data_arg);
	[[nodiscard]] static int _get_import_flags(const String &in_scene_import_type, const HashMap<StringName, Variant> &in_options);

	void _fill_missing_defaults(Dictionary &io_settings, InternalImportCategory in_category) const;
	[[nodiscard]] static String _get_import_id(const Entity *in_node_arg, const Entity *in_root);
	[[nodiscard]] Dictionary _make_node_settings(const Dictionary &in_stored, InternalImportCategory in_category) const;

	void _pre_fix_global(Entity *in_scene_arg, const HashMap<StringName, Variant> &in_options) const;
	static Entity *_pre_fix_node(Entity *in_node_arg, PreFixState &io_state);
	static Entity *_apply_node_role(Entity *in_node_arg, SceneImportRules::NodeRole in_role, const String &in_name, PreFixState &io_state);
	Entity *_pre_fix_animations(Entity *in_node_arg, Entity *in_root, const Dictionary &in_node_data);
	static void _fix_material_hints(ImporterMeshInstance3D *in_mesh_node);
	static void _fix_animation_hints(AnimationPlayer *in_player, const PreFixState &in_state);
	static Entity *_fix_occluder_node(Entity *in_node_arg, const String &in_name, PreFixState &io_state);
	static Entity *_fix_navmesh_node(Entity *in_node_arg, const String &in_name);
	static Entity *_fix_collision_only_node(Entity *in_node_arg, const String &in_name, PreFixState &io_state);
	static Entity *_fix_rigid_node(Entity *in_node_arg, const String &in_name, PreFixState &io_state);
	static void _fix_collision_node(Entity *in_node_arg, const String &in_name, PreFixState &io_state);
	static Entity *_fix_vehicle_part(Entity *in_node_arg, Entity3D *in_part, const String &in_hint);
	static void _fix_mesh_data_hints(Entity *in_node_arg, PreFixState &io_state);

	// One surface of a mesh together with the material it holds and the settings of that material.
	struct MaterialSlot final {
		Ref<ImporterMesh> mesh;
		int surface = 0;
		Ref<Material> material;
		String id;
		String file_path;
		Dictionary data;
	};

	Entity *_post_fix_node(Entity *in_node_arg, PostFixState &io_state);
	Entity *_post_fix_mesh_node(Entity *in_node_arg, const Dictionary &in_settings, PostFixState &io_state);
	static void _run_node_plugins(InternalImportCategory in_category, Entity *in_node_arg, const PostFixState &in_state, const Dictionary &in_settings);
	static void _run_category_plugins(Entity *in_node_arg, const PostFixState &in_state, const Dictionary &in_settings);
	static Ref<Animation> _find_rest_pose(Entity *in_root, const Dictionary &in_settings);
	static void _load_rest_pose(Skeleton3D *in_skeleton, Entity *in_root, const Dictionary &in_settings);
	void _scan_mesh_materials(ImporterMeshInstance3D *in_mesh_node, PostFixState &io_state);
	static bool _read_material_path(MaterialSlot &io_slot);
	static void _extract_material(MaterialSlot &io_slot, const PostFixState &in_state);
	static void _link_external_material(MaterialSlot &io_slot);
	static Entity *_generate_physics(Entity *in_node_arg, Dictionary in_settings, PostFixState &io_state);
	static Entity *_attach_static_collider(Entity *in_node_arg, Dictionary in_settings, float in_scale);
	static Entity *_swap_in_rigid_body(Entity *&io_node, Dictionary in_settings, float in_scale);
	static Entity *_swap_in_area(Entity *&io_node, const Dictionary &in_settings, float in_scale);
	static Entity *_generate_navmesh(Entity *in_node_arg, const Dictionary &in_settings);
	static Entity *_generate_occluder(Entity *in_node_arg, const Dictionary &in_settings, PostFixState &io_state);
	static void _apply_mesh_instance_settings(ImporterMeshInstance3D *in_node_arg, const Dictionary &in_settings);
	void _run_animation_plugins(AnimationPlayer *in_player, const Dictionary &in_settings, const PostFixState &in_state);
	static Entity *_replace_node_with_type_and_script(Entity *in_node_arg, String in_node_type, Ref<Script> in_script);

	static void _trim_immutable_tracks(AnimationPlayer *in_player, Entity *in_root, const Dictionary &in_node_settings);
	void _apply_clip_settings(AnimationPlayer *in_player, const StringName &in_name, Dictionary in_clip_data, float in_fps);
	static void _optimize_track_usage(AnimationPlayer *in_player, SceneImportRules::TrackMode *in_track_actions);

	// What one import run carries from step to step.
	struct ImportContext final {
		String source_file;
		String save_path;
		const HashMap<StringName, Variant> *options = nullptr;
		Dictionary subresources;
		Dictionary mesh_data;
		Entity *scene = nullptr;
		bool apply_root = true;
		real_t root_scale = 1;
		String script_path;
		HashMap<Ref<ImporterMesh>, Vector<Ref<Shape3D>>> collision_map;
		Pair<PackedVector3Array, PackedInt32Array> occluder_arrays;
	};

	void _scale_scene(ImportContext &io_context) const;
	void _run_pre_fix(ImportContext &io_context);
	void _run_post_fix(ImportContext &io_context);
	void _finish_root(ImportContext &io_context);
	void _generate_mesh_resources(ImportContext &io_context);
	[[nodiscard]] static Error _load_post_import_script(ImportContext &io_context, Ref<EditorScenePostImport> &out_script);
	[[nodiscard]] static bool _run_post_import_script(ImportContext &io_context, const Ref<EditorScenePostImport> &in_script);
	[[nodiscard]] static Error _check_all_save_paths(ResourceUID::ID in_source_id, const ImportContext &in_context);
	[[nodiscard]] bool _run_post_steps(ImportContext &io_context, const Ref<EditorScenePostImport> &in_script);
	[[nodiscard]] Error _save_scene(const ImportContext &in_context, int in_flags);

	static void _process_mesh_job(void *in_jobs, uint32_t in_index);
	static void _apply_mesh_override(const Dictionary &in_mesh_settings, const String &in_key, bool &out_value_arg);
	void _collect_mesh_jobs(Entity *in_node_arg, const MeshGenerateOptions &in_options, MeshJobs &out_jobs);
	void _apply_mesh_settings(ImporterMeshInstance3D *in_node_arg, Dictionary &out_mesh_settings, MeshJob &out_job, bool &out_bake_lightmaps);
	void _add_mesh_job(ImporterMeshInstance3D *in_node_arg, const MeshGenerateOptions &in_options, MeshJobs &out_jobs);
	static void _unwrap_lightmap(ImporterMeshInstance3D *in_node_arg, const MeshGenerateOptions &in_options, Vector<Vector<uint8_t>> &out_lightmap_caches);
	static void _save_meshes(const LocalVector<MeshJob> &in_jobs);
	static MeshInstance3D *_make_mesh_instance(const ImporterMeshInstance3D *in_src, SceneImportRules::LightBake in_light_bake_mode);
	static Entity *_generate_meshes(Entity *in_node_arg, SceneImportRules::LightBake in_light_bake_mode);
	static Array _get_skinned_pose_transforms(ImporterMeshInstance3D *in_src_mesh_node);
};
