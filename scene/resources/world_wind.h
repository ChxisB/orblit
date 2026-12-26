/**************************************************************************/
/*  world_wind.h                                                          */
/**************************************************************************/

#pragma once

#include "core/math/vector3.h"
#include "core/string/string_name.h"

// The one wind of the world. A Wind3D writes it. Shaders read it from two global values and
// code reads it here, so both see the same gusts.
namespace WorldWind {

struct State {
	Vector3 velocity; // Meters per second.
	real_t gustiness = 0.0; // How far a gust strays from the velocity, 0 to 1.
	real_t gust_size = 12.0; // Meters between gusts.
	real_t gust_offset = 0.0; // Meters the gusts have travelled, kept under gust_size.
};

// The shader side of velocity_at. The two change together.
constexpr const char *SHADER_FUNCTION = R"(
global uniform vec4 orblit_wind;
global uniform vec2 orblit_wind_gust;

vec3 world_wind_at(vec3 point) {
	float speed = length(orblit_wind.xz);
	if (speed <= 0.0) {
		return orblit_wind.xyz;
	}
	vec2 along = orblit_wind.xz / speed;
	float k = TAU / orblit_wind_gust.x;
	float s = k * (dot(point.xz, along) - orblit_wind_gust.y);
	float t = k / 1.7 * dot(point.xz, vec2(-along.y, along.x));
	float gust = 0.65 * sin(s + 1.5 * sin(t)) + 0.35 * sin(3.0 * s - 2.0 * t);
	return orblit_wind.xyz * (1.0 + orblit_wind.w * gust);
}
)";

// Adds the global values to the renderer. Called once, as the scene types are registered.
void register_shader_values();
bool is_shader_value(const StringName &in_name);

const State &get_state();
void set_state(const State &in_state);

Vector3 velocity_at(const Vector3 &in_point);

} // namespace WorldWind
