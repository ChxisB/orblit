/**************************************************************************/
/*  gltf_document_extension.h                                             */

#pragma once

#include "../gltf_state.h"

#include "scene/spatial/entity_spatial.h"

class GLTFDocumentExtension : public Resource {
	ORBLIT_CLASS(GLTFDocumentExtension, Resource);

protected:
	static void register_members();

public:
	// Import process.
	virtual Error import_preflight(Ref<GLTFState> in_state_arg, const Vector<String> &in_extensions);
	virtual Vector<String> get_supported_extensions();
	virtual Error parse_node_extensions(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, const Dictionary &in_extensions);
	virtual Error parse_image_data(Ref<GLTFState> in_state_arg, const PackedByteArray &in_image_data, const String &in_mime_type, Ref<Image> out_image_arg);
	virtual String get_image_file_extension();
	virtual Error parse_texture_json(Ref<GLTFState> in_state_arg, const Dictionary &in_texture_json, Ref<GLTFTexture> out_gltf_texture);
	virtual Ref<GLTFObjectModelProperty> import_object_model_property(Ref<GLTFState> in_state_arg, const PackedStringArray &in_split_json_pointer, const TypedArray<EntityPath> &in_partial_paths);
	virtual Error import_post_parse(Ref<GLTFState> in_state_arg);
	virtual Error import_pre_generate(Ref<GLTFState> in_state_arg);
	virtual Entity3D *generate_scene_node(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, Entity *in_scene_parent);
	virtual Error import_node(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, Dictionary &out_json, Entity *in_node_arg);
	virtual Error import_post(Ref<GLTFState> in_state_arg, Entity *in_node_arg);
	// Export process.
	virtual List<PropertyInfo> export_get_property_list(Entity *in_root_node);
	virtual Error export_preflight(Ref<GLTFState> in_state_arg, Entity *in_root);
	virtual void convert_scene_node(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, Entity *in_scene_node);
	virtual Error export_post_convert(Ref<GLTFState> in_state_arg, Entity *in_root);
	virtual Error export_preserialize(Ref<GLTFState> in_state_arg);
	virtual Ref<GLTFObjectModelProperty> export_object_model_property(Ref<GLTFState> in_state_arg, const EntityPath &in_node_path, const Entity *in_orblit_node, GLTFNodeIndex in_gltf_node_index, const Object *in_target_object, int in_target_depth);
	virtual Vector<String> get_saveable_image_formats();
	virtual PackedByteArray serialize_image_to_bytes(Ref<GLTFState> in_state_arg, Ref<Image> in_image_arg, Dictionary &out_image_dict, const String &in_image_format, float in_lossy_quality);
	virtual Error save_image_at_path(Ref<GLTFState> in_state_arg, Ref<Image> in_image_arg, const String &in_file_path, const String &in_image_format, float in_lossy_quality);
	virtual Error serialize_texture_json(Ref<GLTFState> in_state_arg, Dictionary &out_texture_json, Ref<GLTFTexture> in_gltf_texture, const String &in_image_format);
	virtual Error export_node(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, Dictionary &out_json, Entity *in_node_arg);
	virtual Error export_post(Ref<GLTFState> in_state_arg);

	// Import process.
	ORBLIT_VIRTUAL2R(Error, _import_preflight, Ref<GLTFState>, Vector<String>);
	ORBLIT_VIRTUAL0R(Vector<String>, _get_supported_extensions);
	ORBLIT_VIRTUAL3R(Error, _parse_node_extensions, Ref<GLTFState>, Ref<GLTFNode>, Dictionary);
	ORBLIT_VIRTUAL4R(Error, _parse_image_data, Ref<GLTFState>, PackedByteArray, String, Ref<Image>);
	ORBLIT_VIRTUAL0R(String, _get_image_file_extension);
	ORBLIT_VIRTUAL3R(Error, _parse_texture_json, Ref<GLTFState>, Dictionary, Ref<GLTFTexture>);
	ORBLIT_VIRTUAL3R(Ref<GLTFObjectModelProperty>, _import_object_model_property, Ref<GLTFState>, PackedStringArray, TypedArray<EntityPath>);
	ORBLIT_VIRTUAL1R(Error, _import_post_parse, Ref<GLTFState>);
	ORBLIT_VIRTUAL1R(Error, _import_pre_generate, Ref<GLTFState>);
	ORBLIT_VIRTUAL3R(Entity3D *, _generate_scene_node, Ref<GLTFState>, Ref<GLTFNode>, Entity *);
	ORBLIT_VIRTUAL4R(Error, _import_node, Ref<GLTFState>, Ref<GLTFNode>, Dictionary, Entity *);
	ORBLIT_VIRTUAL2R(Error, _import_post, Ref<GLTFState>, Entity *);
	// Export process.
	ORBLIT_VIRTUAL1R(TypedArray<Dictionary>, _export_get_property_list, Entity *);
	ORBLIT_VIRTUAL2R(Error, _export_preflight, Ref<GLTFState>, Entity *);
	ORBLIT_VIRTUAL3(_convert_scene_node, Ref<GLTFState>, Ref<GLTFNode>, Entity *);
	ORBLIT_VIRTUAL2R(Error, _export_post_convert, Ref<GLTFState>, Entity *);
	ORBLIT_VIRTUAL1R(Error, _export_preserialize, Ref<GLTFState>);
	ORBLIT_VIRTUAL6R(Ref<GLTFObjectModelProperty>, _export_object_model_property, Ref<GLTFState>, EntityPath, const Entity *, GLTFNodeIndex, const Object *, int);
	ORBLIT_VIRTUAL0R(Vector<String>, _get_saveable_image_formats);
	ORBLIT_VIRTUAL5R(PackedByteArray, _serialize_image_to_bytes, Ref<GLTFState>, Ref<Image>, Dictionary, String, float);
	ORBLIT_VIRTUAL5R(Error, _save_image_at_path, Ref<GLTFState>, Ref<Image>, String, String, float);
	ORBLIT_VIRTUAL4R(Error, _serialize_texture_json, Ref<GLTFState>, Dictionary, Ref<GLTFTexture>, String);
	ORBLIT_VIRTUAL4R(Error, _export_node, Ref<GLTFState>, Ref<GLTFNode>, Dictionary, Entity *);
	ORBLIT_VIRTUAL1R(Error, _export_post, Ref<GLTFState>);
};
