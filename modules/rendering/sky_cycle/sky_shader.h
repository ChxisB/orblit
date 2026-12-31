/**************************************************************************/
/*  sky_shader.h                                                          */

#pragma once

#include "sky_scatter.h"

#include "core/string/ustring.h"
#include "core/variant/variant.h"

// The sky shader. It does what changes per pixel: the in-scatter of the air,
// the sun disc, the moon as a lit sphere, the ground below the horizon and the
// clouds. Everything that changes once a frame arrives as a uniform.
//
// The output is linear HDR, and sRGB where the renderer reads it so. There is no
// tonemap, no TIME and no LIGHTn_* built-in. Each of those would make the
// engine render the radiance map again every frame.
namespace SkyShader {

// The meters the cloud noise covers before it repeats. The entity needs it to turn
// a wind speed into a scroll of the noise.
constexpr double CLOUD_TILE = 8000.0;

constexpr const char *ATMOSPHERE = R"GLSL(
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
uniform float overcast = 0.0;
// How tightly the haze glows round the sun. Near 1 is a small hard halo.
uniform float sun_halo = 0.76;
// The direction to a lightning strike and how bright its flash is.
global uniform vec4 orblit_sky_flash;
uniform sampler2D star_map : source_color, hint_default_black, filter_linear;

// The star field has this many cells from pole to pole. One star sits in the
// middle of each cell, so a star never crosses a cell edge.
const float STAR_CELLS = 50.0;
const float STAR_JITTER = 0.6;
const float STAR_RADIUS_MIN = 0.05;
const float STAR_RADIUS_MAX = 0.2;
const float STAR_TWINKLE_DEPTH = 0.35;
const float STAR_TAU = 6.2831853;

// The OpenGL renderer hands color inputs over in sRGB and reads COLOR back as
// sRGB. The sky works in linear. These are the renderer's own two curves, so it
// reads back what the sky meant.
// shortcut: the pair drifts above 1.0, which leaves the sun disc a little bright.
vec3 input_to_linear(vec3 c) {
#ifdef SRGB_COLORS
	return c * (c * (c * 0.305306011 + 0.682171111) + 0.012522878);
#else
	return c;
#endif
}

vec3 linear_to_output(vec3 c) {
#ifdef SRGB_COLORS
	return max(vec3(1.055) * pow(c, vec3(0.416666667)) - vec3(0.055), vec3(0.0));
#else
	return c;
#endif
}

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
	float g2 = sun_halo * sun_halo;
	return (1.0 - g2) / pow(1.0 + g2 - 2.0 * sun_halo * cos_angle, 1.5);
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
	return moon_color * input_to_linear(texture(moon_texture, uv).rgb) * lit * edge;
}
)GLSL";

// Thin high cloud and lit cumulus. Where the renderer has a half resolution pass
// they are drawn there, so they cost a quarter of the pixels. The radiance map
// gets one flat tint instead of the march.
constexpr const char *CLOUDS = R"GLSL(
uniform sampler2D cloud_noise : repeat_enable, filter_linear_mipmap, hint_default_white;
uniform float cloud_coverage = 0.5;
uniform float cloud_density = 1.0;
uniform float cloud_altitude = 1500.0;
uniform float cirrus_coverage = 0.3;
uniform vec2 cloud_offset = vec2(0.0);

// The depth of the cumulus slab in meters. CLOUD_TILE, the meters the noise
// covers before it repeats, comes from the head of the shader.
const float CLOUD_THICKNESS = 900.0;
const int CLOUD_STEPS = 6;
// Opacity a meter of full density adds.
const float CLOUD_EXTINCTION = 0.004;
// How far toward the sun the one shadow fetch looks, in meters.
const float CLOUD_SHADOW_REACH = 250.0;
const float CIRRUS_HEIGHT = 7000.0;
const float CLOUD_PIXEL_ANGLE = 0.003;

float cloud_at(vec2 uv, float height_in_slab, float lod) {
	vec2 n = textureLod(cloud_noise, uv, lod).rg;
	// More coverage means a lower bar for the noise to clear. The noise rarely leaves 0.25 to 0.75.
	float threshold = mix(0.76, 0.34, cloud_coverage);
	// The slab is thin at both ends, and the detail erodes the top more than the base.
	float profile = smoothstep(0.0, 0.2, height_in_slab) * (1.0 - smoothstep(0.55, 1.0, height_in_slab));
	float shape = n.r - (1.0 - profile) * 0.25 - n.g * 0.2 * height_in_slab;
	return smoothstep(threshold, threshold + 0.12, shape);
}

// Premultiplied color in rgb and opacity in a.
vec4 cumulus(vec3 dir, float lod) {
	float up = dir.y;
	float t0 = cloud_altitude / up;
	float t1 = (cloud_altitude + CLOUD_THICKNESS) / up;
	float dt = (t1 - t0) / float(CLOUD_STEPS);

	float clear = 1.0;
	float weighted_height = 0.0;
	for (int i = 0; i < CLOUD_STEPS; i++) {
		float h = (float(i) + 0.5) / float(CLOUD_STEPS);
		vec3 p = dir * (t0 + (float(i) + 0.5) * dt);
		float d = cloud_at(p.xz / CLOUD_TILE + cloud_offset, h, lod);
		float a = 1.0 - exp(-d * cloud_density * CLOUD_EXTINCTION * dt);
		weighted_height += clear * a * h;
		clear *= 1.0 - a;
		// Nothing past this shows.
		if (clear < 0.02) {
			break;
		}
	}
	float opacity = 1.0 - clear;
	if (opacity < 0.003) {
		return vec4(0.0);
	}

	// One fetch toward the sun says how much cloud lies between the sun and
	// the middle of what the eye sees.
	float h_mid = weighted_height / opacity;
	vec3 mid = dir * mix(t0, t1, h_mid);
	vec3 toward = mid + sun_direction * CLOUD_SHADOW_REACH;
	float h_sun = clamp(h_mid + sun_direction.y * CLOUD_SHADOW_REACH / CLOUD_THICKNESS, 0.0, 1.0);
	float shadow = exp(-cloud_at(toward.xz / CLOUD_TILE + cloud_offset, h_sun, lod) * cloud_density * CLOUD_EXTINCTION * CLOUD_SHADOW_REACH);

	// Thin cloud toward the sun shines at its edge, as light bends forward through it.
	float forward = pow(max(dot(dir, sun_direction), 0.0), 10.0);
	vec3 direct = light_high * (shadow * mix(0.6, 1.0, h_mid) + 3.0 * forward * (1.0 - opacity));
	vec3 ambient = horizon_color * 0.85 * mix(0.5, 1.0, h_mid);
	return vec4((direct + ambient) * opacity, opacity);
}

vec4 cirrus(vec3 dir, float lod) {
	// A plane far above the cumulus. The streaks run along X.
	vec2 plane = dir.xz / dir.y * CIRRUS_HEIGHT / CLOUD_TILE;
	float n = textureLod(cloud_noise, vec2(plane.x * 0.4, plane.y) * 1.5 + cloud_offset * 2.0, lod).g;
	float opacity = smoothstep(mix(0.7, 0.35, cirrus_coverage), mix(0.9, 0.6, cirrus_coverage), n) * 0.5;
	vec3 lit = light_high * 0.8 + horizon_color * 0.7;
	return vec4(lit * opacity, opacity);
}

vec4 cloud_layers(vec3 dir) {
	if (dir.y <= 0.0) {
		return vec4(0.0);
	}
	// The plane stretches toward the horizon, so a pixel covers more noise there.
	float lod = max(log2(cloud_altitude * float(textureSize(cloud_noise, 0).x) * CLOUD_PIXEL_ANGLE / CLOUD_TILE) - 2.0 * log2(max(dir.y, 0.02)), 0.0);

	vec4 low = vec4(0.0);
	if (cloud_coverage > 0.0) {
		low = cumulus(dir, lod);
	}
	vec4 high = vec4(0.0);
	if (cirrus_coverage > 0.0) {
		high = cirrus(dir, lod);
	}
	// The thin cloud is behind the cumulus.
	vec4 both = vec4(low.rgb + high.rgb * (1.0 - low.a), low.a + high.a * (1.0 - low.a));
	// Cloud ends at the horizon, as the ground hides it.
	return both * smoothstep(0.0, 0.12, dir.y);
}

// The radiance map sees the mean of the clouds as an even veil.
vec4 cloud_veil(vec3 dir) {
	float opacity = cloud_coverage * 0.6 * min(cloud_density, 1.0) * smoothstep(0.0, 0.3, dir.y);
	return vec4((light_high * 0.35 + horizon_color * 0.7) * opacity, opacity);
}
)GLSL";

constexpr const char *SKY_MAIN = R"GLSL(
vec3 sky_color(vec3 dir) {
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
		color = mix(color, input_to_linear(ground_color) * lit, 1.0 - smoothstep(-0.08, 0.0, dir.y));
	}

	// The discs are hidden by the ground, a little before the horizon, and by overcast.
	float above = smoothstep(-0.05, 0.0, dir.y) * (1.0 - overcast);

	// By day both levels are 0 and the block costs one compare.
	if (star_level > 0.0 || star_map_level > 0.0) {
		vec3 star_dir = star_rotation * dir;
		float visible = above * smoothstep(0.0, 0.2, dir.y);
		if (star_level > 0.0) {
			color += star_field(star_dir) * (star_level * visible);
		}
		if (star_map_level > 0.0) {
			// The fetch is skipped when there is no map. The lookup has a seam, so it takes no mipmap.
			color += input_to_linear(textureLod(star_map, equirect(star_dir), 0.0).rgb) * (star_map_level * visible);
		}
	}
	if (sun_disk_cos < 1.0 && cos_sun > sun_disk_cos) {
		color += sun_color * smoothstep(sun_disk_cos, mix(sun_disk_cos, 1.0, 0.3), cos_sun) * above;
	}
	float moon_cos = dot(dir, moon_direction);
	if (moon_disk_cos < 1.0 && moon_cos > moon_disk_cos) {
		color += moon_face(dir, moon_cos) * above;
	}

	return color;
}

// Cloud over the whole sky takes its color and some of its light. With the sun
// hidden, no part of it is brighter than the air at the horizon.
vec3 gray_by_overcast(vec3 color, float height) {
	const vec3 LUMA = vec3(0.2126, 0.7152, 0.0722);
	float gray = min(dot(color, LUMA), dot(horizon_color, LUMA)) * 0.65;
	// The ground below keeps its own color.
	return mix(color, vec3(gray), overcast * smoothstep(-0.08, 0.0, height));
}

// A strike lights the cloud around it more than the rest of the sky.
vec3 flash_light(vec3 dir, float cloud) {
	if (orblit_sky_flash.w <= 0.0) {
		return vec3(0.0);
	}
	float toward = pow(max(dot(dir, orblit_sky_flash.xyz), 0.0), 8.0);
	return vec3(0.6, 0.65, 0.85) * orblit_sky_flash.w * (0.06 + 0.5 * toward) * (0.25 + 0.75 * cloud) * smoothstep(-0.02, 0.15, dir.y);
}

void sky() {
#ifdef CLOUDS
#ifdef HALF_RES_CLOUDS
	if (AT_HALF_RES_PASS) {
		// The radiance map takes its veil in the full pass.
		vec4 drawn = AT_CUBEMAP_PASS ? vec4(0.0) : cloud_layers(EYEDIR);
		COLOR = drawn.rgb;
		ALPHA = drawn.a;
	} else {
		vec4 clouds = AT_CUBEMAP_PASS ? cloud_veil(EYEDIR) : HALF_RES_COLOR;
#else
	{
		vec4 clouds = AT_CUBEMAP_PASS ? cloud_veil(EYEDIR) : cloud_layers(EYEDIR);
#endif
		// The clouds hide what is behind them, the discs and the stars too.
		vec3 color = gray_by_overcast(sky_color(EYEDIR) * (1.0 - clouds.a) + clouds.rgb, EYEDIR.y);
		// The reflection map is not redrawn for a flash, so it leaves the flash out.
		COLOR = linear_to_output(AT_CUBEMAP_PASS ? color : color + flash_light(EYEDIR, max(clouds.a, overcast)));
	}
#else
	vec3 color = gray_by_overcast(sky_color(EYEDIR), EYEDIR.y);
	COLOR = linear_to_output(AT_CUBEMAP_PASS ? color : color + flash_light(EYEDIR, overcast));
#endif
}
)GLSL";

// The constants the shader shares with SkyScatter are written into its head,
// so the two cannot drift apart. The OpenGL renderer works in sRGB and has no
// half resolution pass, where it would hand back a blank one. The half
// resolution pass is a cost of its own, so only a shader with clouds asks for it.
inline String get_code(bool in_clouds, bool in_opengl) {
	String code = "shader_type sky;\n";
	if (in_clouds) {
		if (!in_opengl) {
			code += "render_mode use_half_res_pass;\n#define HALF_RES_CLOUDS\n";
		}
		code += vformat("#define CLOUDS\nconst float CLOUD_TILE = %s;\n", rtos(CLOUD_TILE));
	}
	if (in_opengl) {
		code += "#define SRGB_COLORS\n";
	}
	code += vformat("\nconst float MIE_EXTINCTION = %s;\nconst float AIR_MASS_OFFSET = %s;\nconst float SUN_DISK_GAIN = %s;\n",
			rtos(SkyScatter::MIE_EXTINCTION), rtos(SkyScatter::AIR_MASS_OFFSET), rtos(SkyScatter::SUN_DISK_GAIN));
	code += String::utf8(ATMOSPHERE);
	if (in_clouds) {
		code += String::utf8(CLOUDS);
	}
	return code + String::utf8(SKY_MAIN);
}

} // namespace SkyShader
