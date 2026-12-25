/**************************************************************************/
/*  shader_looks.cpp                                                      */
/**************************************************************************/

#include "shader_looks.h"

#include "core/error/error_macros.h"

namespace {

const ShaderLook LOOKS[ShaderLooks::COUNT] = {
	{ "glow", TTRC("Glow"), R"(shader_type spatial;

uniform vec4 color : source_color = vec4(1.0, 0.72, 0.42, 1.0);
uniform float strength : hint_range(0.0, 8.0) = 2.4;
uniform float speed : hint_range(0.0, 4.0) = 0.6;

void fragment() {
	float pulse = 0.85 + 0.15 * sin(TIME * speed * TAU);
	ALBEDO = color.rgb * 0.2;
	EMISSION = color.rgb * strength * pulse;
}
)" },
	{ "water", TTRC("Water"), R"(shader_type spatial;

uniform vec4 color : source_color = vec4(0.12, 0.42, 0.86, 0.8);
uniform float wave : hint_range(0.0, 0.5) = 0.08;
uniform float speed : hint_range(0.0, 4.0) = 1.0;

void vertex() {
	VERTEX.y += sin(VERTEX.x * 4.0 + TIME * speed) * cos(VERTEX.z * 4.0 + TIME * speed) * wave;
}

void fragment() {
	ALBEDO = color.rgb;
	ALPHA = color.a;
	ROUGHNESS = 0.1;
	METALLIC = 0.3;
}
)" },
	{ "dissolve", TTRC("Dissolve"), R"(shader_type spatial;
render_mode cull_disabled;

uniform vec4 color : source_color = vec4(0.8, 0.75, 0.7, 1.0);
uniform vec4 edge : source_color = vec4(1.0, 0.5, 0.2, 1.0);
uniform float amount : hint_range(0.0, 1.0) = 0.4;

varying vec3 local_position;

float speckle(vec3 point) {
	return fract(sin(dot(floor(point * 12.0), vec3(12.9898, 78.233, 37.719))) * 43758.5453);
}

void vertex() {
	local_position = VERTEX;
}

void fragment() {
	float value = speckle(local_position);
	if (value < amount) {
		discard;
	}
	ALBEDO = color.rgb;
	EMISSION = value < amount + 0.08 ? edge.rgb * 2.0 : vec3(0.0);
}
)" },
	{ "rim_light", TTRC("Rim light"), R"(shader_type spatial;

uniform vec4 color : source_color = vec4(0.08, 0.07, 0.06, 1.0);
uniform vec4 rim : source_color = vec4(0.55, 0.72, 1.0, 1.0);
uniform float tightness : hint_range(0.5, 8.0) = 3.0;

void fragment() {
	float glance = pow(1.0 - clamp(dot(NORMAL, VIEW), 0.0, 1.0), tightness);
	ALBEDO = color.rgb;
	EMISSION = rim.rgb * glance * 2.0;
}
)" },
	{ "scrolling", TTRC("Scrolling"), R"(shader_type spatial;

uniform vec4 color : source_color = vec4(0.78, 0.7, 0.62, 1.0);
uniform vec4 stripe : source_color = vec4(0.14, 0.11, 0.09, 1.0);
uniform float stripes : hint_range(1.0, 40.0) = 8.0;
uniform float speed : hint_range(-4.0, 4.0) = 0.5;

void fragment() {
	float band = step(0.5, fract((UV.x + UV.y) * stripes - TIME * speed));
	ALBEDO = mix(color.rgb, stripe.rgb, band);
}
)" },
	{ "blank", TTRC("Blank"), R"(shader_type spatial;

uniform vec4 color : source_color = vec4(0.8, 0.8, 0.8, 1.0);

void fragment() {
	ALBEDO = color.rgb;
}
)" },
};

} // namespace

const ShaderLook &ShaderLooks::get(int in_index) {
	RETURN_VALUE_IF_BAD_INDEX(in_index, COUNT, LOOKS[COUNT - 1]);
	return LOOKS[in_index];
}

String ShaderLooks::free_path(const ShaderLook &in_look, bool (*in_taken)(const String &in_path)) {
	const String stem = String("res://shaders/") + in_look.id;
	String path = stem + ".oshader";
	for (int i = 2; in_taken(path); i++) {
		path = stem + "_" + itos(i) + ".oshader";
	}
	return path;
}
