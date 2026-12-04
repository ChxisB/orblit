/**************************************************************************/
/*  gltf_document_extension.cpp                                           */

#include "gltf_document_extension.h"

#include "core/object/class_registry.h" // IWYU pragma: keep. `ORBLIT_VIRTUAL_BIND` macro.

void GLTFDocumentExtension::register_members() {
	// Import process.
	ORBLIT_VIRTUAL_BIND(_import_preflight, "state", "extensions");
	ORBLIT_VIRTUAL_BIND(_get_supported_extensions);
	ORBLIT_VIRTUAL_BIND(_parse_node_extensions, "state", "gltf_node", "extensions");
	ORBLIT_VIRTUAL_BIND(_parse_image_data, "state", "image_data", "mime_type", "ret_image");
	ORBLIT_VIRTUAL_BIND(_get_image_file_extension);
	ORBLIT_VIRTUAL_BIND(_parse_texture_json, "state", "texture_json", "ret_gltf_texture");
	ORBLIT_VIRTUAL_BIND(_import_object_model_property, "state", "split_json_pointer", "partial_paths");
	ORBLIT_VIRTUAL_BIND(_import_post_parse, "state");
	ORBLIT_VIRTUAL_BIND(_import_pre_generate, "state");
	ORBLIT_VIRTUAL_BIND(_generate_scene_node, "state", "gltf_node", "scene_parent");
	ORBLIT_VIRTUAL_BIND(_import_node, "state", "gltf_node", "json", "node");
	ORBLIT_VIRTUAL_BIND(_import_post, "state", "root");
	// Export process.
	ORBLIT_VIRTUAL_BIND(_export_get_property_list, "root_node");
	ORBLIT_VIRTUAL_BIND(_export_preflight, "state", "root");
	ORBLIT_VIRTUAL_BIND(_convert_scene_node, "state", "gltf_node", "scene_node");
	ORBLIT_VIRTUAL_BIND(_export_post_convert, "state", "root");
	ORBLIT_VIRTUAL_BIND(_export_preserialize, "state");
	ORBLIT_VIRTUAL_BIND(_export_object_model_property, "state", "node_path", "orblit_node", "gltf_node_index", "target_object", "target_depth");
	ORBLIT_VIRTUAL_BIND(_get_saveable_image_formats);
	ORBLIT_VIRTUAL_BIND(_serialize_image_to_bytes, "state", "image", "image_dict", "image_format", "lossy_quality");
	ORBLIT_VIRTUAL_BIND(_save_image_at_path, "state", "image", "file_path", "image_format", "lossy_quality");
	ORBLIT_VIRTUAL_BIND(_serialize_texture_json, "state", "texture_json", "gltf_texture", "image_format");
	ORBLIT_VIRTUAL_BIND(_export_node, "state", "gltf_node", "json", "node");
	ORBLIT_VIRTUAL_BIND(_export_post, "state");
}

// Import process.
Error GLTFDocumentExtension::import_preflight(Ref<GLTFState> in_state_arg, const Vector<String> &in_extensions) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_import_preflight, in_state_arg, in_extensions, err);
	return err;
}

Vector<String> GLTFDocumentExtension::get_supported_extensions() {
	Vector<String> ret;
	ORBLIT_VIRTUAL_CALL(_get_supported_extensions, ret);
	return ret;
}

Error GLTFDocumentExtension::parse_node_extensions(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, const Dictionary &in_extensions) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_gltf_node.is_null(), ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_parse_node_extensions, in_state_arg, in_gltf_node, Dictionary(in_extensions), err);
	return err;
}

Error GLTFDocumentExtension::parse_image_data(Ref<GLTFState> in_state_arg, const PackedByteArray &in_image_data, const String &in_mime_type, Ref<Image> out_image_arg) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(out_image_arg.is_null(), ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_parse_image_data, in_state_arg, in_image_data, in_mime_type, out_image_arg, err);
	return err;
}

String GLTFDocumentExtension::get_image_file_extension() {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_image_file_extension, ret);
	return ret;
}

Error GLTFDocumentExtension::parse_texture_json(Ref<GLTFState> in_state_arg, const Dictionary &in_texture_json, Ref<GLTFTexture> out_gltf_texture) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(out_gltf_texture.is_null(), ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_parse_texture_json, in_state_arg, Dictionary(in_texture_json), out_gltf_texture, err);
	return err;
}

Ref<GLTFObjectModelProperty> GLTFDocumentExtension::import_object_model_property(Ref<GLTFState> in_state_arg, const PackedStringArray &in_split_json_pointer, const TypedArray<EntityPath> &in_partial_paths) {
	Ref<GLTFObjectModelProperty> ret;
	RETURN_VALUE_IF(in_state_arg.is_null(), ret);
	ORBLIT_VIRTUAL_CALL(_import_object_model_property, in_state_arg, in_split_json_pointer, in_partial_paths, ret);
	return ret;
}

Error GLTFDocumentExtension::import_post_parse(Ref<GLTFState> in_state_arg) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_import_post_parse, in_state_arg, err);
	return err;
}

Error GLTFDocumentExtension::import_pre_generate(Ref<GLTFState> in_state_arg) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_import_pre_generate, in_state_arg, err);
	return err;
}

Entity3D *GLTFDocumentExtension::generate_scene_node(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, Entity *in_scene_parent) {
	RETURN_VALUE_IF(in_state_arg.is_null(), nullptr);
	RETURN_VALUE_IF(in_gltf_node.is_null(), nullptr);
	Entity3D *ret_node = nullptr;
	ORBLIT_VIRTUAL_CALL(_generate_scene_node, in_state_arg, in_gltf_node, in_scene_parent, ret_node);
	return ret_node;
}

Error GLTFDocumentExtension::import_node(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, Dictionary &out_dict, Entity *in_node_arg) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_gltf_node.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_NULL(in_node_arg, ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_import_node, in_state_arg, in_gltf_node, Dictionary(out_dict), in_node_arg, err);
	return err;
}

Error GLTFDocumentExtension::import_post(Ref<GLTFState> in_state_arg, Entity *in_root) {
	RETURN_VALUE_IF_NULL(in_root, ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_import_post, in_state_arg, in_root, err);
	return err;
}

// Export process.
List<PropertyInfo> GLTFDocumentExtension::export_get_property_list(Entity *in_root_node) {
	TypedArray<Dictionary> ret_dicts;
	ORBLIT_VIRTUAL_CALL(_export_get_property_list, in_root_node, ret_dicts);
	List<PropertyInfo> ret;
	if (ret_dicts.is_empty()) {
		return ret;
	}
	for (int i = 0; i < ret_dicts.size(); i++) {
		ret.push_back(PropertyInfo::from_dict(ret_dicts[i]));
	}
	return ret;
}

Error GLTFDocumentExtension::export_preflight(Ref<GLTFState> in_state_arg, Entity *in_root) {
	RETURN_VALUE_IF_NULL(in_root, ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_export_preflight, in_state_arg, in_root, err);
	return err;
}

void GLTFDocumentExtension::convert_scene_node(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, Entity *in_scene_node) {
	RETURN_IF(in_state_arg.is_null());
	RETURN_IF(in_gltf_node.is_null());
	RETURN_IF_NULL(in_scene_node);
	ORBLIT_VIRTUAL_CALL(_convert_scene_node, in_state_arg, in_gltf_node, in_scene_node);
}

Error GLTFDocumentExtension::export_post_convert(Ref<GLTFState> in_state_arg, Entity *in_root) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_NULL(in_root, ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_export_post_convert, in_state_arg, in_root, err);
	return err;
}

Error GLTFDocumentExtension::export_preserialize(Ref<GLTFState> in_state_arg) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_export_preserialize, in_state_arg, err);
	return err;
}

Ref<GLTFObjectModelProperty> GLTFDocumentExtension::export_object_model_property(Ref<GLTFState> in_state_arg, const EntityPath &in_node_path, const Entity *in_orblit_node, GLTFNodeIndex in_gltf_node_index, const Object *in_target_object, int in_target_depth) {
	Ref<GLTFObjectModelProperty> ret;
	RETURN_VALUE_IF(in_state_arg.is_null(), ret);
	RETURN_VALUE_IF_NULL(in_orblit_node, ret);
	RETURN_VALUE_IF_NULL(in_target_object, ret);
	ORBLIT_VIRTUAL_CALL(_export_object_model_property, in_state_arg, in_node_path, in_orblit_node, in_gltf_node_index, in_target_object, in_target_depth, ret);
	return ret;
}

Vector<String> GLTFDocumentExtension::get_saveable_image_formats() {
	Vector<String> ret;
	ORBLIT_VIRTUAL_CALL(_get_saveable_image_formats, ret);
	return ret;
}

PackedByteArray GLTFDocumentExtension::serialize_image_to_bytes(Ref<GLTFState> in_state_arg, Ref<Image> in_image_arg, Dictionary &out_image_dict, const String &in_image_format, float in_lossy_quality) {
	PackedByteArray ret;
	RETURN_VALUE_IF(in_state_arg.is_null(), ret);
	RETURN_VALUE_IF(in_image_arg.is_null(), ret);
	ORBLIT_VIRTUAL_CALL(_serialize_image_to_bytes, in_state_arg, in_image_arg, Dictionary(out_image_dict), in_image_format, in_lossy_quality, ret);
	return ret;
}

Error GLTFDocumentExtension::save_image_at_path(Ref<GLTFState> in_state_arg, Ref<Image> in_image_arg, const String &in_file_path, const String &in_image_format, float in_lossy_quality) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_image_arg.is_null(), ERR_INVALID_PARAMETER);
	Error ret = OK;
	ORBLIT_VIRTUAL_CALL(_save_image_at_path, in_state_arg, in_image_arg, in_file_path, in_image_format, in_lossy_quality, ret);
	return ret;
}

Error GLTFDocumentExtension::serialize_texture_json(Ref<GLTFState> in_state_arg, Dictionary &out_texture_json, Ref<GLTFTexture> in_gltf_texture, const String &in_image_format) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_gltf_texture.is_null(), ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_serialize_texture_json, in_state_arg, Dictionary(out_texture_json), in_gltf_texture, in_image_format, err);
	return err;
}

Error GLTFDocumentExtension::export_node(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, Dictionary &out_dict, Entity *in_node_arg) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_gltf_node.is_null(), ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_export_node, in_state_arg, in_gltf_node, Dictionary(out_dict), in_node_arg, err);
	return err;
}

Error GLTFDocumentExtension::export_post(Ref<GLTFState> in_state_arg) {
	RETURN_VALUE_IF(in_state_arg.is_null(), ERR_INVALID_PARAMETER);
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_export_post, in_state_arg, err);
	return err;
}
