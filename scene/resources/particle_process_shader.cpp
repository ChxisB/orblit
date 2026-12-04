/**************************************************************************/
/*  particle_process_shader.cpp                                           */

#include "particle_process_shader.h"

#include "core/version.h"
#include "systems/rendering/rendering_system.h"

// The GPU code is kept as the shader reads it. Each block is one piece of the
// program, and the writer only decides which pieces a material needs.
namespace {

constexpr const char *SHADER_TYPE = R"(shader_type particles;
render_mode disable_velocity;
)";
constexpr const char *MOTION_UNIFORMS = R"(uniform vec3 direction;
uniform float spread;
uniform float flatness;
uniform float inherit_emitter_velocity_ratio = 0.0;
uniform float initial_linear_velocity_min;
uniform float initial_linear_velocity_max;
uniform float directional_velocity_min;
uniform float directional_velocity_max;
uniform float angular_velocity_min;
uniform float angular_velocity_max;
uniform float orbit_velocity_min;
uniform float orbit_velocity_max;
uniform float radial_velocity_min;
uniform float radial_velocity_max;
uniform float linear_accel_min;
uniform float linear_accel_max;
uniform float radial_accel_min;
uniform float radial_accel_max;
uniform float tangent_accel_min;
uniform float tangent_accel_max;
uniform float damping_min;
uniform float damping_max;
uniform float initial_angle_min;
uniform float initial_angle_max;
)";
constexpr const char *SCALE_3D_UNIFORMS = R"(uniform vec3 scale_3d_min;
uniform vec3 scale_3d_max;
)";
constexpr const char *SCALE_UNIFORMS = R"(uniform float scale_min;
uniform float scale_max;
)";
constexpr const char *ROTATION_3D_UNIFORMS = R"(uniform vec3 rotation_3d_min;
uniform vec3 rotation_3d_max;
)";
constexpr const char *LOOK_AND_SHAPE_UNIFORMS = R"(uniform float hue_variation_min;
uniform float hue_variation_max;
uniform float anim_speed_min;
uniform float anim_speed_max;
uniform float anim_offset_min;
uniform float anim_offset_max;
uniform float lifetime_randomness;
uniform vec3 emission_shape_offset = vec3(0.0);
uniform vec3 emission_shape_scale = vec3(1.0);
uniform vec3 velocity_pivot = vec3(0.0);
)";
constexpr const char *ROTATION_VELOCITY_UNIFORMS = R"(uniform vec3 rotation_velocity_3d_min = vec3(0.0);
uniform vec3 rotation_velocity_3d_max = vec3(0.0);
)";
constexpr const char *SCALE_OVER_VELOCITY_UNIFORMS = R"(uniform float scale_over_velocity_min = 0.0;
uniform float scale_over_velocity_max = 5.0;
)";
constexpr const char *POINT_CLOUD_UNIFORMS = R"(uniform sampler2D emission_texture_points : hint_default_black;
uniform int emission_texture_point_count;
)";
constexpr const char *RING_UNIFORMS = R"(uniform vec3 emission_ring_axis;
uniform float emission_ring_height;
uniform float emission_ring_radius;
uniform float emission_ring_inner_radius;
uniform float emission_ring_cone_angle;
)";
constexpr const char *COLOR_AND_GRAVITY_UNIFORMS = R"(uniform vec4 color_value : source_color;
uniform vec3 gravity;
)";
constexpr const char *COLLISION_UNIFORMS = R"(uniform float collision_friction;
uniform float collision_bounce;
)";
constexpr const char *TURBULENCE_UNIFORMS = R"(uniform float turbulence_noise_strength;
uniform float turbulence_noise_scale;
uniform float turbulence_influence_min;
uniform float turbulence_influence_max;
uniform float turbulence_initial_displacement_min;
uniform float turbulence_initial_displacement_max;
uniform float turbulence_noise_speed_random;
uniform vec3 turbulence_noise_speed = vec3(1.0, 1.0, 1.0);
)";
constexpr const char *NOISE_FUNCTIONS = R"(// Functions for 3D noise / turbulence.
vec4 grad(vec4 p) {
	p = fract(vec4(
			dot(p, vec4(0.143081, 0.001724, 0.280166, 0.262771)),
			dot(p, vec4(0.645401, -0.047791, -0.146698, 0.595016)),
			dot(p, vec4(-0.499665, -0.095734, 0.425674, -0.207367)),
			dot(p, vec4(-0.013596, -0.848588, 0.423736, 0.17044))));
	return fract((p.xyzw * p.yzwx) * 2365.952041) * 2.0 - 1.0;
}

float noise(vec4 coord) {
	// Domain rotation to improve the look of XYZ slices + animation patterns.
	coord = vec4(
			coord.xyz + dot(coord, vec4(vec3(-0.1666667), -0.5)),
			dot(coord, vec4(0.5)));

	vec4 base = floor(coord), delta = coord - base;

	vec4 grad_0000 = grad(base + vec4(0.0, 0.0, 0.0, 0.0)), grad_1000 = grad(base + vec4(1.0, 0.0, 0.0, 0.0));
	vec4 grad_0100 = grad(base + vec4(0.0, 1.0, 0.0, 0.0)), grad_1100 = grad(base + vec4(1.0, 1.0, 0.0, 0.0));
	vec4 grad_0010 = grad(base + vec4(0.0, 0.0, 1.0, 0.0)), grad_1010 = grad(base + vec4(1.0, 0.0, 1.0, 0.0));
	vec4 grad_0110 = grad(base + vec4(0.0, 1.0, 1.0, 0.0)), grad_1110 = grad(base + vec4(1.0, 1.0, 1.0, 0.0));
	vec4 grad_0001 = grad(base + vec4(0.0, 0.0, 0.0, 1.0)), grad_1001 = grad(base + vec4(1.0, 0.0, 0.0, 1.0));
	vec4 grad_0101 = grad(base + vec4(0.0, 1.0, 0.0, 1.0)), grad_1101 = grad(base + vec4(1.0, 1.0, 0.0, 1.0));
	vec4 grad_0011 = grad(base + vec4(0.0, 0.0, 1.0, 1.0)), grad_1011 = grad(base + vec4(1.0, 0.0, 1.0, 1.0));
	vec4 grad_0111 = grad(base + vec4(0.0, 1.0, 1.0, 1.0)), grad_1111 = grad(base + vec4(1.0, 1.0, 1.0, 1.0));

	vec4 result_0123 = vec4(
			dot(delta - vec4(0.0, 0.0, 0.0, 0.0), grad_0000), dot(delta - vec4(1.0, 0.0, 0.0, 0.0), grad_1000),
			dot(delta - vec4(0.0, 1.0, 0.0, 0.0), grad_0100), dot(delta - vec4(1.0, 1.0, 0.0, 0.0), grad_1100));
	vec4 result_4567 = vec4(
			dot(delta - vec4(0.0, 0.0, 1.0, 0.0), grad_0010), dot(delta - vec4(1.0, 0.0, 1.0, 0.0), grad_1010),
			dot(delta - vec4(0.0, 1.0, 1.0, 0.0), grad_0110), dot(delta - vec4(1.0, 1.0, 1.0, 0.0), grad_1110));
	vec4 result_89AB = vec4(
			dot(delta - vec4(0.0, 0.0, 0.0, 1.0), grad_0001), dot(delta - vec4(1.0, 0.0, 0.0, 1.0), grad_1001),
			dot(delta - vec4(0.0, 1.0, 0.0, 1.0), grad_0101), dot(delta - vec4(1.0, 1.0, 0.0, 1.0), grad_1101));
	vec4 result_CDEF = vec4(
			dot(delta - vec4(0.0, 0.0, 1.0, 1.0), grad_0011), dot(delta - vec4(1.0, 0.0, 1.0, 1.0), grad_1011),
			dot(delta - vec4(0.0, 1.0, 1.0, 1.0), grad_0111), dot(delta - vec4(1.0, 1.0, 1.0, 1.0), grad_1111));

	vec4 fade = delta * delta * delta * (10.0 + delta * (-15.0 + delta * 6.0));
	vec4 result_W0 = mix(result_0123, result_89AB, fade.w), result_W1 = mix(result_4567, result_CDEF, fade.w);
	vec4 result_WZ = mix(result_W0, result_W1, fade.z);
	vec2 result_WZY = mix(result_WZ.xy, result_WZ.zw, fade.y);
	return mix(result_WZY.x, result_WZY.y, fade.x);
}

// Curl 3D and three-noise function with friendly permission by Isaac Cohen.
// Modified to accept 4D noise.
vec3 noise_3x(vec4 p) {
	float s = noise(p);
	float s1 = noise(p + vec4(vec3(0.0), 1.7320508 * 2048.333333));
	float s2 = noise(p - vec4(vec3(0.0), 1.7320508 * 2048.333333));
	vec3 c = vec3(s, s1, s2);
	return c;
}

vec3 curl_3d(vec4 p, float c) {
	float epsilon = 0.001 + c;
	vec4 dx = vec4(epsilon, 0.0, 0.0, 0.0);
	vec4 dy = vec4(0.0, epsilon, 0.0, 0.0);
	vec4 dz = vec4(0.0, 0.0, epsilon, 0.0);
	vec3 x0 = noise_3x(p - dx).xyz;
	vec3 x1 = noise_3x(p + dx).xyz;
	vec3 y0 = noise_3x(p - dy).xyz;
	vec3 y1 = noise_3x(p + dy).xyz;
	vec3 z0 = noise_3x(p - dz).xyz;
	vec3 z1 = noise_3x(p + dz).xyz;
	float x = (y1.z - y0.z) - (z1.y - z0.y);
	float y = (z1.x - z0.x) - (x1.z - x0.z);
	float z = (x1.y - x0.y) - (y1.x - y0.x);
	return normalize(vec3(x, y, z));
}

vec3 get_noise_direction(vec3 pos) {
	float adj_contrast = max((turbulence_noise_strength - 1.0), 0.0) * 70.0;
	vec4 noise_time = TIME * vec4(turbulence_noise_speed, turbulence_noise_speed_random);
	vec4 noise_pos = vec4(pos * turbulence_noise_scale, 0.0);
	vec3 noise_direction = curl_3d(noise_pos + noise_time, adj_contrast);
	noise_direction = mix(0.9 * noise_direction, noise_direction, turbulence_noise_strength - 9.0);
	return noise_direction;
}

)";
constexpr const char *MATH_AND_RANDOM_FUNCTIONS = R"(vec3 normalize_or_else(vec3 _in, const vec3 _else) {
	if (_in == vec3(0.0)) {
		return _else;
	}
	return normalize(_in);
}

vec4 rotate_hue(vec4 current_color, float hue_rot_angle) {
	float hue_rot_c = cos(hue_rot_angle);
	float hue_rot_s = sin(hue_rot_angle);
	mat4 hue_rot_mat =
			mat4(vec4(0.299, 0.587, 0.114, 0.0),
					vec4(0.299, 0.587, 0.114, 0.0),
					vec4(0.299, 0.587, 0.114, 0.0),
					vec4(0.000, 0.000, 0.000, 1.0)) +
			mat4(vec4(0.701, -0.587, -0.114, 0.0),
					vec4(-0.299, 0.413, -0.114, 0.0),
					vec4(-0.300, -0.588, 0.886, 0.0),
					vec4(0.000, 0.000, 0.000, 0.0)) *
					hue_rot_c +
			mat4(vec4(0.168, 0.330, -0.497, 0.0),
					vec4(-0.328, 0.035, 0.292, 0.0),
					vec4(1.250, -1.050, -0.203, 0.0),
					vec4(0.000, 0.000, 0.000, 0.0)) *
					hue_rot_s;
	return hue_rot_mat * current_color;
}

float rand_from_seed(inout uint seed) {
	int k;
	int s = int(seed);
	if (s == 0) {
		s = 305420679;
	}
	k = s / 127773;
	s = 16807 * (s - k * 127773) - 2836 * k;
	if (s < 0) {
		s += 2147483647;
	}
	seed = uint(s);
	return float(seed % uint(65536)) / 65535.0;
}

float rand_from_seed_m1_p1(inout uint seed) {
	return rand_from_seed(seed) * 2.0 - 1.0;
}

uint hash(uint x) {
	x = ((x >> uint(16)) ^ x) * uint(73244475);
	x = ((x >> uint(16)) ^ x) * uint(73244475);
	x = (x >> uint(16)) ^ x;
	return x;
}

)";
constexpr const char *DISPLAY_STRUCT = R"(struct DisplayParameters {
	vec3 scale;
	float hue_rotation;
	float animation_speed;
	float animation_offset;
	float lifetime;
	vec4 color;
	float emission_texture_position;
};

)";
constexpr const char *DYNAMICS_STRUCT_FIELDS = R"(struct DynamicsParameters {
	float angle;
	float angular_velocity;
	float initial_velocity_multiplier;
	float directional_velocity;
	float radial_velocity;
	float orbit_velocity;
)";
constexpr const char *PHYSICAL_STRUCT = R"(struct PhysicalParameters {
	float linear_accel;
	float radial_accel;
	float tangent_accel;
	float damping;
};

void calculate_initial_physical_params(inout PhysicalParameters params, inout uint alt_seed) {
	params.linear_accel = mix(linear_accel_min, linear_accel_max, rand_from_seed(alt_seed));
	params.radial_accel = mix(radial_accel_min, radial_accel_max, rand_from_seed(alt_seed));
	params.tangent_accel = mix(tangent_accel_min, tangent_accel_max, rand_from_seed(alt_seed));
	params.damping = mix(damping_min, damping_max, rand_from_seed(alt_seed));
}

)";
constexpr const char *INITIAL_DYNAMICS = R"(void calculate_initial_dynamics_params(inout DynamicsParameters params, inout uint alt_seed) {
	// -------------------- DO NOT REORDER OPERATIONS, IT BREAKS VISUAL COMPATIBILITY
	// -------------------- ADD NEW OPERATIONS AT THE BOTTOM
	params.angle = mix(initial_angle_min, initial_angle_max, rand_from_seed(alt_seed));
	params.angular_velocity = mix(angular_velocity_min, angular_velocity_max, rand_from_seed(alt_seed));
	params.initial_velocity_multiplier = mix(initial_linear_velocity_min, initial_linear_velocity_max, rand_from_seed(alt_seed));
	params.directional_velocity = mix(directional_velocity_min, directional_velocity_max, rand_from_seed(alt_seed));
	params.radial_velocity = mix(radial_velocity_min, radial_velocity_max, rand_from_seed(alt_seed));
	params.orbit_velocity = mix(orbit_velocity_min, orbit_velocity_max, rand_from_seed(alt_seed));
)";
constexpr const char *INITIAL_TURBULENCE_INFLUENCE = "	params.turb_influence = mix(turbulence_influence_min, turbulence_influence_max, rand_from_seed(alt_seed));\n";
constexpr const char *INITIAL_ROTATION_3D = R"(	params.rotation_3d.x = mix(rotation_3d_min.x, rotation_3d_max.x, rand_from_seed(alt_seed));
	params.rotation_3d.y = mix(rotation_3d_min.y, rotation_3d_max.y, rand_from_seed(alt_seed));
	params.rotation_3d.z = mix(rotation_3d_min.z, rotation_3d_max.z, rand_from_seed(alt_seed));
	params.rotation_3d *= 3.14159 / 180.0;
)";
constexpr const char *INITIAL_ROTATION_VELOCITY = R"(	params.rotation_velocity_3d.x = mix(rotation_velocity_3d_min.x, rotation_velocity_3d_max.x, rand_from_seed(alt_seed));
	params.rotation_velocity_3d.y = mix(rotation_velocity_3d_min.y, rotation_velocity_3d_max.y, rand_from_seed(alt_seed));
	params.rotation_velocity_3d.z = mix(rotation_velocity_3d_min.z, rotation_velocity_3d_max.z, rand_from_seed(alt_seed));
	params.rotation_velocity_3d *= 3.14159 / 180.0;
)";
constexpr const char *INITIAL_DISPLAY_HEAD = R"(void calculate_initial_display_params(inout DisplayParameters params, inout uint alt_seed, vec4 color_multiplier) {
	// -------------------- DO NOT REORDER OPERATIONS, IT BREAKS VISUAL COMPATIBILITY
	// -------------------- ADD NEW OPERATIONS AT THE BOTTOM
	float pi = 3.14159;
)";
constexpr const char *INITIAL_SCALE_3D = "	params.scale = mix(scale_3d_min, scale_3d_max, rand_from_seed(alt_seed));\n";
constexpr const char *INITIAL_SCALE = "	params.scale = vec3(mix(scale_min, scale_max, rand_from_seed(alt_seed)));\n";
constexpr const char *INITIAL_DISPLAY_BODY = R"(	params.scale = sign(params.scale) * max(abs(params.scale), 0.001);
	params.hue_rotation = pi * 2.0 * mix(hue_variation_min, hue_variation_max, rand_from_seed(alt_seed));
	params.animation_speed = mix(anim_speed_min, anim_speed_max, rand_from_seed(alt_seed));
	params.animation_offset = mix(anim_offset_min, anim_offset_max, rand_from_seed(alt_seed));
	params.lifetime = (1.0 - lifetime_randomness * rand_from_seed(alt_seed));
	params.color = color_value * color_multiplier;
)";
constexpr const char *INITIAL_COLOR_RAMP = "	params.color *= texture(color_initial_ramp, vec2(rand_from_seed(alt_seed)));\n";
constexpr const char *EMISSION_POINT_PICK = "	params.emission_texture_position = rand_from_seed(alt_seed);\n";
constexpr const char *TINT_FROM_EMISSION_POINT = R"(	int point = min(emission_texture_point_count - 1, int(params.emission_texture_position * float(emission_texture_point_count)));
	ivec2 emission_tex_size = textureSize(emission_texture_points, 0);
	ivec2 emission_tex_ofs = ivec2(point % emission_tex_size.x, point / emission_tex_size.x);
	params.color *= texelFetch(emission_texture_color, emission_tex_ofs, 0);
)";
constexpr const char *DISPLAY_OVER_LIFETIME_HEAD = R"(void process_display_param(inout DisplayParameters parameters, float lifetime) {
	// Compile-time add textures.
)";
constexpr const char *SCALE_OVER_LIFE = "	parameters.scale *= texture(scale_curve, vec2(lifetime)).rgb;\n";
constexpr const char *HUE_OVER_LIFE = "	parameters.hue_rotation *= texture(hue_rot_curve, vec2(lifetime)).r;\n";
constexpr const char *ANIMATION_OFFSET_OVER_LIFE = "	parameters.animation_offset += texture(animation_offset_curve, vec2(lifetime)).r;\n";
constexpr const char *ANIMATION_SPEED_OVER_LIFE = "	parameters.animation_speed *= texture(animation_speed_curve, vec2(lifetime)).r;\n";
constexpr const char *COLOR_OVER_LIFE = "	parameters.color *= texture(color_ramp, vec2(lifetime));\n";
constexpr const char *ALPHA_OVER_LIFE = "	parameters.color.a *= texture(alpha_curve, vec2(lifetime)).r;\n";
constexpr const char *APPLY_HUE = "	parameters.color = rotate_hue(parameters.color, parameters.hue_rotation);\n";
constexpr const char *EMISSION_OVER_LIFE = "	parameters.color.rgb *= 1.0 + texture(emission_curve, vec2(lifetime)).r;\n";
constexpr const char *POSITION_HEAD = R"(vec3 calculate_initial_position(inout DisplayParameters params, inout uint alt_seed) {
	float pi = 3.14159;
	vec3 pos = vec3(0.0);
	{ // Emission shape.
)";
constexpr const char *POSITION_AT_ORIGIN = "	 	pos = vec3(0.0);\n";
constexpr const char *POSITION_IN_SPHERE = R"(		float s = rand_from_seed(alt_seed) * 2.0 - 1.0;
		float t = rand_from_seed(alt_seed) * 2.0 * pi;
		float p = rand_from_seed(alt_seed);
		float radius = emission_sphere_radius * sqrt(1.0 - s * s);
		pos = mix(vec3(0.0, 0.0, 0.0), vec3(radius * cos(t), radius * sin(t), emission_sphere_radius * s), p);
)";
constexpr const char *POSITION_ON_SPHERE = R"(		float s = rand_from_seed(alt_seed) * 2.0 - 1.0;
		float t = rand_from_seed(alt_seed) * 2.0 * pi;
		float radius = emission_sphere_radius * sqrt(1.0 - s * s);
		pos = vec3(radius * cos(t), radius * sin(t), emission_sphere_radius * s);
)";
constexpr const char *POSITION_IN_BOX = "		pos = vec3(rand_from_seed(alt_seed) * 2.0 - 1.0, rand_from_seed(alt_seed) * 2.0 - 1.0, rand_from_seed(alt_seed) * 2.0 - 1.0) * emission_box_extents;\n";
constexpr const char *POSITION_FROM_POINTS = R"(		int point = min(emission_texture_point_count - 1, int(params.emission_texture_position * float(emission_texture_point_count)));
		ivec2 emission_tex_size = textureSize(emission_texture_points, 0);
		ivec2 emission_tex_ofs = ivec2(point % emission_tex_size.x, point / emission_tex_size.x);
		pos = texelFetch(emission_texture_points, emission_tex_ofs, 0).xyz;
)";
constexpr const char *POSITION_IN_RING = R"(		float radius_clamped = max(0.001, emission_ring_radius);
		float top_radius = max(radius_clamped - tan(radians(90.0 - emission_ring_cone_angle)) * emission_ring_height, 0.0);
		float y_pos = rand_from_seed(alt_seed);
		float skew = max(min(radius_clamped, top_radius) / max(radius_clamped, top_radius), 0.5);
		y_pos = radius_clamped < top_radius ? pow(y_pos, skew) : 1.0 - pow(y_pos, skew);
		float ring_spawn_angle = rand_from_seed(alt_seed) * 2.0 * pi;
		float ring_random_radius = sqrt(rand_from_seed(alt_seed) * (radius_clamped * radius_clamped - emission_ring_inner_radius * emission_ring_inner_radius) + emission_ring_inner_radius * emission_ring_inner_radius);
		ring_random_radius = mix(ring_random_radius, ring_random_radius * (top_radius / radius_clamped), y_pos);
		vec3 axis = emission_ring_axis == vec3(0.0) ? vec3(0.0, 0.0, 1.0) : normalize(emission_ring_axis);
		vec3 ortho_axis = vec3(0.0);
		if (abs(axis) == vec3(1.0, 0.0, 0.0)) {
			ortho_axis = cross(axis, vec3(0.0, 1.0, 0.0));
		} else {
 			ortho_axis = cross(axis, vec3(1.0, 0.0, 0.0));
		}
		ortho_axis = normalize(ortho_axis);
		float s = sin(ring_spawn_angle);
		float c = cos(ring_spawn_angle);
		float oc = 1.0 - c;
		ortho_axis = mat3(
			vec3(c + axis.x * axis.x * oc, axis.x * axis.y * oc - axis.z * s, axis.x * axis.z *oc + axis.y * s),
			vec3(axis.x * axis.y * oc + s * axis.z, c + axis.y * axis.y * oc, axis.y * axis.z * oc - axis.x * s),
			vec3(axis.z * axis.x * oc - axis.y * s, axis.z * axis.y * oc + axis.x * s, c + axis.z * axis.z * oc)
			) * ortho_axis;
		ortho_axis = normalize(ortho_axis);
		pos = ortho_axis * ring_random_radius + (y_pos * emission_ring_height - emission_ring_height / 2.0) * axis;
)";
constexpr const char *POSITION_TAIL = R"(	}
	return pos * emission_shape_scale + emission_shape_offset;
}

)";
constexpr const char *ORBIT_HEAD = R"(vec3 process_orbit_displacement(DynamicsParameters param, float lifetime, inout uint alt_seed, mat4 transform, mat4 emission_transform, float delta, float total_lifetime) {
	if (abs(param.orbit_velocity) < 0.01 || delta < 0.001) {
		return vec3(0.0);
	}
	vec3 displacement = vec3(0.0);
	float pi = 3.14159;
)";
constexpr const char *FLAT_ORBIT_SINGLE_CURVE = "	orbit_amount *= texture(orbit_velocity_curve, vec2(lifetime)).r;\n";
constexpr const char *FLAT_ORBIT_AXIS_CURVE = "	orbit_amount *= texture(orbit_velocity_curve, vec2(lifetime)).b;\n";
constexpr const char *FLAT_ORBIT_TURN = R"(	if (orbit_amount != 0.0) {
		vec3 pos = transform[3].xyz;
		vec3 org = emission_transform[3].xyz;
		vec3 diff = pos - org;
		float ang = orbit_amount * pi * 2.0 * delta;
		mat2 rot = mat2(vec2(cos(ang), -sin(ang)), vec2(sin(ang), cos(ang)));
		displacement.xy -= diff.xy;
		displacement.xy += rot * diff.xy;
	}
)";
constexpr const char *ORBIT_3D = R"(	vec3 orbit_velocities = vec3(param.orbit_velocity);
	orbit_velocities *= texture(orbit_velocity_curve, vec2(lifetime)).rgb;
	orbit_velocities *= pi * 2.0;
	orbit_velocities *= delta; // We wanna process those by the delta angle.

	// X axis.
	vec3 local_pos = (inverse(emission_transform) * transform[3]).xyz;
	local_pos -= velocity_pivot;
	local_pos.x = 0.0;
	mat3 x_rotation_mat = mat3(
		vec3(1.0, 0.0, 0.0),
		vec3(0.0, cos(orbit_velocities.x), sin(orbit_velocities.x)),
		vec3(0.0, -sin(orbit_velocities.x), cos(orbit_velocities.x))
	);
	vec3 new_pos = x_rotation_mat * local_pos;
	displacement = new_pos - local_pos;

	// Y axis.
	local_pos = (inverse(emission_transform) * transform[3]).xyz;
	local_pos -= velocity_pivot;
	local_pos.y = 0.0;
	mat3 y_rotation_mat = mat3(
		vec3(cos(orbit_velocities.y), 0.0, -sin(orbit_velocities.y)),
		vec3(0.0, 1.0, 0.0),
		vec3(sin(orbit_velocities.y), 0.0, cos(orbit_velocities.y))
	);
	new_pos = y_rotation_mat * local_pos;
	displacement += new_pos - local_pos;

	// Z axis.
	local_pos = (inverse(emission_transform) * transform[3]).xyz;
	local_pos -= velocity_pivot;
	local_pos.z = 0.0;
	mat3 z_rotation_mat = mat3(
		vec3(cos(orbit_velocities.z), sin(orbit_velocities.z), 0.0),
		vec3(-sin(orbit_velocities.z), cos(orbit_velocities.z), 0.0),
		vec3(0.0, 0.0, 1.0)
	);
	new_pos = z_rotation_mat * local_pos;
	displacement += new_pos - local_pos;

)";
constexpr const char *ORBIT_TAIL = R"(	return (emission_transform * vec4(displacement / delta, 0.0)).xyz;
}

)";
constexpr const char *SPREAD_HEAD = R"(vec3 get_random_direction_from_spread(inout uint alt_seed, float spread_angle) {
	float pi = 3.14159;
	float degree_to_rad = pi / 180.0;
	float spread_rad = spread_angle * degree_to_rad;
)";
constexpr const char *SPREAD_2D = R"(	float angle1_rad = rand_from_seed_m1_p1(alt_seed) * spread_rad;
	angle1_rad += direction.x != 0.0 ? atan(direction.y, direction.x) : sign(direction.y) * (pi / 2.0);
	vec3 spread_direction = vec3(cos(angle1_rad), sin(angle1_rad), 0.0);
	return spread_direction;
)";
constexpr const char *SPREAD_3D = R"(	float angle1_rad = rand_from_seed_m1_p1(alt_seed) * spread_rad;
	float angle2_rad = rand_from_seed_m1_p1(alt_seed) * spread_rad * (1.0 - flatness);
	vec3 direction_xz = vec3(sin(angle1_rad), 0.0, cos(angle1_rad));
	vec3 direction_yz = vec3(0.0, sin(angle2_rad), cos(angle2_rad));
	direction_yz.z = direction_yz.z / max(0.0001, sqrt(abs(direction_yz.z))); // Better uniform distribution.
	vec3 spread_direction = vec3(direction_xz.x * direction_yz.z, direction_yz.y, direction_xz.z * direction_yz.z);
	vec3 direction_nrm = length(direction) > 0.0 ? normalize(direction) : vec3(0.0, 0.0, 1.0);
	// Rotate spread to direction.
	vec3 binormal = cross(vec3(0.0, 1.0, 0.0), direction_nrm);
	if (length(binormal) < 0.0001) {
		// Direction is parallel to Y. Choose Z as the binormal.
		binormal = vec3(0.0, 0.0, 1.0);
	}
	binormal = normalize(binormal);
	vec3 normal = cross(binormal, direction_nrm);
	spread_direction = binormal * spread_direction.x + normal * spread_direction.y + direction_nrm * spread_direction.z;
	return normalize(spread_direction);
)";
constexpr const char *RADIAL_HEAD = R"(vec3 process_radial_displacement(DynamicsParameters param, float lifetime, inout uint alt_seed, mat4 transform, mat4 emission_transform, float delta) {
	vec3 radial_displacement = vec3(0.0);
	if (delta < 0.001) {
		return radial_displacement;
	}
	float radial_displacement_multiplier = 1.0;
)";
constexpr const char *RADIAL_OVER_LIFE = "	radial_displacement_multiplier = texture(radial_velocity_curve, vec2(lifetime)).r;\n";
constexpr const char *RADIAL_BODY = R"(	vec3 global_pivot = (emission_transform * vec4(velocity_pivot, 1.0)).xyz;
	if (length(transform[3].xyz - global_pivot) > 0.01) {
		radial_displacement = normalize(transform[3].xyz - global_pivot) * radial_displacement_multiplier * param.radial_velocity;
	} else {
		radial_displacement = get_random_direction_from_spread(alt_seed, 360.0) * param.radial_velocity;
	}
	if (radial_displacement_multiplier * param.radial_velocity < 0.0) {
		// Prevent inwards velocity to flicker once the point is reached.
		radial_displacement = normalize(radial_displacement) * min(abs(radial_displacement_multiplier * param.radial_velocity), length(transform[3].xyz - global_pivot) / delta);
	}
	return radial_displacement;
}

)";
constexpr const char *DIRECTIONAL_DISPLACEMENT = R"(vec3 process_directional_displacement(DynamicsParameters param, float lifetime_percent, mat4 transform, mat4 emission_transform) {
	vec3 displacement = texture(directional_velocity_curve, vec2(lifetime_percent)).xyz * param.directional_velocity;
	return displacement;
}

)";
constexpr const char *PHYSICS_OVER_LIFE_HEAD = "void process_physical_parameters(inout PhysicalParameters params, float lifetime_percent) {\n";
constexpr const char *LINEAR_ACCEL_OVER_LIFE = "	params.linear_accel *= texture(linear_accel_texture, vec2(lifetime_percent)).r;\n";
constexpr const char *RADIAL_ACCEL_OVER_LIFE = "	params.radial_accel *= texture(radial_accel_texture, vec2(lifetime_percent)).r;\n";
constexpr const char *TANGENT_ACCEL_OVER_LIFE = "	params.tangent_accel *= texture(tangent_accel_texture, vec2(lifetime_percent)).r;\n";
constexpr const char *DAMPING_OVER_LIFE = "	params.damping *= texture(damping_texture, vec2(lifetime_percent)).r;\n";
constexpr const char *START_HEAD = R"(void start() {
	uint base_number = NUMBER;
	uint alt_seed = hash(base_number + uint(1) + RANDOM_SEED);
	DisplayParameters params;
)";
constexpr const char *START_STORE_COLOR = R"(	USERDATA2 = COLOR;
	calculate_initial_display_params(params, alt_seed, USERDATA2);
)";
constexpr const char *START_WHITE_COLOR = "	calculate_initial_display_params(params, alt_seed, vec4(1.0));\n";
constexpr const char *START_SPAWN = R"(	// Reset alt seed?
	//alt_seed = hash(base_number + uint(1) + RANDOM_SEED);
	DynamicsParameters dynamic_params;
	calculate_initial_dynamics_params(dynamic_params, alt_seed);
	PhysicalParameters physics_params;
	calculate_initial_physical_params(physics_params, alt_seed);
	process_display_param(params, 0.0);
	if (rand_from_seed(alt_seed) > AMOUNT_RATIO) {
		ACTIVE = false;
	}

	if (RESTART_CUSTOM) {
		CUSTOM = vec4(0.0);
		CUSTOM.w = params.lifetime;
		CUSTOM.x = dynamic_params.angle;
		USERDATA1.w = 0.0;
	}
	COLOR = params.color;
	if (RESTART_ROT_SCALE) {
		TRANSFORM[0].xyz = vec3(1.0, 0.0, 0.0);
		TRANSFORM[1].xyz = vec3(0.0, 1.0, 0.0);
		TRANSFORM[2].xyz = vec3(0.0, 0.0, 1.0);
	}
	process_display_param(params, 0.0);

)";
constexpr const char *START_ROTATION_3D = R"(
	if (dot(dynamic_params.rotation_3d, dynamic_params.rotation_3d) > 0.0) {
		mat4 rx = mat4(
				vec4(1.0, 0.0, 0.0, 0.0),
				vec4(0.0, cos(dynamic_params.rotation_3d.x), sin(dynamic_params.rotation_3d.x), 0.0),
				vec4(0.0, -sin(dynamic_params.rotation_3d.x), cos(dynamic_params.rotation_3d.x), 0.0),
				vec4(0.0, 0.0, 0.0, 1.0)
			);
		mat4 ry = mat4(
				vec4(cos(dynamic_params.rotation_3d.y), 0.0, -sin(dynamic_params.rotation_3d.y), 0.0),
				vec4(0.0, 1.0, 0.0, 0.0),
				vec4(sin(dynamic_params.rotation_3d.y), 0.0, cos(dynamic_params.rotation_3d.y), 0.0),
				vec4(0.0, 0.0, 0.0, 1.0)
			);
		mat4 rz = mat4(
				vec4(cos(dynamic_params.rotation_3d.z), sin(dynamic_params.rotation_3d.z), 0.0, 0.0),
				vec4(-sin(dynamic_params.rotation_3d.z), cos(dynamic_params.rotation_3d.z), 0.0, 0.0),
				vec4(0.0, 0.0, 1.0, 0.0),
				vec4(0.0, 0.0, 0.0, 1.0)
			);
		TRANSFORM[3].xyz = vec3(0.);
		TRANSFORM = rz * ry * rx * TRANSFORM;
	}
)";
constexpr const char *START_POSITION_HEAD = R"(	if (RESTART_POSITION) {
		TRANSFORM[3].xyz = calculate_initial_position(params, alt_seed);
)";
constexpr const char *START_TURBULENCE = R"(		float initial_turbulence_displacement = mix(turbulence_initial_displacement_min, turbulence_initial_displacement_max, rand_from_seed(alt_seed));
		vec3 noise_direction = get_noise_direction(TRANSFORM[3].xyz);
		TRANSFORM[3].xyz += noise_direction * initial_turbulence_displacement;
)";
constexpr const char *START_POSITION_TAIL = R"(		TRANSFORM = EMISSION_TRANSFORM * TRANSFORM;
	}
	if (RESTART_VELOCITY) {
		// We use USERDATA to accumulate our velocities. That way, we can pass both animated velocities and accumulated velocities from
		// acceleration in VELOCITY, allowing for proper interpolation of animated velocities as well.
		USERDATA1.xyz = get_random_direction_from_spread(alt_seed, spread) * dynamic_params.initial_velocity_multiplier;
)";
constexpr const char *EMISSION_NORMAL_LOOKUP = R"(		int point = min(emission_texture_point_count - 1, int(params.emission_texture_position * float(emission_texture_point_count)));
		ivec2 emission_tex_size = textureSize(emission_texture_points, 0);
		ivec2 emission_tex_ofs = ivec2(point % emission_tex_size.x, point / emission_tex_size.x);
)";
constexpr const char *ALIGN_TO_NORMAL_2D = R"(		{
			mat2 rotm;
			rotm[0] = texelFetch(emission_texture_normal, emission_tex_ofs, 0).xy;
			rotm[1] = rotm[0].yx * vec2(1.0, -1.0);
			USERDATA1.xy = rotm * USERDATA1.xy;
		}
)";
constexpr const char *ALIGN_TO_NORMAL_3D = R"(		{
			vec3 normal = texelFetch(emission_texture_normal, emission_tex_ofs, 0).xyz;
			vec3 v0 = abs(normal.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
			vec3 tangent = normalize(cross(v0, normal));
			vec3 bitangent = normalize(cross(tangent, normal));
			USERDATA1.xyz = mat3(tangent, bitangent, normal) * USERDATA1.xyz;
		}
)";
constexpr const char *START_INHERIT_VELOCITY = R"(	} else {
		USERDATA1.xyz = VELOCITY.xyz;
	}

	process_display_param(params, 0.0);

	USERDATA1.xyz = (EMISSION_TRANSFORM * vec4(USERDATA1.xyz, 0.0)).xyz;
	USERDATA1.xyz += EMITTER_VELOCITY * inherit_emitter_velocity_ratio;
)";
constexpr const char *START_FLATTEN = R"(	USERDATA1.z = 0.0;
	TRANSFORM[3].z = 0.0;
)";
constexpr const char *PROCESS_HEAD = R"(void process() {
	uint base_number = NUMBER;
	//if (repeatable) {
	//	base_number = INDEX;
	//}
	uint alt_seed = hash(base_number + uint(1) + RANDOM_SEED);
	DisplayParameters params;
)";
constexpr const char *PROCESS_STORED_COLOR = "	calculate_initial_display_params(params, alt_seed, USERDATA2);\n";
constexpr const char *PROCESS_WHITE_COLOR = "	calculate_initial_display_params(params, alt_seed, vec4(1.0));\n";
constexpr const char *PROCESS_PARAMETERS = R"(	DynamicsParameters dynamic_params;
	calculate_initial_dynamics_params(dynamic_params, alt_seed);
	PhysicalParameters physics_params;
	calculate_initial_physical_params(physics_params, alt_seed);

	float pi = 3.14159;
	float degree_to_rad = pi / 180.0;

)";
constexpr const char *JUST_SPAWNED = "	bool just_spawned = CUSTOM.y == 0.0;\n";
constexpr const char *PROCESS_LIFETIME = R"(	bool first_frame = CUSTOM.y == 0.0;
	CUSTOM.y += DELTA / LIFETIME;
	CUSTOM.y = mix(CUSTOM.y, 1.0, INTERPOLATE_TO_END);
	float lifetime_percent = CUSTOM.y / params.lifetime;
	if (CUSTOM.y > CUSTOM.w) {
		ACTIVE = false;
	}

	// Calculate all velocity.
	vec3 controlled_displacement = vec3(0.0);
)";
constexpr const char *ADD_ORBIT = "	controlled_displacement += process_orbit_displacement(dynamic_params, lifetime_percent, alt_seed, TRANSFORM, EMISSION_TRANSFORM, DELTA, params.lifetime * LIFETIME);\n";
constexpr const char *ADD_RADIAL = "	controlled_displacement += process_radial_displacement(dynamic_params, lifetime_percent, alt_seed, TRANSFORM, EMISSION_TRANSFORM, DELTA);\n";
constexpr const char *ADD_DIRECTIONAL = "	controlled_displacement += process_directional_displacement(dynamic_params, lifetime_percent, TRANSFORM, EMISSION_TRANSFORM);\n";
constexpr const char *FORCE_HEAD = R"(	process_physical_parameters(physics_params, lifetime_percent);
	vec3 force;
	{
		// Copied from previous version.
		vec3 pos = TRANSFORM[3].xyz;
		force = gravity;
		// Apply linear acceleration.
		force += length(USERDATA1.xyz) > 0.0 ? normalize(USERDATA1.xyz) * physics_params.linear_accel : vec3(0.0);
		// Apply radial acceleration.
		vec3 org = EMISSION_TRANSFORM[3].xyz;
		vec3 diff = pos - org;
		force += length(diff) > 0.0 ? normalize(diff) * physics_params.radial_accel : vec3(0.0);
		// Apply tangential acceleration.
		float tangent_accel_val = physics_params.tangent_accel;
)";
constexpr const char *TANGENT_FORCE_2D = "		force += length(diff.yx) > 0.0 ? vec3(normalize(diff.yx * vec2(-1.0, 1.0)), 0.0) * tangent_accel_val : vec3(0.0);\n";
constexpr const char *TANGENT_FORCE_3D = R"(		vec3 crossDiff = cross(normalize(diff), normalize(gravity));
		force += length(crossDiff) > 0.0 ? normalize(crossDiff) * tangent_accel_val : vec3(0.0);
)";
constexpr const char *DAMPING_HEAD = R"(		// Apply attractor forces.
		USERDATA1.xyz += force * DELTA;
	}
	{
		// Copied from previous version.
		if (physics_params.damping > 0.0) {
			float v = length(USERDATA1.xyz);
)";
constexpr const char *DAMPING_LINEAR = "			v -= physics_params.damping * DELTA;\n";
constexpr const char *DAMPING_AS_FRICTION = R"(			if (v > 0.001) {
				// Realistic friction formula. We assume the mass of a particle to be 0.05 kg.
				float damp = v * v * physics_params.damping * 0.05 * DELTA;
				v -= damp;
			}
)";
constexpr const char *DAMPING_TAIL = R"(			if (v < 0.0) {
				USERDATA1.xyz = vec3(0.0);
			} else {
				USERDATA1.xyz = normalize(USERDATA1.xyz) * v;
			}
		}
	}

)";
constexpr const char *COLLISION_BOUNCE = R"(	if (COLLIDED) {
		float collision_response = dot(COLLISION_NORMAL, USERDATA1.xyz);
		float slide_to_bounce_trigger = step(2.0 / clamp(collision_bounce + 1.0, 1.0, 2.0), abs(collision_response));
		TRANSFORM[3].xyz += COLLISION_NORMAL * COLLISION_DEPTH;
		// Remove all components that are not tangential to COLLISION_NORMAL.
		USERDATA1.xyz -= COLLISION_NORMAL * collision_response;
		// Apply friction only across the surface (effectively decouples friction and bounce behavior).
		USERDATA1.xyz = mix(USERDATA1.xyz, vec3(0.0), clamp(collision_friction, 0.0, 1.0));
		// Add bounce velocity.
		USERDATA1.xyz -= COLLISION_NORMAL * collision_response * (collision_bounce * slide_to_bounce_trigger);
	}

)";
constexpr const char *COLLISION_HIDE = R"(	if (COLLIDED) {
		ACTIVE = false;
	}

)";
constexpr const char *TURBULENCE_FROM_CURVE = "	float turbulence_influence = textureLod(turbulence_influence_over_life, vec2(lifetime_percent, 0.0), 0.0).r;\n";
constexpr const char *TURBULENCE_FULL = "	float turbulence_influence = 1.0;\n";
constexpr const char *TURBULENCE_DIRECTION = R"(
	vec3 noise_direction = get_noise_direction(TRANSFORM[3].xyz);
)";
constexpr const char *TURBULENCE_MIX = R"(		float vel_mag = length(USERDATA1.xyz);
		float vel_infl = clamp(dynamic_params.turb_influence * turbulence_influence, 0.0, 1.0) * (DELTA <= 0.0 ? 0.0 : 1.0);
		USERDATA1.xyz = mix(USERDATA1.xyz, normalize(noise_direction) * vel_mag * (1.0 + (1.0 - vel_infl) * 0.2), vel_infl);
		vel_mag = length(controlled_displacement);
		controlled_displacement = mix(controlled_displacement, normalize(noise_direction) * vel_mag * (1.0 + (1.0 - vel_infl) * 0.2), vel_infl);
	}
)";
constexpr const char *SUM_VELOCITY = R"(	vec3 final_velocity = controlled_displacement + USERDATA1.xyz;

)";
constexpr const char *LIMIT_VELOCITY = R"(	// Limit velocity.
	if (length(final_velocity) > 0.001) {
		final_velocity = normalize(final_velocity) * min(abs(length(final_velocity)), abs(texture(velocity_limit_curve, vec2(lifetime_percent)).r));
	}

)";
constexpr const char *APPLY_VELOCITY = R"(	VELOCITY = final_velocity;
	TRANSFORM[3].xyz += final_velocity * DELTA;

	process_display_param(params, lifetime_percent);

	float base_angle = dynamic_params.angle;
)";
constexpr const char *ANGLE_OVER_LIFE = "	base_angle *= texture(angle_texture, vec2(lifetime_percent)).r;\n";
constexpr const char *SPIN_FROM_CURVE = R"(	USERDATA1.w += texture(angular_velocity_texture, vec2(lifetime_percent)).r * DELTA * dynamic_params.angular_velocity;
	CUSTOM.x = base_angle * degree_to_rad + USERDATA1.w;
)";
constexpr const char *SPIN_CONSTANT = R"(	base_angle += CUSTOM.y * LIFETIME * dynamic_params.angular_velocity;
	CUSTOM.x = base_angle * degree_to_rad;
)";
constexpr const char *ORIENT_2D_TO_VELOCITY = R"(	if (length(final_velocity) > 0.0) {
		TRANSFORM[1].xyz = normalize(final_velocity);
	} else {
		TRANSFORM[1].xyz = normalize(TRANSFORM[1].xyz);
	}
	TRANSFORM[0].xyz = normalize(cross(TRANSFORM[1].xyz, TRANSFORM[2].xyz));
	TRANSFORM[2] = vec4(0.0, 0.0, 1.0, 0.0);
)";
constexpr const char *ORIENT_2D_BY_ANGLE = R"(	TRANSFORM[0] = vec4(cos(CUSTOM.x), -sin(CUSTOM.x), 0.0, 0.0);
	TRANSFORM[1] = vec4(sin(CUSTOM.x), cos(CUSTOM.x), 0.0, 0.0);
	TRANSFORM[2] = vec4(0.0, 0.0, 1.0, 0.0);
)";
constexpr const char *ORIENT_3D_TO_VELOCITY = R"(	if (length(final_velocity) > 0.0) {
		TRANSFORM[1].xyz = normalize_or_else(final_velocity, vec3(0.0, 1.0, 0.0));
	} else {
		TRANSFORM[1].xyz = normalize_or_else(TRANSFORM[1].xyz, vec3(0.0, 1.0, 0.0));
	}
	if (TRANSFORM[1].xyz == normalize_or_else(TRANSFORM[0].xyz, vec3(1.0, 0.0, 0.0))) {
		TRANSFORM[0].xyz = normalize_or_else(cross(TRANSFORM[1].xyz, TRANSFORM[2].xyz), vec3(1.0, 0.0, 0.0));
		TRANSFORM[2].xyz = normalize_or_else(cross(TRANSFORM[0].xyz, TRANSFORM[1].xyz), vec3(0.0, 0.0, 1.0));
	} else {
		TRANSFORM[2].xyz = normalize_or_else(cross(TRANSFORM[0].xyz, TRANSFORM[1].xyz), vec3(0.0, 0.0, 1.0));
		TRANSFORM[0].xyz = normalize_or_else(cross(TRANSFORM[1].xyz, TRANSFORM[2].xyz), vec3(1.0, 0.0, 0.0));
	}
)";
constexpr const char *ORIENT_3D_KEEP_AXES = R"(	TRANSFORM[0].xyz = normalize_or_else(TRANSFORM[0].xyz, vec3(1.0, 0.0, 0.0));
	TRANSFORM[1].xyz = normalize_or_else(TRANSFORM[1].xyz, vec3(0.0, 1.0, 0.0));
	TRANSFORM[2].xyz = normalize_or_else(TRANSFORM[2].xyz, vec3(0.0, 0.0, 1.0));
)";
constexpr const char *ROTATE_AROUND_Y = R"(	vec4 origin = TRANSFORM[3];
	TRANSFORM = mat4(vec4(cos(CUSTOM.x), 0.0, -sin(CUSTOM.x), 0.0), vec4(0.0, 1.0, 0.0, 0.0), vec4(sin(CUSTOM.x), 0.0, cos(CUSTOM.x), 0.0), vec4(0.0, 0.0, 0.0, 1.0));
	TRANSFORM[3] = origin;
)";
constexpr const char *SCALE_BY_SPEED = R"(	if (length(final_velocity) > 0.001) {
		params.scale *= texture(scale_over_velocity_curve, vec2(clamp(length(final_velocity) / (scale_over_velocity_max - scale_over_velocity_min), 0.0, 1.0), 0.0)).rgb;
	} else {
		params.scale *= texture(scale_over_velocity_curve, vec2(0.0)).rgb;
	}
)";
constexpr const char *INHERIT_EMITTER_SCALE = R"(	vec3 emitter_scale = vec3(length(EMISSION_TRANSFORM[0].xyz), length(EMISSION_TRANSFORM[1].xyz), length(EMISSION_TRANSFORM[2].xyz));
	params.scale = params.scale * emitter_scale;
)";
constexpr const char *APPLY_SCALE = R"(	if (first_frame) {
		float scale_sign_x = params.scale.x < 0.0 ? -1.0 : 1.0;
		float scale_sign_y = params.scale.y < 0.0 ? -1.0 : 1.0;
		float scale_sign_z = params.scale.z < 0.0 ? -1.0 : 1.0;
		float scale_minimum = 0.001;
		TRANSFORM[0].xyz *= scale_sign_x * max(abs(params.scale.x), scale_minimum);
		TRANSFORM[1].xyz *= scale_sign_y * max(abs(params.scale.y), scale_minimum);
		TRANSFORM[2].xyz *= scale_sign_z * max(abs(params.scale.z), scale_minimum);
	} else {
		float scale_minimum = 0.001;
		TRANSFORM[0].xyz *= max(abs(params.scale.x), scale_minimum);
		TRANSFORM[1].xyz *= max(abs(params.scale.y), scale_minimum);
		TRANSFORM[2].xyz *= max(abs(params.scale.z), scale_minimum);
	}

	CUSTOM.z = params.animation_offset + lifetime_percent * params.animation_speed;

)";
constexpr const char *ROTATION_VELOCITY_OVER_LIFE = "	dynamic_params.rotation_velocity_3d *= texture(rotation_velocity_3d_curve, vec2(lifetime_percent)).xyz;\n";
constexpr const char *ROTATION_VELOCITY_APPLY = R"(
	if (length(dynamic_params.rotation_velocity_3d) > 0.0) {
		vec3 r = dynamic_params.rotation_velocity_3d * DELTA;
		vec4 origin = TRANSFORM[3];
		vec4 norm_axis = normalize(TRANSFORM[0]);
		float ux = norm_axis.x;
		float uy = norm_axis.y;
		float uz = norm_axis.z;
		float s = sin(r.x);
		float c = cos(r.x);
		float cm = 1.0 - c;
		mat4 rx = mat4(
				vec4(ux * ux * cm + c,      ux * uy * cm - uz * s, ux * uz * cm + uy * s, 0.0),
				vec4(ux * uy * cm + uz * s, uy * uy * cm + c,      uy * uz * cm - ux * s, 0.0),
				vec4(ux * uz * cm - uy * s, uy * uz * cm + ux * s, uz * uz * cm + c,      0.0),
				vec4(0.0, 0.0, 0.0, 1.0)
			);
		norm_axis = normalize(TRANSFORM[1]);
		ux = norm_axis.x;
		uy = norm_axis.y;
		uz = norm_axis.z;
		s = sin(r.y);
		c = cos(r.y);
		cm = 1.0 - c;
		mat4 ry = mat4(
				vec4(ux * ux * cm + c,      ux * uy * cm - uz * s, ux * uz * cm + uy * s, 0.0),
				vec4(ux * uy * cm + uz * s, uy * uy * cm + c,      uy * uz * cm - ux * s, 0.0),
				vec4(ux * uz * cm - uy * s, uy * uz * cm + ux * s, uz * uz * cm + c,      0.0),
				vec4(0.0, 0.0, 0.0, 1.0)
			);
		norm_axis = normalize(TRANSFORM[2]);
		ux = norm_axis.x;
		uy = norm_axis.y;
		uz = norm_axis.z;
		s = sin(r.z);
		c = cos(r.z);
		cm = 1.0 - c;
		mat4 rz = mat4(
				vec4(ux * ux * cm + c,      ux * uy * cm - uz * s, ux * uz * cm + uy * s, 0.0),
				vec4(ux * uy * cm + uz * s, uy * uy * cm + c,      uy * uz * cm - ux * s, 0.0),
				vec4(ux * uz * cm - uy * s, uy * uz * cm + ux * s, uz * uz * cm + c,      0.0),
				vec4(0.0, 0.0, 0.0, 1.0)
			);
		TRANSFORM[3].xyz = vec3(0.);
		TRANSFORM = rz * ry * rx * TRANSFORM;
		TRANSFORM[3] = origin;
	}
)";
constexpr const char *COUNT_AT_INTERVAL = R"(	float interval_from = CUSTOM.y * LIFETIME - DELTA;
	float interval_rem = sub_emitter_frequency - mod(interval_from, sub_emitter_frequency);
	if (DELTA >= interval_rem) {
		emit_count = 1;
	}
)";
constexpr const char *COUNT_AT_COLLISION = R"(	if (COLLIDED) {
		emit_count = sub_emitter_amount_at_collision;
	}
)";
constexpr const char *COUNT_AT_END = R"(	if ((CUSTOM.y / CUSTOM.w * LIFETIME) > (LIFETIME - DELTA)) {
		emit_count = sub_emitter_amount_at_end;
	}
)";
constexpr const char *COUNT_AT_START = R"(	if (just_spawned) {
		emit_count = sub_emitter_amount_at_start;
	}
)";
constexpr const char *EMIT_SUB_PARTICLES = R"(	for (int i = 0; i < emit_count; i++) {
		uint flags = FLAG_EMIT_POSITION | FLAG_EMIT_ROT_SCALE;
		if (sub_emitter_keep_velocity) {
			flags |= FLAG_EMIT_VELOCITY;
		}
		emit_subparticle(TRANSFORM, VELOCITY, vec4(0.0), vec4(0.0), flags);
	}

)";
constexpr const char *PROCESS_TAIL = R"(	if (CUSTOM.y > CUSTOM.w) {
		ACTIVE = false;
	}
}
)";

struct ParameterSampler {
	ParticleProcessMaterial::Parameter parameter;
	const char *uniform;
};

// The order here is the order of the uniforms in the shader.
constexpr ParameterSampler PARAMETER_SAMPLERS[] = {
	{ ParticleProcessMaterial::PARAM_INITIAL_LINEAR_VELOCITY, "linear_velocity_texture" },
	{ ParticleProcessMaterial::PARAM_ORBIT_VELOCITY, "orbit_velocity_curve" },
	{ ParticleProcessMaterial::PARAM_ANGULAR_VELOCITY, "angular_velocity_texture" },
	{ ParticleProcessMaterial::PARAM_LINEAR_ACCEL, "linear_accel_texture" },
	{ ParticleProcessMaterial::PARAM_RADIAL_ACCEL, "radial_accel_texture" },
	{ ParticleProcessMaterial::PARAM_TANGENTIAL_ACCEL, "tangent_accel_texture" },
	{ ParticleProcessMaterial::PARAM_DAMPING, "damping_texture" },
	{ ParticleProcessMaterial::PARAM_ANGLE, "angle_texture" },
	{ ParticleProcessMaterial::PARAM_SCALE, "scale_curve" },
	{ ParticleProcessMaterial::PARAM_HUE_VARIATION, "hue_rot_curve" },
	{ ParticleProcessMaterial::PARAM_ANIM_SPEED, "animation_speed_curve" },
	{ ParticleProcessMaterial::PARAM_ANIM_OFFSET, "animation_offset_curve" },
	{ ParticleProcessMaterial::PARAM_RADIAL_VELOCITY, "radial_velocity_curve" },
	{ ParticleProcessMaterial::PARAM_SCALE_OVER_VELOCITY, "scale_over_velocity_curve" },
	{ ParticleProcessMaterial::PARAM_DIRECTIONAL_VELOCITY, "directional_velocity_curve" },
};

} // namespace

ParticleShaderWriter::ParticleShaderWriter(const ParticleProcessMaterial &in_material) :
		material(in_material),
		flat(in_material.particle_flags[ParticleProcessMaterial::PARTICLE_FLAG_DISABLE_Z]),
		rotates_in_3d(!flat && in_material.use_rotation_3d),
		emits_sub_particles(in_material.sub_emitter_mode != ParticleProcessMaterial::SUB_EMITTER_DISABLED && !RenderingSystem::get_singleton()->is_low_end()),
		emits_from_points(in_material.emission_shape == ParticleProcessMaterial::EMISSION_SHAPE_POINTS || in_material.emission_shape == ParticleProcessMaterial::EMISSION_SHAPE_DIRECTED_POINTS) {}

String ParticleShaderWriter::write() {
	_write_header();
	_write_uniforms();
	_write_helper_functions();
	_write_parameter_structs();
	_write_initial_parameters();
	_write_display_over_lifetime();
	_write_emission_position();
	_write_movement_functions();
	_write_start();
	_write_process();
	return code;
}

bool ParticleShaderWriter::_has_curve(ParticleProcessMaterial::Parameter in_parameter) const {
	return material.tex_parameters[in_parameter].is_valid();
}

bool ParticleShaderWriter::_has_flag(ParticleProcessMaterial::ParticleFlags in_flag) const {
	return material.particle_flags[in_flag];
}

void ParticleShaderWriter::_add_if(bool in_wanted, const char *in_text) {
	if (in_wanted) {
		code += in_text;
	}
}

void ParticleShaderWriter::_add_sampler_if(bool in_wanted, const char *in_name) {
	if (!in_wanted) {
		return;
	}
	code += "uniform sampler2D ";
	code += in_name;
	code += " : repeat_disable;\n";
}

void ParticleShaderWriter::_write_header() {
	code += "// NOTE: Shader automatically converted from " ORBLIT_VERSION_NAME " " ORBLIT_VERSION_FULL_CONFIG "'s ParticleProcessMaterial.\n\n";
	code += SHADER_TYPE;
	_add_if(material.collision_scale, "render_mode collision_use_scale;\n");
	code += "\n";
}

void ParticleShaderWriter::_write_uniforms() {
	code += MOTION_UNIFORMS;
	code += material.use_scale_3d ? SCALE_3D_UNIFORMS : SCALE_UNIFORMS;
	_add_if(rotates_in_3d, ROTATION_3D_UNIFORMS);
	code += LOOK_AND_SHAPE_UNIFORMS;
	_write_rotation_velocity_uniforms();
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_SCALE_OVER_VELOCITY), SCALE_OVER_VELOCITY_UNIFORMS);
	_write_emission_uniforms();
	_write_sub_emitter_uniforms();
	code += COLOR_AND_GRAVITY_UNIFORMS;
	_write_curve_uniforms();
	_add_if(material.collision_mode == ParticleProcessMaterial::COLLISION_RIGID, COLLISION_UNIFORMS);
	_write_turbulence_uniforms();
	code += "\n";
}

void ParticleShaderWriter::_write_rotation_velocity_uniforms() {
	if (!material.using_rotation_velocity_3d) {
		return;
	}
	code += ROTATION_VELOCITY_UNIFORMS;
	_add_sampler_if(material.rotation_velocity_3d_curve.is_valid(), "rotation_velocity_3d_curve");
}

void ParticleShaderWriter::_write_emission_uniforms() {
	switch (material.emission_shape) {
		case ParticleProcessMaterial::EMISSION_SHAPE_SPHERE:
		case ParticleProcessMaterial::EMISSION_SHAPE_SPHERE_SURFACE: {
			code += "uniform float emission_sphere_radius;\n";
		} break;
		case ParticleProcessMaterial::EMISSION_SHAPE_BOX: {
			code += "uniform vec3 emission_box_extents;\n";
		} break;
		case ParticleProcessMaterial::EMISSION_SHAPE_DIRECTED_POINTS: {
			code += "uniform sampler2D emission_texture_normal : hint_default_black;\n";
			[[fallthrough]];
		}
		case ParticleProcessMaterial::EMISSION_SHAPE_POINTS: {
			code += POINT_CLOUD_UNIFORMS;
			_add_if(material.emission_color_texture.is_valid(), "uniform sampler2D emission_texture_color : hint_default_white;\n");
		} break;
		case ParticleProcessMaterial::EMISSION_SHAPE_RING: {
			code += RING_UNIFORMS;
		} break;
		case ParticleProcessMaterial::EMISSION_SHAPE_POINT:
		case ParticleProcessMaterial::EMISSION_SHAPE_MAX: {
		} break;
	}
}

void ParticleShaderWriter::_write_sub_emitter_uniforms() {
	if (!emits_sub_particles) {
		return;
	}
	const ParticleProcessMaterial::SubEmitterMode mode = material.sub_emitter_mode;
	_add_if(mode == ParticleProcessMaterial::SUB_EMITTER_CONSTANT, "uniform float sub_emitter_frequency;\n");
	_add_if(mode == ParticleProcessMaterial::SUB_EMITTER_AT_END, "uniform int sub_emitter_amount_at_end;\n");
	_add_if(mode == ParticleProcessMaterial::SUB_EMITTER_AT_COLLISION, "uniform int sub_emitter_amount_at_collision;\n");
	_add_if(mode == ParticleProcessMaterial::SUB_EMITTER_AT_START, "uniform int sub_emitter_amount_at_start;\n");
	code += "uniform bool sub_emitter_keep_velocity;\n";
}

void ParticleShaderWriter::_write_curve_uniforms() {
	_add_sampler_if(material.color_ramp.is_valid(), "color_ramp");
	_add_sampler_if(material.color_initial_ramp.is_valid(), "color_initial_ramp");
	_add_sampler_if(material.alpha_curve.is_valid(), "alpha_curve");
	_add_sampler_if(material.emission_curve.is_valid(), "emission_curve");
	for (const ParameterSampler &sampler : PARAMETER_SAMPLERS) {
		_add_sampler_if(_has_curve(sampler.parameter), sampler.uniform);
	}
	_add_sampler_if(material.velocity_limit_curve.is_valid(), "velocity_limit_curve");
}

void ParticleShaderWriter::_write_turbulence_uniforms() {
	if (!material.turbulence_enabled) {
		return;
	}
	code += TURBULENCE_UNIFORMS;
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_TURB_INFLUENCE_OVER_LIFE), "uniform sampler2D turbulence_influence_over_life;\n");
}

void ParticleShaderWriter::_write_helper_functions() {
	_add_if(material.turbulence_enabled, NOISE_FUNCTIONS);
	code += MATH_AND_RANDOM_FUNCTIONS;
}

void ParticleShaderWriter::_write_parameter_structs() {
	code += DISPLAY_STRUCT;
	code += DYNAMICS_STRUCT_FIELDS;
	_add_if(rotates_in_3d, "	vec3 rotation_3d;\n");
	_add_if(material.turbulence_enabled, "	float turb_influence;\n");
	_add_if(material.using_rotation_velocity_3d, "	vec3 rotation_velocity_3d;\n");
	code += "};\n\n";
	code += PHYSICAL_STRUCT;
}

void ParticleShaderWriter::_write_initial_parameters() {
	code += INITIAL_DYNAMICS;
	_add_if(material.turbulence_enabled, INITIAL_TURBULENCE_INFLUENCE);
	_add_if(rotates_in_3d, INITIAL_ROTATION_3D);
	_add_if(material.using_rotation_velocity_3d, INITIAL_ROTATION_VELOCITY);
	code += "}\n\n";

	// Later additions go at the end, so particles with a fixed seed keep their look.
	code += INITIAL_DISPLAY_HEAD;
	code += material.use_scale_3d ? INITIAL_SCALE_3D : INITIAL_SCALE;
	code += INITIAL_DISPLAY_BODY;
	_add_if(material.color_initial_ramp.is_valid(), INITIAL_COLOR_RAMP);
	if (emits_from_points) {
		code += EMISSION_POINT_PICK;
		_add_if(material.emission_color_texture.is_valid(), TINT_FROM_EMISSION_POINT);
	}
	code += "}\n\n";
}

void ParticleShaderWriter::_write_display_over_lifetime() {
	code += DISPLAY_OVER_LIFETIME_HEAD;
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_SCALE), SCALE_OVER_LIFE);
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_HUE_VARIATION), HUE_OVER_LIFE);
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_ANIM_OFFSET), ANIMATION_OFFSET_OVER_LIFE);
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_ANIM_SPEED), ANIMATION_SPEED_OVER_LIFE);
	_add_if(material.color_ramp.is_valid(), COLOR_OVER_LIFE);
	_add_if(material.alpha_curve.is_valid(), ALPHA_OVER_LIFE);
	code += APPLY_HUE;
	_add_if(material.emission_curve.is_valid(), EMISSION_OVER_LIFE);
	code += "}\n\n";
}

void ParticleShaderWriter::_write_emission_position() {
	code += POSITION_HEAD;
	switch (material.emission_shape) {
		case ParticleProcessMaterial::EMISSION_SHAPE_POINT: {
			code += POSITION_AT_ORIGIN;
		} break;
		case ParticleProcessMaterial::EMISSION_SHAPE_SPHERE: {
			code += POSITION_IN_SPHERE;
		} break;
		case ParticleProcessMaterial::EMISSION_SHAPE_SPHERE_SURFACE: {
			code += POSITION_ON_SPHERE;
		} break;
		case ParticleProcessMaterial::EMISSION_SHAPE_BOX: {
			code += POSITION_IN_BOX;
		} break;
		case ParticleProcessMaterial::EMISSION_SHAPE_POINTS:
		case ParticleProcessMaterial::EMISSION_SHAPE_DIRECTED_POINTS: {
			code += POSITION_FROM_POINTS;
		} break;
		case ParticleProcessMaterial::EMISSION_SHAPE_RING: {
			code += POSITION_IN_RING;
		} break;
		case ParticleProcessMaterial::EMISSION_SHAPE_MAX: {
		} break;
	}
	code += POSITION_TAIL;
}

void ParticleShaderWriter::_write_movement_functions() {
	_write_orbit_displacement();
	code += SPREAD_HEAD;
	code += flat ? SPREAD_2D : SPREAD_3D;
	code += "}\n\n";
	code += RADIAL_HEAD;
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_RADIAL_VELOCITY), RADIAL_OVER_LIFE);
	code += RADIAL_BODY;
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_DIRECTIONAL_VELOCITY), DIRECTIONAL_DISPLACEMENT);
	_write_physics_over_lifetime();
}

void ParticleShaderWriter::_write_orbit_displacement() {
	if (!_has_curve(ParticleProcessMaterial::PARAM_ORBIT_VELOCITY) && !flat) {
		return;
	}
	code += ORBIT_HEAD;
	if (flat) {
		_write_flat_orbit();
	} else {
		code += ORBIT_3D;
	}
	code += ORBIT_TAIL;
}

void ParticleShaderWriter::_write_flat_orbit() {
	code += "	float orbit_amount = param.orbit_velocity;\n";
	if (_has_curve(ParticleProcessMaterial::PARAM_ORBIT_VELOCITY)) {
		// A single curve is read from red. A curve per axis keeps the flat orbit in blue.
		const bool single = Object::cast_to<CurveTexture>(material.tex_parameters[ParticleProcessMaterial::PARAM_ORBIT_VELOCITY].ptr()) != nullptr;
		code += single ? FLAT_ORBIT_SINGLE_CURVE : FLAT_ORBIT_AXIS_CURVE;
	}
	code += FLAT_ORBIT_TURN;
}

void ParticleShaderWriter::_write_physics_over_lifetime() {
	code += PHYSICS_OVER_LIFE_HEAD;
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_LINEAR_ACCEL), LINEAR_ACCEL_OVER_LIFE);
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_RADIAL_ACCEL), RADIAL_ACCEL_OVER_LIFE);
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_TANGENTIAL_ACCEL), TANGENT_ACCEL_OVER_LIFE);
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_DAMPING), DAMPING_OVER_LIFE);
	code += "}\n\n";
}

void ParticleShaderWriter::_write_start() {
	const bool keeps_color = _has_flag(ParticleProcessMaterial::PARTICLE_FLAG_PRESERVE_COLOR);
	code += START_HEAD;
	code += keeps_color ? START_STORE_COLOR : START_WHITE_COLOR;
	code += START_SPAWN;
	_add_if(rotates_in_3d, START_ROTATION_3D);
	_write_start_position();
	_write_start_velocity();
	code += START_INHERIT_VELOCITY;
	_add_if(flat, START_FLATTEN);
	code += "}\n\n";
}

void ParticleShaderWriter::_write_start_position() {
	code += START_POSITION_HEAD;
	_add_if(material.turbulence_enabled, START_TURBULENCE);
	code += START_POSITION_TAIL;
}

void ParticleShaderWriter::_write_start_velocity() {
	if (material.emission_shape != ParticleProcessMaterial::EMISSION_SHAPE_DIRECTED_POINTS) {
		return;
	}
	code += EMISSION_NORMAL_LOOKUP;
	code += flat ? ALIGN_TO_NORMAL_2D : ALIGN_TO_NORMAL_3D;
}

void ParticleShaderWriter::_write_process() {
	_write_process_setup();
	_write_controlled_velocity();
	_write_forces();
	_write_damping();
	_write_collision();
	_write_turbulence();
	_write_final_velocity();
	_write_rotation();
	_write_orientation();
	_write_scale();
	_write_rotation_velocity();
	_write_sub_emitter();
	code += PROCESS_TAIL;
}

void ParticleShaderWriter::_write_process_setup() {
	code += PROCESS_HEAD;
	code += _has_flag(ParticleProcessMaterial::PARTICLE_FLAG_PRESERVE_COLOR) ? PROCESS_STORED_COLOR : PROCESS_WHITE_COLOR;
	code += PROCESS_PARAMETERS;
	_add_if(emits_sub_particles && material.sub_emitter_mode == ParticleProcessMaterial::SUB_EMITTER_AT_START, JUST_SPAWNED);
	code += PROCESS_LIFETIME;
}

void ParticleShaderWriter::_write_controlled_velocity() {
	_add_if(flat || _has_curve(ParticleProcessMaterial::PARAM_ORBIT_VELOCITY), ADD_ORBIT);
	code += ADD_RADIAL;
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_DIRECTIONAL_VELOCITY), ADD_DIRECTIONAL);
	code += "\n";
}

void ParticleShaderWriter::_write_forces() {
	code += FORCE_HEAD;
	code += flat ? TANGENT_FORCE_2D : TANGENT_FORCE_3D;
	_add_if(material.attractor_interaction_enabled, "		force += ATTRACTOR_FORCE;\n");
	_add_if(flat, "		force.z = 0.0;\n");
}

void ParticleShaderWriter::_write_damping() {
	code += DAMPING_HEAD;
	code += _has_flag(ParticleProcessMaterial::PARTICLE_FLAG_DAMPING_AS_FRICTION) ? DAMPING_AS_FRICTION : DAMPING_LINEAR;
	code += DAMPING_TAIL;
}

void ParticleShaderWriter::_write_collision() {
	_add_if(material.collision_mode == ParticleProcessMaterial::COLLISION_RIGID, COLLISION_BOUNCE);
	_add_if(material.collision_mode == ParticleProcessMaterial::COLLISION_HIDE_ON_CONTACT, COLLISION_HIDE);
}

void ParticleShaderWriter::_write_turbulence() {
	code += "	// Turbulence before limiting.\n";
	if (!material.turbulence_enabled) {
		return;
	}
	code += _has_curve(ParticleProcessMaterial::PARAM_TURB_INFLUENCE_OVER_LIFE) ? TURBULENCE_FROM_CURVE : TURBULENCE_FULL;
	code += TURBULENCE_DIRECTION;
	// Any mention of COLLIDED makes the renderer build its screen space distance
	// field, so the test is left out unless the particles collide.
	code += material.collision_mode == ParticleProcessMaterial::COLLISION_RIGID ? "	if (!COLLIDED) {\n" : "	{\n";
	code += TURBULENCE_MIX;
}

void ParticleShaderWriter::_write_final_velocity() {
	code += SUM_VELOCITY;
	_add_if(material.velocity_limit_curve.is_valid(), LIMIT_VELOCITY);
	_add_if(flat, "	final_velocity.z = 0.0;\n\n");
	code += APPLY_VELOCITY;
}

void ParticleShaderWriter::_write_rotation() {
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_ANGLE), ANGLE_OVER_LIFE);
	code += _has_curve(ParticleProcessMaterial::PARAM_ANGULAR_VELOCITY) ? SPIN_FROM_CURVE : SPIN_CONSTANT;
	code += "	COLOR = params.color;\n\n";
}

void ParticleShaderWriter::_write_orientation() {
	const bool follows_velocity = _has_flag(ParticleProcessMaterial::PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY);
	if (flat) {
		code += follows_velocity ? ORIENT_2D_TO_VELOCITY : ORIENT_2D_BY_ANGLE;
		code += "	TRANSFORM[3].z = 0.0;\n\n";
		return;
	}
	code += follows_velocity ? ORIENT_3D_TO_VELOCITY : ORIENT_3D_KEEP_AXES;
	_add_if(_has_flag(ParticleProcessMaterial::PARTICLE_FLAG_ROTATE_Y), ROTATE_AROUND_Y);
}

void ParticleShaderWriter::_write_scale() {
	_add_if(_has_curve(ParticleProcessMaterial::PARAM_SCALE_OVER_VELOCITY), SCALE_BY_SPEED);
	_add_if(_has_flag(ParticleProcessMaterial::PARTICLE_FLAG_INHERIT_EMITTER_SCALE), INHERIT_EMITTER_SCALE);
	// A scale of zero stops emission at some amounts, such as 3 and 6. The first
	// frame cannot use sign(), because sign(0) is 0 and would undo the minimum.
	code += APPLY_SCALE;
}

void ParticleShaderWriter::_write_rotation_velocity() {
	if (!material.using_rotation_velocity_3d || flat) {
		return;
	}
	_add_if(material.rotation_velocity_3d_curve.is_valid(), ROTATION_VELOCITY_OVER_LIFE);
	code += ROTATION_VELOCITY_APPLY;
}

void ParticleShaderWriter::_write_sub_emitter() {
	if (!emits_sub_particles) {
		return;
	}
	const ParticleProcessMaterial::SubEmitterMode mode = material.sub_emitter_mode;
	code += "	int emit_count = 0;\n";
	_add_if(mode == ParticleProcessMaterial::SUB_EMITTER_CONSTANT, COUNT_AT_INTERVAL);
	_add_if(mode == ParticleProcessMaterial::SUB_EMITTER_AT_COLLISION, COUNT_AT_COLLISION);
	_add_if(mode == ParticleProcessMaterial::SUB_EMITTER_AT_END, COUNT_AT_END);
	_add_if(mode == ParticleProcessMaterial::SUB_EMITTER_AT_START, COUNT_AT_START);
	code += EMIT_SUB_PARTICLES;
}
