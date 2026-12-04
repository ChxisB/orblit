/**************************************************************************/
/*  test_gltf_object_model.h                                              */

#pragma once

#include "../gltf_document.h"
#include "../gltf_state.h"
#include "../structures/gltf_mesh.h"
#include "../structures/gltf_node.h"
#include "../structures/gltf_object_model_property.h"

#include "scene/resources/material.h"
#include "tests/test_macros.h"

namespace TestGltfObjectModel {

// One node whose mesh uses one material with its occlusion texture on UV2.
static Ref<GLTFState> make_state() {
	Ref<StandardMaterial3D> material;
	material.instantiate();
	material->set_flag(BaseMaterial3D::FLAG_AO_ON_UV2, true);

	Ref<GLTFMesh> mesh;
	mesh.instantiate();
	mesh->set_instance_materials({ material });

	Ref<GLTFNode> node;
	node.instantiate();
	node->set_name("Model");
	node->set_mesh(0);

	Ref<GLTFState> state;
	state.instantiate();
	state->set_materials({ material });
	state->set_meshes({ mesh });
	state->set_nodes({ node });
	return state;
}

TEST_CASE("[GLTF] A texture transform pointer maps to the UV set of its texture") {
	const Ref<GLTFState> state = make_state();
	const Ref<GLTFObjectModelProperty> property = GLTFDocument::import_object_model_property(state, "/materials/0/occlusionTexture/extensions/KHR_texture_transform/offset");
	REQUIRE(property.is_valid());
	CHECK(property->get_node_paths() == TypedArray<EntityPath>({ EntityPath("Model:mesh:surface_0/material:uv2_offset") }));
}

TEST_CASE("[GLTF] A texture transform pointer without its last segment maps nothing") {
	const Ref<GLTFState> state = make_state();
	MUTE_ERROR_PRINTING
	for (const char *pointer : { "/materials/0/occlusionTexture/extensions/KHR_texture_transform", "/materials/0/pbrMetallicRoughness/baseColorTexture/extensions/KHR_texture_transform" }) {
		const Ref<GLTFObjectModelProperty> property = GLTFDocument::import_object_model_property(state, pointer);
		REQUIRE(property.is_valid());
		CHECK_FALSE(property->has_node_paths());
	}
	UNMUTE_ERROR_PRINTING
}

} // namespace TestGltfObjectModel
