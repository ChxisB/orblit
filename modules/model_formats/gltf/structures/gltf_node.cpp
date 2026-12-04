/**************************************************************************/
/*  gltf_node.cpp                                                         */

#include "gltf_node.h"

#include "../gltf_state.h"

#include "core/object/class_registry.h"

void GLTFNode::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_original_name"), &GLTFNode::get_original_name);
	ClassRegistry::bind_method(D_METHOD("set_original_name", "original_name"), &GLTFNode::set_original_name);
	ClassRegistry::bind_method(D_METHOD("get_parent"), &GLTFNode::get_parent);
	ClassRegistry::bind_method(D_METHOD("set_parent", "parent"), &GLTFNode::set_parent);
	ClassRegistry::bind_method(D_METHOD("get_height"), &GLTFNode::get_height);
	ClassRegistry::bind_method(D_METHOD("set_height", "height"), &GLTFNode::set_height);
	ClassRegistry::bind_method(D_METHOD("get_xform"), &GLTFNode::get_xform);
	ClassRegistry::bind_method(D_METHOD("set_xform", "xform"), &GLTFNode::set_xform);
	ClassRegistry::bind_method(D_METHOD("get_mesh"), &GLTFNode::get_mesh);
	ClassRegistry::bind_method(D_METHOD("set_mesh", "mesh"), &GLTFNode::set_mesh);
	ClassRegistry::bind_method(D_METHOD("get_camera"), &GLTFNode::get_camera);
	ClassRegistry::bind_method(D_METHOD("set_camera", "camera"), &GLTFNode::set_camera);
	ClassRegistry::bind_method(D_METHOD("get_skin"), &GLTFNode::get_skin);
	ClassRegistry::bind_method(D_METHOD("set_skin", "skin"), &GLTFNode::set_skin);
	ClassRegistry::bind_method(D_METHOD("get_skeleton"), &GLTFNode::get_skeleton);
	ClassRegistry::bind_method(D_METHOD("set_skeleton", "skeleton"), &GLTFNode::set_skeleton);
	ClassRegistry::bind_method(D_METHOD("get_position"), &GLTFNode::get_position);
	ClassRegistry::bind_method(D_METHOD("set_position", "position"), &GLTFNode::set_position);
	ClassRegistry::bind_method(D_METHOD("get_rotation"), &GLTFNode::get_rotation);
	ClassRegistry::bind_method(D_METHOD("set_rotation", "rotation"), &GLTFNode::set_rotation);
	ClassRegistry::bind_method(D_METHOD("get_scale"), &GLTFNode::get_scale);
	ClassRegistry::bind_method(D_METHOD("set_scale", "scale"), &GLTFNode::set_scale);
	ClassRegistry::bind_method(D_METHOD("get_children"), &GLTFNode::get_children);
	ClassRegistry::bind_method(D_METHOD("set_children", "children"), &GLTFNode::set_children);
	ClassRegistry::bind_method(D_METHOD("append_child_index", "child_index"), &GLTFNode::append_child_index);
	ClassRegistry::bind_method(D_METHOD("get_light"), &GLTFNode::get_light);
	ClassRegistry::bind_method(D_METHOD("set_light", "light"), &GLTFNode::set_light);
	ClassRegistry::bind_method(D_METHOD("get_visible"), &GLTFNode::get_visible);
	ClassRegistry::bind_method(D_METHOD("set_visible", "visible"), &GLTFNode::set_visible);
	ClassRegistry::bind_method(D_METHOD("get_additional_data", "extension_name"), &GLTFNode::get_additional_data);
	ClassRegistry::bind_method(D_METHOD("set_additional_data", "extension_name", "additional_data"), &GLTFNode::set_additional_data);
	ClassRegistry::bind_method(D_METHOD("get_scene_node_path", "gltf_state", "handle_skeletons"), &GLTFNode::get_scene_node_path, DEFVAL(true));

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "original_name"), "set_original_name", "get_original_name"); // String
	ADD_PROPERTY(PropertyInfo(Variant::INT, "parent"), "set_parent", "get_parent"); // GLTFNodeIndex
	ADD_PROPERTY(PropertyInfo(Variant::INT, "height"), "set_height", "get_height"); // int
	ADD_PROPERTY(PropertyInfo(Variant::TRANSFORM3D, "xform"), "set_xform", "get_xform"); // Transform3D
	ADD_PROPERTY(PropertyInfo(Variant::INT, "mesh"), "set_mesh", "get_mesh"); // GLTFMeshIndex
	ADD_PROPERTY(PropertyInfo(Variant::INT, "camera"), "set_camera", "get_camera"); // GLTFCameraIndex
	ADD_PROPERTY(PropertyInfo(Variant::INT, "skin"), "set_skin", "get_skin"); // GLTFSkinIndex
	ADD_PROPERTY(PropertyInfo(Variant::INT, "skeleton"), "set_skeleton", "get_skeleton"); // GLTFSkeletonIndex
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "position"), "set_position", "get_position"); // Vector3
	ADD_PROPERTY(PropertyInfo(Variant::QUATERNION, "rotation"), "set_rotation", "get_rotation"); // Quaternion
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "scale"), "set_scale", "get_scale"); // Vector3
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "children"), "set_children", "get_children"); // Vector<int>
	ADD_PROPERTY(PropertyInfo(Variant::INT, "light"), "set_light", "get_light"); // GLTFLightIndex
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "visible"), "set_visible", "get_visible"); // bool
}

String GLTFNode::get_original_name() {
	return original_name;
}
void GLTFNode::set_original_name(const String &in_name_arg) {
	original_name = in_name_arg;
}

GLTFNodeIndex GLTFNode::get_parent() {
	return parent;
}

void GLTFNode::set_parent(GLTFNodeIndex in_parent) {
	parent = in_parent;
}

int GLTFNode::get_height() {
	return height;
}

void GLTFNode::set_height(int in_height_arg) {
	height = in_height_arg;
}

Transform3D GLTFNode::get_xform() {
	return transform;
}

void GLTFNode::set_xform(const Transform3D &in_xform) {
	transform = in_xform;
}

GLTFMeshIndex GLTFNode::get_mesh() {
	return mesh;
}

void GLTFNode::set_mesh(GLTFMeshIndex in_mesh) {
	mesh = in_mesh;
}

GLTFCameraIndex GLTFNode::get_camera() {
	return camera;
}

void GLTFNode::set_camera(GLTFCameraIndex in_camera) {
	camera = in_camera;
}

GLTFSkinIndex GLTFNode::get_skin() {
	return skin;
}

void GLTFNode::set_skin(GLTFSkinIndex in_skin) {
	skin = in_skin;
}

GLTFSkeletonIndex GLTFNode::get_skeleton() {
	return skeleton;
}

void GLTFNode::set_skeleton(GLTFSkeletonIndex in_skeleton) {
	skeleton = in_skeleton;
}

Vector3 GLTFNode::get_position() {
	return transform.origin;
}

void GLTFNode::set_position(const Vector3 &in_position) {
	transform.origin = in_position;
}

Quaternion GLTFNode::get_rotation() {
	return transform.basis.get_rotation_quaternion();
}

void GLTFNode::set_rotation(const Quaternion &in_rotation) {
	transform.basis.set_quaternion_scale(in_rotation, transform.basis.get_scale());
}

Vector3 GLTFNode::get_scale() {
	return transform.basis.get_scale();
}

void GLTFNode::set_scale(const Vector3 &in_scale) {
	transform.basis = transform.basis.orthonormalized() * Basis::from_scale(in_scale);
}

Vector<int> GLTFNode::get_children() {
	return Vector<int>(children);
}

void GLTFNode::set_children(const Vector<int> &in_children) {
	children = Vector<int>(in_children);
}

void GLTFNode::append_child_index(int in_child_index) {
	children.append(in_child_index);
}

GLTFLightIndex GLTFNode::get_light() {
	return light;
}

void GLTFNode::set_light(GLTFLightIndex in_light) {
	light = in_light;
}

bool GLTFNode::get_visible() {
	return visible;
}

void GLTFNode::set_visible(bool in_visible) {
	visible = in_visible;
}

Variant GLTFNode::get_additional_data(const StringName &in_extension_name) {
	return additional_data.get(in_extension_name, Variant());
}

bool GLTFNode::has_additional_data(const StringName &in_extension_name) {
	return additional_data.has(in_extension_name);
}

void GLTFNode::set_additional_data(const StringName &in_extension_name, Variant in_additional_data) {
	additional_data[in_extension_name] = in_additional_data;
}

EntityPath GLTFNode::get_scene_node_path(Ref<GLTFState> in_state_arg, bool in_handle_skeletons) {
	RETURN_VALUE_IF_MSG(in_state_arg.is_null(), EntityPath(), "Cannot get scene node path because GLTFState is null.");
	Vector<StringName> path;
	Vector<StringName> subpath;
	Ref<GLTFNode> current_gltf_node = this;
	const int gltf_node_count = in_state_arg->nodes.size();
	if (in_handle_skeletons && skeleton != -1) {
		// Special case for skeleton nodes, skip all bones so that the path is to the Skeleton3D node.
		// A path that would otherwise be `A/B/C/Bone1/Bone2/Bone3` becomes `A/B/C/Skeleton3D:Bone3`.
		subpath.append(get_name());
		// The generated Skeleton3D node will be named Skeleton3D, so add it to the path.
		path.append("Skeleton3D");
		do {
			const int parent_index = current_gltf_node->get_parent();
			RETURN_VALUE_IF_BAD_INDEX(parent_index, gltf_node_count, EntityPath());
			current_gltf_node = in_state_arg->nodes[parent_index];
		} while (current_gltf_node->skeleton != -1);
	}
	const bool is_orblit_single_root = in_state_arg->extensions_used.has("ORBLIT_single_root");
	while (true) {
		const int parent_index = current_gltf_node->get_parent();
		if (is_orblit_single_root && parent_index == -1) {
			// For ORBLIT_single_root scenes, the root glTF node becomes the Orblit scene root, so it
			// should not be included in the path. Ex: A/B/C, A is single root, we want B/C only.
			break;
		}
		path.insert(0, current_gltf_node->get_name());
		if (!is_orblit_single_root && parent_index == -1) {
			break;
		}
		RETURN_VALUE_IF_BAD_INDEX(parent_index, gltf_node_count, EntityPath());
		current_gltf_node = in_state_arg->nodes[parent_index];
	}
	if (unlikely(path.is_empty())) {
		path.append(".");
	}
	return EntityPath(path, subpath, false);
}
