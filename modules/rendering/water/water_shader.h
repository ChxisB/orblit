/**************************************************************************/
/*  water_shader.h                                                        */

#pragma once

#include "core/string/ustring.h"

// The surface shaders of the lake and the river. Both read the scene depth and the screen
// behind the water, so the shore fades, the bottom bends and foam gathers where the water is
// shallow. Neither uses a texture file. Foam and ripples come from sines, so a build of any
// tier draws them without an asset.
namespace WaterShader {

// The lake needs a table of waves as long as the renderer draws. The river needs no table.
constexpr const char *TERMS_MARK = "%TERMS%";

// The fewest depth bands a low poly surface can have. One band would be a flat color.
constexpr int MIN_POLY_STEPS = 2;

constexpr const char *COMMON = R"GLSL(
uniform float time = 0.0;
uniform vec3 shallow_color : source_color = vec3(0.2, 0.55, 0.6);
uniform vec3 deep_color : source_color = vec3(0.02, 0.12, 0.25);
uniform float clarity = 2.5;
uniform float refraction = 0.05;
uniform float foam_depth = 0.35;
// Zero draws smooth water. A step count draws flat faces, bands the depth color in that many
// steps and gives the foam a hard edge.
uniform float poly_steps = 0.0;
// The compatibility renderer keeps depth from -1 to 1. The others keep it from 0 to 1.
uniform float depth_is_signed = 0.0;
uniform sampler2D depth_texture : hint_depth_texture, repeat_disable, filter_nearest;
uniform sampler2D screen_texture : hint_screen_texture, repeat_disable, filter_linear_mipmap;

// How far the water stands above what is behind it, in meters along the view.
float water_depth(vec2 screen_uv, float surface_z, mat4 inv_projection) {
	float raw = texture(depth_texture, screen_uv).x;
	float depth = raw * (1.0 + depth_is_signed) - depth_is_signed;
	vec4 view = inv_projection * vec4(screen_uv * 2.0 - 1.0, depth, 1.0);
	view.xyz /= view.w;
	return max(-view.z + surface_z, 0.0);
}

void shade(vec2 screen_uv, float depth, vec3 normal, float extra_foam, out vec3 albedo, out vec3 emission, out float roughness) {
	bool poly = poly_steps > 0.0;
	float deep = clamp(depth / clarity, 0.0, 1.0);
	deep = poly ? floor(deep * poly_steps) / poly_steps : deep;
	float shore = poly ? 1.0 - step(foam_depth, depth) : 1.0 - smoothstep(0.0, foam_depth, depth);
	float pulse = poly ? 1.0 : 0.65 + 0.35 * sin(time * 1.7 + depth * 9.0);
	float foam = clamp(shore * pulse + extra_foam, 0.0, 1.0);
	foam = poly ? step(0.5, foam) : foam;
	vec3 behind = textureLod(screen_texture, screen_uv + normal.xy * refraction * (1.0 - deep), 0.0).rgb;
	float body = mix(0.1, 1.0, deep);
	albedo = mix(mix(shallow_color, deep_color, deep) * body, vec3(0.9), foam);
	emission = behind * (1.0 - body) * (1.0 - foam);
	roughness = mix(0.05, 0.8, foam);
}
)GLSL";

constexpr const char *LAKE = R"GLSL(
shader_type spatial;
render_mode specular_schlick_ggx;

uniform vec4 wave_dir[%TERMS%];
uniform vec2 wave_amp[%TERMS%];
)GLSL";

constexpr const char *LAKE_BODY = R"GLSL(
void vertex() {
	vec3 offset = vec3(0.0);
	vec3 slope = vec3(0.0, 1.0, 0.0);
	for (int i = 0; i < %TERMS%; i++) {
		float phase = wave_dir[i].z * dot(wave_dir[i].xy, VERTEX.xz) - wave_dir[i].w * time;
		float s = sin(phase);
		float c = cos(phase);
		offset.xz += wave_dir[i].xy * wave_amp[i].y * c;
		offset.y += wave_amp[i].x * s;
		slope.xz -= wave_dir[i].xy * wave_dir[i].z * wave_amp[i].x * c;
		slope.y -= wave_dir[i].z * wave_amp[i].y * s;
	}
	VERTEX += offset;
	NORMAL = normalize(slope);
}

void fragment() {
	if (poly_steps > 0.0) {
		NORMAL = normalize(cross(dFdx(VERTEX), dFdy(VERTEX)));
	}
	float depth = water_depth(SCREEN_UV, VERTEX.z, INV_PROJECTION_MATRIX);
	vec3 albedo;
	vec3 emitted;
	float rough;
	shade(SCREEN_UV, depth, NORMAL, 0.0, albedo, emitted, rough);
	ALBEDO = albedo;
	EMISSION = emitted;
	ROUGHNESS = rough;
}
)GLSL";

// The flow map holds, per texel across and along the strip: the push toward a bank, the speed
// downstream and the foam. UV tiles the ripples, UV2 reads the map.
constexpr const char *RIVER = R"GLSL(
shader_type spatial;
render_mode specular_schlick_ggx;

uniform sampler2D flow_map : filter_linear, repeat_disable;
uniform float flow_speed = 1.0;
uniform float tile_size = 4.0;
uniform float ripple_strength = 0.35;

float ripple(vec2 p) {
	return sin(p.x * 6.2831853 + sin(p.y * 3.1)) * sin(p.y * 5.3 + sin(p.x * 2.3));
}

void fragment() {
	vec3 flow = texture(flow_map, UV2).rgb;
	vec2 direction = vec2((flow.r - 0.5) * 2.0, flow.g) * flow_speed;
	// Two copies of the pattern slide downstream and fade in turn. Each runs two seconds a cycle.
	float phase_a = fract(time * 0.5);
	float phase_b = fract(time * 0.5 + 0.5);
	float blend = abs(2.0 * phase_a - 1.0);
	vec2 travel = direction * (2.0 / tile_size);
	float wobble = mix(ripple(UV - travel * phase_a), ripple(UV - travel * phase_b), blend);
	vec3 normal = normalize(NORMAL + vec3(wobble, 0.0, wobble * 0.5) * ripple_strength);
	if (poly_steps > 0.0) {
		normal = normalize(cross(dFdx(VERTEX), dFdy(VERTEX)));
	}
	float depth = water_depth(SCREEN_UV, VERTEX.z, INV_PROJECTION_MATRIX);
	vec3 albedo;
	vec3 emitted;
	float rough;
	shade(SCREEN_UV, depth, normal, flow.b * (0.6 + 0.4 * wobble), albedo, emitted, rough);
	ALBEDO = albedo;
	EMISSION = emitted;
	ROUGHNESS = rough;
	NORMAL = normal;
}
)GLSL";

inline String lake_code(int in_terms) {
	return (String(LAKE) + COMMON + LAKE_BODY).replace(TERMS_MARK, itos(in_terms));
}

inline String river_code() {
	return String(RIVER).replace("void fragment()", String(COMMON) + "\nvoid fragment()");
}

} //namespace WaterShader
