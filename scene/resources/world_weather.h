/**************************************************************************/
/*  world_weather.h                                                       */
/**************************************************************************/

#pragma once

#include "core/containers/rid.h"
#include "core/math/vector2.h"
#include "core/math/vector4.h"
#include "core/object/object_id.h"
#include "core/string/string_name.h"

// Wet and snowy surfaces. A SkyCycle writes how wet and how snowy the world
// is, and where its roofs are. Materials that opt in and Ground3D read them
// from two global values.
namespace WorldWeather {

// The roof grid is this many meters wide, one texel a meter, and wraps. See
// SkyShelter.
// shortcut: a surface more than 16 m from the camera reads as open, so a far
// floor indoors looks wet. Add a coarse far grid when a game needs one.
constexpr int SHELTER_SPAN = 32;

// Declarations the surface code reads.
constexpr const char *SHADER_FUNCTIONS = R"(
global uniform vec4 orblit_surface_weather; // Wetness, snow cover, roof grid corner.
global uniform sampler2D orblit_shelter : filter_nearest, repeat_enable;

float weather_hash(vec2 cell) {
	vec3 p = fract(vec3(cell.xyx) * 0.1031);
	p += dot(p, p.yzx + 33.33);
	return fract((p.x + p.y) * p.z);
}

float weather_noise(vec2 at) {
	vec2 cell = floor(at);
	vec2 blend = smoothstep(vec2(0.0), vec2(1.0), at - cell);
	return mix(mix(weather_hash(cell), weather_hash(cell + vec2(1.0, 0.0)), blend.x),
			mix(weather_hash(cell + vec2(0.0, 1.0)), weather_hash(cell + vec2(1.0)), blend.x), blend.y);
}
)";

// The end of a fragment function. A dry world costs one test.
constexpr const char *SHADER_SURFACE = R"(
	float weather_flatten = 0.0;
	if (orblit_surface_weather.x + orblit_surface_weather.y > 0.0) {
		vec3 weather_point = (INV_VIEW_MATRIX * vec4(VERTEX, 1.0)).xyz;
		vec3 weather_normal = normalize(mat3(INV_VIEW_MATRIX) * NORMAL);
		float weather_broad = weather_noise(weather_point.xz * 0.35);
		float weather_fine = weather_noise(weather_point.xz * 2.3);
		// Read off the face by its normal, so a wall reads the cell it looks at.
		// The noise makes the edge of the dry patch ragged, not square.
		vec2 weather_roof_at = weather_point.xz + weather_normal.xz * 0.5 + (vec2(weather_fine, weather_broad) - 0.5) * 0.6;
		vec2 weather_roof_from_middle = abs(weather_roof_at - orblit_surface_weather.zw - 16.0);
		float weather_up = weather_normal.y;
		// Nothing falls on a face that looks down.
		float weather_open = smoothstep(-0.5, -0.1, weather_up);
		if (max(weather_roof_from_middle.x, weather_roof_from_middle.y) < 16.0) {
			// A slope needs more room than a floor or a wall, or it reads as roofed.
			float weather_margin = 0.3 + 3.0 * max(weather_up, 0.0) * (1.0 - max(weather_up, 0.0));
			weather_open *= step(textureLod(orblit_shelter, weather_roof_at / 32.0, 0.0).r - weather_margin, weather_point.y);
		}
		float weather_wet = orblit_surface_weather.x * weather_open;
		float weather_snow = orblit_surface_weather.y * weather_open;

		float weather_porous = clamp(ROUGHNESS * 1.5, 0.0, 1.0) * (1.0 - METALLIC);
		ALBEDO *= 1.0 - 0.45 * weather_wet * weather_porous;
		float weather_puddle = smoothstep(0.6, 0.66, weather_broad) * smoothstep(0.96, 0.995, weather_up) * smoothstep(0.5, 1.0, weather_wet);
		ROUGHNESS = mix(ROUGHNESS, min(ROUGHNESS, mix(0.25, 0.03, weather_puddle)), weather_wet * smoothstep(-0.2, 0.8, weather_up));

		float weather_snow_edge = 1.0 - 0.75 * weather_snow;
		float weather_cover = smoothstep(weather_snow_edge, weather_snow_edge + 0.25, weather_up + (weather_fine - 0.5) * 0.4) * min(weather_snow * 6.0, 1.0);
		ALBEDO = mix(ALBEDO, vec3(0.86, 0.88, 0.92), weather_cover);
		ROUGHNESS = mix(ROUGHNESS, 0.65, weather_cover);
		METALLIC *= 1.0 - weather_cover;
		weather_flatten = 1.0 - (1.0 - weather_puddle) * (1.0 - 0.7 * weather_cover);
	}
)";

// Goes after the surface code of a shader that writes NORMAL_MAP. Water and
// snow hide its bumps. A shader without one is left off the tangent path.
constexpr const char *SHADER_FLATTEN_NORMALS = "	NORMAL_MAP_DEPTH *= 1.0 - weather_flatten;\n";

// Adds the global values to the renderer. Called once, as the scene types are
// registered.
void register_shader_values();

// One sky writes the world at a time, so two never fight over it. The first to
// claim it keeps it until it releases it.
void claim(ObjectID in_sky);
[[nodiscard]] bool is_writer(ObjectID in_sky);
// Dries the world if this sky was writing it.
void release(ObjectID in_sky);

// Whether a global shader value is the engine's own, which the editor leaves out
// of its lists.
[[nodiscard]] bool is_engine_value(const StringName &in_name);

void set_surface(real_t in_wetness, real_t in_snow_cover);
// The roof grid's heights, one meter a texel. An invalid texture means no roofs.
void set_shelter(const RID &in_heights);
void set_shelter_corner(const Vector2 &in_low);
// A lightning flash the sky shader adds: the direction to it and how bright.
void set_flash(const Vector4 &in_flash);

// What the shaders read: wetness, snow cover, roof grid corner.
Vector4 get_values();

} // namespace WorldWeather
