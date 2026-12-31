/**************************************************************************/
/*  cloud_shader.h                                                        */
/**************************************************************************/

#pragma once

#include "core/string/ustring.h"
#include "core/variant/variant.h"
#include "scene/resources/world_clouds.h"

// Cumulus as a volume. It finds where a ray is inside the cloud layer, how much
// cloud stands at a point, and what light the cloud sends to the eye. A sky
// shader and a spatial shader can share it, so it reads no built-in of either.
namespace CloudShader {

// The meters the flat noise covers before it repeats. The wind is counted in it.
constexpr double TILE = 8000.0;

constexpr const char *VOLUME = R"GLSL(
// Where cloud stands, as a flat picture, then the volumes that shape and carve it.
uniform sampler2D cloud_noise : repeat_enable, filter_linear_mipmap, hint_default_white;
uniform sampler3D cloud_shape : repeat_enable, filter_linear_mipmap, hint_default_white;
uniform sampler3D cloud_detail : repeat_enable, filter_linear_mipmap, hint_default_white;
uniform float cloud_coverage = 0.5;
uniform float cloud_density = 1.0;
uniform float cloud_altitude = 1500.0;
uniform float cloud_thickness = 900.0;

// Each volume tiles a whole number of times in the flat noise, so the wind wraps with no seam.
const float CLOUD_SHAPE_TILE = CLOUD_TILE / 3.0;
const float CLOUD_DETAIL_TILE = CLOUD_TILE / 16.0;
// Light a meter of full density stops.
const float CLOUD_EXTINCTION = 0.02;
// The share of the sunlight a cloud gives back. Higher and the tops clip to flat white.
const float CLOUD_ALBEDO = 0.65;
// How wide a pixel is, in radians, for picking mipmap levels.
const float CLOUD_PIXEL_ANGLE = 0.002;
// Clouds thin into the air between these distances and are gone past the second.
const float CLOUD_FADE_BEGIN = 10000.0;
const float CLOUD_FADE_END = 40000.0;
// The most a ray walks inside the layer.
const float CLOUD_MARCH_LENGTH = 12000.0;
const vec3 CLOUD_FLASH_COLOR = vec3(0.6, 0.65, 0.85);
// The reach of a ray with nothing solid in its way.
const float CLOUD_OPEN = 1.0e9;

// Samples along the view ray and toward the light, one for each sample level.
const int CLOUD_STEPS[5] = { 12, 16, 20, 24, 48 };
const int CLOUD_LIGHT_STEPS[5] = { 3, 3, 4, 4, 6 };
// How many times shorter a view step is where cloud can stand. Without it a far
// step is longer than a cloud is wide, and the edges break into teeth.
const int CLOUD_REFINE[5] = { 1, 2, 3, 3, 3 };

struct CloudRay {
	vec3 from;
	vec3 dir;
	// How far the wind has carried the clouds, in tiles of the flat noise.
	vec2 drift;
	// 0 to 1. Moves the samples along the ray, which turns their bands into grain.
	float jitter;
	int steps;
	int light_steps;
	int refine;
	// The meters to the first solid thing, where the ray stops.
	float reach;
};

struct CloudLight {
	// To the sun or the moon, whichever lights the clouds.
	vec3 toward;
	vec3 direct;
	// The light of the sky on the tops and on the bases.
	vec3 above;
	vec3 below;
	// A point a strike lights from, and how bright it is.
	vec4 flash;
};

struct CloudSample {
	// Both are premultiplied by the opacity. The flash is apart, so overcast does not gray it.
	vec3 light;
	vec3 flash;
	float opacity;
};

// The density at a point of the world, from 0 to 1. `lod` is the level of the shape volume.
// Below 0 the sample is finer than a shape voxel, and only the detail has more to give.
// `covered` is whether the flat noise lets cloud stand here at all.
float cloud_probe(vec3 at, vec2 drift, float lod, out bool covered) {
	covered = false;
	float height = (at.y - cloud_altitude) / cloud_thickness;
	if (height <= 0.0 || height >= 1.0) {
		return 0.0;
	}
	vec3 moved = at + vec3(drift.x, 0.0, drift.y) * CLOUD_TILE;
	// More coverage means a lower bar for the noise to clear. The noise rarely leaves 0.25 to 0.75.
	float threshold = mix(0.74, 0.32, cloud_coverage);
	float cover = smoothstep(threshold - 0.06, threshold + 0.2, textureLod(cloud_noise, moved.xz / CLOUD_TILE, lod).r);
	// A flat base, then less room for cloud toward the top. The more cloud there is, the taller it stands.
	float top = mix(0.45, 1.0, cover);
	float room = cover * smoothstep(0.0, 0.08, height) * clamp((top - height) / (top * 0.75), 0.0, 1.0);
	if (room <= 0.0) {
		return 0.0;
	}
	covered = true;
	// The flat noise alone would stand as blocks. The billows eat into it, so tops and sides are lumps.
	vec2 billows = textureLod(cloud_shape, moved / CLOUD_SHAPE_TILE, lod).rg;
	// Both channels keep near their middle, so their sum is stretched over 0 to 1.
	float lumps = clamp((0.5 * billows.r + billows.g - 0.6) * 2.0, 0.0, 1.0);
	float body = clamp((room - 0.85 * (1.0 - lumps)) * 2.5, 0.0, 1.0);
	// The detail is finer than the shape, and far off it averages away. It fades
	// out, because a switch would draw an edge across a cloud.
	float bite = clamp(2.0 - lod, 0.0, 1.0);
	if (body <= 0.0 || bite <= 0.0) {
		return body;
	}
	// The noise keeps near its middle, so it is stretched to bite.
	float carve = smoothstep(0.2, 0.8, textureLod(cloud_detail, moved / CLOUD_DETAIL_TILE, lod + 2.0).g);
	// Wisps tear off the base and small billows round the top.
	carve = mix(1.0 - carve, carve, clamp(height * 4.0, 0.0, 1.0));
	// Under a closed sky the volume would show its repeats, so it bites less.
	carve *= 1.0 - 0.75 * smoothstep(0.7, 1.0, cloud_coverage);
	return clamp(body - (1.0 - body * body) * carve * bite, 0.0, 1.0);
}

float cloud_density_at(vec3 at, vec2 drift, float lod) {
	bool covered;
	return cloud_probe(at, drift, lod, covered);
}

// Where a ray is inside the layer: x is where it enters and y where it leaves.
// y is not past x when the ray misses.
vec2 cloud_span(vec3 from, vec3 dir) {
	// A level ray would divide by zero, so it climbs by a hair.
	float climb = abs(dir.y) < 0.00001 ? 0.00001 : dir.y;
	float base = (cloud_altitude - from.y) / climb;
	float top = (cloud_altitude + cloud_thickness - from.y) / climb;
	float near = max(min(base, top), 0.0);
	return vec2(near, min(min(max(base, top), near + CLOUD_MARCH_LENGTH), CLOUD_FADE_END));
}

// The optical depth between a point and the light. The steps grow, and add up to
// seven tenths of the layer.
float cloud_shadow_depth(vec3 at, vec3 toward, CloudRay ray, float lod) {
	float stride = cloud_thickness * 1.4 / float(ray.light_steps * (ray.light_steps + 1));
	float depth = 0.0;
	float walked = 0.0;
	for (int i = 0; i < ray.light_steps; i++) {
		float reach = stride * float(i + 1);
		depth += cloud_density_at(at + toward * (walked + 0.5 * reach), ray.drift, lod + 1.0) * reach;
		walked += reach;
	}
	return depth * cloud_density * CLOUD_EXTINCTION;
}

// Henyey-Greenstein, scaled so that light scattered evenly reads as 1.
float cloud_lobe(float cos_angle, float g) {
	float g2 = g * g;
	return (1.0 - g2) / pow(1.0 + g2 - 2.0 * g * cos_angle, 1.5);
}

// The forward lobe is the silver lining. The back lobe keeps the far side from
// going flat. `spread` near 0 is light that has bounced until it has no direction.
float cloud_phase(float cos_angle, float spread) {
	return mix(cloud_lobe(cos_angle, -0.25 * spread), cloud_lobe(cos_angle, 0.8 * spread), 0.35);
}

// Three bounces, each weaker, wider and able to reach deeper than the last.
vec3 cloud_bounces(float cos_light) {
	return vec3(cloud_phase(cos_light, 1.0), 0.5 * cloud_phase(cos_light, 0.5), 0.25 * cloud_phase(cos_light, 0.25));
}

// The sun or moon light a sample sends to the eye from `depth` into the cloud.
vec3 cloud_sunlight(vec3 direct, vec3 bounces, float depth) {
	return direct * (CLOUD_ALBEDO * dot(bounces, exp(-depth * vec3(1.0, 0.25, 0.07))));
}

// The sky lights the thin parts more than the heart of the cloud.
vec3 cloud_skylight(CloudLight light, vec3 at, float density) {
	float height = clamp((at.y - cloud_altitude) / cloud_thickness, 0.0, 1.0);
	return mix(light.below, light.above, height) * (1.25 - 0.6 * density);
}

// A strike shines out from inside, so the cloud on the way to a point shades it.
vec3 cloud_flash(vec3 at, vec4 flash, vec2 drift, float lod) {
	if (flash.w <= 0.0) {
		return vec3(0.0);
	}
	vec3 away = flash.xyz - at;
	float reach = length(away);
	float shade = cloud_density_at(at + away * (min(reach, 150.0) / max(reach, 1.0)), drift, lod);
	return CLOUD_FLASH_COLOR * (flash.w * 4.0 * exp(-reach / 700.0 - 2.5 * shade));
}

// Bends the brightest light down, so sunlit tops keep their shape instead of
// clipping to flat white. Light below the knee is left alone.
vec3 cloud_shoulder(vec3 light) {
	float peak = max(light.r, max(light.g, light.b));
	if (peak <= 0.7) {
		return light;
	}
	float over = peak - 0.7;
	return light * ((0.7 + over / (1.0 + over / 0.45)) / peak);
}

// Stretches the last of a thick cloud closed and thins the far ones into the air.
CloudSample finish_clouds(CloudSample seen, float clear, float far_sum) {
	float opacity = 1.0 - clear;
	if (opacity < 0.003) {
		return CloudSample(vec3(0.0), vec3(0.0), 0.0);
	}
	float fade = 1.0 - smoothstep(CLOUD_FADE_BEGIN, CLOUD_FADE_END, far_sum / opacity);
	// The march stops a little short of opaque.
	float closed = min(opacity / 0.98, 1.0);
	float scale = closed / opacity * fade;
	return CloudSample(seen.light * scale, seen.flash * scale, closed * fade);
}

// Where the ray meets the face of a cloud, found by halving the gap between a
// sample that missed it and one that hit it.
float cloud_face(CloudRay ray, float miss, float hit, float lod) {
	for (int i = 0; i < 3; i++) {
		float middle = 0.5 * (miss + hit);
		if (cloud_density_at(ray.from + ray.dir * middle, ray.drift, lod) > 0.0) {
			hit = middle;
		} else {
			miss = middle;
		}
	}
	return hit;
}

// Where the sample `s` of the way through a march stands, in x, and the meters of
// its step, in y. The first step is about a slice of the layer, and they grow.
vec2 cloud_step(vec2 span, float s, int count) {
	float inside = span.y - span.x;
	float even = clamp(cloud_thickness / inside, 0.2, 1.0);
	float along = inside * s * (even + (1.0 - even) * s);
	return vec2(span.x + along, inside * (even + 2.0 * (1.0 - even) * s) / float(count));
}

// The cloud along a ray from anywhere: below the layer, inside it or above it.
CloudSample march_clouds(CloudRay ray, CloudLight light) {
	CloudSample seen = CloudSample(vec3(0.0), vec3(0.0), 0.0);
	vec2 span = cloud_span(ray.from, ray.dir);
	span.y = min(span.y, ray.reach);
	if (span.y <= span.x || cloud_coverage <= 0.0) {
		return seen;
	}
	vec3 bounces = cloud_bounces(dot(ray.dir, light.toward));
	float clear = 1.0;
	float far_sum = 0.0;
	float shift = 0.0;
	// The steps are fine where cloud can stand, and `refine` of them at once in open air.
	int count = ray.steps * ray.refine;
	float last = span.x;
	float depth = 0.0;
	// The samples since the ray came into this cloud.
	int run = 0;
	for (int i = 0; i < count && clear > 0.02;) {
		vec2 stride = cloud_step(span, (float(i) + ray.jitter) / float(count), count);
		float t = stride.x + shift;
		float dt = stride.y;
		float lod = log2(max(dt * 0.25, t * CLOUD_PIXEL_ANGLE) / (CLOUD_SHAPE_TILE / 64.0));
		bool covered;
		float density = cloud_probe(ray.from + ray.dir * t, ray.drift, lod, covered);
		i += covered ? 1 : ray.refine;
		// The first cloud is sampled from its face. Neighboring pixels then light it
		// from the same depth, whatever their jitter, which takes the grain off it.
		if (density > 0.0 && clear >= 1.0) {
			float settled = cloud_face(ray, last, t, lod) + 0.5 * dt;
			shift += settled - t;
			t = settled;
			density = cloud_density_at(ray.from + ray.dir * t, ray.drift, lod);
		}
		last = t;
		if (density <= 0.0) {
			run = 0;
			continue;
		}
		// From the first cloud on, a step is centered on `t`. A solid thing cuts it short.
		float walked = min(dt, ray.reach - t + 0.5 * dt);
		if (walked <= 0.0) {
			break;
		}
		float through = exp(-density * cloud_density * CLOUD_EXTINCTION * walked);
		float share = clear * (1.0 - through);
		vec3 at = ray.from + ray.dir * t;
		// The shadow changes slowly, so not every sample walks to the light again.
		// It walks in steps as coarse as open air, which are soft enough for a shadow.
		if (run < 2 || run % 3 == 0) {
			depth = cloud_shadow_depth(at, light.toward, ray, lod + log2(float(ray.refine)));
		}
		run++;
		vec3 lit = cloud_sunlight(light.direct, bounces, depth) + cloud_skylight(light, at, density);
		seen.light += cloud_shoulder(lit) * share;
		seen.flash += cloud_flash(at, light.flash, ray.drift, lod) * share;
		far_sum += t * share;
		clear *= through;
	}
	return finish_clouds(seen, clear, far_sum);
}
)GLSL";

// Everything a shader needs before it can march: the tile, the global values and
// the code. The shader adds its own type and render modes above this.
inline String get_volume_code() {
	return vformat("const float CLOUD_TILE = %s;\n", rtos(TILE)) + WorldClouds::SHADER_VALUES + String::utf8(VOLUME);
}

} // namespace CloudShader
