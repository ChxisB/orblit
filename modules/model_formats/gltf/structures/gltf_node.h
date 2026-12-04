/**************************************************************************/
/*  gltf_node.h                                                           */

#pragma once

#include "../gltf_defines.h"

#include "core/io/resource.h"

class GLTFNode : public Resource {
	ORBLIT_CLASS(GLTFNode, Resource);
	friend class GLTFAnimationExport;
	friend class GLTFAnimationImport;
	friend class GLTFDocument;
	friend class GLTFObjectModel;
	friend class SkinTool;
	friend class FBXDocument;

private:
	String original_name;
	GLTFNodeIndex parent = -1;
	int height = -1;
	Transform3D transform;
	GLTFMeshIndex mesh = -1;
	GLTFCameraIndex camera = -1;
	GLTFSkinIndex skin = -1;
	GLTFSkeletonIndex skeleton = -1;
	bool joint = false;
	bool visible = true;
	Vector<int> children;
	GLTFLightIndex light = -1;
	Dictionary additional_data;

protected:
	static void register_members();

public:
	String get_original_name();
	void set_original_name(const String &in_name_arg);

	GLTFNodeIndex get_parent();
	void set_parent(GLTFNodeIndex in_parent);

	int get_height();
	void set_height(int in_height_arg);

	Transform3D get_xform();
	void set_xform(const Transform3D &in_xform);

	Transform3D get_rest_xform();
	void set_rest_xform(const Transform3D &in_rest_xform);

	GLTFMeshIndex get_mesh();
	void set_mesh(GLTFMeshIndex in_mesh);

	GLTFCameraIndex get_camera();
	void set_camera(GLTFCameraIndex in_camera);

	GLTFSkinIndex get_skin();
	void set_skin(GLTFSkinIndex in_skin);

	GLTFSkeletonIndex get_skeleton();
	void set_skeleton(GLTFSkeletonIndex in_skeleton);

	Vector3 get_position();
	void set_position(const Vector3 &in_position);

	Quaternion get_rotation();
	void set_rotation(const Quaternion &in_rotation);

	Vector3 get_scale();
	void set_scale(const Vector3 &in_scale);

	Vector<int> get_children();
	void set_children(const Vector<int> &in_children);
	void append_child_index(int in_child_index);

	GLTFLightIndex get_light();
	void set_light(GLTFLightIndex in_light);

	bool get_visible();
	void set_visible(bool in_visible);

	Variant get_additional_data(const StringName &in_extension_name);
	bool has_additional_data(const StringName &in_extension_name);
	void set_additional_data(const StringName &in_extension_name, Variant in_additional_data);

	EntityPath get_scene_node_path(Ref<GLTFState> in_state_arg, bool in_handle_skeletons = true);
};
