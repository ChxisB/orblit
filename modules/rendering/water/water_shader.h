/**************************************************************************/
/*  water_shader.h                                                        */

#pragma once

#include "core/math/math_funcs.h"
#include "core/string/ustring.h"
#include "scene/resources/spatial/clipmap_mesh.h"

// The surface shaders of the lake, the sea and the river. All read the scene depth and the screen
// behind the water, so the shore fades, the bottom bends, foam gathers where the water is
// shallow and what stands on the shore is reflected. None uses a texture file. Foam and ripples
// come from sines, so a build of any tier draws them without an asset.
namespace WaterShader {

// The lake needs a table of waves as long as the renderer draws. The river needs no table.
constexpr const char *TERMS_MARK = "%TERMS%";
// How many steps a reflection searches the screen with. None draws no screen reflection.
constexpr const char *STEPS_MARK = "%STEPS%";

// Where each shader hides the far sides of waves, and where it draws the surface from below.
constexpr const char *FAR_SIDE_MARK = "%FAR_SIDE%";
constexpr const char *UNDERSIDE_MARK = "%UNDERSIDE%";

// The fewest depth bands a low poly surface can have. One band would be a flat color.
constexpr int MIN_POLY_STEPS = 2;

// How far the wave table moves a point at rest, and how the surface leans there.
constexpr const char *WAVES = R"GLSL(
vec3 wave_offset(vec2 rest, inout vec3 slope) {
	vec3 offset = vec3(0.0);
	for (int i = 0; i < %TERMS%; i++) {
		float phase = wave_dir[i].z * dot(wave_dir[i].xy, rest) - wave_dir[i].w * time + wave_amp[i].z;
		float s = sin(phase);
		float c = cos(phase);
		offset.xz += wave_dir[i].xy * wave_amp[i].y * c;
		offset.y += wave_amp[i].x * s;
		slope.xz -= wave_dir[i].xy * wave_dir[i].z * wave_amp[i].x * c;
		slope.y -= wave_dir[i].z * wave_amp[i].y * s;
	}
	return offset;
}
)GLSL";

// Small waves that something made, from a grid that the CPU steps round the action.
constexpr const char *RIPPLES = R"GLSL(
// Height, slope along x, slope along z and foam of each cell.
uniform sampler2D ripple_map : filter_linear, repeat_disable;
uniform vec2 ripple_origin;
// The side of the grid in meters. Zero means calm water.
uniform float ripple_span = 0.0;

vec4 ripples(vec2 point) {
	if (ripple_span <= 0.0) {
		return vec4(0.0);
	}
	vec2 at = (point - ripple_origin) / ripple_span;
	if (any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) {
		return vec4(0.0);
	}
	return textureLod(ripple_map, at, 0.0);
}
)GLSL";

// Water is drawn from both sides. With the eye over every crest, a back face is the far side of
// a wave and must not show. Nearer the surface, the eye may be under it.
constexpr const char *FAR_SIDE = R"GLSL(if (!FRONT_FACING && CAMERA_POSITION_WORLD.y > (INV_VIEW_MATRIX * vec4(VERTEX, 1.0)).y + 2.0 * wave_reach) {
		discard;
	})GLSL";

// Light from above comes through a circle overhead, out to about 49 degrees from straight up.
// Outside it the surface mirrors the water back down. It is lit like the top, so night stays dark.
constexpr const char *UNDERSIDE = R"GLSL(if (!FRONT_FACING) {
		float window = smoothstep(0.62, 0.7, abs(dot(VIEW, normal)));
		ALBEDO = deep_color * (1.0 - window);
		vec3 level_up = normalize((VIEW_MATRIX * vec4(0.0, 1.0, 0.0, 0.0)).xyz);
		EMISSION = textureLod(screen_texture, SCREEN_UV + (normal - level_up).xy * refraction, 0.0).rgb * window;
		NORMAL = level_up;
		ROUGHNESS = 1.0;
		SPECULAR = 0.0;
		RADIANCE = vec4(0.0);
	})GLSL";

constexpr const char *COMMON = R"GLSL(
uniform float time = 0.0;
// How far the waves stand above or below the water's level. A river has none.
uniform float wave_reach = 0.0;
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

// The projection's depth of what is behind a pixel.
float scene_depth(vec2 screen_uv) {
	return textureLod(depth_texture, screen_uv, 0.0).x * (1.0 + depth_is_signed) - depth_is_signed;
}

// The view depth of what is behind a pixel. Only two rows of the inverse projection bear on it,
// so this skips the rest of the matrix.
float scene_z(vec2 screen_uv, mat4 inv_projection) {
	float depth = scene_depth(screen_uv);
	return (inv_projection[2][2] * depth + inv_projection[3][2]) / (inv_projection[2][3] * depth + inv_projection[3][3]);
}

// How far the water stands above what is behind it, in meters along the view.
float water_depth(vec2 screen_uv, float surface_z, mat4 inv_projection) {
	return max(surface_z - scene_z(screen_uv, inv_projection), 0.0);
}

uniform float caustics = 1.0;

// A web of light. It gathers where each of two wandering ripple sums crosses zero.
float caustic_web(vec2 p) {
	vec2 a = p + vec2(sin(p.y * 1.3 + time), cos(p.x * 1.1 - time)) * 0.6;
	float first = sin(a.x * 1.9 + time * 0.7) + sin(a.y * 2.3 - time * 0.9) + sin((a.x + a.y) * 1.4 + time * 1.1);
	vec2 b = a.yx * 1.37 + 2.0;
	float second = sin(b.x * 1.7 - time * 1.2) + sin(b.y * 2.1 + time * 0.8) + sin((b.x - b.y) * 1.3 - time);
	vec2 lines = max(1.0 - abs(vec2(first, second)), 0.0);
	return dot(lines * lines, lines);
}

// The factor the web puts on a point `depth` under the surface, fading out by `reach`. A
// factor keeps a dark night dark.
float caustic_light(vec3 point, float depth, float reach) {
	// Leaning with height, so a wall takes the web too and not stripes.
	vec2 at = (point.xz + point.y * vec2(0.7, 0.4)) * 4.0;
	// Far off the web is finer than a pixel and would shimmer, so it fades out.
	float spread = length(fwidth(at));
	float fade = caustics * smoothstep(0.0, 0.2, depth) * (1.0 - smoothstep(0.3, 1.0, depth / reach));
	fade *= (1.0 - smoothstep(0.5, 1.5, spread)) * (1.0 - min(poly_steps, 1.0));
	return fade > 0.0 ? 1.0 + fade * (caustic_web(at) * 1.2 - 0.25) : 1.0;
}

// The light on the bed seen through shallow water. The bed lies on the same view ray as the
// surface. That ray runs from the eye, or straight ahead in an orthographic view.
float bed_light(vec3 surface, float depth, mat4 inv_view, mat4 projection) {
	vec3 to_eye = mix(-surface, vec3(0.0, 0.0, 1.0), projection[3][3]);
	return caustic_light((inv_view * vec4(surface - to_eye * (depth / to_eye.z), 1.0)).xyz, depth, clarity);
}

// Rough water smears what it reflects into the sky, so the search fades out and then stops.
float mirror_share(float roughness) {
	return 1.0 - smoothstep(0.25, 0.4, roughness);
}

// A ray reflected below the horizon would show the sky's ground, or search the bed, where real
// water meets more water. Tilting the normal keeps the ray level at the lowest.
vec3 above_horizon(vec3 normal, vec3 to_eye, vec3 up) {
	vec3 ray = reflect(-to_eye, normal);
	ray -= up * min(dot(ray, up), 0.0);
	return normalize(to_eye + normalize(ray));
}

// Thin crests. `fold` is how far the waves squeeze the surface, and `fold_scale` is one over
// the spread of it, so the limits below hold for a pond and for a storm.
uniform float crest_light = 0.0;
uniform float fold_scale = 0.0;
uniform float foam_from = 2.0;
uniform float foam_gain = 0.0;

// Noise that tears foam into patches. Patches finer than the pixel would shimmer, so they
// smooth out with distance.
float ragged_foam(vec2 at, float footprint) {
	float ragged = sin(at.x * 1.7 + sin(at.y * 1.3 + time)) * sin(at.y * 2.3 + sin(at.x * 1.9 - time * 0.7));
	ragged *= 1.0 - smoothstep(0.7, 2.0, footprint);
	ragged += 0.5 * sin(at.x * 5.1 + at.y * 3.7) * sin(at.y * 6.3 - at.x * 2.9) * (1.0 - smoothstep(0.2, 0.6, footprint));
	return 1.0 + ragged;
}

// Broken water where the waves squeeze hardest.
float crest_foam(float fold, vec2 at, float footprint) {
	float over = fold * fold_scale - foam_from;
	// Most of the sea has no foam, so it skips the noise.
	if (over <= 0.0 || foam_gain <= 0.0) {
		return 0.0;
	}
	return clamp(over * 1.5 * ragged_foam(at, footprint), 0.0, 1.0) * foam_gain;
}

// The foam a push left, torn so that it does not show the cells of the ripple grid.
float churned_foam(float churn, vec2 at, float footprint) {
	return churn <= 0.0 ? 0.0 : clamp(churn * ragged_foam(at, footprint), 0.0, 1.0);
}

// Light through the thin top of a wave, and through foam, which stays white against a low sun.
// The engine multiplies it by the albedo, so divide that out of the water's share.
vec3 crest_glow(float fold, vec3 albedo, float foam) {
	vec3 water = shallow_color * (crest_light * clamp((fold * fold_scale - 0.5) * 0.35, 0.0, 1.0)) / max(albedo, vec3(0.04));
	return mix(water, vec3(0.6), foam);
}

// The engine's own screen reflections skip see-through surfaces, so water searches the screen
// itself. A second camera would draw the scene twice.
uniform bool reflections = true;

const int REFLECT_STEPS = %STEPS%;
const int REFINE_STEPS = 5;
// Meters a reflected ray runs. The screen's edge ends most searches first.
const float REFLECT_REACH = 1000.0;
// Pixels a step covers, until a ray needs more steps than there are.
const float STRIDE_PIXELS = 4.0;
// How deep a thing is taken to be: this much, and this share of its distance. A far tree is meters
// through. A thin rule lets rays slip between its branches and mirrors it in broken dashes.
const float THICKNESS = 0.5;
const float THICKNESS_SHARE = 0.06;
// How far past a side of the screen a ray may run, as a share of its width.
const float SIDE_MARGIN = 0.25;

// A ray that leaves by a side reads the screen mirrored back, which carries a far shore on past
// the edge. Fading to the sky there leaves a bright wedge.
vec2 on_screen(vec2 uv) {
	return vec2(1.0 - abs(1.0 - abs(uv.x)), uv.y);
}

// A ray in view space as it lies on the screen. Along it one over w changes evenly, and so does
// z over w, which gives the depth of each point without a matrix.
struct ScreenRay {
	vec2 start;
	vec2 travel;
	vec2 inv_w;
	vec2 z_over_w;
};

float ray_z(ScreenRay ray, float at) {
	return mix(ray.z_over_w.x, ray.z_over_w.y, at) / mix(ray.inv_w.x, ray.inv_w.y, at);
}

// Above zero, the scene at this point of the ray is nearer than the ray.
float behind_scene(ScreenRay ray, float at, mat4 inv_projection) {
	return scene_z(on_screen(ray.start + ray.travel * at), inv_projection) - ray_z(ray, at);
}

// Halves the span that holds the first hit.
float refine_hit(ScreenRay ray, vec2 span, mat4 inv_projection) {
	for (int i = 0; i < REFINE_STEPS; i++) {
		float middle = 0.5 * (span.x + span.y);
		span = behind_scene(ray, middle, inv_projection) > 0.0 ? vec2(span.x, middle) : vec2(middle, span.y);
	}
	return span.y;
}

// How far along the ray it first goes behind the scene, from 0 to 1. Below zero, it never does.
float find_hit(ScreenRay ray, mat4 inv_projection) {
	vec2 ahead = mix(ray.start + vec2(SIDE_MARGIN, 0.0), vec2(1.0 + SIDE_MARGIN, 1.0) - ray.start, step(0.0, ray.travel));
	vec2 room = ahead / max(abs(ray.travel), vec2(1e-6));
	float reach = min(1.0, min(room.x, room.y));
	vec2 pixels = abs(ray.travel) * reach * vec2(textureSize(depth_texture, 0));
	int count = clamp(int(max(pixels.x, pixels.y) / STRIDE_PIXELS), 1, max(REFLECT_STEPS, 1));
	float stride = reach / float(count);
	float last_z = ray_z(ray, 0.0);
	for (int i = 1; i <= count; i++) {
		float at = stride * float(i);
		float z = ray_z(ray, at);
		float behind = behind_scene(ray, at, inv_projection);
		// Farther behind than one step and the thing's own depth, the ray is passing behind it.
		if (behind > 0.0 && behind < 2.0 * (last_z - z) + THICKNESS - THICKNESS_SHARE * z) {
			return refine_hit(ray, vec2(at - stride, at), inv_projection);
		}
		last_z = z;
	}
	return -1.0;
}

// What a reflected ray sees on the screen, in view space. Alpha is how far to trust it, and
// zero leaves the sky and the probes.
vec4 reflect_scene(vec3 origin, vec3 direction, mat4 projection, mat4 inv_projection) {
	// A ray that turns back toward the eye comes from looking down, where water reflects too
	// little to pay for a search. One that comes at the camera would need the far side of
	// things, which no screen holds.
	float weight = reflections ? smoothstep(0.3, 0.6, dot(direction, normalize(origin))) : 0.0;
	if (REFLECT_STEPS == 0 || weight <= 0.0 || direction.z >= 0.0) {
		return vec4(0.0);
	}
	vec3 end = origin + direction * REFLECT_REACH;
	vec4 from = projection * vec4(origin, 1.0);
	vec4 to = projection * vec4(end, 1.0);
	ScreenRay ray;
	ray.inv_w = 1.0 / vec2(from.w, to.w);
	ray.z_over_w = vec2(origin.z, end.z) * ray.inv_w;
	ray.start = from.xy * ray.inv_w.x * 0.5 + 0.5;
	ray.travel = to.xy * ray.inv_w.y * 0.5 + 0.5 - ray.start;
	float at = find_hit(ray, inv_projection);
	if (at < 0.0) {
		return vec4(0.0);
	}
	vec2 hit = ray.start + ray.travel * at;
	// Fades out toward the ends of the search, where the screen has nothing more to give.
	vec2 inside = smoothstep(vec2(0.0), vec2(0.1), min(hit + vec2(SIDE_MARGIN, 0.0), vec2(1.0 + SIDE_MARGIN, 1.0) - hit));
	return vec4(textureLod(screen_texture, on_screen(hit), 0.0).rgb, weight * inside.x * inside.y);
}

// Where the screen behind the water is read. Only the tilt of the surface from level bends the
// view. A bent read that lands on something in front of the water is dropped.
vec2 behind_uv(vec2 screen_uv, vec3 tilt, float depth, float surface_z, mat4 inv_projection) {
	vec2 bent = screen_uv + tilt.xy * refraction * (1.0 - clamp(depth / clarity, 0.0, 1.0));
	return scene_z(bent, inv_projection) < surface_z ? bent : screen_uv;
}

void shade(vec2 behind_at, float depth, float extra_foam, out vec3 albedo, out vec3 emission, out float roughness) {
	bool poly = poly_steps > 0.0;
	float deep = clamp(depth / clarity, 0.0, 1.0);
	deep = poly ? floor(deep * poly_steps) / poly_steps : deep;
	float shore = poly ? 1.0 - step(foam_depth, depth) : 1.0 - smoothstep(0.0, foam_depth, depth);
	float pulse = poly ? 1.0 : 0.65 + 0.35 * sin(time * 1.7 + depth * 9.0);
	float foam = clamp(shore * pulse + extra_foam, 0.0, 1.0);
	foam = poly ? step(0.5, foam) : foam;
	vec3 behind = textureLod(screen_texture, behind_at, 0.0).rgb;
	float body = mix(0.1, 1.0, deep);
	albedo = mix(mix(shallow_color, deep_color, deep) * body, vec3(0.9), foam);
	emission = behind * (1.0 - body) * (1.0 - foam);
	roughness = mix(0.05, 0.8, foam);
}
)GLSL";

constexpr const char *LAKE = R"GLSL(
shader_type spatial;
render_mode specular_schlick_ggx, cull_disabled, depth_draw_always;

uniform vec4 wave_dir[%TERMS%];
uniform vec3 wave_amp[%TERMS%];
varying vec2 rest_point;
varying float vertex_fold;
// Where the vertex ends up, which is where the ripples are read.
varying vec2 ripple_point;
)GLSL";

constexpr const char *LAKE_BODY = R"GLSL(
void vertex() {
	vec3 slope = vec3(0.0, 1.0, 0.0);
	vec3 offset = wave_offset(VERTEX.xz, slope);
	rest_point = VERTEX.xz;
	vertex_fold = 1.0 - slope.y;
	VERTEX += offset;
	ripple_point = VERTEX.xz;
	VERTEX.y += ripples(ripple_point).x;
	NORMAL = normalize(slope);
}

void fragment() {
	%FAR_SIDE%
	// The engine turns a back face's normal over. Work with the upward one.
	vec3 normal = normalize(FRONT_FACING ? NORMAL : -NORMAL);
	vec4 ripple = ripples(ripple_point);
	normal = normalize(normal - (VIEW_MATRIX * vec4(MODEL_NORMAL_MATRIX * vec3(ripple.y, 0.0, ripple.z), 0.0)).xyz);
	if (poly_steps > 0.0) {
		normal = normalize(cross(dFdx(VERTEX), dFdy(VERTEX)));
	}
	float depth = water_depth(SCREEN_UV, VERTEX.z, INV_PROJECTION_MATRIX);
	vec3 albedo;
	vec3 emitted;
	float rough;
	float footprint = length(fwidth(rest_point));
	float foam = min(crest_foam(vertex_fold, rest_point, footprint) + churned_foam(ripple.a, ripple_point, footprint), 1.0);
	vec3 up = normalize((VIEW_MATRIX * vec4(0.0, 1.0, 0.0, 0.0)).xyz);
	shade(behind_uv(SCREEN_UV, normal - up, depth, VERTEX.z, INV_PROJECTION_MATRIX), depth, foam, albedo, emitted, rough);
	ALBEDO = albedo;
	BACKLIGHT = crest_glow(vertex_fold, albedo, foam);
	EMISSION = emitted * bed_light(VERTEX, depth, INV_VIEW_MATRIX, PROJECTION_MATRIX);
	ROUGHNESS = rough;
	NORMAL = above_horizon(normal, VIEW, up);
	float mirror = FRONT_FACING ? mirror_share(rough) : 0.0;
	RADIANCE = mirror > 0.0 ? reflect_scene(VERTEX, reflect(-VIEW, NORMAL), PROJECTION_MATRIX, INV_PROJECTION_MATRIX) * vec4(vec3(1.0), mirror) : vec4(0.0);
	%UNDERSIDE%
}
)GLSL";

// The sea draws the terrain's clipmap, so the grid is fine near the camera and reaches the
// horizon. Waves are sorted long to short. A ring's cells cannot draw the short ones, so they
// fade out with the distance from the camera. Both sides of a seam are at one distance, so
// they fade alike.
constexpr const char *SEA = R"GLSL(
shader_type spatial;
render_mode specular_schlick_ggx, cull_disabled, depth_draw_always;

uniform vec4 wave_dir[%TERMS%];
uniform vec3 wave_amp[%TERMS%];
uniform float vertex_spacing = 1.0;
uniform int ring_cells = 64;
// Light each pixel with every wave it can show. Off, the normal comes from the vertices.
uniform bool pixel_waves = true;
varying vec2 rest_point;
varying float vertex_fold;
varying vec2 ripple_point;
)GLSL";

constexpr const char *SEA_BODY = R"GLSL(
// A wave needs two samples a length to be drawn at all and four to be drawn whole.
float drawn_weight(float k, float sample_size) {
	return clamp(3.14159265 / (k * max(sample_size, 0.001)) - 1.0, 0.0, 1.0);
}

// How far the point at rest moves. `slope` gathers the lean of the surface.
vec3 sea_offset(vec2 rest, vec2 camera, inout vec3 slope) {
	float sample_size = max(vertex_spacing, distance(rest, camera) * 2.5 / float(ring_cells));
	vec3 offset = vec3(0.0);
	for (int i = 0; i < %TERMS%; i++) {
		float weight = drawn_weight(wave_dir[i].z, sample_size);
		if (weight <= 0.0) {
			break;
		}
		float phase = wave_dir[i].z * dot(wave_dir[i].xy, rest) - wave_dir[i].w * time + wave_amp[i].z;
		float s = sin(phase);
		float c = cos(phase);
		offset.xz += wave_dir[i].xy * wave_amp[i].y * c * weight;
		offset.y += wave_amp[i].x * s * weight;
		slope.xz -= wave_dir[i].xy * wave_dir[i].z * wave_amp[i].x * c * weight;
		slope.y -= wave_dir[i].z * wave_amp[i].y * s * weight;
	}
	return offset;
}

void vertex() {
	ivec2 index = ivec2(round(VERTEX.xz));
	int level = int(VERTEX.y + 0.5);
	// The sea only moves, turns and scales, so this undoes it without a full inverse per vertex.
	mat3 basis = mat3(MODEL_MATRIX);
	vec2 camera = ((MAIN_CAM_INV_VIEW_MATRIX[3].xyz - MODEL_MATRIX[3].xyz) * basis /
			vec3(dot(basis[0], basis[0]), dot(basis[1], basis[1]), dot(basis[2], basis[2])))
			.xz;
	rest_point = clipmap_place(index, level, camera, vertex_spacing, ring_cells);
	ivec2 seam = clipmap_seam(index, ring_cells);
	vec3 slope = vec3(0.0, 1.0, 0.0);
	vec3 offset;
	if (seam == ivec2(0)) {
		offset = sea_offset(rest_point, camera, slope);
	} else {
		// Halfway between the two neighbors, where the coarser ring's edge runs.
		offset = sea_offset(clipmap_place(index - seam, level, camera, vertex_spacing, ring_cells), camera, slope);
		offset += sea_offset(clipmap_place(index + seam, level, camera, vertex_spacing, ring_cells), camera, slope);
		offset *= 0.5;
		slope.y += 1.0;
		slope *= 0.5;
	}
	vertex_fold = 1.0 - slope.y;
	VERTEX = vec3(rest_point.x, 0.0, rest_point.y) + offset;
	ripple_point = VERTEX.xz;
	VERTEX.y += ripples(ripple_point).x;
	NORMAL = normalize(slope);
}

void fragment() {
	%FAR_SIDE%
	// The engine turns a back face's normal over. Work with the upward one.
	vec3 normal = FRONT_FACING ? NORMAL : -NORMAL;
	vec3 up = normalize((VIEW_MATRIX * vec4(0.0, 1.0, 0.0, 0.0)).xyz);
	// The slope variance of the waves too short for this pixel, and of all of them.
	float unseen = 0.0;
	float total = 0.0;
	float fold = vertex_fold;
	float footprint = length(fwidth(rest_point));
	vec4 ripple = ripples(ripple_point);
	if (poly_steps > 0.0) {
		normal = normalize(cross(dFdx(VERTEX), dFdy(VERTEX)));
	} else {
		vec3 slope = vec3(0.0, 1.0, 0.0);
		for (int i = 0; i < %TERMS%; i++) {
			float weight = drawn_weight(wave_dir[i].z, footprint);
			float steep = wave_dir[i].z * wave_amp[i].x;
			total += 0.5 * steep * steep;
			unseen += 0.5 * steep * steep * (1.0 - weight * weight);
			if (pixel_waves && weight > 0.0) {
				float phase = wave_dir[i].z * dot(wave_dir[i].xy, rest_point) - wave_dir[i].w * time + wave_amp[i].z;
				slope.xz -= wave_dir[i].xy * steep * cos(phase) * weight;
				slope.y -= wave_dir[i].z * wave_amp[i].y * sin(phase) * weight;
			}
		}
		fold = pixel_waves ? 1.0 - slope.y : fold;
		// Vertex normals keep waves a far pixel cannot show, so they flatten out instead.
		normal = pixel_waves ? normalize((VIEW_MATRIX * vec4(MODEL_NORMAL_MATRIX * slope, 0.0)).xyz) : normalize(mix(normal, up, unseen / max(total, 1e-6)));
		normal = normalize(normal - (VIEW_MATRIX * vec4(MODEL_NORMAL_MATRIX * vec3(ripple.y, 0.0, ripple.z), 0.0)).xyz);
	}
	float depth = water_depth(SCREEN_UV, VERTEX.z, INV_PROJECTION_MATRIX);
	vec3 albedo;
	vec3 emitted;
	float rough;
	float foam = min(crest_foam(fold, rest_point, footprint) + churned_foam(ripple.a, ripple_point, footprint), 1.0);
	shade(behind_uv(SCREEN_UV, normal - up, depth, VERTEX.z, INV_PROJECTION_MATRIX), depth, foam, albedo, emitted, rough);
	ALBEDO = albedo;
	BACKLIGHT = crest_glow(fold, albedo, foam);
	EMISSION = emitted * bed_light(VERTEX, depth, INV_VIEW_MATRIX, PROJECTION_MATRIX);
	// Unseen slopes blur the highlight instead of glittering.
	ROUGHNESS = pow(clamp(pow(rough, 4.0) + 2.0 * unseen, 0.0, 1.0), 0.25);
	NORMAL = above_horizon(normal, VIEW, up);
	float mirror = FRONT_FACING ? mirror_share(ROUGHNESS) : 0.0;
	RADIANCE = mirror > 0.0 ? reflect_scene(VERTEX, reflect(-VIEW, NORMAL), PROJECTION_MATRIX, INV_PROJECTION_MATRIX) * vec4(vec3(1.0), mirror) : vec4(0.0);
	%UNDERSIDE%
}
)GLSL";

// The flow map holds, per texel across and along the strip: the push toward a bank, the speed
// downstream and the foam. UV tiles the ripples, UV2 reads the map.
constexpr const char *RIVER = R"GLSL(
shader_type spatial;
render_mode specular_schlick_ggx, cull_disabled, depth_draw_always;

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
	vec3 normal = normalize((FRONT_FACING ? NORMAL : -NORMAL) + vec3(wobble, 0.0, wobble * 0.5) * ripple_strength);
	if (poly_steps > 0.0) {
		normal = normalize(cross(dFdx(VERTEX), dFdy(VERTEX)));
	}
	float depth = water_depth(SCREEN_UV, VERTEX.z, INV_PROJECTION_MATRIX);
	vec3 albedo;
	vec3 emitted;
	float rough;
	vec3 up = normalize((VIEW_MATRIX * vec4(0.0, 1.0, 0.0, 0.0)).xyz);
	shade(behind_uv(SCREEN_UV, normal - up, depth, VERTEX.z, INV_PROJECTION_MATRIX), depth, flow.b * (0.6 + 0.4 * wobble), albedo, emitted, rough);
	ALBEDO = albedo;
	EMISSION = emitted * bed_light(VERTEX, depth, INV_VIEW_MATRIX, PROJECTION_MATRIX);
	ROUGHNESS = rough;
	NORMAL = above_horizon(normal, VIEW, up);
	float mirror = FRONT_FACING ? mirror_share(rough) : 0.0;
	RADIANCE = mirror > 0.0 ? reflect_scene(VERTEX, reflect(-VIEW, NORMAL), PROJECTION_MATRIX, INV_PROJECTION_MATRIX) * vec4(vec3(1.0), mirror) : vec4(0.0);
	%UNDERSIDE%
}
)GLSL";

// The water seen from inside it: a grid over the screen, on the near plane. It fogs by the
// distance through water and stops at the waterline. With the eye clear of the water its
// vertices leave the screen, so it costs no pixels.
constexpr const char *UNDERWATER = R"GLSL(
shader_type spatial;
render_mode blend_premul_alpha, depth_draw_never, depth_test_disabled, cull_disabled, specular_disabled, shadows_disabled, fog_disabled;

uniform vec4 wave_dir[%TERMS%];
uniform vec3 wave_amp[%TERMS%];
// Half the lake's size in meters. Below zero, the water has no edge.
uniform vec2 half_size = vec2(-1.0);
// Where the water near the eye has its grid points.
uniform vec2 grid_origin;
uniform vec2 grid_cell = vec2(1.0);
varying mat4 view_to_water;
varying vec3 eye;
// The height of the surface over the eye.
varying float level;
// How far this point of the near plane is above the surface.
varying float above;
)GLSL";

constexpr const char *UNDERWATER_BODY = R"GLSL(
vec3 placed(vec2 point) {
	vec3 slope = vec3(0.0);
	vec3 at = vec3(point.x, 0.0, point.y) + wave_offset(point, slope);
	at.y += ripples(at.xz).x;
	return at;
}

// The height of the drawn water over `at`. It is flat between grid points, and the waves move
// those sideways, so search for the triangle that ends up there.
float drawn_height(vec2 at) {
	vec2 rest = at;
	vec3 p0;
	vec3 p1;
	vec3 p2;
	for (int i = 0; i < 3; i++) {
		vec2 cells = (rest - grid_origin) / grid_cell;
		vec2 corner = floor(cells);
		// Each square is cut into two triangles from one corner to the other.
		float upper = floor(dot(cells - corner, vec2(1.0)));
		vec2 a = grid_origin + (corner + vec2(upper)) * grid_cell;
		vec2 b = grid_origin + (corner + vec2(1.0, 0.0)) * grid_cell;
		vec2 c = grid_origin + (corner + vec2(0.0, 1.0)) * grid_cell;
		p0 = placed(a);
		p1 = placed(b);
		p2 = placed(c);
		// Where `at` lies in the moved triangle is where its rest point lies in the flat one.
		vec2 weight = inverse(mat2(p1.xz - p0.xz, p2.xz - p0.xz)) * (at - p0.xz);
		rest = a + (b - a) * weight.x + (c - a) * weight.y;
	}
	vec3 face = cross(p1 - p0, p2 - p0);
	return p0.y - dot(face.xz, at - p0.xz) / face.y;
}

void vertex() {
	mat4 to_water = inverse(MODEL_MATRIX);
	view_to_water = to_water * INV_VIEW_MATRIX;
	eye = (to_water * vec4(CAMERA_POSITION_WORLD, 1.0)).xyz;
	// How far the near plane reaches from the eye.
	vec4 corner = INV_PROJECTION_MATRIX * vec4(1.0, 1.0, 1.0, 1.0);
	float margin = 2.0 * length(corner.xyz / corner.w);
	POSITION = vec4(2.0, 2.0, 1.0, 1.0);
	// Over every crest or off the lake is dry, and costs no wave.
	if (eye.y < wave_reach + margin && (half_size.x < 0.0 || all(lessThan(abs(eye.xz), half_size + margin)))) {
		level = drawn_height(eye.xz);
		vec4 near_point = INV_PROJECTION_MATRIX * vec4(VERTEX.xy, 1.0, 1.0);
		vec3 start = (view_to_water * vec4(near_point.xyz / near_point.w, 1.0)).xyz;
		above = start.y - drawn_height(start.xz);
		if (eye.y < level + margin) {
			POSITION = vec4(VERTEX.xy, 1.0, 1.0);
		}
	}
}

void fragment() {
	// The part of the near plane above the water sees air.
	if (above > 0.0) {
		discard;
	}
	// The points the pixel's ray starts at and ends at. It starts on the near plane, so an
	// orthographic view reads right too.
	vec4 near_point = INV_PROJECTION_MATRIX * vec4(SCREEN_UV * 2.0 - 1.0, 1.0, 1.0);
	vec3 ray = near_point.xyz / near_point.w;
	vec4 far_point = INV_PROJECTION_MATRIX * vec4(SCREEN_UV * 2.0 - 1.0, scene_depth(SCREEN_UV), 1.0);
	vec3 seen = far_point.xyz / far_point.w;
	vec3 from = (view_to_water * vec4(ray, 1.0)).xyz;
	vec3 there = (view_to_water * vec4(seen, 1.0)).xyz;
	// Looking up and out, the ray leaves the water at the surface.
	float share = there.y > level ? clamp((level - from.y) / max(there.y - from.y, 0.0001), 0.0, 1.0) : 1.0;
	float through = exp(-length(seen - ray) * share / (clarity * 4.0));
	ALBEDO = mix(deep_color, shallow_color, 0.25) * (1.0 - through);
	ALPHA = 1.0 - through;
	// Lit like the top of the water, so a night stays dark.
	// shortcut: lit per pixel, about 1 ms on a full 1080p screen on Mobile and none when dry.
	// Light it on the CPU if a weak machine needs that back.
	LIGHT_VERTEX = ray;
	NORMAL = normalize((VIEW_MATRIX * vec4(0.0, 1.0, 0.0, 0.0)).xyz);
	ROUGHNESS = 1.0;
	RADIANCE = vec4(0.0, 0.0, 0.0, 1.0);
	// The web of light on what stands in the water, as more of the colour already on screen.
	float web = share < 1.0 ? 0.0 : max(caustic_light((INV_VIEW_MATRIX * vec4(seen, 1.0)).xyz, level - there.y, clarity * 4.0) - 1.0, 0.0);
	EMISSION = web > 0.0 ? textureLod(screen_texture, SCREEN_UV, 0.0).rgb * web * through : vec3(0.0);
}
)GLSL";

// What the waves and the author give the crests.
struct CrestInputs {
	float fold_spread = 0.0f;
	// Wave height over wavelength. Only steep water glows and breaks.
	float height_ratio = 0.0f;
	float light = 1.0f;
	float foam = 0.5f;
};

// The uniforms of the crests.
struct Crest {
	float fold_scale = 0.0f;
	float light = 0.0f;
	float foam_from = 0.0f;
	float foam_gain = 0.0f;
};

inline Crest crest_for(const CrestInputs &in) {
	Crest crest;
	crest.fold_scale = in.fold_spread > 0.0f ? 1.0f / in.fold_spread : 0.0f;
	crest.light = in.light * Math::smoothstep(0.01f, 0.05f, in.height_ratio);
	// More foam starts it lower on the crest, from two and a half spreads down to a half.
	crest.foam_from = Math::lerp(2.5f, 0.5f, in.foam);
	crest.foam_gain = Math::smoothstep(0.045f, 0.08f, in.height_ratio) * MIN(1.0f, 2.0f * in.foam);
	return crest;
}

// A step is a depth read a pixel, so phones take few and the compatibility renderer none. Only a
// long ray uses them all.
inline int reflect_steps_for_renderer(const String &in_method) {
	if (in_method == "forward_plus") {
		return 64;
	}
	return in_method == "mobile" ? 8 : 0;
}

// Fills in the marks every water shader shares.
inline String finish_code(const String &in_code, int in_steps) {
	return in_code.replace(STEPS_MARK, itos(in_steps)).replace(FAR_SIDE_MARK, FAR_SIDE).replace(UNDERSIDE_MARK, UNDERSIDE);
}

inline String lake_code(int in_terms, int in_steps) {
	return finish_code((String(LAKE) + COMMON + RIPPLES + WAVES + LAKE_BODY).replace(TERMS_MARK, itos(in_terms)), in_steps);
}

inline String sea_code(int in_terms, int in_steps) {
	return finish_code((String(SEA) + COMMON + RIPPLES + ClipmapMesh::SHADER_FUNCTIONS + SEA_BODY).replace(TERMS_MARK, itos(in_terms)), in_steps);
}

inline String underwater_code(int in_terms) {
	return finish_code((String(UNDERWATER) + COMMON + RIPPLES + WAVES + UNDERWATER_BODY).replace(TERMS_MARK, itos(in_terms)), 0);
}

inline String river_code(int in_steps) {
	return finish_code(String(RIVER).replace("void fragment()", String(COMMON) + "\nvoid fragment()"), in_steps);
}

} //namespace WaterShader
