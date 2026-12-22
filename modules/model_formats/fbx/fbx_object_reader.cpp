/**************************************************************************/
/*  fbx_object_reader.cpp                                                 */

// FBXDocument: lights and cameras.

#include "fbx_convert.h"
#include "fbx_document.h"

#include "modules/model_formats/gltf/extensions/gltf_light.h"
#include "modules/model_formats/gltf/structures/gltf_camera.h"

namespace {

// Each table follows the order of the parser's enum.
constexpr const char *LIGHT_TYPE_NAMES[] = { "point", "directional", "spot", "area", "volume" };
constexpr const char *LIGHT_DECAY_NAMES[] = { "none", "linear", "quadratic", "cubic" };
constexpr const char *AREA_SHAPE_NAMES[] = { "rectangle", "sphere" };

// The engine's lights do not hold everything the file says. The scene builder
// reads the rest back from here.
Dictionary light_extras(const ufbx_light &in_light) {
	Dictionary extras;
	extras["shadow"] = in_light.cast_shadows;
	if (size_t(in_light.decay) < std_size(LIGHT_DECAY_NAMES)) {
		extras["decay"] = LIGHT_DECAY_NAMES[in_light.decay];
	}
	if (size_t(in_light.area_shape) < std_size(AREA_SHAPE_NAMES)) {
		extras["areaShape"] = AREA_SHAPE_NAMES[in_light.area_shape];
	}
	extras["castLight"] = in_light.cast_light;
	extras["castShadows"] = in_light.cast_shadows;
	return extras;
}

Ref<GLTFLight> read_light(const ufbx_light &in_source) {
	Ref<GLTFLight> light;
	light.instantiate();
	light->set_name(FBXConvert::to_string(in_source.name));
	light->set_color(Color(in_source.color.x, in_source.color.y, in_source.color.z));
	light->set_intensity(in_source.intensity);
	const size_t type = size_t(in_source.type);
	light->set_light_type(type < std_size(LIGHT_TYPE_NAMES) ? LIGHT_TYPE_NAMES[type] : "unknown");
	light->set_inner_cone_angle(in_source.inner_angle);
	light->set_outer_cone_angle(in_source.outer_angle);
	light->set_additional_data("ORBLIT_fbx_light", light_extras(in_source));
	return light;
}

Ref<GLTFCamera> read_camera(const ufbx_camera &in_source) {
	Ref<GLTFCamera> camera;
	camera.instantiate();
	camera->set_name(FBXConvert::to_string(in_source.name));
	const bool perspective = in_source.projection_mode == UFBX_PROJECTION_MODE_PERSPECTIVE;
	camera->set_perspective(perspective);
	if (perspective) {
		camera->set_fov(Math::deg_to_rad(real_t(in_source.field_of_view_deg.y)));
	} else {
		// The file gives the full height and the engine takes half of it.
		camera->set_size_mag(real_t(in_source.orthographic_size.y * 0.5f));
	}
	// Zero means the file does not say, and the default stands.
	if (in_source.near_plane != 0.0f) {
		camera->set_depth_near(in_source.near_plane);
	}
	if (in_source.far_plane != 0.0f) {
		camera->set_depth_far(in_source.far_plane);
	}
	return camera;
}

} // namespace

Error FBXDocument::_parse_lights(Ref<FBXState> in_state_arg) {
	for (const ufbx_light *source : in_state_arg->scene->lights) {
		in_state_arg->lights.push_back(read_light(*source));
	}
	print_verbose("FBX: Total lights: " + itos(in_state_arg->lights.size()));
	return OK;
}

Error FBXDocument::_parse_cameras(Ref<FBXState> in_state_arg) {
	for (const ufbx_camera *source : in_state_arg->scene->cameras) {
		in_state_arg->cameras.push_back(read_camera(*source));
	}
	print_verbose("FBX: Total cameras: " + itos(in_state_arg->cameras.size()));
	return OK;
}
