/**************************************************************************/
/*  sky_shader.h                                                          */

#pragma once

#include "sky_scatter.h"

#include "core/string/print_string.h"
#include "core/string/ustring.h"

// The sky shader. It does what changes per pixel: the in-scatter of the air,
// the sun disc, the moon as a lit sphere and the ground below the horizon.
// Everything that changes once a frame arrives as a uniform.
//
// The output is linear HDR. There is no tonemap, no TIME and no LIGHTn_*
// built-in. Each of those would make the engine render the radiance map
// again every frame.
namespace SkyShader {

constexpr const char *BODY = R"GLSL(
uniform vec3 sun_direction = vec3(0.0, 1.0, 0.0);
uniform vec3 moon_direction = vec3(0.0, -1.0, 0.0);
uniform vec3 rayleigh;
uniform vec3 mie;
uniform vec3 light_low;
uniform vec3 light_high;
uniform vec3 sun_color;
uniform vec3 horizon_color;
uniform vec3 moon_color;
uniform vec3 night_sky;
uniform float moon_glow = 0.0;
uniform float sun_disk_cos = 0.9998;
uniform float moon_disk_cos = 0.9998;
uniform vec3 ground_color : source_color = vec3(0.3, 0.28, 0.25);
uniform sampler2D moon_texture : source_color, hint_default_white, filter_linear;
uniform mat3 star_rotation = mat3(1.0);
uniform float star_level = 0.0;
uniform float star_twinkle = 0.0;
uniform float star_map_level = 0.0;
uniform sampler2D star_map : source_color, hint_default_black, filter_linear;

// The star field has this many cells from pole to pole. One star sits in the
// middle of each cell, so a star never crosses a cell edge.
const float STAR_CELLS = 50.0;
const float STAR_JITTER = 0.6;
const float STAR_RADIUS_MIN = 0.05;
const float STAR_RADIUS_MAX = 0.2;
const float STAR_TWINKLE_DEPTH = 0.35;
const float STAR_TAU = 6.2831853;

vec4 hash43(vec3 p) {
	vec4 p4 = fract(vec4(p.xyzx) * vec4(0.1031, 0.1030, 0.0973, 0.1099));
	p4 += dot(p4, p4.wzxy + 33.33);
	return fract((p4.xxyz + p4.yzzw) * p4.zywx);
}

// One hash a pixel finds its star. A second hash runs only for a pixel that
// lands on one.
vec3 star_field(vec3 star_dir) {
	vec3 p = star_dir * STAR_CELLS;
	vec3 cell = floor(p);
	vec4 h = hash43(cell);
	float radius = mix(STAR_RADIUS_MIN, STAR_RADIUS_MAX, h.w * h.w * h.w);
	float d = length(p - (cell + 0.5 + (h.xyz - 0.5) * STAR_JITTER));
	if (d >= radius) {
		return vec3(0.0);
	}
	vec3 g = hash43(cell + 17.0).xyz;
	float core = 1.0 - smoothstep(0.0, radius, d);
	float brightness = 0.15 + 1.85 * g.x * g.x * g.x;
	vec3 tint = mix(vec3(1.0, 0.75, 0.55), vec3(0.65, 0.78, 1.0), g.y);
	float phase = star_twinkle * floor(1.0 + 3.0 * g.z) + STAR_TAU * fract(g.x * 57.3);
	float twinkle = 1.0 - STAR_TWINKLE_DEPTH * (0.5 + 0.5 * sin(phase));
	return tint * (core * core * brightness * twinkle);
}

vec2 equirect(vec3 dir) {
	return vec2(atan(dir.x, -dir.z) / STAR_TAU + 0.5, acos(clamp(dir.y, -1.0, 1.0)) / PI);
}

float mie_phase(float cos_angle) {
	float g2 = MIE_G * MIE_G;
	return (1.0 - g2) / pow(1.0 + g2 - 2.0 * MIE_G * cos_angle, 1.5);
}

vec3 moon_face(vec3 dir, float moon_cos) {
	float radius = sqrt(1.0 - moon_disk_cos * moon_disk_cos);
	vec3 local = (dir - moon_direction * moon_cos) / radius;
	float q = length(local);
	if (q >= 1.0) {
		return vec3(0.0);
	}
	// The sphere normal faces the viewer. The sun lights the side it faces.
	vec3 normal = local - moon_direction * sqrt(1.0 - q * q);
	float lit = max(dot(normal, sun_direction), 0.0);

	vec3 right = normalize(cross(moon_direction, abs(moon_direction.y) > 0.99 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0)));
	vec3 up = cross(right, moon_direction);
	vec2 uv = 0.5 + 0.5 * vec2(dot(local, right), -dot(local, up));
	float edge = 1.0 - smoothstep(0.92, 1.0, q);
	return moon_color * texture(moon_texture, uv).rgb * lit * edge;
}

void sky() {
	vec3 dir = EYEDIR;
	float up = max(dir.y, 0.0);
	float cos_sun = dot(dir, sun_direction);

	// Single scattering along the view ray. A level ray scatters light that
	// reached the ground. A ray straight up scatters light from high in the air.
	vec3 extinction = rayleigh + mie * MIE_EXTINCTION;
	vec3 reached = 1.0 - exp(-extinction / (up + AIR_MASS_OFFSET));
	vec3 light = mix(light_low, light_high, up);
	vec3 scatter = rayleigh * (0.75 * (1.0 + cos_sun * cos_sun)) + mie * mie_phase(cos_sun);
	vec3 color = light * scatter * reached / (extinction + 1e-5) + night_sky;

	if (moon_glow > 0.0) {
		color += moon_color * moon_glow * 0.002 * mie_phase(dot(dir, moon_direction));
	}

	if (dir.y < 0.0) {
		vec3 lit = sun_color * (max(sun_direction.y, 0.0) / (SUN_DISK_GAIN * PI)) + horizon_color * 0.5;
		color = mix(color, ground_color * lit, 1.0 - smoothstep(-0.08, 0.0, dir.y));
	}

	// The discs are hidden by the ground, a little before the horizon.
	float above = smoothstep(-0.05, 0.0, dir.y);

	// By day both levels are 0 and the block costs one compare.
	if (star_level > 0.0 || star_map_level > 0.0) {
		vec3 star_dir = star_rotation * dir;
		float visible = above * smoothstep(0.0, 0.2, dir.y);
		if (star_level > 0.0) {
			color += star_field(star_dir) * (star_level * visible);
		}
		if (star_map_level > 0.0) {
			// The fetch is skipped when there is no map. The lookup has a seam, so it takes no mipmap.
			color += textureLod(star_map, equirect(star_dir), 0.0).rgb * (star_map_level * visible);
		}
	}
	if (sun_disk_cos < 1.0 && cos_sun > sun_disk_cos) {
		color += sun_color * smoothstep(sun_disk_cos, mix(sun_disk_cos, 1.0, 0.3), cos_sun) * above;
	}
	float moon_cos = dot(dir, moon_direction);
	if (moon_disk_cos < 1.0 && moon_cos > moon_disk_cos) {
		color += moon_face(dir, moon_cos) * above;
	}

	COLOR = color;
}
)GLSL";

// The constants the shader shares with SkyScatter are written into its head,
// so the two cannot drift apart.
inline String get_code() {
	return vformat("shader_type sky;\n\nconst float MIE_G = %s;\nconst float MIE_EXTINCTION = %s;\nconst float AIR_MASS_OFFSET = %s;\nconst float SUN_DISK_GAIN = %s;\n",
				   rtos(SkyScatter::MIE_G), rtos(SkyScatter::MIE_EXTINCTION), rtos(SkyScatter::AIR_MASS_OFFSET), rtos(SkyScatter::SUN_DISK_GAIN)) +
			String::utf8(BODY);
}

} // namespace SkyShader
