/**************************************************************************/
/*  base_material_shader.cpp                                              */

#include "base_material_shader.h"

#include "core/config/project_settings.h"
#include "core/version.h"
#include "scene/resources/texture.h"
#include "scene/resources/world_weather.h"
#include "scene/resources/world_wind.h"

#include "modules/modules_enabled.gen.h" // IWYU pragma: keep. For texture_streaming.

namespace {

// The GPU code is kept as the shader reads it. Each block is one piece of the
// program, and the writer only decides which pieces a material needs.
constexpr const char *ALBEDO_UNIFORMS = R"(
uniform vec4 albedo : source_color;
uniform sampler2D texture_albedo : source_color, %s;
)";
constexpr const char *DISTANCE_FADE_UNIFORMS = R"(
uniform float distance_fade_min : hint_range(0.0, 4096.0, 0.01);
uniform float distance_fade_max : hint_range(0.0, 4096.0, 0.01);
)";
constexpr const char *MSDF_UNIFORMS = R"(
uniform float msdf_pixel_range : hint_range(1.0, 100.0, 1.0);
uniform float msdf_outline_size : hint_range(0.0, 250.0, 1.0);
)";
constexpr const char *METAL_UNIFORMS = R"(
uniform float roughness : hint_range(0.0, 1.0);
uniform sampler2D texture_metallic : hint_default_white, %s;
uniform vec4 metallic_texture_channel;
)";
constexpr const char *SPECULAR_UNIFORMS = R"(
uniform float specular : hint_range(0.0, 1.0, 0.01);
uniform float metallic : hint_range(0.0, 1.0, 0.01);
)";
constexpr const char *HEIGHT_UNIFORMS = R"(
uniform sampler2D texture_heightmap : hint_default_black, %s;
uniform float heightmap_scale : hint_range(-16.0, 16.0, 0.001);
uniform int heightmap_min_layers : hint_range(1, 64);
uniform int heightmap_max_layers : hint_range(1, 64);
uniform vec2 heightmap_flip;
)";
constexpr const char *UV1_BLEND_UNIFORMS = R"(
uniform float uv1_blend_sharpness : hint_range(0.0, 150.0, 0.001);
varying vec3 uv1_power_normal;
)";
constexpr const char *UV2_BLEND_UNIFORMS = R"(uniform float uv2_blend_sharpness : hint_range(0.0, 150.0, 0.001);
varying vec3 uv2_power_normal;
)";
constexpr const char *UV_UNIFORMS = R"(
uniform vec3 uv1_scale;
uniform vec3 uv1_offset;
uniform vec3 uv2_scale;
uniform vec3 uv2_offset;
)";
constexpr const char *VERTEX_START = R"(
void vertex() {)";
constexpr const char *SRGB_VERTEX_COLOR = R"(
	// Vertex Color is sRGB: Enabled
	if (!OUTPUT_IS_SRGB) {
		COLOR.rgb = mix(
				pow((COLOR.rgb + vec3(0.055)) * (1.0 / (1.0 + 0.055)), vec3(2.4)),
				COLOR.rgb * (1.0 / 12.92),
				lessThan(COLOR.rgb, vec3(0.04045)));
	}
)";
constexpr const char *POINT_SIZE_OUTPUT = R"(
	// Use Point Size: Enabled
	POINT_SIZE = point_size;
)";
constexpr const char *PER_VERTEX_ROUGHNESS = R"(
	// Shading Mode: Per Vertex
	ROUGHNESS = roughness;
)";
constexpr const char *UV1_TRANSFORM = R"(
	UV = UV * uv1_scale.xy + uv1_offset.xy;
)";
constexpr const char *UV2_TRANSFORM = R"(	// Detail UV Layer: UV2
	UV2 = UV2 * uv2_scale.xy + uv2_offset.xy;
)";
constexpr const char *BILLBOARD_FACING = R"(
	// Billboard Mode: Enabled
	MODELVIEW_MATRIX = VIEW_MATRIX * mat4(
			MAIN_CAM_INV_VIEW_MATRIX[0],
			MAIN_CAM_INV_VIEW_MATRIX[1],
			MAIN_CAM_INV_VIEW_MATRIX[2],
			MODEL_MATRIX[3]);
)";
constexpr const char *BILLBOARD_UPRIGHT = R"(
	// Billboard Mode: Y-Billboard
	MODELVIEW_MATRIX = VIEW_MATRIX * mat4(
			vec4(normalize(cross(vec3(0.0, 1.0, 0.0), MAIN_CAM_INV_VIEW_MATRIX[2].xyz)), 0.0),
			vec4(0.0, 1.0, 0.0, 0.0),
			vec4(normalize(cross(MAIN_CAM_INV_VIEW_MATRIX[0].xyz, vec3(0.0, 1.0, 0.0))), 0.0),
			MODEL_MATRIX[3]);
)";
constexpr const char *BILLBOARD_PARTICLE = R"(
	// Billboard Mode: Particles
	mat4 mat_world = mat4(
			normalize(INV_VIEW_MATRIX[0]),
			normalize(INV_VIEW_MATRIX[1]),
			normalize(INV_VIEW_MATRIX[2]),
			MODEL_MATRIX[3]);
	mat_world = mat_world * mat4(
			vec4(cos(INSTANCE_CUSTOM.x), -sin(INSTANCE_CUSTOM.x), 0.0, 0.0),
			vec4(sin(INSTANCE_CUSTOM.x), cos(INSTANCE_CUSTOM.x), 0.0, 0.0),
			vec4(0.0, 0.0, 1.0, 0.0),
			vec4(0.0, 0.0, 0.0, 1.0));
)";
constexpr const char *BILLBOARD_KEEP_SCALE = R"(
	// Billboard Keep Scale: Enabled
	MODELVIEW_MATRIX = MODELVIEW_MATRIX * mat4(
			vec4(length(MODEL_MATRIX[0].xyz), 0.0, 0.0, 0.0),
			vec4(0.0, length(MODEL_MATRIX[1].xyz), 0.0, 0.0),
			vec4(0.0, 0.0, length(MODEL_MATRIX[2].xyz), 0.0),
			vec4(0.0, 0.0, 0.0, 1.0));
)";
constexpr const char *PARTICLE_ANIMATION = R"(
		float h_frames = float(particles_anim_h_frames);
		float v_frames = float(particles_anim_v_frames);
		float particle_total_frames = float(particles_anim_h_frames * particles_anim_v_frames);
		float particle_frame = floor(INSTANCE_CUSTOM.z * float(particle_total_frames));
		if (!particles_anim_loop) {
			particle_frame = clamp(particle_frame, 0.0, particle_total_frames - 1.0);
		} else {
			particle_frame = mod(particle_frame, particle_total_frames);
		}
		UV /= vec2(h_frames, v_frames);
		UV += vec2(mod(particle_frame, h_frames) / h_frames, floor((particle_frame + 0.5) / h_frames) / v_frames);
)";
constexpr const char *FIXED_SIZE = R"(
	// Fixed Size: Enabled
	if (PROJECTION_MATRIX[3][3] != 0.0) {
		// Orthogonal matrix; try to do about the same with viewport size.
		float h = abs(1.0 / (2.0 * PROJECTION_MATRIX[1][1]));
		// Consistent with vertical FOV (Keep Height).
		float sc = (h * 2.0);
		MODELVIEW_MATRIX[0] *= sc;
		MODELVIEW_MATRIX[1] *= sc;
		MODELVIEW_MATRIX[2] *= sc;
	} else {
		// Scale by depth.
		float sc;
		if (IS_MULTIVIEW) {
			// Assuming stereo rendering.
			// Moving in the z-plane gives the illusion of the object growing/shrinking in size.
			// We need to take the full distance to camera to compensate.
			sc = length((MODELVIEW_MATRIX)[3].xyz);
		} else {
			sc = -(MODELVIEW_MATRIX)[3].z;
		}
		MODELVIEW_MATRIX[0] *= sc;
		MODELVIEW_MATRIX[1] *= sc;
		MODELVIEW_MATRIX[2] *= sc;
	}
)";
constexpr const char *WORLD_NORMAL = R"(
	vec3 normal = MODEL_NORMAL_MATRIX * NORMAL;
)";
constexpr const char *MODEL_NORMAL = R"(
	vec3 normal = NORMAL;
)";
constexpr const char *TRIPLANAR_TANGENT = R"(
	TANGENT = vec3(0.0, 0.0, -1.0) * abs(normal.x);
	TANGENT += vec3(1.0, 0.0, 0.0) * abs(normal.y);
	TANGENT += vec3(1.0, 0.0, 0.0) * abs(normal.z);
)";
constexpr const char *TRIPLANAR_BINORMAL = R"(
	BINORMAL = vec3(0.0, 1.0, 0.0) * abs(normal.x);
	BINORMAL += vec3(0.0, 0.0, -1.0) * abs(normal.y);
	BINORMAL += vec3(0.0, 1.0, 0.0) * abs(normal.z);
)";
constexpr const char *UV1_WORLD_POSITION = R"(
	// UV1 Triplanar: Enabled (with World Triplanar)
	uv1_power_normal = pow(abs(normal), vec3(uv1_blend_sharpness));
	uv1_triplanar_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz * uv1_scale + uv1_offset;
)";
constexpr const char *UV1_MODEL_POSITION = R"(
	// UV1 Triplanar: Enabled
	uv1_power_normal = pow(abs(NORMAL), vec3(uv1_blend_sharpness));
	uv1_triplanar_pos = VERTEX * uv1_scale + uv1_offset;
)";
constexpr const char *UV1_WEIGHTS = R"(	uv1_power_normal /= dot(uv1_power_normal, vec3(1.0));
	uv1_triplanar_pos *= vec3(1.0, -1.0, 1.0);
)";
constexpr const char *UV2_WORLD_POSITION = R"(
	// UV2 Triplanar: Enabled (with World Triplanar)
	uv2_power_normal = pow(abs(mat3(MODEL_MATRIX) * NORMAL), vec3(uv2_blend_sharpness));
	uv2_triplanar_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz * uv2_scale + uv2_offset;
)";
constexpr const char *UV2_MODEL_POSITION = R"(
	// UV2 Triplanar: Enabled
	uv2_power_normal = pow(abs(NORMAL), vec3(uv2_blend_sharpness));
	uv2_triplanar_pos = VERTEX * uv2_scale + uv2_offset;
)";
constexpr const char *UV2_WEIGHTS = R"(	uv2_power_normal /= dot(uv2_power_normal, vec3(1.0));
	uv2_triplanar_pos *= vec3(1.0, -1.0, 1.0);
)";
constexpr const char *GROW = R"(
	// Grow: Enabled
	VERTEX += NORMAL * grow;
)";
constexpr const char *WIND_UNIFORMS = R"(
uniform float wind_bend : hint_range(0.0, 4.0, 0.001);
uniform float wind_height : hint_range(0.01, 50.0, 0.01);
uniform float wind_flutter : hint_range(0.0, 0.5, 0.001);
uniform float wind_sway : hint_range(0.0, 2.0, 0.001);
)";
// Bend is the lean at full height in a wind of 10 meters per second. Sway is the
// travel of a branch tip in that wind. The trunk stands at x = z = 0, so reach is
// the distance from it. The limb phase turns a whole number of times round the
// trunk, so a mesh never tears where the angle wraps.
// shortcut: the slow lean writes no motion vectors. Add them if temporal
// filters smear swaying trunks.
constexpr const char *WIND = R"(
	// Wind: Enabled
	float wind_lean = clamp(VERTEX.y / wind_height, 0.0, 1.0);
	float wind_beat = sin(TIME * 13.0 + dot(VERTEX, vec3(3.1, 2.3, 2.7)));
	vec3 wind_here = world_wind_at(MODEL_MATRIX[3].xyz);
	vec3 wind_push = wind_here * (0.1 * wind_bend * wind_lean * wind_lean);
	wind_push += wind_beat * wind_flutter * wind_lean * min(length(orblit_wind.xyz) * 0.1, 1.0);
	float wind_own = dot(MODEL_MATRIX[3].xz, vec2(0.73, 1.17));
	float wind_reach = smoothstep(0.05, 0.3, length(VERTEX.xz) / wind_height) * min(wind_lean * 3.0, 1.0);
	float wind_limb = atan(VERTEX.z, VERTEX.x + 0.00001) * 3.0 + VERTEX.y * 1.7 + wind_own;
	float wind_bob = (sin(TIME * 2.1 + wind_limb) * 0.7 + sin(TIME * 3.4 + wind_limb * 2.0) * 0.3) * wind_reach;
	float wind_rock = sin(TIME * 1.3 + wind_own) * wind_lean * wind_lean;
	float wind_travel = wind_sway * min(length(wind_here) * 0.1, 2.0);
	vec2 wind_along = wind_here.xz / max(length(wind_here.xz), 0.001);
	wind_push.xz += wind_along * ((wind_rock * 0.5 + wind_bob * 0.6) * wind_travel);
	wind_push.y += wind_bob * wind_travel;
)";
// The push is in the world, so it goes back through the basis that places the vertex.
constexpr const char *WIND_MODEL_BASIS = R"(	mat3 wind_basis = mat3(MODEL_MATRIX);
)";
constexpr const char *WIND_BILLBOARD_BASIS = R"(	mat3 wind_basis = mat3(INV_VIEW_MATRIX * MODELVIEW_MATRIX);
)";
constexpr const char *WIND_APPLY = R"(	vec3 wind_size = vec3(dot(wind_basis[0], wind_basis[0]), dot(wind_basis[1], wind_basis[1]), dot(wind_basis[2], wind_basis[2]));
	VERTEX += (wind_push * wind_basis) / wind_size;
)";
constexpr const char *Z_CLIP = R"(
	Z_CLIP_SCALE = z_clip_scale;
)";
constexpr const char *FOV_OVERRIDE = R"(
	if (!IN_SHADOW_PASS) {
		float flip_y = sign(PROJECTION_MATRIX[1][1]);
		float aspect = PROJECTION_MATRIX[1][1] / PROJECTION_MATRIX[0][0];
		float f = flip_y / tan(fov_override * PI / 360.0);
		PROJECTION_MATRIX[0][0] = f / aspect;
		PROJECTION_MATRIX[1][1] = f;
	}
)";
constexpr const char *MSDF_MEDIAN = R"(
float msdf_median(float r, float g, float b) {
	return max(min(r, g), min(max(r, g), b));
}
)";
constexpr const char *TRIPLANAR_SAMPLER = R"(
vec4 triplanar_texture(sampler2D p_sampler, vec3 p_weights, vec3 p_triplanar_pos) {
	vec4 samp = vec4(0.0);
	samp += texture(p_sampler, p_triplanar_pos.xy) * p_weights.z;
	samp += texture(p_sampler, p_triplanar_pos.xz) * p_weights.y;
	samp += texture(p_sampler, p_triplanar_pos.zy * vec2(-1.0, 1.0)) * p_weights.x;
	return samp;
}
)";
constexpr const char *FRAGMENT_START = R"(
void fragment() {)";
constexpr const char *BASE_UV = R"(
	vec2 base_uv = UV;
)";
constexpr const char *BASE_UV2 = R"(	vec2 base_uv2 = UV2;
)";
constexpr const char *HEIGHT_VIEW = R"(
	{
		// Height: Enabled
		vec3 view_dir = normalize(normalize(-VERTEX + EYE_OFFSET) * mat3(TANGENT * heightmap_flip.x, -BINORMAL * heightmap_flip.y, NORMAL));
)";
constexpr const char *PARALLAX_LAYERS = R"(
		// Height Deep Parallax: Enabled
		float num_layers = mix(float(heightmap_max_layers), float(heightmap_min_layers), abs(dot(vec3(0.0, 0.0, 1.0), view_dir)));
		float layer_depth = 1.0 / num_layers;
		float current_layer_depth = 0.0;
		vec2 p = view_dir.xy * heightmap_scale * 0.01;
		vec2 delta = p / num_layers;
		vec2 ofs = base_uv;
)";
constexpr const char *PARALLAX_WALK = R"(
		float current_depth = 0.0;
		while (current_depth < depth) {
			ofs -= delta;
)";
constexpr const char *PARALLAX_STEP = R"(
			current_depth += layer_depth;
		}

		vec2 prev_ofs = ofs + delta;
		float after_depth = depth - current_depth;
)";
constexpr const char *PARALLAX_BLEND = R"(
		float weight = after_depth / (after_depth - before_depth);
		ofs = mix(ofs, prev_ofs, weight);
)";
constexpr const char *ALBEDO_AT_POINT = R"(
	// Use Point Size: Enabled
	vec4 albedo_tex = texture(texture_albedo, POINT_COORD);
)";
constexpr const char *MSDF_DISTANCE = R"(
	{
		// Albedo Texture MSDF: Enabled
		if (!OUTPUT_IS_SRGB) {
			albedo_tex.rgb = mix(
					vec3(1.0 + 0.055) * pow(albedo_tex.rgb, vec3(1.0 / 2.4)) - vec3(0.055),
					vec3(12.92) * albedo_tex.rgb,
					lessThan(albedo_tex.rgb, vec3(0.0031308)));
		}
		vec2 msdf_size = vec2(msdf_pixel_range) / vec2(albedo_texture_size);
)";
constexpr const char *MSDF_COVERAGE = R"(
		float px_size = max(0.5 * dot(msdf_size, dest_size), 1.0);
		float d = msdf_median(albedo_tex.r, albedo_tex.g, albedo_tex.b);
		if (msdf_outline_size > 0.0) {
			float cr = clamp(msdf_outline_size, 0.0, (msdf_pixel_range / 2.0) - 1.0) / msdf_pixel_range;
			d = min(d, albedo_tex.a);
			albedo_tex.a = clamp((d - 0.5 + cr) * px_size, 0.0, 1.0);
		} else {
			albedo_tex.a = clamp((d - 0.5) * px_size + 0.5, 0.0, 1.0);
		}
		albedo_tex.rgb = vec3(1.0);
	}
)";
constexpr const char *FORCE_SRGB_ALBEDO = R"(
	// Albedo Texture Force sRGB: Enabled
	albedo_tex.rgb = mix(
			pow((albedo_tex.rgb + vec3(0.055)) * (1.0 / (1.0 + 0.055)), vec3(2.4)),
			albedo_tex.rgb.rgb * (1.0 / 12.92),
			lessThan(albedo_tex.rgb, vec3(0.04045)));
)";
constexpr const char *VERTEX_COLOR_ALBEDO = R"(
	// Vertex Color Use as Albedo: Enabled
	albedo_tex *= COLOR;

)";
constexpr const char *METAL_OUTPUTS = R"(	METALLIC = metallic_tex * metallic;
	SPECULAR = specular;
)";
constexpr const char *ROUGHNESS_OUTPUT = R"(	ROUGHNESS = roughness_tex * roughness;
)";
constexpr const char *ORM_OUTPUTS = R"(	ROUGHNESS = orm_tex.g;
 	METALLIC = orm_tex.b;
)";
constexpr const char *NORMAL_MAP_COMMENT = R"(
	// Normal Map: Enabled
)";
constexpr const char *BENT_NORMAL_COMMENT = R"(
	// Bent Normal Map: Enabled
)";
constexpr const char *EMISSION_COMMENT = R"(
	// Emission: Enabled
)";
constexpr const char *EMISSION_ADD = R"(	// Emission Operator: Add
	EMISSION = (emission.rgb + emission_tex) * emission_energy;
)";
constexpr const char *EMISSION_MULTIPLY = R"(	// Emission Operator: Multiply
	EMISSION = (emission.rgb * emission_tex) * emission_energy;
)";
constexpr const char *REFRACTION_NORMAL_MAPPED = R"(
	// Refraction: Enabled (with normal map texture)
	vec3 unpacked_normal = NORMAL_MAP;
	unpacked_normal.xy = unpacked_normal.xy * 2.0 - 1.0;
	unpacked_normal.z = sqrt(max(0.0, 1.0 - dot(unpacked_normal.xy, unpacked_normal.xy)));
	vec3 ref_normal = normalize(mix(
			NORMAL,
			TANGENT * unpacked_normal.x + BINORMAL * unpacked_normal.y + NORMAL * unpacked_normal.z,
			NORMAL_MAP_DEPTH));
)";
constexpr const char *REFRACTION_FLAT = R"(
	// Refraction: Enabled
	vec3 ref_normal = NORMAL;
)";
constexpr const char *REFRACTION_COMPOSE = R"(
	float ref_amount = 1.0 - albedo.a * albedo_tex.a;

	float refraction_depth_tex = textureLod(depth_texture, ref_ofs, 0.0).r;
	vec4 refraction_ndc = OUTPUT_IS_SRGB ? vec4(vec3(SCREEN_UV, refraction_depth_tex) * 2.0 - 1.0, 1.0) : vec4(SCREEN_UV * 2.0 - 1.0, refraction_depth_tex, 1.0);
	vec4 refraction_view_pos = INV_PROJECTION_MATRIX * refraction_ndc;
	refraction_view_pos.xyz /= refraction_view_pos.w;

	// If the depth buffer is lower then the model's Z position, use the refracted UV, otherwise use the normal screen UV.
	// At low depth differences, decrease refraction intensity to avoid sudden discontinuities.
	EMISSION += textureLod(screen_texture, mix(SCREEN_UV, ref_ofs, smoothstep(0.0, 1.0, VERTEX.z - refraction_view_pos.z)), ROUGHNESS * 8.0).rgb * ref_amount * EXPOSURE;
	ALBEDO *= 1.0 - ref_amount;
	// Force transparency on the material (required for refraction).
	ALPHA = 1.0;
)";
constexpr const char *PROXIMITY_FADE = R"(
	// Proximity Fade: Enabled
	float proximity_depth_tex = textureLod(depth_texture, SCREEN_UV, 0.0).r;
	vec4 proximity_ndc = OUTPUT_IS_SRGB ? vec4(vec3(SCREEN_UV, proximity_depth_tex) * 2.0 - 1.0, 1.0) : vec4(SCREEN_UV * 2.0 - 1.0, proximity_depth_tex, 1.0);
	vec4 proximity_view_pos = INV_PROJECTION_MATRIX * proximity_ndc;
	proximity_view_pos.xyz /= proximity_view_pos.w;
	ALPHA *= clamp(1.0 - smoothstep(proximity_view_pos.z %s proximity_fade_distance, proximity_view_pos.z, VERTEX.z), 0.0, 1.0);
)";
constexpr const char *FADE_BY_OBJECT = R"(
		// Distance Fade: Object Dither
		float fade_distance = length((VIEW_MATRIX * MODEL_MATRIX[3]));
)";
constexpr const char *FADE_BY_PIXEL = R"(
		// Distance Fade: Pixel Dither
		float fade_distance = length(VERTEX);
)";
constexpr const char *FADE_DITHER = R"(
		// Use interleaved gradient noise, which is fast but still looks good.
		const vec3 magic = vec3(0.06711056, 0.00583715, 52.9829189);
		float fade = clamp(smoothstep(distance_fade_min, distance_fade_max, fade_distance), 0.0, 1.0);
		// Use a hard cap to prevent a few stray pixels from remaining when past the fade-out distance.
		if (fade < 0.001 || fade < fract(magic.z * fract(dot(FRAGCOORD.xy, magic.xy)))) {
			discard;
		}
	}
)";
constexpr const char *FADE_ALPHA = R"(
	// Distance Fade: Pixel Alpha
	ALPHA *= clamp(smoothstep(distance_fade_min, distance_fade_max, length(VERTEX)), 0.0, 1.0);
)";
constexpr const char *OCCLUSION_COMMENT = R"(
	// Ambient Occlusion: Enabled
)";
constexpr const char *DETAIL_COMMENT = R"(
	// Detail: Enabled
)";
constexpr const char *DETAIL_APPLY = R"(	vec3 detail_norm = mix(NORMAL_MAP, detail_norm_tex.rgb, detail_tex.a);
	NORMAL_MAP = mix(NORMAL_MAP, detail_norm, detail_mask_tex.r);
	ALBEDO.rgb = mix(ALBEDO.rgb, detail, detail_mask_tex.r);
)";
#ifdef MODULE_TEXTURE_STREAMING_ENABLED
constexpr const char *STREAMING_FEEDBACK = R"(
	// Texture streaming feedback for triplanar.
	// Keep in sync with visual shader.
	{
		vec3 pos_ddx = dFdx(uv1_triplanar_pos);
		vec3 pos_ddy = dFdy(uv1_triplanar_pos);
		vec2 uv_ddx;
		vec2 uv_ddy;
		if (uv1_power_normal.x >= uv1_power_normal.y && uv1_power_normal.x >= uv1_power_normal.z) {
			uv_ddx = pos_ddx.zy;
			uv_ddy = pos_ddy.zy;
		} else if (uv1_power_normal.y >= uv1_power_normal.z) {
			uv_ddx = pos_ddx.xz;
			uv_ddy = pos_ddy.xz;
		} else {
			uv_ddx = pos_ddx.xy;
			uv_ddy = pos_ddy.xy;
		}

		float uv_ddx_sq = dot(uv_ddx, uv_ddx);
		float uv_ddy_sq = dot(uv_ddy, uv_ddy);
		const float MAX_ANISOTROPY = 16.0;
		float footprint_sq = max(min(uv_ddx_sq, uv_ddy_sq), max(uv_ddx_sq, uv_ddy_sq) / (MAX_ANISOTROPY * MAX_ANISOTROPY));
		STREAMING_LOD = 0.5 * log2(max(footprint_sq, 1e-30)) + 12.0;
	}
)";
#endif

// Render mode words, indexed by the material's enums.
constexpr const char *BLEND_MODES[] = { "blend_mix", "blend_add", "blend_sub", "blend_mul", "blend_premul_alpha" };
constexpr const char *DEPTH_DRAW_MODES[] = { ", depth_draw_opaque", ", depth_draw_always", ", depth_draw_never" };
constexpr const char *CULL_MODES[] = { ", cull_back", ", cull_front", ", cull_disabled" };
constexpr const char *DIFFUSE_MODES[] = { ", diffuse_burley", ", diffuse_lambert", ", diffuse_lambert_wrap", ", diffuse_toon" };
constexpr const char *SPECULAR_MODES[] = { ", specular_schlick_ggx", ", specular_toon", ", specular_disabled" };
constexpr const char *STENCIL_COMPARES[] = { ", compare_always", ", compare_less", ", compare_equal", ", compare_less_or_equal", ", compare_greater", ", compare_not_equal", ", compare_greater_or_equal" };

struct FlagMode {
	BaseMaterial3D::Flags flag;
	const char *word;
};

constexpr FlagMode LIGHTING_FLAG_MODES[] = {
	{ BaseMaterial3D::FLAG_DONT_RECEIVE_SHADOWS, ", shadows_disabled" },
	{ BaseMaterial3D::FLAG_DISABLE_AMBIENT_LIGHT, ", ambient_light_disabled" },
	{ BaseMaterial3D::FLAG_USE_SHADOW_TO_OPACITY, ", shadow_to_opacity" },
	{ BaseMaterial3D::FLAG_DISABLE_FOG, ", fog_disabled" },
	{ BaseMaterial3D::FLAG_DISABLE_SPECULAR_OCCLUSION, ", specular_occlusion_disabled" },
};

// In the order of TextureFilter.
constexpr const char *FILTER_HINTS[] = { "filter_nearest", "filter_linear", "filter_nearest_mipmap", "filter_linear_mipmap", "filter_nearest_mipmap_anisotropic", "filter_linear_mipmap_anisotropic" };
// Height mapping looks broken with nearest filtering, so it always blends.
constexpr const char *HEIGHT_FILTER_HINTS[] = { "filter_linear", "filter_linear", "filter_linear_mipmap", "filter_linear_mipmap", "filter_linear_mipmap_anisotropic", "filter_linear_mipmap_anisotropic" };

// In the order of TextureChannel.
struct RoughnessChannel {
	const char *hint;
	const char *mask;
};

constexpr RoughnessChannel ROUGHNESS_CHANNELS[] = {
	{ "r", "vec4(1.0, 0.0, 0.0, 0.0)" },
	{ "g", "vec4(0.0, 1.0, 0.0, 0.0)" },
	{ "b", "vec4(0.0, 0.0, 1.0, 0.0)" },
	{ "a", "vec4(0.0, 0.0, 0.0, 1.0)" },
	{ "gray", "vec4(0.333333, 0.333333, 0.333333, 0.0)" },
};

// The uniforms one feature adds. "%s" stands for the texture hint.
struct FeatureUniforms {
	BaseMaterial3D::Feature feature;
	const char *text;
};

// These come before the depth texture, and the rest after it.
constexpr FeatureUniforms EARLY_FEATURE_UNIFORMS[] = {
	{ BaseMaterial3D::FEATURE_PARTICLES_ANIMATION, R"(
uniform int particles_anim_h_frames : hint_range(1, 128);
uniform int particles_anim_v_frames : hint_range(1, 128);
uniform bool particles_anim_loop;
)" },
	{ BaseMaterial3D::FEATURE_EMISSION, R"(
uniform sampler2D texture_emission : source_color, hint_default_black, %s;
uniform vec4 emission : source_color;
uniform float emission_energy : hint_range(0.0, 100.0, 0.01);
)" },
	{ BaseMaterial3D::FEATURE_REFRACTION, R"(
uniform sampler2D texture_refraction : %s;
uniform float refraction : hint_range(-1.0, 1.0, 0.001);
uniform vec4 refraction_texture_channel;
uniform sampler2D screen_texture : hint_screen_texture, repeat_disable, filter_linear_mipmap;
)" },
};

constexpr FeatureUniforms LATE_FEATURE_UNIFORMS[] = {
	{ BaseMaterial3D::FEATURE_NORMAL_MAPPING, R"(
uniform sampler2D texture_normal : hint_roughness_normal, %s;
uniform float normal_scale : hint_range(-16.0, 16.0);
)" },
	{ BaseMaterial3D::FEATURE_BENT_NORMAL_MAPPING, R"(
uniform sampler2D texture_bent_normal : hint_roughness_normal, %s;
)" },
	{ BaseMaterial3D::FEATURE_RIM, R"(
uniform float rim : hint_range(0.0, 1.0, 0.01);
uniform float rim_tint : hint_range(0.0, 1.0, 0.01);
uniform sampler2D texture_rim : hint_default_white, %s;
)" },
	{ BaseMaterial3D::FEATURE_CLEARCOAT, R"(
uniform float clearcoat : hint_range(0.0, 1.0, 0.01);
uniform float clearcoat_roughness : hint_range(0.0, 1.0, 0.01);
uniform sampler2D texture_clearcoat : hint_default_white, %s;
)" },
	{ BaseMaterial3D::FEATURE_ANISOTROPY, R"(
uniform float anisotropy_ratio : hint_range(0.0, 1.0, 0.01);
uniform sampler2D texture_flowmap : hint_anisotropy, %s;
)" },
	{ BaseMaterial3D::FEATURE_AMBIENT_OCCLUSION, R"(
uniform sampler2D texture_ambient_occlusion : hint_default_white, %s;
uniform vec4 ao_texture_channel;
uniform float ao_light_affect : hint_range(0.0, 1.0, 0.01);
)" },
	{ BaseMaterial3D::FEATURE_DETAIL, R"(
uniform sampler2D texture_detail_albedo : source_color, %s;
uniform sampler2D texture_detail_normal : hint_normal, %s;
uniform sampler2D texture_detail_mask : hint_default_white, %s;
)" },
	{ BaseMaterial3D::FEATURE_SUBSURFACE_SCATTERING, R"(
uniform float subsurface_scattering_strength : hint_range(0.0, 1.0, 0.01);
uniform sampler2D texture_subsurface_scattering : hint_default_white, %s;
)" },
	{ BaseMaterial3D::FEATURE_SUBSURFACE_TRANSMITTANCE, R"(
uniform vec4 transmittance_color : source_color;
uniform float transmittance_depth : hint_range(0.001, 8.0, 0.001);
uniform sampler2D texture_subsurface_transmittance : hint_default_white, %s;
uniform float transmittance_boost : hint_range(0.0, 1.0, 0.01);
)" },
	{ BaseMaterial3D::FEATURE_BACKLIGHT, R"(
uniform vec4 backlight : source_color;
uniform sampler2D texture_backlight : hint_default_black, %s;
)" },
};

// A feature of the fragment shader that reads one texture and assigns from it.
// The sample goes between "before" and "after".
struct SampledFeature {
	BaseMaterial3D::Feature feature;
	const char *sampler;
	const char *before;
	const char *after;
};

// These come before ambient occlusion, and the rest after it.
constexpr SampledFeature COAT_FEATURES[] = {
	{ BaseMaterial3D::FEATURE_RIM, "texture_rim", "\n\t// Rim: Enabled\n\tvec2 rim_tex = ",
			".xy;\n\tRIM = rim * rim_tex.x;\n\tRIM_TINT = rim_tint * rim_tex.y;\n" },
	{ BaseMaterial3D::FEATURE_CLEARCOAT, "texture_clearcoat", "\n\t// Clearcoat: Enabled\n\tvec2 clearcoat_tex = ",
			".xy;\n\tCLEARCOAT = clearcoat * clearcoat_tex.x;\n\tCLEARCOAT_ROUGHNESS = clearcoat_roughness * clearcoat_tex.y;\n" },
	{ BaseMaterial3D::FEATURE_ANISOTROPY, "texture_flowmap", "\n\t// Anisotropy: Enabled\n\tvec3 anisotropy_tex = ",
			".rga;\n\tANISOTROPY = anisotropy_ratio * anisotropy_tex.b;\n\tANISOTROPY_FLOW = anisotropy_tex.rg * 2.0 - 1.0;\n" },
};

constexpr SampledFeature SCATTER_FEATURES[] = {
	{ BaseMaterial3D::FEATURE_SUBSURFACE_SCATTERING, "texture_subsurface_scattering", "\n\t// Subsurface Scattering: Enabled\n\tfloat sss_tex = ",
			".r;\n\tSSS_STRENGTH = subsurface_scattering_strength * sss_tex;\n" },
	{ BaseMaterial3D::FEATURE_SUBSURFACE_TRANSMITTANCE, "texture_subsurface_transmittance", "\n\t// Subsurface Scattering Transmittance: Enabled\n\tvec4 trans_color_tex = ",
			";\n\tSSS_TRANSMITTANCE_COLOR = transmittance_color * trans_color_tex;\n\tSSS_TRANSMITTANCE_DEPTH = transmittance_depth;\n\tSSS_TRANSMITTANCE_BOOST = transmittance_boost;\n" },
	{ BaseMaterial3D::FEATURE_BACKLIGHT, "texture_backlight", "\n\t// Backlight: Enabled\n\tvec3 backlight_tex = ",
			".rgb;\n\tBACKLIGHT = (backlight.rgb + backlight_tex);\n" },
};

// In the order of BlendMode. Each value is the whole detail color.
struct DetailBlend {
	const char *name;
	const char *color;
};

constexpr DetailBlend DETAIL_BLENDS[] = {
	{ "Mix", "mix(ALBEDO.rgb, detail_tex.rgb, detail_tex.a)" },
	{ "Add", "mix(ALBEDO.rgb, ALBEDO.rgb + detail_tex.rgb, detail_tex.a)" },
	{ "Subtract", "mix(ALBEDO.rgb, ALBEDO.rgb - detail_tex.rgb, detail_tex.a)" },
	{ "Multiply", "mix(ALBEDO.rgb, ALBEDO.rgb * detail_tex.rgb, detail_tex.a)" },
	// The layer's color already carries its alpha.
	{ "Premultiplied Alpha", "ALBEDO.rgb * (1.0 - detail_tex.a) + detail_tex.rgb" },
};

// An enum value past the table writes nothing.
template <int SIZE>
const char *word_at(const char *const (&in_words)[SIZE], int in_index) {
	return in_index >= 0 && in_index < SIZE ? in_words[in_index] : "";
}

} // namespace

BaseMaterialShaderWriter::BaseMaterialShaderWriter(const BaseMaterial3D &in_material, bool in_orm) :
		material(in_material),
		orm(in_orm),
		uv1_triplanar(in_material.get_flag(BaseMaterial3D::FLAG_UV1_USE_TRIPLANAR)),
		uv2_triplanar(in_material.get_flag(BaseMaterial3D::FLAG_UV2_USE_TRIPLANAR)) {
}

String BaseMaterialShaderWriter::write() {
	// Names the material type for whoever converts it to a ShaderMaterial.
	code = vformat(
			"// NOTE: Shader automatically converted from " ORBLIT_VERSION_NAME " " ORBLIT_VERSION_FULL_CONFIG "'s %s.\n\n",
			orm ? "ORMMaterial3D" : "StandardMaterial3D");
	_write_render_mode();
	_write_stencil_mode();
	_write_surface_uniforms();
	_write_alpha_uniforms();
	_write_roughness_uniforms();
	_write_feature_uniforms();
	_write_uv_uniforms();
	_write_vertex();
	_write_helper_functions();
	_write_fragment();
	return code;
}

bool BaseMaterialShaderWriter::_has_flag(BaseMaterial3D::Flags in_flag) const {
	return material.get_flag(in_flag);
}

bool BaseMaterialShaderWriter::_has_feature(BaseMaterial3D::Feature in_feature) const {
	return material.get_feature(in_feature);
}

// Alpha hash and alpha scissor keep or drop whole pixels.
bool BaseMaterialShaderWriter::_is_cut_out() const {
	const BaseMaterial3D::Transparency transparency = material.get_transparency();
	return transparency == BaseMaterial3D::TRANSPARENCY_ALPHA_HASH || transparency == BaseMaterial3D::TRANSPARENCY_ALPHA_SCISSOR;
}

String BaseMaterialShaderWriter::_texture_hint(bool in_for_heightmap) const {
	const int filter = material.get_texture_filter();
	const String hint = word_at(in_for_heightmap ? HEIGHT_FILTER_HINTS : FILTER_HINTS, filter);
	return hint + (_has_flag(BaseMaterial3D::FLAG_USE_TEXTURE_REPEAT) ? ", repeat_enable" : ", repeat_disable");
}

// Adds a line that reads a texture at the material's first or second UVs. The
// read goes between in_before and in_after.
void BaseMaterialShaderWriter::_add_read(const char *in_before, const char *in_sampler, const char *in_after, bool in_uv2) {
	code += in_before;
	if (in_uv2 ? uv2_triplanar : uv1_triplanar) {
		code += "triplanar_texture(";
		code += in_sampler;
		code += in_uv2 ? ", uv2_power_normal, uv2_triplanar_pos)" : ", uv1_power_normal, uv1_triplanar_pos)";
	} else {
		code += "texture(";
		code += in_sampler;
		code += in_uv2 ? ", base_uv2)" : ", base_uv)";
	}
	code += in_after;
}

void BaseMaterialShaderWriter::_add_if(bool in_wanted, const char *in_text) {
	if (in_wanted) {
		code += in_text;
	}
}

// Materials are often built into scenes, so the albedo texture helps find one.
void BaseMaterialShaderWriter::_warn_ignored_on_triplanar(const String &in_message) const {
	const Ref<Texture2D> albedo = material.get_texture(BaseMaterial3D::TEXTURE_ALBEDO);
	if (albedo.is_valid()) {
		PRINT_WARNING(vformat("%s (albedo %s): " + in_message, material.get_path(), albedo->get_path()));
	} else if (!material.get_path().is_empty()) {
		PRINT_WARNING(vformat("%s: " + in_message, material.get_path()));
	} else {
		PRINT_WARNING(in_message);
	}
}

void BaseMaterialShaderWriter::_write_render_mode() {
	const bool refracts = _has_feature(BaseMaterial3D::FEATURE_REFRACTION);
	code += "shader_type spatial;\nrender_mode ";
	code += word_at(BLEND_MODES, material.get_blend_mode());
	code += word_at(DEPTH_DRAW_MODES, refracts ? BaseMaterial3D::DEPTH_DRAW_ALWAYS : material.get_depth_draw_mode());
	code += word_at(CULL_MODES, material.get_cull_mode());
	code += word_at(DIFFUSE_MODES, material.get_diffuse_mode());
	code += word_at(SPECULAR_MODES, material.get_specular_mode());
	_add_if(_has_feature(BaseMaterial3D::FEATURE_SUBSURFACE_SCATTERING) && _has_flag(BaseMaterial3D::FLAG_SUBSURFACE_MODE_SKIN), ", sss_mode_skin");
	_add_if(material.get_shading_mode() == BaseMaterial3D::SHADING_MODE_UNSHADED, ", unshaded");
	if (_has_flag(BaseMaterial3D::FLAG_DISABLE_DEPTH_TEST)) {
		code += ", depth_test_disabled";
	} else {
		// The default depth test needs no word.
		_add_if(material.get_depth_test() == BaseMaterial3D::DEPTH_TEST_INVERTED, ", depth_test_inverted");
	}
	_add_if(_has_flag(BaseMaterial3D::FLAG_PARTICLE_TRAILS_MODE), ", particle_trails");
	_add_if(material.get_shading_mode() == BaseMaterial3D::SHADING_MODE_PER_VERTEX, ", vertex_lighting");
	for (const FlagMode &mode : LIGHTING_FLAG_MODES) {
		_add_if(_has_flag(mode.flag), mode.word);
	}
	_add_if(material.get_transparency() == BaseMaterial3D::TRANSPARENCY_ALPHA_DEPTH_PRE_PASS, ", depth_prepass_alpha");
	// Alpha antialiasing only helps cut out edges. With blended alpha it can
	// fill the whole MSAA mask.
	if (_is_cut_out()) {
		_add_if(material.get_alpha_antialiasing() == BaseMaterial3D::ALPHA_ANTIALIASING_ALPHA_TO_COVERAGE, ", alpha_to_coverage");
		_add_if(material.get_alpha_antialiasing() == BaseMaterial3D::ALPHA_ANTIALIASING_ALPHA_TO_COVERAGE_AND_TO_ONE, ", alpha_to_coverage_and_one");
	}
	code += ";\n";
}

void BaseMaterialShaderWriter::_write_stencil_mode() {
	const int flags = material.get_stencil_flags();
	if (material.get_stencil_mode() == BaseMaterial3D::STENCIL_MODE_DISABLED || flags == 0) {
		return;
	}
	PackedStringArray words;
	if (flags & BaseMaterial3D::STENCIL_FLAG_READ) {
		words.push_back("read");
	}
	if (flags & BaseMaterial3D::STENCIL_FLAG_WRITE) {
		words.push_back("write");
	}
	if (flags & BaseMaterial3D::STENCIL_FLAG_WRITE_DEPTH_FAIL) {
		words.push_back("write_depth_fail");
	}
	code += "stencil_mode " + String(", ").join(words);
	code += word_at(STENCIL_COMPARES, material.get_stencil_compare());
	code += vformat(", %s;\n", material.get_stencil_reference());
}

void BaseMaterialShaderWriter::_write_surface_uniforms() {
	code += vformat(ALBEDO_UNIFORMS, _texture_hint(false));
	_add_if(material.is_grow_enabled(), "uniform float grow : hint_range(-16.0, 16.0, 0.001);\n");
	_add_if(material.is_proximity_fade_enabled(), "uniform float proximity_fade_distance : hint_range(0.0, 4096.0, 0.01);\n");
	_add_if(material.get_distance_fade() != BaseMaterial3D::DISTANCE_FADE_DISABLED, DISTANCE_FADE_UNIFORMS);
	if (_has_flag(BaseMaterial3D::FLAG_ALBEDO_TEXTURE_MSDF)) {
		if (uv1_triplanar) {
			_warn_ignored_on_triplanar("MSDF is not supported on triplanar materials. Ignoring MSDF in favor of triplanar mapping.");
		} else {
			code += MSDF_UNIFORMS;
		}
	}
}

void BaseMaterialShaderWriter::_write_alpha_uniforms() {
	const BaseMaterial3D::Transparency transparency = material.get_transparency();
	_add_if(transparency == BaseMaterial3D::TRANSPARENCY_ALPHA_SCISSOR, "uniform float alpha_scissor_threshold : hint_range(0.0, 1.0, 0.001);\n");
	_add_if(transparency == BaseMaterial3D::TRANSPARENCY_ALPHA_HASH, "uniform float alpha_hash_scale : hint_range(0.0, 2.0, 0.01);\n");
	_add_if(material.get_alpha_antialiasing() != BaseMaterial3D::ALPHA_ANTIALIASING_OFF && _is_cut_out(), "uniform float alpha_antialiasing_edge : hint_range(0.0, 1.0, 0.01);\n");
	code += "uniform ivec2 albedo_texture_size;\n";
	code += "uniform float point_size : hint_range(0.1, 128.0, 0.1);\n";
}

void BaseMaterialShaderWriter::_write_roughness_uniforms() {
	const String hint = _texture_hint(false);
	if (orm) {
		code += "uniform sampler2D texture_orm : hint_roughness_g, " + hint + ";\n";
		return;
	}
	code += vformat(METAL_UNIFORMS, hint);
	const int channel = material.get_roughness_texture_channel();
	if (channel >= 0 && channel < int(std_size(ROUGHNESS_CHANNELS))) {
		code += vformat("uniform sampler2D texture_roughness : hint_roughness_%s, %s;\n", ROUGHNESS_CHANNELS[channel].hint, hint);
	}
	code += SPECULAR_UNIFORMS;
}

void BaseMaterialShaderWriter::_write_feature_uniforms() {
	const String hint = _texture_hint(false);
	for (const FeatureUniforms &uniforms : EARLY_FEATURE_UNIFORMS) {
		if (_has_feature(uniforms.feature)) {
			code += String(uniforms.text).replace("%s", hint);
		}
	}
	_add_if(_has_feature(BaseMaterial3D::FEATURE_REFRACTION) || material.is_proximity_fade_enabled(), "uniform sampler2D depth_texture : hint_depth_texture, repeat_disable, filter_nearest;\n");
	for (const FeatureUniforms &uniforms : LATE_FEATURE_UNIFORMS) {
		if (_has_feature(uniforms.feature)) {
			code += String(uniforms.text).replace("%s", hint);
		}
	}
	if (_has_feature(BaseMaterial3D::FEATURE_HEIGHT_MAPPING)) {
		code += vformat(HEIGHT_UNIFORMS, _texture_hint(true));
	}
}

void BaseMaterialShaderWriter::_write_uv_uniforms() {
	_add_if(uv1_triplanar, "varying vec3 uv1_triplanar_pos;\n");
	_add_if(uv2_triplanar, "varying vec3 uv2_triplanar_pos;\n");
	_add_if(uv1_triplanar, UV1_BLEND_UNIFORMS);
	_add_if(uv2_triplanar, UV2_BLEND_UNIFORMS);
	code += UV_UNIFORMS;
	_add_if(_has_flag(BaseMaterial3D::FLAG_USE_Z_CLIP_SCALE), "uniform float z_clip_scale : hint_range(0.01, 1.0, 0.01);\n");
	_add_if(_has_flag(BaseMaterial3D::FLAG_USE_FOV_OVERRIDE), "uniform float fov_override : hint_range(1.0, 179.0, 0.1);\n");
	// Declares the function that vertex() calls, so it comes first.
	_add_if(material.is_wind_enabled(), WorldWind::SHADER_FUNCTION);
	_add_if(material.is_wind_enabled(), WIND_UNIFORMS);
}

void BaseMaterialShaderWriter::_write_vertex() {
	code += VERTEX_START;
	_add_if(_has_flag(BaseMaterial3D::FLAG_SRGB_VERTEX_COLOR), SRGB_VERTEX_COLOR);
	_add_if(_has_flag(BaseMaterial3D::FLAG_USE_POINT_SIZE), POINT_SIZE_OUTPUT);
	// An ORM material declares no roughness. Its texture is read per pixel only.
	_add_if(!orm && material.get_shading_mode() == BaseMaterial3D::SHADING_MODE_PER_VERTEX, PER_VERTEX_ROUGHNESS);
	_add_if(!uv1_triplanar, UV1_TRANSFORM);
	if (material.get_detail_uv() == BaseMaterial3D::DETAIL_UV_2 && !uv2_triplanar) {
		// Keeps the two UV lines together when the first one is there.
		_add_if(uv1_triplanar, "\n");
		code += UV2_TRANSFORM;
	}
	_write_billboard();
	_add_if(_has_feature(BaseMaterial3D::FEATURE_PARTICLES_ANIMATION), PARTICLE_ANIMATION);
	_add_if(_has_flag(BaseMaterial3D::FLAG_FIXED_SIZE), FIXED_SIZE);
	_write_triplanar_basis();
	_write_triplanar_positions();
	_add_if(material.is_grow_enabled(), GROW);
	_write_wind();
	_add_if(_has_flag(BaseMaterial3D::FLAG_USE_Z_CLIP_SCALE), Z_CLIP);
	_add_if(_has_flag(BaseMaterial3D::FLAG_USE_FOV_OVERRIDE), FOV_OVERRIDE);
	code += "}\n";
}

// The matrices use the camera's inverse view even in shadow passes, so the
// billboard faces the camera when it casts a shadow.
void BaseMaterialShaderWriter::_write_billboard() {
	const BaseMaterial3D::BillboardMode mode = material.get_billboard_mode();
	const bool particles = mode == BaseMaterial3D::BILLBOARD_PARTICLES;
	switch (mode) {
		case BaseMaterial3D::BILLBOARD_ENABLED:
			code += BILLBOARD_FACING;
			break;
		case BaseMaterial3D::BILLBOARD_FIXED_Y:
			code += BILLBOARD_UPRIGHT;
			break;
		case BaseMaterial3D::BILLBOARD_PARTICLES:
			code += BILLBOARD_PARTICLE;
			code += "	MODELVIEW_MATRIX = VIEW_MATRIX * mat_world;\n";
			break;
		default:
			return;
	}
	_add_if(_has_flag(BaseMaterial3D::FLAG_BILLBOARD_KEEP_SCALE), BILLBOARD_KEEP_SCALE);
	_add_if(particles, "\n");
	code += "	MODELVIEW_NORMAL_MATRIX = mat3(MODELVIEW_MATRIX);\n";
}

void BaseMaterialShaderWriter::_write_wind() {
	if (!material.is_wind_enabled()) {
		return;
	}
	code += WIND;
	code += material.get_billboard_mode() == BaseMaterial3D::BILLBOARD_DISABLED ? WIND_MODEL_BASIS : WIND_BILLBOARD_BASIS;
	code += WIND_APPLY;
}

// Triplanar mapping has no mesh tangents to use, so it makes them in world or
// model space. Both UV sets share the world choice of the first.
void BaseMaterialShaderWriter::_write_triplanar_basis() {
	if (!uv1_triplanar && !uv2_triplanar) {
		return;
	}
	const bool world = _has_flag(BaseMaterial3D::FLAG_UV1_USE_WORLD_TRIPLANAR);
	code += world ? WORLD_NORMAL : MODEL_NORMAL;
	code += TRIPLANAR_TANGENT;
	code += world ? "	TANGENT = inverse(MODEL_NORMAL_MATRIX) * normalize(TANGENT);\n" : "	TANGENT = normalize(TANGENT);\n";
	code += TRIPLANAR_BINORMAL;
	code += world ? "	BINORMAL = inverse(MODEL_NORMAL_MATRIX) * normalize(BINORMAL);\n" : "	BINORMAL = normalize(BINORMAL);\n";
}

void BaseMaterialShaderWriter::_write_triplanar_positions() {
	if (uv1_triplanar) {
		code += _has_flag(BaseMaterial3D::FLAG_UV1_USE_WORLD_TRIPLANAR) ? UV1_WORLD_POSITION : UV1_MODEL_POSITION;
		code += UV1_WEIGHTS;
	}
	if (uv2_triplanar) {
		code += _has_flag(BaseMaterial3D::FLAG_UV2_USE_WORLD_TRIPLANAR) ? UV2_WORLD_POSITION : UV2_MODEL_POSITION;
		code += UV2_WEIGHTS;
	}
}

void BaseMaterialShaderWriter::_write_helper_functions() {
	_add_if(_has_flag(BaseMaterial3D::FLAG_ALBEDO_TEXTURE_MSDF) && !uv1_triplanar, MSDF_MEDIAN);
	_add_if(uv1_triplanar || uv2_triplanar, TRIPLANAR_SAMPLER);
	_add_if(material.is_weather_enabled(), WorldWeather::SHADER_FUNCTIONS);
}

void BaseMaterialShaderWriter::_write_fragment() {
	code += FRAGMENT_START;
	_write_base_uvs();
	_write_height_mapping();
	_write_albedo();
	_write_roughness();
	_write_normals();
	_write_emission();
	_write_transparency();
	_write_proximity_fade();
	_write_distance_fade();
	for (const SampledFeature &sampled : COAT_FEATURES) {
		if (_has_feature(sampled.feature)) {
			_add_read(sampled.before, sampled.sampler, sampled.after);
		}
	}
	_write_ambient_occlusion();
	for (const SampledFeature &sampled : SCATTER_FEATURES) {
		if (_has_feature(sampled.feature)) {
			_add_read(sampled.before, sampled.sampler, sampled.after);
		}
	}
	_write_detail();
	_add_if(material.is_weather_enabled(), WorldWeather::SHADER_SURFACE);
	const bool writes_normals = _has_feature(BaseMaterial3D::FEATURE_NORMAL_MAPPING) || _has_feature(BaseMaterial3D::FEATURE_DETAIL);
	_add_if(material.is_weather_enabled() && writes_normals, WorldWeather::SHADER_FLATTEN_NORMALS);
	_write_streaming_feedback();
	code += "}\n";
}

void BaseMaterialShaderWriter::_write_base_uvs() {
	_add_if(!uv1_triplanar, BASE_UV);
	const bool detail_on_uv2 = _has_feature(BaseMaterial3D::FEATURE_DETAIL) && material.get_detail_uv() == BaseMaterial3D::DETAIL_UV_2;
	const bool occlusion_on_uv2 = _has_feature(BaseMaterial3D::FEATURE_AMBIENT_OCCLUSION) && _has_flag(BaseMaterial3D::FLAG_AO_ON_UV2);
	const bool emission_on_uv2 = _has_feature(BaseMaterial3D::FEATURE_EMISSION) && _has_flag(BaseMaterial3D::FLAG_EMISSION_ON_UV2);
	if (detail_on_uv2 || occlusion_on_uv2 || emission_on_uv2) {
		_add_if(uv1_triplanar, "\n");
		code += BASE_UV2;
	}
}

void BaseMaterialShaderWriter::_write_height_mapping() {
	if (!_has_feature(BaseMaterial3D::FEATURE_HEIGHT_MAPPING)) {
		return;
	}
	if (uv1_triplanar) {
		_warn_ignored_on_triplanar("Height mapping is not supported on triplanar materials. Ignoring height mapping in favor of triplanar mapping.");
		return;
	}
	// The binormal is negated because mikktspace gives it the other way round.
	code += HEIGHT_VIEW;
	if (material.is_heightmap_deep_parallax_enabled()) {
		_write_deep_parallax();
	} else {
		// Limiting the offset looks flatter but warps less in the distance.
		const char *flip = _has_flag(BaseMaterial3D::FLAG_INVERT_HEIGHTMAP) ? "" : "1.0 - ";
		code += vformat("		float depth = %stexture(texture_heightmap, base_uv).r;\n", flip);
		// The 0.01 gives the scale slider a usable range.
		code += "		vec2 ofs = base_uv - view_dir.xy * depth * heightmap_scale * 0.01;\n";
	}
	code += "		base_uv = ofs;\n";
	_add_if(_has_feature(BaseMaterial3D::FEATURE_DETAIL) && material.get_detail_uv() == BaseMaterial3D::DETAIL_UV_2, "		base_uv2 -= ofs;\n");
	code += "	}\n";
}

// Steps down through layers of depth until the ray passes under the surface.
void BaseMaterialShaderWriter::_write_deep_parallax() {
	const bool inverted = _has_flag(BaseMaterial3D::FLAG_INVERT_HEIGHTMAP);
	const char *flip = inverted ? "" : "1.0 - ";
	code += PARALLAX_LAYERS;
	code += vformat("		float depth = %stexture(texture_heightmap, ofs).r;\n", flip);
	code += PARALLAX_WALK;
	code += vformat("			depth = %stexture(texture_heightmap, ofs).r;\n", flip);
	code += PARALLAX_STEP;
	code += inverted ? "		float before_depth = texture(texture_heightmap, prev_ofs).r - current_depth + layer_depth;\n" : "		float before_depth = (1.0 - texture(texture_heightmap, prev_ofs).r) - current_depth + layer_depth;\n";
	code += PARALLAX_BLEND;
}

void BaseMaterialShaderWriter::_write_albedo() {
	if (_has_flag(BaseMaterial3D::FLAG_USE_POINT_SIZE)) {
		code += ALBEDO_AT_POINT;
	} else {
		_add_read("\n	vec4 albedo_tex = ", "texture_albedo", ";\n");
	}
	if (_has_flag(BaseMaterial3D::FLAG_ALBEDO_TEXTURE_MSDF) && !uv1_triplanar) {
		_write_msdf();
	} else {
		_add_if(_has_flag(BaseMaterial3D::FLAG_ALBEDO_TEXTURE_FORCE_SRGB), FORCE_SRGB_ALBEDO);
	}
	_add_if(_has_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR), VERTEX_COLOR_ALBEDO);
	code += "	ALBEDO = albedo.rgb * albedo_tex.rgb;\n";
}

// Reads the albedo texture as a multi-channel signed distance field.
void BaseMaterialShaderWriter::_write_msdf() {
	code += MSDF_DISTANCE;
	code += vformat("		vec2 dest_size = vec2(1.0) / fwidth(%s);\n", _has_flag(BaseMaterial3D::FLAG_USE_POINT_SIZE) ? "POINT_COORD" : "base_uv");
	code += MSDF_COVERAGE;
}

void BaseMaterialShaderWriter::_write_roughness() {
	if (orm) {
		_add_read("\n	vec4 orm_tex = ", "texture_orm", ";\n");
		code += ORM_OUTPUTS;
		return;
	}
	_add_read("\n	float metallic_tex = dot(", "texture_metallic", ", metallic_texture_channel);\n");
	code += METAL_OUTPUTS;
	const int channel = material.get_roughness_texture_channel();
	if (channel >= 0 && channel < int(std_size(ROUGHNESS_CHANNELS))) {
		code += vformat("\n	vec4 roughness_texture_channel = %s;\n", ROUGHNESS_CHANNELS[channel].mask);
	}
	_add_read("	float roughness_tex = dot(", "texture_roughness", ", roughness_texture_channel);\n");
	code += ROUGHNESS_OUTPUT;
}

void BaseMaterialShaderWriter::_write_normals() {
	if (_has_feature(BaseMaterial3D::FEATURE_NORMAL_MAPPING)) {
		code += NORMAL_MAP_COMMENT;
		_add_read("	NORMAL_MAP = ", "texture_normal", ".rgb;\n");
		code += "	NORMAL_MAP_DEPTH = normal_scale;\n";
	}
	if (_has_feature(BaseMaterial3D::FEATURE_BENT_NORMAL_MAPPING)) {
		code += BENT_NORMAL_COMMENT;
		_add_read("	BENT_NORMAL_MAP = ", "texture_bent_normal", ".rgb;\n");
	}
}

void BaseMaterialShaderWriter::_write_emission() {
	if (!_has_feature(BaseMaterial3D::FEATURE_EMISSION)) {
		return;
	}
	code += EMISSION_COMMENT;
	_add_read("	vec3 emission_tex = ", "texture_emission", ".rgb;\n", _has_flag(BaseMaterial3D::FLAG_EMISSION_ON_UV2));
	code += material.get_emission_operator() == BaseMaterial3D::EMISSION_OP_ADD ? EMISSION_ADD : EMISSION_MULTIPLY;
}

void BaseMaterialShaderWriter::_write_transparency() {
	const BaseMaterial3D::Transparency transparency = material.get_transparency();
	if (_has_feature(BaseMaterial3D::FEATURE_REFRACTION)) {
		_write_refraction();
	} else {
		const bool blends = transparency != BaseMaterial3D::TRANSPARENCY_DISABLED || _has_flag(BaseMaterial3D::FLAG_USE_SHADOW_TO_OPACITY);
		const bool fades = material.get_distance_fade() == BaseMaterial3D::DISTANCE_FADE_PIXEL_ALPHA || material.is_proximity_fade_enabled();
		_add_if(blends || fades, "	ALPHA *= albedo.a * albedo_tex.a;\n");
	}
	_add_if(transparency == BaseMaterial3D::TRANSPARENCY_ALPHA_HASH, "	ALPHA_HASH_SCALE = alpha_hash_scale;\n");
	_add_if(transparency == BaseMaterial3D::TRANSPARENCY_ALPHA_SCISSOR, "	ALPHA_SCISSOR_THRESHOLD = alpha_scissor_threshold;\n");
	if (material.get_alpha_antialiasing() != BaseMaterial3D::ALPHA_ANTIALIASING_OFF && _is_cut_out()) {
		code += "	ALPHA_ANTIALIASING_EDGE = alpha_antialiasing_edge;\n";
		code += "	ALPHA_TEXTURE_COORDINATE = UV * vec2(albedo_texture_size);\n";
	}
}

// Draws what is behind the surface itself, so the surface is then opaque.
void BaseMaterialShaderWriter::_write_refraction() {
	code += _has_feature(BaseMaterial3D::FEATURE_NORMAL_MAPPING) ? REFRACTION_NORMAL_MAPPED : REFRACTION_FLAT;
	_add_read("	vec2 ref_ofs = SCREEN_UV - ref_normal.xy * dot(", "texture_refraction", ", refraction_texture_channel) * refraction;\n");
	code += REFRACTION_COMPOSE;
}

void BaseMaterialShaderWriter::_write_proximity_fade() {
	if (!material.is_proximity_fade_enabled()) {
		return;
	}
	// The fade runs the other way with inverted depth, or nothing would show.
	code += vformat(PROXIMITY_FADE, material.get_depth_test() == BaseMaterial3D::DEPTH_TEST_INVERTED ? "-" : "+");
}

// Fades by distance to the camera rather than depth, so turning the camera does
// not change the fade.
void BaseMaterialShaderWriter::_write_distance_fade() {
	const BaseMaterial3D::DistanceFadeMode mode = material.get_distance_fade();
	const bool per_object = mode == BaseMaterial3D::DISTANCE_FADE_OBJECT_DITHER;
	if (per_object || mode == BaseMaterial3D::DISTANCE_FADE_PIXEL_DITHER) {
		code += "\n	{";
		code += per_object ? FADE_BY_OBJECT : FADE_BY_PIXEL;
		code += FADE_DITHER;
	} else if (mode != BaseMaterial3D::DISTANCE_FADE_DISABLED) {
		code += FADE_ALPHA;
	}
}

void BaseMaterialShaderWriter::_write_ambient_occlusion() {
	if (!_has_feature(BaseMaterial3D::FEATURE_AMBIENT_OCCLUSION)) {
		return;
	}
	code += OCCLUSION_COMMENT;
	if (orm) {
		code += "	AO = orm_tex.r;\n";
	} else {
		_add_read("	AO = dot(", "texture_ambient_occlusion", ", ao_texture_channel);\n", _has_flag(BaseMaterial3D::FLAG_AO_ON_UV2));
	}
	code += "	AO_LIGHT_AFFECT = ao_light_affect;\n";
}

void BaseMaterialShaderWriter::_write_detail() {
	if (!_has_feature(BaseMaterial3D::FEATURE_DETAIL)) {
		return;
	}
	const bool uv2 = material.get_detail_uv() == BaseMaterial3D::DETAIL_UV_2;
	code += DETAIL_COMMENT;
	_add_read("	vec4 detail_tex = ", "texture_detail_albedo", ";\n", uv2);
	_add_read("	vec4 detail_norm_tex = ", "texture_detail_normal", ";\n", uv2);
	_add_read("	vec4 detail_mask_tex = ", "texture_detail_mask", ";\n");
	const int blend = material.get_detail_blend_mode();
	if (blend >= 0 && blend < int(std_size(DETAIL_BLENDS))) {
		code += vformat("\n	// Detail Blend Mode: %s\n	vec3 detail = %s;\n", DETAIL_BLENDS[blend].name, DETAIL_BLENDS[blend].color);
	}
	code += DETAIL_APPLY;
}

// Tells texture streaming which mip levels triplanar mapping reads.
void BaseMaterialShaderWriter::_write_streaming_feedback() {
#ifdef MODULE_TEXTURE_STREAMING_ENABLED
	if (uv1_triplanar && GET_PROJECT_SETTING_CACHED(bool, "rendering/textures/streaming/enabled")) {
		code += STREAMING_FEEDBACK;
	}
#endif
}
