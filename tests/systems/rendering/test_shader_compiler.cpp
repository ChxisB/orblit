/**************************************************************************/
/*  test_shader_compiler.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_shader_compiler)

#include "systems/rendering/shader_compiler.h"

namespace TestShaderCompiler {

TEST_CASE("[ShaderCompiler] Generated code lays out uniforms and reports what the shader uses") {
	ShaderCompiler::DefaultIdentifierActions defaults;
	defaults.base_uniform_string = "material.";
	defaults.usage_defines["UV"] = "#define UV_USED";
	defaults.usage_defines["UV2"] = "@UV";
	defaults.default_filter = ShaderLanguage::FILTER_LINEAR;
	defaults.default_repeat = ShaderLanguage::REPEAT_ENABLE;
	ShaderCompiler compiler;
	compiler.initialize(defaults);

	HashMap<StringName, ShaderLanguage::ShaderNode::Uniform> uniforms;
	bool wrote_normal = false;
	ShaderCompiler::IdentifierActions actions;
	actions.uniforms = &uniforms;
	actions.entry_point_stages["fragment"] = ShaderCompiler::STAGE_FRAGMENT;
	actions.entry_point_stages["light"] = ShaderCompiler::STAGE_FRAGMENT;
	actions.write_flag_pointers["NORMAL"] = &wrote_normal;

	const String source = R"(shader_type spatial;
uniform float scale;
uniform vec3 tint;
uniform float weights[2];
uniform sampler2D screen : hint_screen_texture;
varying float glow;
float half_of(float value) {
	return value * 0.5;
}
float quarter_of(float value) {
	return half_of(half_of(value));
}
void fragment() {
	glow = quarter_of(scale) + weights[1];
	ALBEDO = texture(screen, UV2).rgb * tint;
	NORMAL.x = modf(glow, NORMAL.y);
}
void light() {
	DIFFUSE_LIGHT = vec3(glow);
}
)";

	ShaderCompiler::GeneratedCode code;
	REQUIRE(compiler.compile(RenderingSystemEnums::SHADER_SPATIAL, source, &actions, "", code) == OK);

	// std140 puts a vec3 and every array element on a 16-byte boundary.
	CHECK(code.uniform_offsets == Vector<uint32_t>({ 0, 16, 32 }));
	CHECK(code.uniform_total_size == 64);
	CHECK(code.texture_uniforms.is_empty());
	CHECK(code.uses_screen_texture);
	CHECK(wrote_normal);
	// "@UV" gives UV2 the define of UV.
	CHECK(code.defines.has("#define UV_USED"));

	const String &globals = code.stage_globals[ShaderCompiler::STAGE_FRAGMENT];
	CHECK(globals.find("m_half_of(float") < globals.find("m_quarter_of(float"));
	CHECK(code.code["fragment"].contains("color_buffer"));
	CHECK(code.code["light"].contains("frag_to_light.m_glow"));
}

static Error compile_spatial(const String &in_source, ShaderCompiler::GeneratedCode &r_code) {
	ShaderCompiler compiler;
	compiler.initialize(ShaderCompiler::DefaultIdentifierActions());
	HashMap<StringName, ShaderLanguage::ShaderNode::Uniform> uniforms;
	ShaderCompiler::IdentifierActions actions;
	actions.uniforms = &uniforms;
	actions.entry_point_stages["vertex"] = ShaderCompiler::STAGE_VERTEX;
	actions.entry_point_stages["fragment"] = ShaderCompiler::STAGE_FRAGMENT;
	actions.entry_point_stages["light"] = ShaderCompiler::STAGE_FRAGMENT;
	return compiler.compile(RenderingSystemEnums::SHADER_SPATIAL, in_source, &actions, "", r_code);
}

TEST_CASE("[ShaderCompiler] Array lengths and switch blocks parse with what follows them") {
	const String source = R"(shader_type spatial;
void fragment() {
	float values[3];
	int count = values.length() + 1;
	switch (count) {
		case 4:
			for (int i = 0; i < 2; i++) {
				break;
			}
			if (count > 3) {
				break;
			}
			break;
		default:
			ALBEDO = vec3(0.0);
	}
	ALPHA = count > 0 ? float(values.length()) : 0.0;
	switch (count) {
		default:
			count = 1;
		case 2:
			count = 2;
	}
}
)";

	ShaderCompiler::GeneratedCode code;
	REQUIRE(compile_spatial(source, code) == OK);
	CHECK(code.code["fragment"].contains("m_values.length() + 1"));
}

TEST_CASE("[ShaderCompiler] A vertex varying keeps its name inside an assignment in the fragment function") {
	const String source = R"(shader_type spatial;
varying vec2 place;
varying float shade[4];
void vertex() {
	place = VERTEX.xy;
}
void fragment() {
	shade[int(place.x) + 1] = place.y;
}
void light() {
	DIFFUSE_LIGHT = vec3(shade[0]);
}
)";

	ShaderCompiler::GeneratedCode code;
	REQUIRE(compile_spatial(source, code) == OK);
	CHECK(code.code["fragment"].contains("frag_to_light.m_shade"));
	CHECK_FALSE(code.code["fragment"].contains("frag_to_light.m_place"));
}

} // namespace TestShaderCompiler
