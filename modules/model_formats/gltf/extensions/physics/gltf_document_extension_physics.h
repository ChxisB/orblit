/**************************************************************************/
/*  gltf_document_extension_physics.h                                     */

#pragma once

#include "../gltf_document_extension.h"

class GLTFDocumentExtensionPhysics : public GLTFDocumentExtension {
	ORBLIT_CLASS(GLTFDocumentExtensionPhysics, GLTFDocumentExtension);

public:
	// Import process.
	Error import_preflight(Ref<GLTFState> in_state_arg, const Vector<String> &in_extensions) override;
	Vector<String> get_supported_extensions() override;
	Error parse_node_extensions(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, const Dictionary &in_extensions) override;
	Ref<GLTFObjectModelProperty> import_object_model_property(Ref<GLTFState> in_state_arg, const PackedStringArray &in_split_json_pointer, const TypedArray<EntityPath> &in_partial_paths) override;
	Entity3D *generate_scene_node(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, Entity *in_scene_parent) override;
	// Export process.
	void convert_scene_node(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, Entity *in_scene_node) override;
	Error export_preserialize(Ref<GLTFState> in_state_arg) override;
	Ref<GLTFObjectModelProperty> export_object_model_property(Ref<GLTFState> in_state_arg, const EntityPath &in_node_path, const Entity *in_orblit_node, GLTFNodeIndex in_gltf_node_index, const Object *in_target_object, int in_target_depth) override;
	Error export_node(Ref<GLTFState> in_state_arg, Ref<GLTFNode> in_gltf_node, Dictionary &out_node_json, Entity *in_scene_node) override;
};
