/**************************************************************************/
/*  gltf_camera.h                                                         */

#pragma once

#include "core/io/resource.h"

class Camera3D;
class GLTFObjectModelProperty;

// Reference and test file:
// https://github.com/KhronosGroup/glTF-Tutorials/blob/master/gltfTutorial/gltfTutorial_015_SimpleCameras.md

class GLTFCamera : public Resource {
	ORBLIT_CLASS(GLTFCamera, Resource);

private:
	// glTF has no default camera values, they should always be specified in
	// the glTF file. Here we default to Orblit's default camera settings.
	bool perspective = true;
	real_t fov = Math::deg_to_rad(75.0);
	real_t size_mag = 0.5;
	real_t depth_far = 4000.0;
	real_t depth_near = 0.05;

protected:
	static void register_members();

public:
	static void set_fov_conversion_expressions(Ref<GLTFObjectModelProperty> &out_obj_model_prop);

	bool get_perspective() const { return perspective; }
	void set_perspective(bool in_val) { perspective = in_val; }
	real_t get_fov() const { return fov; }
	void set_fov(real_t in_val) { fov = in_val; }
	real_t get_size_mag() const { return size_mag; }
	void set_size_mag(real_t in_val) { size_mag = in_val; }
	real_t get_depth_far() const { return depth_far; }
	void set_depth_far(real_t in_val) { depth_far = in_val; }
	real_t get_depth_near() const { return depth_near; }
	void set_depth_near(real_t in_val) { depth_near = in_val; }

	static Ref<GLTFCamera> from_node(const Camera3D *in_camera);
	Camera3D *to_node() const;

	static Ref<GLTFCamera> from_dictionary(const Dictionary &in_dictionary);
	virtual Dictionary to_dictionary() const;
};
