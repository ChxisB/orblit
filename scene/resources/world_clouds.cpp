/**************************************************************************/
/*  world_clouds.cpp                                                      */
/**************************************************************************/

#include "world_clouds.h"

#include "systems/rendering/rendering_system.h"

namespace WorldClouds {

static constexpr const char *CAMERA_VALUE = "orblit_cloud_camera";
static constexpr const char *DRIFT_VALUE = "orblit_cloud_drift";
static constexpr const char *LEVEL_VALUE = "orblit_cloud_level";

static Vector3 camera;
static Vector2 drift;
static int sample_level = DEFAULT_SAMPLE_LEVEL;
static ObjectID writer;

void register_shader_values() {
	RS *rendering = RS::get_singleton();
	rendering->global_shader_parameter_add(CAMERA_VALUE, RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC3, Vector3());
	rendering->global_shader_parameter_add(DRIFT_VALUE, RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC2, Vector2());
	rendering->global_shader_parameter_add(LEVEL_VALUE, RenderingSystemEnums::GLOBAL_VAR_TYPE_INT, DEFAULT_SAMPLE_LEVEL);
	camera = Vector3();
	drift = Vector2();
	sample_level = DEFAULT_SAMPLE_LEVEL;
	writer = ObjectID();
}

void claim(ObjectID in_sky) {
	if (writer.is_null()) {
		writer = in_sky;
	}
}

bool is_writer(ObjectID in_sky) {
	return writer == in_sky;
}

void release(ObjectID in_sky) {
	if (writer != in_sky) {
		return;
	}
	writer = ObjectID();
	set_camera(Vector3());
	set_drift(Vector2());
}

bool is_engine_value(const StringName &in_name) {
	return in_name == CAMERA_VALUE || in_name == DRIFT_VALUE || in_name == LEVEL_VALUE;
}

void set_camera(const Vector3 &in_position) {
	if (in_position != camera) {
		camera = in_position;
		RS::get_singleton()->global_shader_parameter_set(CAMERA_VALUE, camera);
	}
}

void set_drift(const Vector2 &in_tiles) {
	if (in_tiles != drift) {
		drift = in_tiles;
		RS::get_singleton()->global_shader_parameter_set(DRIFT_VALUE, drift);
	}
}

void set_sample_level(int in_level) {
	const int level = CLAMP(in_level, 0, MAX_SAMPLE_LEVEL);
	if (level != sample_level) {
		sample_level = level;
		RS::get_singleton()->global_shader_parameter_set(LEVEL_VALUE, sample_level);
	}
}

Vector3 get_camera() {
	return camera;
}

Vector2 get_drift() {
	return drift;
}

int get_sample_level() {
	return sample_level;
}

} // namespace WorldClouds
