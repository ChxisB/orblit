/**************************************************************************/
/*  sky_cloud_front.cpp                                                   */
/**************************************************************************/

#include "sky_cloud_front.h"

#include "sky_shader.h"

#include "core/os/os.h"
#include "scene/resources/shader.h"
#include "scene/resources/spatial/primitive_meshes.h"

namespace {

// The test is inverted against the sky's rule, so open sky fails it and keeps
// the cloud the sky pass drew. It reads the depth as it is now, so water with
// nothing under it passes.
constexpr const char *SHADER_HEAD = "shader_type spatial;\n"
									"render_mode unshaded, blend_premul_alpha, depth_test_inverted, cull_disabled, fog_disabled;\n";

constexpr const char *SHADER_BODY = R"GLSL(
uniform sampler2D depth_texture : hint_depth_texture, repeat_disable, filter_nearest;
uniform float fade = 1.0;
uniform float brightness = 1.0;

// The meters between samples on a short walk to something near.
const float FRONT_STRIDE = 40.0;

// The depth of the far plane. The OpenGL renderer keeps depth from -1 to 1.
#ifdef SRGB_COLORS
const float FAR_DEPTH = -1.0;
#else
const float FAR_DEPTH = 0.0;
#endif

void vertex() {
	POSITION = vec4(VERTEX.xy, FAR_DEPTH, 1.0);
}

// The cloud between the camera and what is in a pixel, premultiplied.
vec4 front_clouds(vec3 from, vec3 dir, vec2 pixel, float reach) {
	CloudRay ray = cloud_ray(dir, pixel, false);
	ray.from = from;
	ray.reach = reach;
	vec2 span = cloud_span(ray.from, ray.dir);
	int needed = int(ceil((min(span.y, reach) - span.x) / FRONT_STRIDE));
	// A walk this short is fine enough in even steps.
	if (needed < ray.steps * ray.refine) {
		ray.steps = max(needed, 1);
		ray.refine = 1;
	}
	vec4 clouds = cloud_layers(ray, cloud_light(ray.from));
	// The glow a strike gives the overcast, as far as cloud is here to take it.
	clouds.rgb += flash_light(dir, overcast) * clouds.a;
	return clouds * vec4(vec3(brightness * fade), fade);
}

void fragment() {
	vec2 screen = SCREEN_UV * 2.0 - 1.0;
	// The near plane is at a depth of 1.
	vec4 near = INV_PROJECTION_MATRIX * vec4(screen, 1.0, 1.0);
	vec3 dir = normalize(mat3(INV_VIEW_MATRIX) * (near.xyz / near.w));
	// The depth from before anything see-through. Water over nothing reads as open.
	float depth = textureLod(depth_texture, SCREEN_UV, 0.0).x;
	float reach = CLOUD_OPEN;
	if (depth > 0.0) {
		vec4 solid = INV_PROJECTION_MATRIX * vec4(screen, depth * (1.0 - FAR_DEPTH) + FAR_DEPTH, 1.0);
		reach = length(solid.xyz / solid.w);
	}
	vec4 clouds = front_clouds(CAMERA_POSITION_WORLD, dir, FRAGCOORD.xy, reach);
#ifdef SRGB_COLORS
	// The OpenGL renderer blends in sRGB, so it takes the color and the opacity apart.
	ALBEDO = linear_to_output(clouds.rgb / max(clouds.a, 0.001));
	PREMUL_ALPHA_FACTOR = clouds.a;
#else
	ALBEDO = clouds.rgb;
#endif
	ALPHA = clouds.a;
}
)GLSL";

// The defines match the sky shader's, so both take the same number of samples.
String make_code() {
	const bool opengl = OS::get_singleton()->get_current_rendering_method() == "gl_compatibility";
	const String defines = opengl ? "#define SRGB_COLORS\n" : "#define HALF_RES_CLOUDS\n";
	return String(SHADER_HEAD) + defines + SkyShader::get_cloud_code() + String::utf8(SHADER_BODY);
}

} // namespace

real_t SkyCloudFront::get_fade(real_t in_eye_height, real_t in_cloud_base) {
	// A low cloud base leaves less room under it, so the ground stays clear.
	const real_t depth = MIN(FADE_DEPTH, in_cloud_base * 0.5);
	return Math::smoothstep(in_cloud_base - depth, in_cloud_base, in_eye_height);
}

void SkyCloudFront::set_view(real_t in_fade, real_t in_brightness) {
	set_visible(in_fade > 0.0);
	if (in_fade > 0.0) {
		material->set_shader_parameter("fade", in_fade);
		material->set_shader_parameter("brightness", in_brightness);
	}
}

SkyCloudFront::SkyCloudFront() {
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(make_code());
	material.instantiate();
	material->set_shader(shader);
	material->set_render_priority(RENDER_PRIORITY);

	Ref<QuadMesh> quad;
	quad.instantiate();
	// The shader takes these as screen positions, from -1 to 1.
	quad->set_size(Size2(2, 2));
	quad->set_material(material);
	set_mesh(quad);
	set_cast_shadows_setting(SHADOW_CASTING_SETTING_OFF);
	set_gi_mode(GI_MODE_DISABLED);
	// The quad covers the screen wherever the camera is, so it must not be culled.
	set_custom_aabb(AABB(Vector3(-1e5, -1e5, -1e5), Vector3(2e5, 2e5, 2e5)));
	set_ignore_occlusion_culling(true);
}
