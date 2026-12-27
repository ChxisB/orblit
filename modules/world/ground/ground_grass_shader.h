/**************************************************************************/
/*  ground_grass_shader.h                                                 */

#pragma once

#include "ground_shader.h"

#include "scene/resources/world_weather.h"

// Places one tuft of three blades for each instance. The instance holds a ring
// cell counted from the camera, so tufts stay put in the world while the rings
// follow. A tuft that shows nothing collapses to a point and costs no pixels.
namespace GroundGrassShader {

constexpr const char *CODE = R"GLSL(
shader_type spatial;
render_mode cull_disabled;

// ground lookup

uniform float near_range = 10.0;
uniform float ring_fade = 0.15;
uniform float grass_range = 80.0;
uniform float grass_spacing = 0.22;
uniform float blade_height = 0.35;
uniform float blade_width = 0.04;
uniform vec3 base_color : source_color;
uniform vec3 tip_color : source_color;
uniform uint slot_mask = 4294967295u;
uniform float max_slope = 40.0;
uniform vec2 wind = vec2(0.28, 0.1);
// How far the gusts have moved, in noise cells.
uniform vec2 drift = vec2(0.0);
uniform vec4 pushers[8];
uniform int pusher_count = 0;

varying float along_blade;
varying vec3 blade_tint;

vec4 hash4(vec2 at) {
	vec4 p = fract(at.xyxy * vec4(0.1031, 0.1030, 0.0973, 0.1099));
	p += dot(p, p.wzxy + 33.33);
	return fract((p.xxyz + p.yzzw) * p.zywx);
}

// The noise repeats every 64 cells, so the drift can wrap without a jump.
float corner_value(vec2 cell) {
	return hash4(mod(cell, 64.0)).x;
}

float smooth_noise(vec2 at) {
	vec2 cell = floor(at);
	vec2 blend = smoothstep(vec2(0.0), vec2(1.0), at - cell);
	return mix(mix(corner_value(cell), corner_value(cell + vec2(1.0, 0.0)), blend.x),
			mix(corner_value(cell + vec2(0.0, 1.0)), corner_value(cell + vec2(1.0)), blend.x), blend.y);
}

// The height of the triangle the ground draws under a point, and its slope.
// The finest ground ring that covers the point sets the cell size. The rings
// stretch some cells along their edges, so the triangle is found from the
// placed corners. A corner only ever moves one cell forward, so the four
// cells at and before the point hold it.
float drawn_height(vec2 at, vec2 camera, out vec2 slope, out bool present) {
	float cell = vertex_spacing;
	int level = 0;
	for (; level < 7; level++) {
		vec2 middle = floor(camera / (2.0 * cell)) * 2.0 * cell;
		if (all(lessThanEqual(abs(at - middle), vec2(float(ring_cells / 2) * cell)))) {
			break;
		}
		cell *= 2.0;
	}
	ivec2 under = ivec2(floor((at - floor(camera / (2.0 * cell)) * 2.0 * cell) / cell));
	slope = vec2(0.0);
	present = false;
	for (int i = 0; i < 8; i++) {
		// A ground cell splits from (1, 0) to (0, 1).
		ivec2 first = under - ivec2((i >> 1) & 1, i >> 2);
		ivec2 a = first + ivec2(i & 1);
		ivec2 b = first + ivec2(1, 0);
		ivec2 c = first + ivec2(0, 1);
		vec2 from = place(a, level, camera);
		vec2 to_b = place(b, level, camera) - from;
		vec2 to_c = place(c, level, camera) - from;
		float area = to_b.x * to_c.y - to_b.y * to_c.x;
		if (abs(area) < 0.0001 * cell * cell) {
			continue;
		}
		vec2 to_at = at - from;
		float u = (to_at.x * to_c.y - to_at.y * to_c.x) / area;
		float v = (to_b.x * to_at.y - to_b.y * to_at.x) / area;
		if (min(u, v) < -0.001 || u + v > 1.001) {
			continue;
		}
		bool has_a;
		bool has_b;
		bool has_c;
		float low = surface_height(a, level, camera, has_a);
		float rise_b = surface_height(b, level, camera, has_b) - low;
		float rise_c = surface_height(c, level, camera, has_c) - low;
		present = has_a && has_b && has_c;
		slope = vec2(rise_b * to_c.y - rise_c * to_b.y, rise_c * to_b.x - rise_b * to_c.x) / area;
		return low + u * rise_b + v * rise_c;
	}
	return 0.0;
}

// Whether the paint under a point grows grass, and its color. `roll` picks a
// side of a blend of two slots, so a painted edge thins out.
bool grows(vec2 at, float upness, float roll, out vec3 tint) {
	ivec2 inside;
	int layer = locate(ivec2(round(at / vertex_spacing)), inside);
	tint = vec3(1.0);
	if (layer < 0) {
		return false;
	}
	uint bits = floatBitsToUint(texelFetch(covers, ivec3(inside, layer), 0).r);
	vec4 paint = texelFetch(colors, ivec3(inside, layer), 0);
	tint = mix(vec3(1.0), paint.rgb, paint.a);
	if ((bits & 4u) != 0u) {
		return false;
	}
	if (slot_count == 0) {
		return true;
	}
	float cos_slope = cos(radians(auto_slope));
	int base;
	int overlay;
	float blend;
	pick_slots(bits, 1.0 - smoothstep(cos_slope - 0.05, cos_slope + 0.05, upness), base, overlay, blend);
	return (slot_mask & (1u << uint(roll < blend ? overlay : base))) != 0u;
}

// Each ring fades in over the end of the one inside it.
float ring_weight(int ring, float away) {
	float outer = min(near_range * float(1 << ring), grass_range);
	float weight = 1.0 - smoothstep(outer * (1.0 - ring_fade), outer, away);
	if (ring > 0) {
		float inner = near_range * float(1 << (ring - 1));
		weight *= smoothstep(inner * (1.0 - ring_fade), inner, away);
	}
	return weight;
}

bool out_of_view(vec4 clip, vec2 margin) {
	return clip.w < -margin.x || abs(clip.x) > clip.w + margin.x || abs(clip.y) > clip.w + margin.y;
}

// How far the wind bends a blade. Gusts roll across the field downwind, with a
// small flutter on top.
vec2 wind_bend(vec2 foot, float phase) {
	float gust = smooth_noise(foot * 0.15 - drift);
	return wind * (0.3 + 1.6 * gust * gust + 0.15 * sin(TIME * 6.0 + phase * TAU));
}

// Blades part around each pusher and flatten under it.
void push(vec2 foot, float ground, inout vec2 bend, inout float height) {
	for (int i = 0; i < pusher_count; i++) {
		vec2 away = foot - pushers[i].xz;
		float close = 1.0 - length(away) / max(pushers[i].w, 0.0001);
		if (close > 0.0 && abs(pushers[i].y - ground) < pushers[i].w + 2.0) {
			bend += away / max(length(away), 0.0001) * close * 1.5;
			height *= 1.0 - 0.6 * close;
		}
	}
}

// weather functions
void vertex() {
	int ring = int(INSTANCE_CUSTOM.z + 0.5);
	float side = grass_spacing * float(1 << ring);
	// The field only moves, turns and scales, so this undoes it without a full inverse per vertex.
	mat3 basis = mat3(MODEL_MATRIX);
	vec3 camera = (MAIN_CAM_INV_VIEW_MATRIX[3].xyz - MODEL_MATRIX[3].xyz) * basis /
			vec3(dot(basis[0], basis[0]), dot(basis[1], basis[1]), dot(basis[2], basis[2]));
	// Counting from the nearest corner keeps the camera within half a cell.
	vec2 cell = floor(camera.xz / side + 0.5) + INSTANCE_CUSTOM.xy;
	vec2 key = mod(cell, 4096.0) + float(ring) * 37.0;
	vec4 roll = hash4(key);
	vec2 root = (cell + roll.xy) * side;
	float fade = ring_weight(ring, length(root - camera.xz));
	vec2 slope = vec2(0.0);
	float ground = 0.0;
	vec3 up = vec3(0.0, 1.0, 0.0);
	vec3 tint = vec3(1.0);
	if (fade > 0.0) {
		bool present;
		ground = drawn_height(root, camera.xz, slope, present);
		up = normalize(vec3(-slope.x, 1.0, -slope.y));
		vec4 clip = PROJECTION_MATRIX * (VIEW_MATRIX * (MODEL_MATRIX * vec4(root.x, ground, root.y, 1.0)));
		vec2 margin = (blade_height * 2.0 + blade_width * 2.0 + side) * abs(vec2(PROJECTION_MATRIX[0][0], PROJECTION_MATRIX[1][1]));
		if (!present || up.y < cos(radians(max_slope)) || out_of_view(clip, margin) || !grows(root, up.y, roll.z, tint)) {
			fade = 0.0;
		}
	}

	float along = VERTEX.y;
	float across = VERTEX.z;
	vec4 own = hash4(key + VERTEX.x * 17.0 + 71.0);
	vec2 facing = vec2(cos(own.x * TAU), sin(own.x * TAU));
	vec2 foot = root + (own.yz - 0.5) * side * 0.7;
	float height = blade_height * (0.6 + 0.8 * own.w) * fade;

	vec2 bend = facing * (0.1 + 0.3 * own.y) + wind_bend(foot, own.x);
	push(foot, ground, bend, height);
	// A blade lies down no further than this, so a strong wind cannot stretch it.
	bend /= max(1.0, length(bend) / 1.4);
	float bent = min(dot(bend, bend), 1.0);
	vec2 flat_at = foot + bend * height * along * along + vec2(-facing.y, facing.x) * across * blade_width * (0.5 + 0.4 * float(ring));
	float rise = ground + dot(slope, foot - root) + height * along * (1.0 - 0.4 * bent * along);

	along_blade = along;
	blade_tint = tint * (0.8 + 0.4 * own.w);
	// Mostly the ground's normal, so the field shades like the land under it.
	NORMAL = normalize(up * 1.6 + vec3(facing.x, 0.0, facing.y) * 0.6);
	VERTEX = fade > 0.0 ? vec3(flat_at.x, rise, flat_at.y) : vec3(0.0);
}

void fragment() {
	// Both faces take the same light.
	if (!FRONT_FACING) {
		NORMAL = -NORMAL;
	}
	ALBEDO = mix(base_color, tip_color, along_blade) * blade_tint;
	ROUGHNESS = 0.85;
	SPECULAR = 0.2;
	BACKLIGHT = tip_color * 0.3 * along_blade;
	vec3 dry = ALBEDO;
// weather surface
	// The tips stick out of the snow.
	ALBEDO = mix(ALBEDO, dry, smoothstep(0.1, 0.7, along_blade));
}
)GLSL";

inline String get_code() {
	return String(CODE)
			.replace("// ground lookup", GroundShader::get_lookup())
			.replace("// weather functions", WorldWeather::SHADER_FUNCTIONS)
			.replace("// weather surface", WorldWeather::SHADER_SURFACE);
}

} // namespace GroundGrassShader
