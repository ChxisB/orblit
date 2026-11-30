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
