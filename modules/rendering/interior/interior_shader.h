/**************************************************************************/
/*  interior_shader.h                                                     */

#pragma once

// The shader of InteriorMaterial3D. Each window is a box, and the sight line is
// traced into it, so a flat face shows rooms with depth for no extra geometry.
namespace InteriorShader {

constexpr const char *CODE = R"GLSL(
shader_type spatial;

uniform vec2 rooms = vec2(4.0, 3.0);
uniform float room_depth = 3.0;
uniform vec4 wall_color : source_color = vec4(0.72, 0.68, 0.6, 1.0);
uniform vec4 floor_color : source_color = vec4(0.35, 0.25, 0.18, 1.0);
uniform vec4 ceiling_color : source_color = vec4(0.85, 0.84, 0.8, 1.0);
uniform vec4 frame_color : source_color = vec4(0.12, 0.12, 0.13, 1.0);
uniform float frame_width = 0.05;
uniform vec4 light_color : source_color = vec4(1.0, 0.82, 0.55, 1.0);
uniform float light_energy = 1.5;
uniform float lit_share = 0.35;
uniform float unlit_energy = 0.15;
uniform sampler2D back_texture : source_color, hint_default_white, filter_linear_mipmap;

// The same room gives the same number every frame, on every GPU.
float room_number(vec2 room) {
	uvec2 cell = uvec2(ivec2(room)) + uvec2(17u, 31u);
	uint mixed = ((cell.x * 2654435761u) ^ (cell.y * 2246822519u)) * 2654435761u;
	return float(mixed >> 8u) / 16777216.0;
}

void fragment() {
	vec2 grid = UV * rooms;
	vec2 at = fract(grid);

	// The meters along U and V come from how UV changes across the screen, so
	// no tangents are needed and a scaled face keeps the same room depth.
	vec2 uv_x = dFdx(UV);
	vec2 uv_y = dFdy(UV);
	vec3 position_x = dFdx(VERTEX);
	vec3 position_y = dFdy(VERTEX);
	float area = uv_x.x * uv_y.y - uv_y.x * uv_x.y;
	area = area == 0.0 ? 1.0 : area;
	vec3 along_u = (position_x * uv_y.y - position_y * uv_x.y) / area;
	vec3 along_v = (position_y * uv_x.x - position_x * uv_y.x) / area;

	// An orthogonal camera looks one way everywhere, which VIEW does not say.
	vec3 toward_camera = PROJECTION_MATRIX[3][3] == 1.0 ? vec3(0.0, 0.0, 1.0) : VIEW;

	// The sight line in room units: one across, one down and one deep.
	vec3 ray = vec3(
			-dot(toward_camera, along_u) / max(dot(along_u, along_u), 1e-8) * rooms.x,
			-dot(toward_camera, along_v) / max(dot(along_v, along_v), 1e-8) * rooms.y,
			max(dot(toward_camera, NORMAL), 1e-4) / room_depth);
	ray = mix(ray, vec3(1e-6), lessThan(abs(ray), vec3(1e-6)));
	vec3 start = vec3(at, 0.0);
	vec3 reach = (step(vec3(0.0), ray) - start) / ray;
	float travelled = min(reach.x, min(reach.y, reach.z));
	vec3 hit = start + ray * travelled;

	vec3 surface = wall_color.rgb;
	float strength = 1.0;
	if (reach.z <= travelled) {
		surface *= textureGrad(back_texture, hit.xy, dFdx(grid), dFdy(grid)).rgb;
	} else if (reach.y <= travelled) {
		// V runs down the face.
		surface = ray.y > 0.0 ? floor_color.rgb : ceiling_color.rgb;
	} else {
		strength = 0.75;
	}
	// Less daylight reaches the back of a room.
	strength *= 1.0 - 0.45 * hit.z;

	bool lit = room_number(floor(grid)) < lit_share;
	strength *= lit ? light_energy : unlit_energy;
	// The Compatibility renderer reads EMISSION as sRGB, which would curve the
	// strength a second time and turn unlit rooms black.
	if (OUTPUT_IS_SRGB) {
		strength = pow(strength, 1.0 / 2.2);
	}
	vec3 glow = surface * (lit ? light_color.rgb : vec3(1.0)) * strength;

	vec2 edge = min(at, 1.0 - at);
	vec2 soft = max(fwidth(grid), vec2(1e-5));
	vec2 open = smoothstep(vec2(frame_width) - soft, vec2(frame_width), edge);
	float glass = open.x * open.y;

	// Black glass adds no diffuse light and still reflects the sky.
	ALBEDO = frame_color.rgb * (1.0 - glass);
	ROUGHNESS = mix(0.8, 0.05, glass);
	EMISSION = glow * glass;
}
)GLSL";

} //namespace InteriorShader
