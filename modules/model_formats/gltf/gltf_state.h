/**************************************************************************/
/*  gltf_state.h                                                          */

#pragma once

#include "extensions/gltf_light.h"
#include "structures/gltf_accessor.h"
#include "structures/gltf_animation.h"
#include "structures/gltf_buffer_view.h"
#include "structures/gltf_camera.h"
#include "structures/gltf_mesh.h"
#include "structures/gltf_node.h"
#include "structures/gltf_object_model_property.h"
#include "structures/gltf_skeleton.h"
#include "structures/gltf_skin.h"
#include "structures/gltf_texture.h"
#include "structures/gltf_texture_sampler.h"

#include "scene/animation/animation_player.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"

class GLTFState : public Resource {
	ORBLIT_CLASS(GLTFState, Resource);
	friend class GLTFAnimationExport;
	friend class GLTFAnimationImport;
	friend class GLTFDocument;
	friend class GLTFMaterialExport;
	friend class GLTFMaterialImport;
	friend class GLTFMeshExport;
	friend class GLTFMeshImport;
	friend class GLTFNode;
	friend class GLTFObjectModel;

public:
	enum HandleBinaryImageMode {
		HANDLE_BINARY_IMAGE_MODE_DISCARD_TEXTURES = 0,
		HANDLE_BINARY_IMAGE_MODE_EXTRACT_TEXTURES,
		HANDLE_BINARY_IMAGE_MODE_EMBED_AS_BASISU,
		HANDLE_BINARY_IMAGE_MODE_EMBED_AS_UNCOMPRESSED, // If this value changes from 3, ResourceImporterScene::pre_import must be changed as well.
	};

protected:
	String base_path;
	String extract_path;
	String extract_prefix;
	String filename;
	Dictionary json;
	int major_version = 0;
	int minor_version = 0;
	String copyright;
	Vector<uint8_t> glb_data;
	double bake_fps = 30.0;

	bool use_named_skin_binds = false;
	bool use_khr_texture_transform = false;
	bool discard_meshes_and_materials = false;
	bool force_generate_tangents = false;
	bool create_animations = true;
	bool force_disable_compression = false;
	bool import_as_skeleton_bones = false;

	HandleBinaryImageMode handle_binary_image_mode = HANDLE_BINARY_IMAGE_MODE_EXTRACT_TEXTURES;

	Vector<Ref<GLTFNode>> nodes;
	Vector<Vector<uint8_t>> buffers;
	Vector<Ref<GLTFBufferView>> buffer_views;
	Vector<Ref<GLTFAccessor>> accessors;

	Vector<Ref<GLTFMesh>> meshes; // Meshes are loaded directly, no reason not to.

	Vector<AnimationPlayer *> animation_players;
	HashMap<Ref<Material>, GLTFMaterialIndex> material_cache;
	Vector<Ref<Material>> materials;

	String scene_name;
	Vector<int> root_nodes;
	Vector<Ref<GLTFTexture>> textures;
	Vector<Ref<GLTFTextureSampler>> texture_samplers;
	Ref<GLTFTextureSampler> default_texture_sampler;
	Vector<Ref<Texture2D>> images;
	Vector<String> extensions_used;
	Vector<String> extensions_required;
	Vector<Ref<Image>> source_images;

	Vector<Ref<GLTFSkin>> skins;
	Vector<Ref<GLTFCamera>> cameras;
	Vector<Ref<GLTFLight>> lights;
	HashSet<String> unique_names;
	HashSet<String> unique_animation_names;

	Vector<Ref<GLTFSkeleton>> skeletons;
	Vector<Ref<GLTFAnimation>> animations;
	HashMap<GLTFNodeIndex, Entity *> scene_nodes;
	HashMap<GLTFNodeIndex, ImporterMeshInstance3D *> scene_mesh_instances;
	HashMap<String, Ref<GLTFObjectModelProperty>> object_model_properties;

	HashMap<ObjectID, GLTFSkeletonIndex> skeleton3d_to_gltf_skeleton;
	HashMap<ObjectID, HashMap<ObjectID, GLTFSkinIndex>> skin_and_skeleton3d_to_gltf_skin;
	Dictionary additional_data;

protected:
	static void register_members();

public:
	double get_bake_fps() const {
		return bake_fps;
	}

	void set_bake_fps(double value) {
		bake_fps = value;
	}

	void add_used_extension(const String &in_extension, bool in_required = false);
	GLTFBufferViewIndex append_data_to_buffers(const Vector<uint8_t> &in_data_arg, const bool in_deduplication);
	GLTFNodeIndex append_gltf_node(Ref<GLTFNode> in_gltf_node, Entity *in_orblit_scene_node, GLTFNodeIndex in_parent_node_index);

	HandleBinaryImageMode get_handle_binary_image_mode() const { return handle_binary_image_mode; }
	void set_handle_binary_image_mode(HandleBinaryImageMode in_handle_binary_image) { handle_binary_image_mode = in_handle_binary_image; }

	Dictionary get_json() const;
	void set_json(const Dictionary &in_json);

	int get_major_version() const;
	void set_major_version(int in_major_version);

	int get_minor_version() const;
	void set_minor_version(int in_minor_version);

	String get_copyright() const;
	void set_copyright(const String &in_copyright);

	Vector<uint8_t> get_glb_data() const;
	void set_glb_data(const Vector<uint8_t> &in_glb_data);

	bool get_use_named_skin_binds() const;
	void set_use_named_skin_binds(bool in_use_named_skin_binds);

	bool get_discard_meshes_and_materials() const;
	void set_discard_meshes_and_materials(bool in_discard_meshes_and_materials);

	const Vector<Ref<GLTFNode>> &get_nodes() const { return nodes; }
	void set_nodes(const Vector<Ref<GLTFNode>> &in_nodes) { nodes = in_nodes; }
	TypedArray<GLTFNode> get_nodes_bind() const;
	void set_nodes_bind(const TypedArray<GLTFNode> &in_nodes);

	const Vector<PackedByteArray> &get_buffers() const { return buffers; }
	void set_buffers(const Vector<PackedByteArray> &in_buffers) { buffers = in_buffers; }
	TypedArray<PackedByteArray> get_buffers_bind() const;
	void set_buffers_bind(const TypedArray<PackedByteArray> &in_buffers);

	const Vector<Ref<GLTFBufferView>> &get_buffer_views() const { return buffer_views; }
	void set_buffer_views(const Vector<Ref<GLTFBufferView>> &in_buffer_views) { buffer_views = in_buffer_views; }
	TypedArray<GLTFBufferView> get_buffer_views_bind() const;
	void set_buffer_views_bind(const TypedArray<GLTFBufferView> &in_buffer_views);

	const Vector<Ref<GLTFAccessor>> &get_accessors() const { return accessors; }
	void set_accessors(const Vector<Ref<GLTFAccessor>> &in_accessors) { accessors = in_accessors; }
	TypedArray<GLTFAccessor> get_accessors_bind() const;
	void set_accessors_bind(const TypedArray<GLTFAccessor> &in_accessors);

	const Vector<Ref<GLTFMesh>> &get_meshes() const { return meshes; }
	void set_meshes(const Vector<Ref<GLTFMesh>> &in_meshes) { meshes = in_meshes; }
	TypedArray<GLTFMesh> get_meshes_bind() const;
	void set_meshes_bind(const TypedArray<GLTFMesh> &in_meshes);

	const Vector<Ref<Material>> &get_materials() const { return materials; }
	void set_materials(const Vector<Ref<Material>> &in_materials) { materials = in_materials; }
	TypedArray<Material> get_materials_bind() const;
	void set_materials_bind(const TypedArray<Material> &in_materials);

	String get_scene_name() const;
	void set_scene_name(const String &in_scene_name);

	String get_base_path() const;
	void set_base_path(const String &in_base_path);

	String get_extract_path() const;
	void set_extract_path(const String &in_extract_path);

	String get_extract_prefix() const;
	void set_extract_prefix(const String &in_extract_prefix);

	String get_filename() const;
	void set_filename(const String &in_filename);

	PackedInt32Array get_root_nodes() const;
	void set_root_nodes(const PackedInt32Array &in_root_nodes);

	const Vector<Ref<GLTFTexture>> &get_textures() const { return textures; }
	void set_textures(const Vector<Ref<GLTFTexture>> &in_textures) { textures = in_textures; }
	TypedArray<GLTFTexture> get_textures_bind() const;
	void set_textures_bind(const TypedArray<GLTFTexture> &in_textures);

	const Vector<Ref<GLTFTextureSampler>> &get_texture_samplers() const { return texture_samplers; }
	void set_texture_samplers(const Vector<Ref<GLTFTextureSampler>> &in_texture_samplers) { texture_samplers = in_texture_samplers; }
	TypedArray<GLTFTextureSampler> get_texture_samplers_bind() const;
	void set_texture_samplers_bind(const TypedArray<GLTFTextureSampler> &in_texture_samplers);

	const Vector<Ref<Texture2D>> &get_images() const { return images; }
	void set_images(const Vector<Ref<Texture2D>> &in_images) { images = in_images; }
	TypedArray<Texture2D> get_images_bind() const;
	void set_images_bind(const TypedArray<Texture2D> &in_images);

	const Vector<Ref<GLTFSkin>> &get_skins() const { return skins; }
	void set_skins(const Vector<Ref<GLTFSkin>> &in_skins) { skins = in_skins; }
	TypedArray<GLTFSkin> get_skins_bind() const;
	void set_skins_bind(const TypedArray<GLTFSkin> &in_skins);

	const Vector<Ref<GLTFCamera>> &get_cameras() const { return cameras; }
	void set_cameras(const Vector<Ref<GLTFCamera>> &in_cameras) { cameras = in_cameras; }
	TypedArray<GLTFCamera> get_cameras_bind() const;
	void set_cameras_bind(const TypedArray<GLTFCamera> &in_cameras);

	const Vector<Ref<GLTFLight>> &get_lights() const { return lights; }
	void set_lights(const Vector<Ref<GLTFLight>> &in_lights) { lights = in_lights; }
	TypedArray<GLTFLight> get_lights_bind() const;
	void set_lights_bind(const TypedArray<GLTFLight> &in_lights);

	const HashSet<String> &get_unique_names() const { return unique_names; }
	void set_unique_names(const HashSet<String> &in_unique_names) { unique_names = in_unique_names; }
	TypedArray<String> get_unique_names_bind() const;
	void set_unique_names_bind(const TypedArray<String> &in_unique_names);

	const HashSet<String> &get_unique_animation_names() const { return unique_animation_names; }
	void set_unique_animation_names(const HashSet<String> &in_unique_animation_names) { unique_animation_names = in_unique_animation_names; }
	TypedArray<String> get_unique_animation_names_bind() const;
	void set_unique_animation_names_bind(const TypedArray<String> &in_unique_names);

	const Vector<Ref<GLTFSkeleton>> &get_skeletons() const { return skeletons; }
	void set_skeletons(const Vector<Ref<GLTFSkeleton>> &in_skeletons) { skeletons = in_skeletons; }
	TypedArray<GLTFSkeleton> get_skeletons_bind() const;
	void set_skeletons_bind(const TypedArray<GLTFSkeleton> &in_skeletons);

	bool get_create_animations() const;
	void set_create_animations(bool in_create_animations);

	bool get_import_as_skeleton_bones() const;
	void set_import_as_skeleton_bones(bool in_import_as_skeleton_bones);

	const Vector<Ref<GLTFAnimation>> &get_animations() const { return animations; }
	void set_animations(const Vector<Ref<GLTFAnimation>> &in_animations) { animations = in_animations; }
	TypedArray<GLTFAnimation> get_animations_bind() const;
	void set_animations_bind(const TypedArray<GLTFAnimation> &in_animations);

	Entity *get_scene_node(GLTFNodeIndex in_gltf_node_index) const;
	GLTFNodeIndex get_node_index(Entity *in_node_arg) const;

	int get_animation_players_count(int in_anim_player_index) const;

	AnimationPlayer *get_animation_player(int in_anim_player_index) const;

	Variant get_additional_data(const StringName &in_extension_name) const;
	void set_additional_data(const StringName &in_extension_name, Variant in_additional_data);
};

DECLARE_VARIANT_ENUM(GLTFState::HandleBinaryImageMode);
