/**************************************************************************/
/*  test_shader_language.cpp                                              */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_shader_language)

#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/shader_language.h"
#include "systems/rendering/shader_types.h"

namespace TestShaderLanguage {

static ShaderLanguage::ShaderCompileInfo make_info(RenderingSystemEnums::ShaderMode p_mode, bool p_is_include = false) {
	ShaderTypes *types = ShaderTypes::get_singleton();
	ShaderLanguage::ShaderCompileInfo info;
	info.functions = types->get_functions(p_mode);
	info.render_modes = types->get_modes(p_mode);
	info.stencil_modes = types->get_stencil_modes(p_mode);
	info.shader_types = types->get_types();
	info.is_include = p_is_include;
	return info;
}

static String spatial_error(const String &p_code, bool p_is_include = false) {
	ShaderLanguage language;
	const Error err = language.compile(p_code, make_info(RenderingSystemEnums::SHADER_SPATIAL, p_is_include));
	return err == OK ? String() : language.get_error_text();
}

TEST_CASE("[ShaderLanguage] The shader type is the word after shader_type, past leading comments") {
	CHECK(ShaderLanguage::get_shader_type("shader_type spatial;") == "spatial");
	CHECK(ShaderLanguage::get_shader_type("  \t\r\nshader_type\tcanvas_item ;") == "canvas_item");
	CHECK(ShaderLanguage::get_shader_type("// note\nshader_type sky;") == "sky");
	CHECK(ShaderLanguage::get_shader_type("/* a */ // b\n shader_type fog; x") == "fog");
	CHECK(ShaderLanguage::get_shader_type("/**/shader_type spatial;") == "spatial");
	CHECK(ShaderLanguage::get_shader_type("/*/ */shader_type spatial;") == "spatial");
	CHECK(ShaderLanguage::get_shader_type("shader_type spatial") == "spatial");
	CHECK(ShaderLanguage::get_shader_type("shader_type spat;ial;") == "spat");
}

TEST_CASE("[ShaderLanguage] The shader type is empty when the declaration is missing or broken") {
	CHECK(ShaderLanguage::get_shader_type("").is_empty());
	CHECK(ShaderLanguage::get_shader_type("// no end").is_empty());
	CHECK(ShaderLanguage::get_shader_type("/* open").is_empty());
	CHECK(ShaderLanguage::get_shader_type("/*/ shader_type spatial;").is_empty());
	CHECK(ShaderLanguage::get_shader_type("shader_type").is_empty());
	CHECK(ShaderLanguage::get_shader_type("shader_type;").is_empty());
	CHECK(ShaderLanguage::get_shader_type("shader_type  ;").is_empty());
	CHECK(ShaderLanguage::get_shader_type("shader_types spatial;").is_empty());
	CHECK(ShaderLanguage::get_shader_type("x shader_type spatial;").is_empty());
	CHECK(ShaderLanguage::get_shader_type("; shader_type spatial;").is_empty());
}

TEST_CASE("[ShaderLanguage] Built-in out parameters are found by function name and slot") {
	CHECK(ShaderLanguage::is_builtin_func_out_parameter("modf", 1));
	CHECK_FALSE(ShaderLanguage::is_builtin_func_out_parameter("modf", 0));
	CHECK_FALSE(ShaderLanguage::is_builtin_func_out_parameter("sin", 0));
	CHECK_FALSE(ShaderLanguage::is_builtin_func_out_parameter("", 0));
	CHECK(ShaderLanguage::is_builtin_vec_constructor("vec3"));
	CHECK_FALSE(ShaderLanguage::is_builtin_vec_constructor("sin"));
}

TEST_CASE("[ShaderLanguage] Render modes are checked for duplicates, clashes and unknown names") {
	CHECK(spatial_error("shader_type spatial;\nrender_mode unshaded, cull_disabled;\nvoid fragment() {}\n").is_empty());
	CHECK(spatial_error("shader_type spatial;\nrender_mode unshaded, unshaded;\n") == "Duplicated render mode: 'unshaded'.");
	CHECK(spatial_error("shader_type spatial;\nrender_mode blend_mix, blend_add;\n") == "Redefinition of render mode: 'blend_add'. The 'blend' mode has already been set to 'blend_mix'.");
	CHECK(spatial_error("shader_type spatial;\nrender_mode nonsense;\n") == "Invalid render mode: 'nonsense'.");
	CHECK(spatial_error("shader_type spatial;\nrender_mode ;\n") == "Expected an identifier for render mode.");
}

TEST_CASE("[ShaderLanguage] An include accepts render modes of any shader type") {
	CHECK(spatial_error("render_mode depth_draw_opaque;\n", true).is_empty());
	// The include search visits every shader type, and each one lists the blend options, so naming one twice clashes.
	CHECK_FALSE(spatial_error("render_mode blend_mix;\n", true).is_empty());
	CHECK(spatial_error("render_mode nonsense;\n", true) == "Invalid render mode: 'nonsense'.");
}

TEST_CASE("[ShaderLanguage] A varying keeps the stage that first assigned it") {
	const String vertex_first = "shader_type spatial;\nvarying vec3 v;\nvoid vertex() { v = vec3(1.0); }\n";
	CHECK(spatial_error(vertex_first + "void fragment() { ALBEDO = v; }\n").is_empty());
	CHECK(spatial_error(vertex_first + "void fragment() { v = vec3(2.0); }\n") == "Varyings which assigned in 'vertex' function may not be reassigned in 'fragment' or 'light'.");
	CHECK(spatial_error("shader_type spatial;\nvarying vec3 v;\nvoid fragment() { v = vec3(2.0); }\nvoid vertex() { v = vec3(1.0); }\n") == "Varyings which assigned in 'fragment' function may not be reassigned in 'vertex' or 'light'.");
	CHECK(spatial_error("shader_type spatial;\nvarying vec3 v;\nvoid light() { v = vec3(2.0); }\n") == "Varying may not be assigned in the 'light' function.");
}

TEST_CASE("[ShaderLanguage] A sampler argument must see the same settings at every call") {
	const String head = "shader_type spatial;\nuniform sampler2D a;\nuniform sampler2D b : filter_nearest;\nvec4 f(sampler2D s) { return texture(s, vec2(0.0)); }\n";
	CHECK(spatial_error(head + "void fragment() { ALBEDO = f(a).rgb + f(a).rgb; }\n").is_empty());
	CHECK(spatial_error(head + "void fragment() { ALBEDO = f(a).rgb + f(b).rgb; }\n") == "Sampler argument 0 of function 'f' called more than once using textures that differ in either filter, repeat, or texture hint setting.");
	const String screen = "shader_type spatial;\nuniform sampler2D a : hint_screen_texture;\nuniform sampler2D b;\nvec4 f(sampler2D s) { return texture(s, vec2(0.0)); }\n";
	CHECK(spatial_error(screen + "void fragment() { ALBEDO = f(a).rgb + f(b).rgb; }\n") == "Sampler argument 0 of function 'f' called more than once using textures that differ in either filter, repeat, or texture hint setting.");
}

TEST_CASE("[ShaderLanguage] Range hints take numeric constant expressions") {
	CHECK(spatial_error("shader_type spatial;\nuniform float u : hint_range(0.0, 2.0 + 3.0);\nvoid fragment() { ALPHA = u; }\n").is_empty());
	CHECK(spatial_error("shader_type spatial;\nconst int C = 4;\nuniform int u : hint_range(0, C);\nvoid fragment() { ALPHA = float(u); }\n").is_empty());
	CHECK(spatial_error("shader_type spatial;\nuniform float u : hint_range(0.0, true);\n") == "Expected a valid numeric expression after ','.");
	CHECK(spatial_error("shader_type spatial;\nconst vec2 C = vec2(1.0);\nuniform float u : hint_range(0.0, C);\n") == "Expected a valid numeric expression after ','.");
}

TEST_CASE("[ShaderLanguage] The precision modifier is refused on structs and booleans") {
	CHECK(spatial_error("shader_type spatial;\nvoid fragment() { highp bool b = true; }\n") == "The precision modifier cannot be used on boolean types.");
	CHECK(spatial_error("shader_type spatial;\nvoid fragment() { lowp bvec3 b; }\n") == "The precision modifier cannot be used on boolean types.");
	CHECK(spatial_error("shader_type spatial;\nvoid fragment() { lowp float f = 1.0; mediump vec3 v; highp mat3 m; lowp int i = 1; }\n").is_empty());
}

} // namespace TestShaderLanguage
