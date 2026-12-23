/**************************************************************************/
/*  fbx_scene_builder.cpp                                                 */

#include "fbx_document.h"
#include "fbx_math.h"
#include "fbx_names.h"

#include "scene/spatial/bone_attachment_spatial.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"
#include "scene/spatial/light_spatial.h"

#include "modules/model_formats/gltf/extensions/gltf_light.h"
#include "modules/model_formats/gltf/structures/gltf_camera.h"
#include "modules/model_formats/gltf/structures/gltf_mesh.h"
#include "modules/model_formats/gltf/structures/gltf_skeleton.h"
#include "modules/model_formats/gltf/structures/gltf_skin.h"

namespace {

// Hangs the attachment in the scene and returns it as the parent to use next.
Entity *place_attachment(BoneAttachment3D *in_attachment, Entity *in_parent, Entity *in_root, const String &in_name) {
	in_parent->add_child(in_attachment, true);
	in_attachment->set_owner(in_root);
	in_attachment->set_name(in_name);
	return in_attachment;
}

// Hands a new node and everything under it to the scene root.
void own_by_scene_root(Entity *in_node, Entity *in_root) {
	if (in_node != in_root) {
		in_node->propagate_call(StringName("set_owner"), Array{ in_root });
	}
}

// The engine node for a light of the importer's type name, or nullptr.
Light3D *new_light(const String &in_type) {
	if (in_type == "point") {
		return heap_new(OmniLight3D);
	}
	if (in_type == "directional") {
		return heap_new(DirectionalLight3D);
	}
	if (in_type == "spot") {
		return heap_new(SpotLight3D);
	}
	return nullptr;
}

void apply_light_settings(const Ref<GLTFLight> &in_source, Light3D *r_light) {
	r_light->set_name(in_source->get_name());
	r_light->set_color(in_source->get_color());
	r_light->set_param(Light3D::PARAM_ENERGY, in_source->get_intensity());
	const Dictionary settings = in_source->get_additional_data("ORBLIT_fbx_light");
	if (settings.has("castShadows")) {
		r_light->set_shadow(settings["castShadows"]);
	}
	if (settings.has("castLight")) {
		r_light->set_visible(settings["castLight"]);
	}
}

// The file's own falloff types are not read: they often do not match what the
// author saw, so lights keep the engine's falloff over a long range.
void apply_light_shape(const Ref<GLTFLight> &in_source, Light3D *r_light) {
	SpotLight3D *spot = Object::cast_to<SpotLight3D>(r_light);
	if (spot) {
		spot->set_param(SpotLight3D::PARAM_SPOT_ANGLE, in_source->get_outer_cone_angle() / 2.0f);
		spot->set_param(SpotLight3D::PARAM_SPOT_ATTENUATION, FBXMath::spot_attenuation(in_source->get_inner_cone_angle(), in_source->get_outer_cone_angle()));
	}
	if (spot || Object::cast_to<OmniLight3D>(r_light)) {
		r_light->set_param(Light3D::PARAM_RANGE, 4096);
	}
}

void move_under_skeleton(ImporterMeshInstance3D *in_instance, Skeleton3D *in_skeleton, const Ref<Skin> &in_skin) {
	in_instance->get_parent()->remove_child(in_instance);
	in_instance->set_owner(nullptr);
	in_skeleton->add_child(in_instance, true);
	in_instance->set_owner(in_skeleton->get_owner());
	in_instance->set_skin(in_skin);
	in_instance->set_skeleton_path(in_instance->get_path_to(in_skeleton));
	in_instance->set_transform(Transform3D());
}

} // namespace

BoneAttachment3D *FBXDocument::_generate_bone_attachment(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index, const GLTFNodeIndex in_bone_index) {
	const Ref<GLTFNode> bone_node = in_state_arg->nodes[in_bone_index];
	BoneAttachment3D *attachment = heap_new(BoneAttachment3D);
	print_verbose("FBX: Creating bone attachment for: " + in_state_arg->nodes[in_node_index]->get_name());
	RETURN_VALUE_IF(!bone_node->joint, nullptr);
	attachment->set_bone_name(bone_node->get_name());
	return attachment;
}

ImporterMeshInstance3D *FBXDocument::_generate_mesh_instance(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index) {
	const Ref<GLTFNode> fbx_node = in_state_arg->nodes[in_node_index];
	RETURN_VALUE_IF_BAD_INDEX(fbx_node->mesh, in_state_arg->meshes.size(), nullptr);

	ImporterMeshInstance3D *instance = heap_new(ImporterMeshInstance3D);
	print_verbose("FBX: Creating mesh for: " + fbx_node->get_name());
	in_state_arg->scene_mesh_instances.insert(in_node_index, instance);
	const Ref<GLTFMesh> mesh = in_state_arg->meshes[fbx_node->mesh];
	if (mesh.is_valid() && mesh->get_mesh().is_valid()) {
		instance->set_mesh(mesh->get_mesh());
	}
	return instance;
}

Camera3D *FBXDocument::_generate_camera(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index) {
	const Ref<GLTFNode> fbx_node = in_state_arg->nodes[in_node_index];
	RETURN_VALUE_IF_BAD_INDEX(fbx_node->camera, in_state_arg->cameras.size(), nullptr);
	print_verbose("FBX: Creating camera for: " + fbx_node->get_name());
	const Ref<GLTFCamera> camera = in_state_arg->cameras[fbx_node->camera];
	return camera->to_node();
}

Light3D *FBXDocument::_generate_light(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index) {
	const Ref<GLTFNode> fbx_node = in_state_arg->nodes[in_node_index];
	RETURN_VALUE_IF_BAD_INDEX(fbx_node->light, in_state_arg->lights.size(), nullptr);
	print_verbose("FBX: Creating light for: " + fbx_node->get_name());

	const Ref<GLTFLight> source = in_state_arg->lights[fbx_node->light];
	Light3D *light = new_light(source->get_light_type());
	RETURN_VALUE_IF_NULL(light, nullptr);
	apply_light_settings(source, light);
	apply_light_shape(source, light);
	return light;
}

Entity3D *FBXDocument::_generate_spatial(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index) {
	Entity3D *spatial = heap_new(Entity3D);
	print_verbose("FBX: Converting spatial: " + in_state_arg->nodes[in_node_index]->get_name());
	return spatial;
}

// What a node shows: a mesh, a camera, a light, or nothing but a transform.
Entity3D *FBXDocument::_generate_content(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index) {
	const Ref<GLTFNode> fbx_node = in_state_arg->nodes[in_node_index];
	if (fbx_node->mesh >= 0) {
		return _generate_mesh_instance(in_state_arg, in_node_index);
	}
	if (fbx_node->camera >= 0) {
		return _generate_camera(in_state_arg, in_node_index);
	}
	if (fbx_node->light >= 0) {
		return _generate_light(in_state_arg, in_node_index);
	}
	return _generate_spatial(in_state_arg, in_node_index);
}

void FBXDocument::_generate_scene_node(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index, Entity *in_scene_parent, Entity *in_scene_root) {
	const Ref<GLTFNode> fbx_node = in_state_arg->nodes[in_node_index];
	if (fbx_node->skeleton >= 0) {
		_generate_skeleton_bone_node(in_state_arg, in_node_index, in_scene_parent, in_scene_root);
		return;
	}
	// A skinned mesh follows its skin. Anything else under a skeleton has to
	// follow the parent bone through an attachment.
	if (Object::cast_to<Skeleton3D>(in_scene_parent) && fbx_node->skin < 0) {
		in_scene_parent = place_attachment(_generate_bone_attachment(in_state_arg, in_node_index, fbx_node->parent), in_scene_parent, in_scene_root, fbx_node->get_name());
	}

	Entity3D *current_node = nullptr;
	if (fbx_node->skin >= 0 && fbx_node->mesh >= 0 && !fbx_node->children.is_empty()) {
		// The mesh gets its own node so the children do not hang under it.
		current_node = _generate_spatial(in_state_arg, in_node_index);
		Entity3D *mesh_instance = _generate_mesh_instance(in_state_arg, in_node_index);
		mesh_instance->set_name(fbx_node->get_name());
		current_node->add_child(mesh_instance, true);
	} else {
		current_node = _generate_content(in_state_arg, in_node_index);
	}
	RETURN_IF_NULL(current_node);

	in_scene_parent->add_child(current_node, true);
	own_by_scene_root(current_node, in_scene_root);
	current_node->set_transform(fbx_node->transform);
	current_node->set_name(fbx_node->get_name());

	in_state_arg->scene_nodes.insert(in_node_index, current_node);
	for (const GLTFNodeIndex child : fbx_node->children) {
		_generate_scene_node(in_state_arg, child, current_node, in_scene_root);
	}
}

void FBXDocument::_generate_skeleton_bone_node(Ref<FBXState> in_state_arg, const GLTFNodeIndex in_node_index, Entity *in_scene_parent, Entity *in_scene_root) {
	const Ref<GLTFNode> fbx_node = in_state_arg->nodes[in_node_index];
	Skeleton3D *skeleton = in_state_arg->skeletons[fbx_node->skeleton]->orblit_skeleton;

	// The first bone met brings its skeleton into the scene.
	const Skeleton3D *parent_skeleton = Object::cast_to<Skeleton3D>(in_scene_parent);
	if (parent_skeleton != skeleton) {
		if (parent_skeleton) {
			// Skeletons are not expected to nest directly.
			PRINT_ERROR(vformat("FBX: Generating scene detected direct parented Skeletons at node %d", in_node_index));
			in_scene_parent = place_attachment(_generate_bone_attachment(in_state_arg, in_node_index, fbx_node->parent), in_scene_parent, in_scene_root, FBXNames::claim_entity_name(in_state_arg->unique_names, "BoneAttachment3D"));
		}
		if (skeleton->get_parent() == nullptr) {
			in_scene_parent->add_child(skeleton, true);
			skeleton->set_owner(in_scene_root);
		}
	}

	// A bone is part of its skeleton. A node that also shows something adds a
	// child for it, and stands for that child in the tables.
	Entity3D *current_node = skeleton;
	if (skeleton) {
		in_scene_parent = skeleton;
	}
	if (fbx_node->mesh >= 0 || fbx_node->camera >= 0 || fbx_node->light >= 0) {
		// A skinned mesh follows its skin, anything else follows the bone.
		if (fbx_node->skin < 0 || fbx_node->mesh < 0) {
			in_scene_parent = place_attachment(_generate_bone_attachment(in_state_arg, in_node_index, in_node_index), in_scene_parent, in_scene_root, fbx_node->get_name());
		}
		// A light on a bone imports as a plain node.
		const bool shows_something = fbx_node->mesh >= 0 || fbx_node->camera >= 0;
		current_node = shows_something ? _generate_content(in_state_arg, in_node_index) : _generate_spatial(in_state_arg, in_node_index);
		in_scene_parent->add_child(current_node, true);
		own_by_scene_root(current_node, in_scene_root);
		// The bone already has the transform.
		current_node->set_name(fbx_node->get_name());
	}

	in_state_arg->scene_nodes.insert(in_node_index, current_node);
	for (const GLTFNodeIndex child : fbx_node->children) {
		_generate_scene_node(in_state_arg, child, skeleton, in_scene_root);
	}
}

// Scene generation places skinned meshes like any other node. They move under
// their skeleton once every skeleton is in the scene.
void FBXDocument::_process_mesh_instances(Ref<FBXState> in_state_arg) {
	for (GLTFNodeIndex node_i = 0; node_i < in_state_arg->nodes.size(); ++node_i) {
		const Ref<GLTFNode> node = in_state_arg->nodes[node_i];
		if (node.is_null() || node->skin < 0 || node->mesh < 0) {
			continue;
		}
		ImporterMeshInstance3D *mi = nullptr;
		if (const auto mi_element = in_state_arg->scene_mesh_instances.find(node_i)) {
			mi = mi_element->value;
		} else {
			const auto si_element = in_state_arg->scene_nodes.find(node_i);
			CONTINUE_IF_MSG(!si_element, vformat("Unable to find node %d", node_i));
			mi = Object::cast_to<ImporterMeshInstance3D>(si_element->value);
			CONTINUE_IF_MSG(mi == nullptr, vformat("Unable to cast node %d of type %s to ImporterMeshInstance3D", node_i, si_element->value->get_class_name()));
		}
		if (node->skin >= in_state_arg->skins.size() || in_state_arg->skins[node->skin]->skeleton < 0) {
			continue;
		}
		Skeleton3D *skeleton = in_state_arg->skeletons[in_state_arg->skins[node->skin]->skeleton]->orblit_skeleton;
		CONTINUE_IF_MSG(skeleton == nullptr, vformat("Unable to find Skeleton for node %d skin %d", node_i, node->skin));
		move_under_skeleton(mi, skeleton, in_state_arg->skins[node->skin]->orblit_skin);
	}
}
