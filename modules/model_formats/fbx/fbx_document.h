/**************************************************************************/
/*  fbx_document.h                                                        */

#pragma once

#include "fbx_state.h"

#include "modules/model_formats/gltf/gltf_defines.h"
#include "modules/model_formats/gltf/gltf_document.h"

#include <ufbx.h>

class FBXDocument : public GLTFDocument {
	ORBLIT_CLASS(FBXDocument, GLTFDocument);

	int _naming_version = 2;

public:
	enum {
		TEXTURE_TYPE_GENERIC = 0,
		TEXTURE_TYPE_NORMAL = 1,
	};

	static Transform3D _as_xform(const ufbx_matrix &in_mat);
	static String _as_string(const ufbx_string &in_string_arg);
	static Vector3 _as_vec3(const ufbx_vec3 &in_vector);
	static String _gen_unique_name(HashSet<String> &unique_names, const String &in_name_arg);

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
	String _get_texture_path(const String &in_base_directory, const String &in_source_file_path) const;
	void _process_uv_set(PackedVector2Array &uv_array);
	void _zero_unused_elements(Vector<float> &cur_custom, int start, int end, int num_channels);
	Error _parse_scenes(Ref<FBXState> in_state_arg);
	Error _parse_nodes(Ref<FBXState> in_state_arg);
	String _sanitize_animation_name(const String &in_name_arg);
	String _gen_unique_animation_name(Ref<FBXState> in_state_arg, const String &in_name_arg);
	Ref<Texture2D> _get_texture(Ref<FBXState> in_state_arg,
			const GLTFTextureIndex in_texture, int in_texture_type);
	Error _parse_meshes(Ref<FBXState> in_state_arg);
	Ref<Image> _parse_image_bytes_into_image(Ref<FBXState> in_state_arg, const Vector<uint8_t> &in_bytes_arg, const String &in_filename, int in_index);
	GLTFImageIndex _parse_image_save_image(Ref<FBXState> in_state_arg, const Vector<uint8_t> &in_bytes_arg, const String &in_file_extension, int in_index, Ref<Image> in_image_arg);
	Error _parse_images(Ref<FBXState> in_state_arg, const String &in_base_path);
	Error _parse_materials(Ref<FBXState> in_state_arg);
	Error _parse_skins(Ref<FBXState> in_state_arg);
	Error _parse_animations(Ref<FBXState> in_state_arg);
	BoneAttachment3D *_generate_bone_attachment(Ref<FBXState> in_state_arg,
			Skeleton3D *in_skeleton,
			const GLTFNodeIndex in_node_index,
			const GLTFNodeIndex in_bone_index);
	ImporterMeshInstance3D *_generate_mesh_instance(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index);
	Camera3D *_generate_camera(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index);
	Light3D *_generate_light(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index);
	Entity3D *_generate_spatial(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index);
	void _assign_node_names(Ref<FBXState> in_state_arg);
	Error _parse_cameras(Ref<FBXState> in_state_arg);
	Error _parse_lights(Ref<FBXState> in_state_arg);

public:
	Error _parse_fbx_state(Ref<FBXState> in_state_arg, const String &in_search_path);
	void _process_mesh_instances(Ref<FBXState> in_state_arg, Entity *in_scene_root);
	void _generate_scene_node(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index, Entity *in_scene_parent, Entity *in_scene_root);
	void _generate_skeleton_bone_node(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index, Entity *in_scene_parent, Entity *in_scene_root);
	void _import_animation(Ref<FBXState> in_state_arg, AnimationPlayer *in_animation_player,
			const GLTFAnimationIndex in_index, const bool in_trimming, const bool in_remove_immutable_tracks);
	Error _parse(Ref<FBXState> in_state_arg, const String &in_path, Ref<FileAccess> in_file);
};
