/**************************************************************************/
/*  world_weather.cpp                                                     */
/**************************************************************************/

#include "world_weather.h"

#include "systems/rendering/rendering_system.h"

namespace WorldWeather {

static constexpr const char *SURFACE_VALUE = "orblit_surface_weather";
static constexpr const char *SHELTER_VALUE = "orblit_shelter";
static constexpr const char *FLASH_VALUE = "orblit_sky_flash";
// A corner no point is near, so every place reads as open.
static constexpr real_t NO_SHELTER = 1.0e9;

static Vector4 values(0, 0, NO_SHELTER, NO_SHELTER);
static RID shelter;
static Vector4 flash;
static ObjectID writer;

static void write_values(const Vector4 &in_values) {
	if (in_values != values) {
		values = in_values;
		RS::get_singleton()->global_shader_parameter_set(SURFACE_VALUE, values);
	}
}

void register_shader_values() {
	RS *rendering = RS::get_singleton();
	rendering->global_shader_parameter_add(SURFACE_VALUE, RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC4, Vector4(0, 0, NO_SHELTER, NO_SHELTER));
	rendering->global_shader_parameter_add(SHELTER_VALUE, RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2D, RID());
	rendering->global_shader_parameter_add(FLASH_VALUE, RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC4, Vector4());
	values = Vector4(0, 0, NO_SHELTER, NO_SHELTER);
	shelter = RID();
	flash = Vector4();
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
	set_surface(0.0, 0.0);
	set_shelter(RID());
	set_flash(Vector4());
}

bool is_engine_value(const StringName &in_name) {
	return in_name == SURFACE_VALUE || in_name == SHELTER_VALUE || in_name == FLASH_VALUE;
}

void set_surface(real_t in_wetness, real_t in_snow_cover) {
	write_values(Vector4(in_wetness, in_snow_cover, values.z, values.w));
}

void set_shelter(const RID &in_heights) {
	if (in_heights == shelter) {
		return;
	}
	shelter = in_heights;
	RS::get_singleton()->global_shader_parameter_set(SHELTER_VALUE, shelter);
	// A new grid has no cells cast yet.
	write_values(Vector4(values.x, values.y, NO_SHELTER, NO_SHELTER));
}

void set_shelter_corner(const Vector2 &in_low) {
	write_values(Vector4(values.x, values.y, in_low.x, in_low.y));
}

void set_flash(const Vector4 &in_flash) {
	if (in_flash != flash) {
		flash = in_flash;
		RS::get_singleton()->global_shader_parameter_set(FLASH_VALUE, flash);
	}
}

Vector4 get_values() {
	return values;
}

} // namespace WorldWeather
