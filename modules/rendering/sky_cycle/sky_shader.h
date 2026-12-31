/**************************************************************************/
/*  sky_shader.h                                                          */

#pragma once

#include "cloud_shader.h"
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
constexpr double CLOUD_TILE = CloudShader::TILE;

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
const vec3 LUMA = vec3(0.2126, 0.7152, 0.0722);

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

// Single scattering along a ray that climbs `up`, at an angle to the sun. A level
// ray scatters light that reached the ground. A ray straight up scatters light
// from high in the air.
vec3 air_light(float up, float cos_sun) {
	vec3 extinction = rayleigh + mie * MIE_EXTINCTION;
	vec3 reached = 1.0 - exp(-extinction / (up + AIR_MASS_OFFSET));
	vec3 light = mix(light_low, light_high, up);
	vec3 scatter = rayleigh * (0.75 * (1.0 + cos_sun * cos_sun)) + mie * mie_phase(cos_sun);
	return light * scatter * reached / (extinction + 1e-5) + night_sky;
}

// Cloud over the whole sky takes its color and some of its light. With the sun
// hidden, no part of it is brighter than the air at the horizon. `color` is
// premultiplied by `share`, the part of the pixel it covers.
vec3 gray_by_overcast(vec3 color, float share, float height) {
	float gray = min(dot(color, LUMA), dot(horizon_color, LUMA) * share) * 0.65;
	// The ground below keeps its own color.
	return mix(color, vec3(gray), overcast * smoothstep(-0.08, 0.0, height));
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

// A strike lights the overcast around it more than the rest of the sky. The
// cumulus is lit from inside, as it is marched.
vec3 flash_light(vec3 dir, float cloud) {
	if (orblit_sky_flash.w <= 0.0) {
		return vec3(0.0);
	}
	float toward = pow(max(dot(dir, orblit_sky_flash.xyz), 0.0), 8.0);
	return vec3(0.6, 0.65, 0.85) * orblit_sky_flash.w * (0.06 + 0.5 * toward) * (0.25 + 0.75 * cloud) * smoothstep(-0.02, 0.15, dir.y);
}
)GLSL";

// The cumulus of CloudShader seen from the camera, with the thin high cloud. Where
// the renderer has a half resolution pass the sky draws them there, so they cost a
// quarter of the pixels. SkyCloudFront draws them again over solid things.
constexpr const char *CLOUDS = R"GLSL(
uniform float cirrus_coverage = 0.3;
// The drift the reflection map was last drawn with.
uniform vec2 cloud_offset = vec2(0.0);

const float CIRRUS_HEIGHT = 7000.0;
const float CIRRUS_FADE_BEGIN = 40000.0;
const float CIRRUS_FADE_END = 150000.0;
// Moonlight on a cloud beside sunlight.
const float MOON_CLOUD_GAIN = 0.03;
// The reflection map is small and blurred, so a short march is enough.
const int REFLECTION_STEPS = 8;
const int REFLECTION_LIGHT_STEPS = 2;

vec4 cirrus(CloudRay ray) {
	// A plane far above the cumulus. The streaks run along X.
	float t = (CIRRUS_HEIGHT - ray.from.y) / ray.dir.y;
	if (t <= 0.0 || t >= min(CIRRUS_FADE_END, ray.reach)) {
		return vec4(0.0);
	}
	vec2 plane = (ray.from.xz + ray.dir.xz * t) / CLOUD_TILE;
	// The plane stretches toward the horizon, so a pixel covers more noise there.
	float lod = max(log2(t * CLOUD_PIXEL_ANGLE * float(textureSize(cloud_noise, 0).x) / CLOUD_TILE) - log2(max(abs(ray.dir.y), 0.02)), 0.0);
	float n = textureLod(cloud_noise, vec2(plane.x * 0.4, plane.y) * 1.5 + ray.drift * 2.0, lod).g;
	float opacity = smoothstep(mix(0.7, 0.35, cirrus_coverage), mix(0.9, 0.6, cirrus_coverage), n) * 0.5;
	opacity *= 1.0 - smoothstep(CIRRUS_FADE_BEGIN, CIRRUS_FADE_END, t);
	return vec4((light_high * 0.8 + horizon_color * 0.7) * opacity, opacity);
}

// A strike lights the cloud from a point in the layer, out along its direction.
vec4 flash_in_layer(vec3 from) {
	if (orblit_sky_flash.w <= 0.0) {
		return vec4(0.0);
	}
	float climb = cloud_altitude + 0.4 * cloud_thickness - from.y;
	float reach = min(abs(climb) / max(abs(orblit_sky_flash.y), 0.05), 6000.0);
	return vec4(from + vec3(orblit_sky_flash.x * reach, climb, orblit_sky_flash.z * reach), orblit_sky_flash.w);
}

// The sun lights the clouds until moonlight is the stronger of the two.
CloudLight cloud_light(vec3 from) {
	vec3 moonlight = moon_color * (moon_glow * MOON_CLOUD_GAIN);
	bool by_sun = dot(light_high, LUMA) >= dot(moonlight, LUMA);
	vec3 above = air_light(1.0, sun_direction.y) * 0.5 + horizon_color * 0.55;
	vec3 below = horizon_color * 0.45 + moonlight * 0.1;
	return CloudLight(by_sun ? sun_direction : moon_direction, by_sun ? light_high : moonlight, above, below, flash_in_layer(from));
}

// Interleaved gradient noise, from Jimenez. It spreads the error of a few
// samples as a fine, even grain.
float cloud_dither(vec2 pixel) {
	return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

// With no half size pass every pixel marches, so it takes the fewest samples.
int cloud_level() {
#ifdef HALF_RES_CLOUDS
	return clamp(orblit_cloud_level, 0, 4);
#else
	return 0;
#endif
}

// The reflection map is seen from the world origin and drifts with the material,
// so that it is drawn again only when that drift is written.
CloudRay cloud_ray(vec3 dir, vec2 pixel, bool in_reflection) {
	if (in_reflection) {
		// The reflection is small and blurred, so it needs no fine steps.
		return CloudRay(vec3(0.0), dir, cloud_offset, cloud_dither(pixel), REFLECTION_STEPS, REFLECTION_LIGHT_STEPS, 1, CLOUD_OPEN);
	}
	int level = cloud_level();
	return CloudRay(orblit_cloud_camera, dir, orblit_cloud_drift, cloud_dither(pixel), CLOUD_STEPS[level], CLOUD_LIGHT_STEPS[level], CLOUD_REFINE[level], CLOUD_OPEN);
}

// Both layers along a ray, premultiplied color in rgb and opacity in a.
vec4 cloud_layers(CloudRay ray, CloudLight light) {
	CloudSample low = march_clouds(ray, light);
	vec4 near = vec4(gray_by_overcast(low.light, low.opacity, ray.dir.y) + low.flash, low.opacity);
	if (cirrus_coverage <= 0.0) {
		return near;
	}
	vec4 high = cirrus(ray);
	high.rgb = gray_by_overcast(high.rgb, high.a, ray.dir.y);
	// The thin cloud is behind the cumulus, until the camera climbs above it.
	if (ray.from.y > CIRRUS_HEIGHT) {
		return high + near * (1.0 - high.a);
	}
	return near + high * (1.0 - near.a);
}

// The cover at which the far clouds begin to close the horizon, and where they have.
const float CLOSING_COVER = 0.45;
const float CLOSED_COVER = 0.65;
// The brightness of a closed horizon beside the clear air's.
const float CLOSED_HORIZON = 0.5;

// The far clouds thin into the air, and under a thick cover that left a bright
// band at the horizon. The air there is as dull as the clouds above it. `eye` is
// the camera's height. From the cloud base up the horizon is open sky, so it is
// left alone.
vec3 close_horizon(vec3 color, float height, float eye) {
	float band = smoothstep(-0.08, -0.02, height) * (1.0 - smoothstep(0.02, 0.12, height));
	float under = 1.0 - smoothstep(0.5 * cloud_altitude, cloud_altitude, eye);
	float closed = smoothstep(CLOSING_COVER, CLOSED_COVER, cloud_coverage) * band * under;
	float ceiling = dot(horizon_color, LUMA) * CLOSED_HORIZON;
	return color * mix(1.0, min(1.0, ceiling / max(dot(color, LUMA), 0.00001)), closed);
}

// The clouds a sky pixel sees.
vec4 cloud_color(vec3 dir, vec2 pixel, bool in_reflection) {
	CloudRay ray = cloud_ray(dir, pixel, in_reflection);
	CloudLight light = cloud_light(ray.from);
	if (in_reflection) {
		// The reflection map is not drawn again for a flash, so it leaves the flash out.
		light.flash = vec4(0.0);
	}
	return cloud_layers(ray, light);
}
)GLSL";

constexpr const char *SKY_MAIN = R"GLSL(
vec3 sky_color(vec3 dir) {
	float up = max(dir.y, 0.0);
	float cos_sun = dot(dir, sun_direction);

	vec3 color = air_light(up, cos_sun);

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

void sky() {
#ifdef CLOUDS
#ifdef HALF_RES_CLOUDS
	if (AT_HALF_RES_PASS) {
		vec4 drawn = cloud_color(EYEDIR, FRAGCOORD.xy, AT_CUBEMAP_PASS);
		COLOR = drawn.rgb;
		ALPHA = drawn.a;
	} else {
		vec4 clouds = HALF_RES_COLOR;
#else
	{
		vec4 clouds = cloud_color(EYEDIR, FRAGCOORD.xy, AT_CUBEMAP_PASS);
#endif
		// The clouds hide what is behind them, the discs and the stars too.
		float clear = 1.0 - clouds.a;
		vec3 seen = gray_by_overcast(sky_color(EYEDIR) * clear, clear, EYEDIR.y) + clouds.rgb;
		// The reflection map is seen from the world origin, as its clouds are.
		vec3 color = close_horizon(seen, EYEDIR.y, AT_CUBEMAP_PASS ? 0.0 : orblit_cloud_camera.y);
		// The reflection map is not redrawn for a flash, so it leaves the flash out.
		COLOR = linear_to_output(AT_CUBEMAP_PASS ? color : color + flash_light(EYEDIR, overcast));
	}
#else
	vec3 color = gray_by_overcast(sky_color(EYEDIR), 1.0, EYEDIR.y);
	COLOR = linear_to_output(AT_CUBEMAP_PASS ? color : color + flash_light(EYEDIR, overcast));
#endif
}
)GLSL";

// The light of the air. The constants it shares with SkyScatter are written
// into its head, so the two cannot drift apart.
inline String get_air_code() {
	return vformat("\nconst float MIE_EXTINCTION = %s;\nconst float AIR_MASS_OFFSET = %s;\nconst float SUN_DISK_GAIN = %s;\n",
				   rtos(SkyScatter::MIE_EXTINCTION), rtos(SkyScatter::AIR_MASS_OFFSET), rtos(SkyScatter::SUN_DISK_GAIN)) +
			String::utf8(ATMOSPHERE);
}

// The air and both cloud layers. The sky shader and SkyCloudFront are built on it.
inline String get_cloud_code() {
	return get_air_code() + CloudShader::get_volume_code() + String::utf8(CLOUDS);
}

// The OpenGL renderer works in sRGB and has no
// half resolution pass, where it would hand back a blank one. The half
// resolution pass is a cost of its own, so only a shader with clouds asks for it.
inline String get_code(bool in_clouds, bool in_opengl) {
	String code = "shader_type sky;\n";
	if (in_clouds) {
		if (!in_opengl) {
			code += "render_mode use_half_res_pass;\n#define HALF_RES_CLOUDS\n";
		}
		code += "#define CLOUDS\n";
	}
	if (in_opengl) {
		code += "#define SRGB_COLORS\n";
	}
	code += in_clouds ? get_cloud_code() : get_air_code();
	return code + String::utf8(SKY_MAIN);
}

} // namespace SkyShader
