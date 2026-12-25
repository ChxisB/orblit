/**************************************************************************/
/*  ground_shader.h                                                       */

#pragma once

#include "core/string/ustring.h"
#include "scene/resources/world_weather.h"

// The vertex shader places every vertex of the ground mesh. A vertex is stored
// as (cell x, level, cell z). The shader snaps each level to the camera, so
// the mesh never changes and the CPU does nothing per frame. The fragment
// shader reads the cover and colour of the four texels around each pixel.
// The bit positions of a cover word match CoverTexel.
namespace GroundShader {

constexpr const char *CODE = R"GLSL(
shader_type spatial;

uniform sampler2DArray heights : filter_nearest;
uniform sampler2DArray covers : filter_nearest;
uniform sampler2DArray colors : source_color, filter_nearest;
uniform sampler2D regions : filter_nearest;
uniform sampler2DArray albedo_array : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2DArray normal_array : filter_linear_mipmap_anisotropic, repeat_enable;
uniform int tile_size = 256;
uniform float vertex_spacing = 1.0;
uniform int ring_cells = 64;
uniform int region_half = 64;
uniform int slot_count = 0;
uniform float repeat_length[32];
uniform int auto_base = 0;
uniform int auto_overlay = 1;
uniform float auto_slope = 35.0;
uniform float blend_depth = 0.2;

varying float valid;
varying float upness;
varying vec2 ground_xz;

// The array layer holding a texel, or -1 where no tile covers it. `inside`
// is the texel inside that tile.
int locate(ivec2 texel, out ivec2 inside) {
	ivec2 tile = ivec2(floor(vec2(texel) / float(tile_size)));
	ivec2 slot = tile + ivec2(region_half);
	ivec2 limit = textureSize(regions, 0);
	inside = texel - tile * tile_size;
	if (slot.x < 0 || slot.y < 0 || slot.x >= limit.x || slot.y >= limit.y) {
		return -1;
	}
	float layer = texelFetch(regions, slot, 0).r;
	if (layer < 0.5) {
		return -1;
	}
	return int(layer + 0.5) - 1;
}

// The height of one texel. `present` is false where no tile covers it.
float texel_height(ivec2 texel, out bool present) {
	ivec2 inside;
	int layer = locate(texel, inside);
	present = layer >= 0;
	return present ? texelFetch(heights, ivec3(inside, layer), 0).r : 0.0;
}

float height_at(vec2 position, out bool present) {
	return texel_height(ivec2(round(position / vertex_spacing)), present);
}

float neighbour_height(vec2 position, float fallback) {
	bool present;
	float h = height_at(position, present);
	if (present) {
		return h;
	}
	return fallback;
}

// Each level sits on the lattice of twice its cell size, so it only ever
// moves in whole steps. The vertices on the inner edge of a ring also take
// the step of the finer level, which closes the gap between the two.
vec2 place(ivec2 index, int level, vec2 camera) {
	float cell = vertex_spacing * float(1 << level);
	vec2 center = floor(camera / (2.0 * cell)) * 2.0 * cell;
	vec2 shift = vec2(0.0);
	if (level > 0 && max(abs(index.x), abs(index.y)) == ring_cells / 4) {
		shift = round((floor(camera / cell) * cell - center) / cell);
	}
	return center + (vec2(index) + shift) * cell;
}

// Odd vertices on the outer edge have no partner on the coarser ring. They
// take the mean of their two neighbors along the edge, so both rings meet
// at one height.
float surface_height(ivec2 index, int level, vec2 camera, out bool present) {
	int edge = ring_cells / 2;
	ivec2 along = ivec2(0);
	if (abs(index.x) == edge && (index.y & 1) == 1) {
		along = ivec2(0, 1);
	} else if (abs(index.y) == edge && (index.x & 1) == 1) {
		along = ivec2(1, 0);
	}
	if (along.x + along.y == 0) {
		return height_at(place(index, level, camera), present);
	}
	bool low_present;
	bool high_present;
	float low = height_at(place(index - along, level, camera), low_present);
	float high = height_at(place(index + along, level, camera), high_present);
	present = low_present && high_present;
	return 0.5 * (low + high);
}

// weather functions
void vertex() {
	ivec2 index = ivec2(round(VERTEX.xz));
	int level = int(VERTEX.y + 0.5);
	vec3 camera = (inverse(MODEL_MATRIX) * vec4(MAIN_CAM_INV_VIEW_MATRIX[3].xyz, 1.0)).xyz;
	vec2 position = place(index, level, camera.xz);
	bool present;
	float h = surface_height(index, level, camera.xz, present);

	float cell = vertex_spacing * float(1 << level);
	float west = neighbour_height(position - vec2(cell, 0.0), h);
	float east = neighbour_height(position + vec2(cell, 0.0), h);
	float north = neighbour_height(position - vec2(0.0, cell), h);
	float south = neighbour_height(position + vec2(0.0, cell), h);
	vec3 normal = normalize(vec3(west - east, 2.0 * cell, north - south));

	valid = present ? 1.0 : 0.0;
	upness = normal.y;
	ground_xz = position;
	VERTEX = vec3(position.x, h, position.y);
	NORMAL = normal;
	TANGENT = normalize(cross(normal, vec3(0.0, 0.0, 1.0)));
	BINORMAL = cross(normal, TANGENT);
}

// A cover word names a base slot, an overlay slot and how far the overlay
// shows. The auto flag swaps in the palette rule, which follows the slope.
void pick_slots(uint bits, float slope_blend, out int base, out int overlay, out float blend) {
	base = int(bits >> 27u);
	overlay = int((bits >> 22u) & 31u);
	blend = float((bits >> 14u) & 255u) / 255.0;
	if ((bits & 1u) != 0u) {
		base = auto_base;
		overlay = auto_overlay;
		blend = slope_blend;
	}
	base = min(base, slot_count - 1);
	overlay = min(overlay, slot_count - 1);
}

// The overlay wins where its height plus the blend is above the base height
// plus the rest of the blend. At a blend of 0 and 1 the result is exactly the
// base and the overlay, whatever the heights.
float height_mix(float base_height, float overlay_height, float blend) {
	float lean = 2.0 * blend - 1.0;
	float reach = (overlay_height - base_height) * (1.0 - abs(lean));
	return clamp(0.5 + (reach + lean) / (2.0 * blend_depth), 0.0, 1.0);
}

vec2 turn(vec2 v, vec2 spin) {
	return vec2(spin.x * v.x + spin.y * v.y, -spin.y * v.x + spin.x * v.y);
}

// The albedo of one slot with its height in alpha.
vec4 slot_albedo(int slot, vec2 uv, vec2 dx, vec2 dy) {
	return textureGrad(albedo_array, vec3(uv, float(slot)), dx, dy);
}

// The normal of one slot, turned to match the texture, with the roughness in
// alpha. The normal map is tangent space with the green channel up.
vec4 slot_normal(int slot, vec2 uv, vec2 dx, vec2 dy, vec2 spin) {
	vec4 texel = textureGrad(normal_array, vec3(uv, float(slot)), dx, dy);
	vec2 flat_xy = turn(texel.xy * 2.0 - 1.0, spin);
	return vec4(flat_xy, texel.z * 2.0 - 1.0, texel.a);
}

// The surface of one cover word at a position. `normal` holds the bent
// normal in xyz and the roughness in `rough`.
void corner_surface(uint bits, float slope_blend, vec2 p, vec2 dx, vec2 dy, out vec3 albedo, out vec3 normal, out float rough) {
	int base;
	int overlay;
	float blend;
	pick_slots(bits, slope_blend, base, overlay, blend);
	float angle = float((bits >> 10u) & 15u) * 0.39269908;
	vec2 spin = vec2(cos(angle), sin(angle));
	float scale = 1.0 + 0.25 * float((bits >> 7u) & 7u);
	vec2 uv_base = turn(p, spin) * scale / repeat_length[base];
	vec2 uv_over = turn(p, spin) * scale / repeat_length[overlay];
	vec2 dx_base = turn(dx, spin) * scale / repeat_length[base];
	vec2 dy_base = turn(dy, spin) * scale / repeat_length[base];
	vec2 dx_over = turn(dx, spin) * scale / repeat_length[overlay];
	vec2 dy_over = turn(dy, spin) * scale / repeat_length[overlay];

	vec4 low = vec4(0.0);
	vec4 high = vec4(0.0);
	if (blend < 1.0) {
		low = slot_albedo(base, uv_base, dx_base, dy_base);
	}
	if (blend > 0.0) {
		high = slot_albedo(overlay, uv_over, dx_over, dy_over);
	}
	float mix_up = blend <= 0.0 ? 0.0 : (blend >= 1.0 ? 1.0 : height_mix(low.a, high.a, blend));

	vec4 low_normal = vec4(0.0);
	vec4 high_normal = vec4(0.0);
	if (mix_up < 1.0) {
		low_normal = slot_normal(base, uv_base, dx_base, dy_base, spin);
	}
	if (mix_up > 0.0) {
		high_normal = slot_normal(overlay, uv_over, dx_over, dy_over, spin);
	}
	albedo = mix(low.rgb, high.rgb, mix_up);
	vec4 bent = mix(low_normal, high_normal, mix_up);
	normal = bent.xyz;
	rough = bent.a;
}

void fragment() {
	if (valid < 0.999) {
		discard;
	}
	vec2 grid = ground_xz / vertex_spacing;
	ivec2 first = ivec2(floor(grid));
	vec2 along = grid - vec2(first);
	ivec2 nearest = ivec2(along + 0.5);
	vec2 dx = dFdx(ground_xz);
	vec2 dy = dFdy(ground_xz);
	float cos_slope = cos(radians(auto_slope));
	float slope_blend = 1.0 - smoothstep(cos_slope - 0.05, cos_slope + 0.05, upness);

	vec3 albedo = vec3(0.0);
	vec3 normal = vec3(0.0);
	vec3 tint = vec3(0.0);
	float rough = 0.0;
	float total = 0.0;
	bool hole = false;
	for (int i = 0; i < 4; i++) {
		ivec2 step_to = ivec2(i & 1, i >> 1);
		vec2 pair = mix(vec2(1.0) - along, along, vec2(step_to));
		float weight = pair.x * pair.y;
		ivec2 inside;
		int layer = locate(first + step_to, inside);
		if (weight <= 0.0 || layer < 0) {
			continue;
		}
		uint bits = floatBitsToUint(texelFetch(covers, ivec3(inside, layer), 0).r);
		vec4 paint = texelFetch(colors, ivec3(inside, layer), 0);
		hole = hole || (step_to == nearest && (bits & 4u) != 0u);
		total += weight;
		tint += weight * mix(vec3(1.0), paint.rgb, paint.a);
		if (slot_count > 0) {
			vec3 corner_albedo;
			vec3 corner_normal;
			float corner_rough;
			corner_surface(bits, slope_blend, ground_xz, dx, dy, corner_albedo, corner_normal, corner_rough);
			albedo += weight * corner_albedo;
			normal += weight * corner_normal;
			rough += weight * corner_rough;
		}
	}
	total = max(total, 0.0001);
	if (slot_count > 0) {
		albedo /= total;
		normal = normalize(normal / total);
		rough /= total;
	} else {
		albedo = mix(vec3(0.42, 0.4, 0.38), vec3(0.3, 0.46, 0.22), smoothstep(0.6, 0.85, upness));
		normal = vec3(0.0, 0.0, 1.0);
		rough = 1.0;
	}
	ALBEDO = albedo * (tint / total);
	ROUGHNESS = rough;
	NORMAL_MAP = normal * 0.5 + 0.5;
// weather surface
	if (hole) {
		discard;
	}
}
)GLSL";

// Terrain is outdoors, so it always gets wet and takes snow.
inline String get_code() {
	return String(CODE).replace("// weather functions", WorldWeather::SHADER_FUNCTIONS).replace("// weather surface", String(WorldWeather::SHADER_SURFACE) + WorldWeather::SHADER_FLATTEN_NORMALS);
}

} // namespace GroundShader
