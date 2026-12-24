/**************************************************************************/
/*  gltf_document.h                                                       */

#pragma once

#include "extensions/gltf_document_extension.h"
#include "extensions/gltf_spec_gloss.h"
#include "gltf_defines.h"
#include "gltf_state.h"

#include "core/containers/span.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/multimesh_instance_spatial.h"

class CSGShape3D;
class GridMap;

class GLTFDocument : public Resource {
	ORBLIT_CLASS(GLTFDocument, Resource);
	friend class GLTFMaterialExport;
	friend class GLTFMaterialImport;
	friend class GLTFMeshImport;

public:
	const int32_t JOINT_GROUP_SIZE = 4;

	enum {
		TEXTURE_TYPE_GENERIC = 0,
		TEXTURE_TYPE_NORMAL = 1,
	};
	enum RootNodeMode {
		ROOT_NODE_MODE_SINGLE_ROOT,
		ROOT_NODE_MODE_KEEP_ROOT,
		ROOT_NODE_MODE_MULTI_ROOT,
	};
	enum TextureMapMode {
		TEXTURE_MAP_MODE_DO_NOT_REMAP,
		TEXTURE_MAP_MODE_REMAP_TO_STANDARD_MATERIAL,
	};
	enum VisibilityMode {
		VISIBILITY_MODE_INCLUDE_REQUIRED,
		VISIBILITY_MODE_INCLUDE_OPTIONAL,
		VISIBILITY_MODE_EXCLUDE,
	};
	enum ImportFlags {
		IMPORT_FLAG_GENERATE_TANGENT_ARRAYS = 8,
		IMPORT_FLAG_USE_NAMED_SKIN_BINDS = 16,
		IMPORT_FLAG_DISCARD_MESHES_AND_MATERIALS = 32,
		IMPORT_FLAG_FORCE_DISABLE_MESH_COMPRESSION = 64,
	};

private:
	int _naming_version = 2;
	String _image_format = "PNG";
	float _lossy_quality = 0.75f;
	String _fallback_image_format = "None";
	float _fallback_image_quality = 0.25f;
	Ref<GLTFDocumentExtension> _image_save_extension;
	RootNodeMode _root_node_mode = RootNodeMode::ROOT_NODE_MODE_SINGLE_ROOT;
	TextureMapMode _texture_map_mode = TextureMapMode::TEXTURE_MAP_MODE_REMAP_TO_STANDARD_MATERIAL;
	VisibilityMode _visibility_mode = VisibilityMode::VISIBILITY_MODE_INCLUDE_REQUIRED;

protected:
	static void register_members();
	String _gen_unique_name(Ref<GLTFState> in_state_arg, const String &in_name_arg);
	static Vector<Ref<GLTFDocumentExtension>> all_document_extensions;
	static Mutex all_document_extensions_mutex;
	Vector<Ref<GLTFDocumentExtension>> document_extensions;

public:
	static void register_gltf_document_extension(Ref<GLTFDocumentExtension> in_extension, bool in_first_priority = false);
	static void unregister_gltf_document_extension(Ref<GLTFDocumentExtension> in_extension);
	static void unregister_all_gltf_document_extensions();
	static Vector<Ref<GLTFDocumentExtension>> get_all_gltf_document_extensions();
	static Vector<String> get_supported_gltf_extensions();
	static HashSet<String> get_supported_gltf_extensions_hashset();

	static Ref<GLTFObjectModelProperty> import_object_model_property(Ref<GLTFState> in_state_arg, const String &in_json_pointer);
	static Ref<GLTFObjectModelProperty> export_object_model_property(Ref<GLTFState> in_state_arg, const EntityPath &in_node_path, const Entity *in_orblit_node, GLTFNodeIndex in_gltf_node_index);

	void set_naming_version(int in_version_arg);
	int get_naming_version() const;
	void set_image_format(const String &in_image_format);
	String get_image_format() const;
	void set_lossy_quality(float in_lossy_quality);
	float get_lossy_quality() const;
	void set_fallback_image_format(const String &in_fallback_image_format);
	String get_fallback_image_format() const;
	void set_fallback_image_quality(float in_fallback_image_quality);
	float get_fallback_image_quality() const;
	void set_root_node_mode(RootNodeMode in_root_node_mode);
	RootNodeMode get_root_node_mode() const;
	void set_texture_map_mode(TextureMapMode in_texture_map_mode);
	TextureMapMode get_texture_map_mode() const { return _texture_map_mode; }
	void set_visibility_mode(VisibilityMode in_visibility_mode);
	VisibilityMode get_visibility_mode() const;
	static String _gen_unique_name_static(HashSet<String> &out_unique_names, const String &in_name_arg);

private:
	// How one image gets encoded. A null saver means the built-in PNG and JPEG writers.
	struct ImageEncoding {
		String format;
		float quality = 0.0f;
		Ref<GLTFDocumentExtension> saver;
	};

	// One image entry of a glTF file on its way to becoming a texture.
	struct ImageSource {
		int index = 0;
		String name;
		String base_path;
		String mime_type;
		String resource_uri;
		String file_extension;
		Vector<uint8_t> bytes;
		Ref<Texture2D> texture; // Set when the resource system could load the file itself.
	};

	using StateStep = Error (GLTFDocument::*)(Ref<GLTFState>);

	// The container: GLB chunks, raw buffers and the typed views into them.
	Error _parse_glb(Ref<FileAccess> in_file, Ref<GLTFState> in_state_arg);
	static Vector<uint8_t> _parse_base64_uri(const String &in_uri);
	Error _parse_buffers(Ref<GLTFState> in_state_arg, const String &in_base_path);
	Error _parse_buffer_views(Ref<GLTFState> in_state_arg);
	Error _parse_accessors(Ref<GLTFState> in_state_arg);
	Error _run_parse_steps(Ref<GLTFState> in_state_arg, Span<StateStep> in_steps);
	Error _parse_appearance(Ref<GLTFState> in_state_arg, const String &in_search_path);
	template <typename T>
	static T _decode_unpack_indexed_data(const T &in_source, const PackedInt32Array &in_indices_arg);
	PackedFloat32Array _decode_accessor_as_float32s(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids = PackedInt32Array());
	PackedFloat64Array _decode_accessor_as_float64s(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids = PackedInt32Array());
	PackedInt32Array _decode_accessor_as_int32s(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids = PackedInt32Array());
	PackedVector2Array _decode_accessor_as_vec2(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids = PackedInt32Array());
	PackedVector3Array _decode_accessor_as_vec3(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids = PackedInt32Array());
	PackedVector4Array _decode_accessor_as_vec4(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids = PackedInt32Array());
	PackedColorArray _decode_accessor_as_color(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, const PackedInt32Array &in_packed_vertex_ids = PackedInt32Array());
	Vector<Quaternion> _decode_accessor_as_quaternion(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index);
	Array _decode_accessor_as_variants(const Ref<GLTFState> in_gltf_state, GLTFAccessorIndex in_accessor_index, Variant::Type in_variant_type);

	// Images, textures and samplers.
	Error _serialize_images(Ref<GLTFState> in_state_arg);
	Dictionary _serialize_state_image(Ref<GLTFState> in_state_arg, int in_index);
	Dictionary _serialize_image(Ref<GLTFState> in_state_arg, Ref<Image> in_image, const ImageEncoding &in_encoding);
	Ref<GLTFDocumentExtension> _find_image_saver(const String &in_format) const;
	void _write_image_file(Ref<GLTFState> in_state_arg, Ref<Image> in_image, const ImageEncoding &in_encoding, Dictionary &io_image);
	void _embed_image(Ref<GLTFState> in_state_arg, Ref<Image> in_image, const ImageEncoding &in_encoding, Dictionary &io_image);
	Error _parse_images(Ref<GLTFState> in_state_arg, const String &in_base_path);
	Error _parse_image(Ref<GLTFState> in_state_arg, const Dictionary &in_entry, ImageSource &io_source);
	static Error _read_image_uri(const String &in_uri, ImageSource &io_source);
	Error _read_image_view(Ref<GLTFState> in_state_arg, GLTFBufferViewIndex bvi, ImageSource &io_source);
	Ref<Image> _decode_image(Ref<GLTFState> in_state_arg, ImageSource &io_source);
	Ref<GLTFDocumentExtension> _decode_image_by_extension(Ref<GLTFState> in_state_arg, const ImageSource &in_source, Ref<Image> out_image);
	void _store_image(Ref<GLTFState> in_state_arg, const ImageSource &in_source, Ref<Image> in_image);
#ifdef TOOLS_ENABLED
	Error _extract_image(Ref<GLTFState> in_state_arg, const ImageSource &in_source, Ref<Image> in_image, Ref<Texture2D> &out_texture);
#endif
	static void _add_image(Ref<GLTFState> in_state_arg, Ref<Texture2D> in_texture, Ref<Image> in_source_image);
	static void _add_missing_image(Ref<GLTFState> in_state_arg, const ImageSource &in_source);
	Error _serialize_textures(Ref<GLTFState> in_state_arg);
	void _serialize_fallback_image(Ref<GLTFState> in_state_arg, GLTFImageIndex in_source, Dictionary &io_texture_dict);
	Error _parse_textures(Ref<GLTFState> in_state_arg);
	void _parse_texture_extensions(Ref<GLTFState> in_state_arg, const Dictionary &in_entry, Ref<GLTFTexture> in_texture);
	GLTFTextureIndex _set_texture(Ref<GLTFState> in_state_arg, Ref<Texture2D> in_texture, StandardMaterial3D::TextureFilter in_filter_mode, bool in_repeats);
	Ref<Texture2D> _get_texture(Ref<GLTFState> in_state_arg, const GLTFTextureIndex in_texture, int in_texture_types);
	void _compress_image_to_basisu(Ref<GLTFState> in_state_arg, GLTFImageIndex in_image, bool in_is_normal_map);
	Error _serialize_texture_samplers(Ref<GLTFState> in_state_arg);
	Error _parse_texture_samplers(Ref<GLTFState> in_state_arg);
	GLTFTextureSamplerIndex _set_sampler_for_mode(Ref<GLTFState> in_state_arg, StandardMaterial3D::TextureFilter in_filter_mode, bool in_repeats);
	Ref<GLTFTextureSampler> _get_sampler_for_texture(Ref<GLTFState> in_state_arg, const GLTFTextureIndex in_texture);

	// Meshes, materials, skins, cameras, lights and animations.
	Error _parse_meshes(Ref<GLTFState> in_state_arg);
	Error _serialize_meshes(Ref<GLTFState> in_state_arg);
	Error _parse_materials(Ref<GLTFState> in_state_arg);
	Error _serialize_materials(Ref<GLTFState> in_state_arg);
	Error _parse_skins(Ref<GLTFState> in_state_arg);
	Error _serialize_skins(Ref<GLTFState> in_state_arg);
	Error _create_skins(Ref<GLTFState> in_state_arg);
	bool _skins_are_same(const Ref<Skin> &in_skin_a, const Ref<Skin> &in_skin_b);
	void _remove_duplicate_skins(Ref<GLTFState> in_state_arg);
	Error _determine_skeletons(Ref<GLTFState> in_state_arg);
	Error _parse_cameras(Ref<GLTFState> in_state_arg);
	Error _serialize_cameras(Ref<GLTFState> in_state_arg);
	Error _parse_lights(Ref<GLTFState> in_state_arg);
	Error _serialize_lights(Ref<GLTFState> in_state_arg);
	Error _parse_animations(Ref<GLTFState> in_state_arg);
	Error _serialize_animations(Ref<GLTFState> in_state_arg);

	// Nodes, scenes and the hierarchy between them.
	Error _parse_scenes(Ref<GLTFState> in_state_arg);
	Error _parse_nodes(Ref<GLTFState> in_state_arg);
	Ref<GLTFNode> _parse_node(Ref<GLTFState> in_state_arg, const Dictionary &in_entry);
	void _parse_node_extensions(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_node, Dictionary in_extensions);
	Error _link_node_parents(Ref<GLTFState> in_state_arg);
	// Adds a node holding generated geometry below the node of the thing that generated it.
	static void _add_gltf_child_node(Ref<GLTFState> in_state, const Ref<GLTFNode> &in_parent, const Ref<GLTFNode> &in_child);
	static GLTFMeshIndex _add_gltf_mesh(Ref<GLTFState> in_state, const Ref<ImporterMesh> &in_mesh, const String &in_original_name, const String &in_name);
	void _compute_node_heights(Ref<GLTFState> in_state_arg);
	void _assign_node_names(Ref<GLTFState> in_state_arg);
	String _sanitize_bone_name(const String &in_name_arg);
	String _gen_unique_bone_name(Ref<GLTFState> in_state_arg, const GLTFSkeletonIndex in_skel_i, const String &in_name_arg);
	Error _serialize_nodes(Ref<GLTFState> in_state_arg);
	Dictionary _serialize_node(Ref<GLTFState> in_state_arg, int in_index);
	void _serialize_node_extensions(Ref<GLTFState> in_state_arg, const Ref<GLTFNode> &in_node, Dictionary &io_extensions);
	Error _serialize_scenes(Ref<GLTFState> in_state_arg);

	// Building the scene tree from a parsed state.
	bool _does_skinned_mesh_require_placeholder_node(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node);
	BoneAttachment3D *_generate_bone_attachment(Skeleton3D *in_orblit_skeleton, const Ref<GLTFNode> &in_bone_node);
	BoneAttachment3D *_generate_bone_attachment_compat_4pt4(Ref<GLTFState> in_state_arg, Skeleton3D *in_skeleton, const GLTFNodeIndex in_node_index, const GLTFNodeIndex in_bone_index);
	ImporterMeshInstance3D *_generate_mesh_instance(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index);
	Camera3D *_generate_camera(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index);
	Light3D *_generate_light(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index);
	Entity3D *_generate_spatial(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index);

	// Writing the parsed state out as a file.
	Error _serialize_gltf_extensions(Ref<GLTFState> in_state_arg);
	Error _serialize_asset_header(Ref<GLTFState> in_state_arg);
	Error _encode_accessors(Ref<GLTFState> in_state_arg);
	Error _encode_buffer_views(Ref<GLTFState> in_state_arg);
	Error _encode_buffer_bins(Ref<GLTFState> in_state_arg, const String &in_path);
	Error _encode_buffer_glb(Ref<GLTFState> in_state_arg, const String &in_path);
	PackedByteArray _serialize_glb_buffer(Ref<GLTFState> in_state_arg, Error *out_err);
	Error _serialize_file(Ref<GLTFState> in_state_arg, const String in_path);
	Error _write_gltf_file(Ref<GLTFState> in_state_arg, const String &in_path);
	Error _write_glb_file(Ref<GLTFState> in_state_arg, const String &in_path);

public:
	// https://www.itu.int/rec/R-REC-BT.601
	// https://www.itu.int/dms_pubrec/itu-r/rec/bt/R-REC-BT.601-7-201103-I!!PDF-E.pdf
	static constexpr float R_BRIGHTNESS_COEFF = 0.299f;
	static constexpr float G_BRIGHTNESS_COEFF = 0.587f;
	static constexpr float B_BRIGHTNESS_COEFF = 0.114f;

public:
	virtual Error append_from_file(const String &in_path, Ref<GLTFState> in_state_arg, uint32_t in_flags_arg = 0, const String &in_base_path = String());
	virtual Error append_from_buffer(const PackedByteArray &in_bytes_arg, const String &in_base_path, Ref<GLTFState> in_state_arg, uint32_t in_flags_arg = 0);
	virtual Error append_from_scene(Entity *in_node_arg, Ref<GLTFState> in_state_arg, uint32_t in_flags_arg = 0);

	virtual Entity *generate_scene(Ref<GLTFState> in_state_arg, float in_bake_fps = 30.0f, bool in_trimming = false, bool in_remove_immutable_tracks = true);
	virtual PackedByteArray generate_buffer(Ref<GLTFState> in_state_arg);
	virtual Error write_to_filesystem(Ref<GLTFState> in_state_arg, const String &in_path);

public:
	Error _parse_gltf_state(Ref<GLTFState> in_state_arg, const String &in_search_path);
	Error _parse_asset_header(Ref<GLTFState> in_state_arg);
	Error _parse_gltf_extensions(Ref<GLTFState> in_state_arg);
	void _process_mesh_instances(Ref<GLTFState> in_state_arg, Entity *in_scene_root);
	Entity *_generate_scene_node_tree(Ref<GLTFState> in_state_arg);
	void _generate_scene_node(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index, Entity *in_scene_parent, Entity *in_scene_root);
	void _generate_skeleton_bone_node(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index, Entity3D *in_current_node, Entity *in_scene_parent, Entity *in_scene_root);
	void _attach_node_to_skeleton(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index, Entity3D *in_current_node, Skeleton3D *in_orblit_skeleton, Entity *in_scene_root, GLTFNodeIndex in_bone_node_index = -1);
	void _generate_scene_node_compat_4pt4(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index, Entity *in_scene_parent, Entity *in_scene_root);
	void _generate_skeleton_bone_node_compat_4pt4(Ref<GLTFState> in_state_arg, const GLTFNodeIndex in_node_index, Entity *in_scene_parent, Entity *in_scene_root);
	void _convert_mesh_instances(Ref<GLTFState> in_state_arg);
	GLTFCameraIndex _convert_camera(Ref<GLTFState> in_state_arg, Camera3D *in_camera);
	void _convert_light_to_gltf(Light3D *in_light, Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node);
	GLTFLightIndex _convert_light(Ref<GLTFState> in_state_arg, Light3D *in_light);
	void _convert_spatial(Ref<GLTFState> in_state_arg, Entity3D *in_spatial, Ref<GLTFNode> in_node_arg);
	void _convert_scene_node(Ref<GLTFState> in_state_arg, Entity *in_current,
			const GLTFNodeIndex in_gltf_current,
			const GLTFNodeIndex in_gltf_root);

	void _convert_csg_shape_to_gltf(CSGShape3D *in_current, GLTFNodeIndex in_gltf_parent, Ref<GLTFNode> in_gltf_node, Ref<GLTFState> in_state_arg);

	void _convert_camera_to_gltf(Camera3D *in_camera, Ref<GLTFState> in_state_arg,
			Ref<GLTFNode> in_gltf_node);
	void _convert_grid_map_to_gltf(
			GridMap *in_grid_map,
			GLTFNodeIndex in_parent_node_index,
			GLTFNodeIndex in_root_node_index,
			Ref<GLTFNode> in_gltf_node, Ref<GLTFState> in_state_arg);
	void _convert_multi_mesh_instance_to_gltf(
			MultiMeshInstance3D *in_multi_mesh_instance,
			GLTFNodeIndex in_parent_node_index,
			GLTFNodeIndex in_root_node_index,
			Ref<GLTFNode> in_gltf_node, Ref<GLTFState> in_state_arg);
	void _convert_skeleton_to_gltf(
			Skeleton3D *in_scene_parent, Ref<GLTFState> in_state_arg,
			GLTFNodeIndex in_parent_node_index,
			GLTFNodeIndex in_root_node_index,
			Ref<GLTFNode> in_gltf_node);
	void _convert_bone_attachment_to_gltf(BoneAttachment3D *in_bone_attachment,
			Ref<GLTFState> in_state_arg,
			GLTFNodeIndex in_parent_node_index,
			GLTFNodeIndex in_root_node_index,
			Ref<GLTFNode> in_gltf_node);
	void _convert_mesh_instance_to_gltf(MeshInstance3D *in_mesh_instance,
			Ref<GLTFState> in_state_arg,
			Ref<GLTFNode> in_gltf_node);
	GLTFMeshIndex _convert_mesh_to_gltf(Ref<GLTFState> in_state_arg,
			MeshInstance3D *in_mesh_instance);

	Error _serialize(Ref<GLTFState> in_state_arg);
	Error _parse(Ref<GLTFState> in_state_arg, const String &in_path, Ref<FileAccess> in_file);
};

DECLARE_VARIANT_ENUM(GLTFDocument::RootNodeMode);
DECLARE_VARIANT_ENUM(GLTFDocument::TextureMapMode);
DECLARE_VARIANT_ENUM(GLTFDocument::VisibilityMode);
DECLARE_VARIANT_BITFIELD(GLTFDocument::ImportFlags);
