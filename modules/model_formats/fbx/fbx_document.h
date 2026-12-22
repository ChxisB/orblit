/**************************************************************************/
/*  fbx_document.h                                                        */

#pragma once

#include "fbx_state.h"

#include "core/io/image.h"

#include "modules/model_formats/gltf/gltf_defines.h"
#include "modules/model_formats/gltf/gltf_document.h"

#include <ufbx.h>

class AnimationPlayer;
class BoneAttachment3D;
class Camera3D;
class Entity3D;
class ImporterMesh;
class ImporterMeshInstance3D;
class Light3D;
class StandardMaterial3D;

// Imports FBX by filling the same state the glTF importer uses, so skeletons,
// skins and extensions behave alike in both.
class FBXDocument : public GLTFDocument {
	ORBLIT_CLASS(FBXDocument, GLTFDocument);

	int _naming_version = 2;

public:
	Error append_from_file(const String &in_path, Ref<GLTFState> in_state_arg, uint32_t in_flags_arg = 0, const String &in_base_path = String()) override;
	Error append_from_buffer(const PackedByteArray &in_bytes_arg, const String &in_base_path, Ref<GLTFState> in_state_arg, uint32_t in_flags_arg = 0) override;
	Error append_from_scene(Entity *in_node_arg, Ref<GLTFState> in_state_arg, uint32_t in_flags_arg = 0) override;

	Entity *generate_scene(Ref<GLTFState> in_state_arg, float in_bake_fps = 30.0f, bool in_trimming = false, bool in_remove_immutable_tracks = true) override;
	PackedByteArray generate_buffer(Ref<GLTFState> in_state_arg) override;
	Error write_to_filesystem(Ref<GLTFState> in_state_arg, const String &in_path) override;

	void set_naming_version(int in_version_arg);
	int get_naming_version() const;

private:
	// One material slot of a mesh, as one surface to build.
	struct SurfaceRequest;

	// fbx_document.cpp: the order of an import.
	Error _parse(Ref<FBXState> in_state_arg, const String &in_path, Ref<FileAccess> in_file);
	Error _parse_fbx_state(Ref<FBXState> in_state_arg, const String &in_search_path);
	Error _read_hierarchy(Ref<FBXState> in_state_arg, const String &in_search_path);
	Error _build_skeletons(Ref<FBXState> in_state_arg);
	Error _read_content(Ref<FBXState> in_state_arg);
	Error _run_post_parse(Ref<FBXState> in_state_arg);
	void _import_extension_nodes(Ref<FBXState> in_state_arg);

	// fbx_node_reader.cpp
	static Ref<GLTFNode> _read_node(const ufbx_node &in_source);
	Error _parse_scenes(Ref<FBXState> in_state_arg);
	Error _parse_nodes(Ref<FBXState> in_state_arg);
	void _assign_node_names(Ref<FBXState> in_state_arg);

	// fbx_image_reader.cpp
	GLTFImageIndex _add_image(Ref<FBXState> in_state_arg, const Ref<Texture2D> &in_texture, const Ref<Image> &in_source);
	GLTFImageIndex _add_missing_image(Ref<FBXState> in_state_arg, int in_index);
	Ref<Image> _parse_image_bytes_into_image(const Vector<uint8_t> &in_bytes_arg, const String &in_filename, int in_index);
	GLTFImageIndex _parse_image_save_image(Ref<FBXState> in_state_arg, int in_index, const Ref<Image> &in_image_arg);
	Error _parse_images(Ref<FBXState> in_state_arg, const String &in_base_path);
	Ref<Texture2D> _get_texture(Ref<FBXState> in_state_arg, const GLTFTextureIndex in_texture, int in_texture_types);

	// fbx_material_reader.cpp
	Ref<Texture2D> _get_file_texture(Ref<FBXState> in_state_arg, const ufbx_texture &in_texture, int in_texture_type);
	Ref<Texture2D> _bake_opacity(Ref<FBXState> in_state_arg, const Ref<Texture2D> &in_albedo, const Ref<Texture2D> &in_opacity);
	Image::AlphaMode _alpha_mode_of(Ref<FBXState> in_state_arg, const Ref<Texture2D> &in_texture);
	Ref<Texture2D> _read_opacity_map(Ref<FBXState> in_state_arg, const ufbx_material &in_source);
	void _apply_albedo_map(Ref<FBXState> in_state_arg, const ufbx_material &in_source, Ref<StandardMaterial3D> in_material);
	void _apply_metal_rough(Ref<FBXState> in_state_arg, const ufbx_material &in_source, Ref<StandardMaterial3D> in_material);
	void _apply_surface_maps(Ref<FBXState> in_state_arg, const ufbx_material &in_source, Ref<StandardMaterial3D> in_material);
	Error _parse_materials(Ref<FBXState> in_state_arg);

	// fbx_skin_reader.cpp
	void _add_joint(Ref<FBXState> in_state_arg, Ref<GLTFSkin> in_skin, GLTFNodeIndex in_node_index);
	void _add_skin(Ref<FBXState> in_state_arg, Ref<GLTFSkin> in_skin);
	void _read_skin(Ref<FBXState> in_state_arg, const ufbx_skin_deformer &in_deformer);
	void _read_unbound_bones(Ref<FBXState> in_state_arg);
	Error _parse_skins(Ref<FBXState> in_state_arg);

	// fbx_mesh_reader.cpp
	const ufbx_skin_deformer *_bind_mesh_skin(Ref<FBXState> in_state_arg, const ufbx_mesh &in_mesh);
	Error _surface_material(Ref<FBXState> in_state_arg, const SurfaceRequest &in_request, Ref<Material> &r_material);
	Error _add_surface(Ref<FBXState> in_state_arg, const Ref<ImporterMesh> &in_import_mesh, const SurfaceRequest &in_request);
	Error _read_mesh(Ref<FBXState> in_state_arg, const ufbx_mesh &in_mesh, GLTFNodeIndex in_owner);
	Error _parse_meshes(Ref<FBXState> in_state_arg);

	// fbx_object_reader.cpp
	Error _parse_lights(Ref<FBXState> in_state_arg);
	Error _parse_cameras(Ref<FBXState> in_state_arg);

	// fbx_animation_reader.cpp
	Ref<GLTFAnimation> _new_clip(Ref<FBXState> in_state_arg, const ufbx_anim_stack &in_stack);
	Error _parse_animations(Ref<FBXState> in_state_arg);

	// fbx_scene_builder.cpp
	BoneAttachment3D *_generate_bone_attachment(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index, const GLTFNodeIndex in_bone_index);
	ImporterMeshInstance3D *_generate_mesh_instance(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index);
	Camera3D *_generate_camera(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index);
	Light3D *_generate_light(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index);
	Entity3D *_generate_spatial(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index);
	Entity3D *_generate_content(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index);
	void _generate_scene_node(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index, Entity *in_scene_parent, Entity *in_scene_root);
	void _generate_skeleton_bone_node(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index, Entity *in_scene_parent, Entity *in_scene_root);
	void _process_mesh_instances(Ref<FBXState> in_state_arg);

	// fbx_animation_builder.cpp
	void _import_animation(Ref<FBXState> in_state_arg, AnimationPlayer *in_animation_player, const GLTFAnimationIndex in_index, const bool in_trimming, const bool in_remove_immutable_tracks);
};
