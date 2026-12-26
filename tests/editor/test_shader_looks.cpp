/**************************************************************************/
/*  test_shader_looks.cpp                                                 */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_shader_looks)

#ifdef TOOLS_ENABLED

#include "editor/shader/shader_looks.h"
#include "systems/rendering/shader_compiler.h"

namespace TestShaderLooks {

TEST_CASE("[Editor] Every shader look compiles and only asks for sliders and colors") {
	for (int i = 0; i < ShaderLooks::COUNT; i++) {
		const ShaderLook &look = ShaderLooks::get(i);
		INFO(look.id);

		ShaderCompiler compiler;
		compiler.initialize(ShaderCompiler::DefaultIdentifierActions());
		HashMap<StringName, ShaderLanguage::ShaderNode::Uniform> uniforms;
		ShaderCompiler::IdentifierActions actions;
		actions.uniforms = &uniforms;
		actions.entry_point_stages["vertex"] = ShaderCompiler::STAGE_VERTEX;
		actions.entry_point_stages["fragment"] = ShaderCompiler::STAGE_FRAGMENT;
		ShaderCompiler::GeneratedCode code;
		CHECK(compiler.compile(RenderingSystemEnums::SHADER_SPATIAL, look.code, &actions, "", code) == OK);

		CHECK_FALSE(uniforms.is_empty());
		for (const KeyValue<StringName, ShaderLanguage::ShaderNode::Uniform> &E : uniforms) {
			const bool slider = E.value.type == ShaderLanguage::TYPE_FLOAT && E.value.hint == ShaderLanguage::ShaderNode::Uniform::HINT_RANGE;
			const bool swatch = E.value.type == ShaderLanguage::TYPE_VEC4 && E.value.hint == ShaderLanguage::ShaderNode::Uniform::HINT_SOURCE_COLOR;
			INFO(String(E.key));
			CHECK((slider || swatch));
		}
	}
}

TEST_CASE("[Editor] A new look never takes the file of an old one") {
	const ShaderLook &glow = ShaderLooks::get(0);

	CHECK(ShaderLooks::free_path(glow, [](const String &) { return false; }) == "res://shaders/glow.oshader");
	CHECK(ShaderLooks::free_path(glow, [](const String &in_path) {
		return in_path == "res://shaders/glow.oshader" || in_path == "res://shaders/glow_2.oshader";
	}) == "res://shaders/glow_3.oshader");
}

} // namespace TestShaderLooks

#endif // TOOLS_ENABLED
