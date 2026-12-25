/**************************************************************************/
/*  test_shader_steps.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_shader_steps)

#ifdef TOOLS_ENABLED

#include "editor/shader/shader_steps.h"
#include "editor/shader/shader_steps_panel.h"
#include "systems/rendering/shader_language.h"
#include "systems/rendering/shader_types.h"
#include "tests/signal_watcher.h"

namespace TestShaderSteps {

static const char *CANVAS = "shader_type canvas_item;\n\nvoid fragment() {\n\t// Called for every pixel.\n}\n";
static const char *SPATIAL = "shader_type spatial;\n\nvoid fragment() {\n}\n";

static String get_compile_error(const String &in_code, Shader::Mode in_mode) {
	ShaderLanguage language;
	ShaderLanguage::ShaderCompileInfo info;
	info.functions = ShaderTypes::get_singleton()->get_functions(RenderingSystemEnums::ShaderMode(in_mode));
	info.render_modes = ShaderTypes::get_singleton()->get_modes(RenderingSystemEnums::ShaderMode(in_mode));
	info.shader_types = ShaderTypes::get_singleton()->get_types();
	return language.compile(in_code, info) == OK ? String() : language.get_error_text();
}

TEST_CASE("[Editor][ShaderSteps] A step is added inside fragment and read back") {
	const String code = ShaderSteps::with_step(CANVAS, "noise", Shader::MODE_CANVAS_ITEM);
	const Vector<ShaderSteps::Step> steps = ShaderSteps::read(code);

	REQUIRE(steps.size() == 1);
	CHECK(steps[0].id == "noise");
	CHECK(steps[0].name == "Noise");
	CHECK(steps[0].enabled);
	CHECK(code.find("// Called for every pixel.") < code.find("// step:noise Noise"));
	CHECK(code.ends_with("// step end\n}\n"));
}

TEST_CASE("[Editor][ShaderSteps] Every built-in step compiles") {
	for (const Shader::Mode mode : { Shader::MODE_SPATIAL, Shader::MODE_CANVAS_ITEM }) {
		String code = mode == Shader::MODE_SPATIAL ? SPATIAL : CANVAS;
		for (const ShaderSteps::Kind &kind : ShaderSteps::KINDS) {
			code = ShaderSteps::with_step(code, kind.id, mode);
		}
		CHECK(ShaderSteps::read(code).size() == 6);
		const String error = get_compile_error(code, mode);
		CHECK_MESSAGE(error.is_empty(), error);
	}
}

TEST_CASE("[Editor][ShaderSteps] A step switches off and back on without losing lines") {
	const String code = ShaderSteps::with_step(CANVAS, "noise", Shader::MODE_CANVAS_ITEM);
	const String off = ShaderSteps::with_enabled(code, 0, false);

	CHECK_FALSE(ShaderSteps::read(off)[0].enabled);
	CHECK(off.contains("//~ "));
	CHECK(get_compile_error(off, Shader::MODE_CANVAS_ITEM).is_empty());
	CHECK(ShaderSteps::with_enabled(off, 0, true) == code);
}

TEST_CASE("[Editor][ShaderSteps] Moving a step keeps hand written lines where they are") {
	String code = ShaderSteps::with_step(CANVAS, "color", Shader::MODE_CANVAS_ITEM);
	code = ShaderSteps::with_step(code, "pulse", Shader::MODE_CANVAS_ITEM);
	code = code.replace("\t// step:pulse", "\tfloat keep = 1.0;\n\t// step:pulse");

	const String moved = ShaderSteps::with_moved(code, 1, -1);
	CHECK(ShaderSteps::read(moved)[0].id == "pulse");
	CHECK(moved.find("// step:pulse") < moved.find("float keep"));
	CHECK(moved.find("float keep") < moved.find("// step:color"));
	CHECK(ShaderSteps::with_moved(moved, 0, 1) == code);
	CHECK(ShaderSteps::with_moved(code, 0, -1) == code);
}

TEST_CASE("[Editor][ShaderSteps] Removing a step leaves the shader as it was") {
	const String code = ShaderSteps::with_step(CANVAS, "swirl", Shader::MODE_CANVAS_ITEM);
	CHECK(ShaderSteps::without(code, 0) == CANVAS);
}

TEST_CASE("[Editor][ShaderSteps] A step finds fragment past comments and makes one if needed") {
	const String commented = "shader_type canvas_item;\nvoid fragment() {\n\t// }\n}\n";
	CHECK(ShaderSteps::with_step(commented, "pulse", Shader::MODE_CANVAS_ITEM).ends_with("// step end\n}\n"));

	const String empty = ShaderSteps::with_step("shader_type canvas_item;\n", "pulse", Shader::MODE_CANVAS_ITEM);
	CHECK(empty.contains("void fragment() {"));
	CHECK(get_compile_error(empty, Shader::MODE_CANVAS_ITEM).is_empty());
}

TEST_CASE("[Editor][ShaderSteps] Settings are the uniform lines") {
	const Vector<ShaderSteps::Setting> settings = ShaderSteps::read_settings(
			"shader_type canvas_item;\nuniform vec4 glow : source_color = vec4(1.0);\n// uniform float hidden;\nuniform float strength[2];\n");

	REQUIRE(settings.size() == 2);
	CHECK(settings[0].name == "glow");
	CHECK(settings[0].line == 1);
	CHECK(settings[1].name == "strength");
	CHECK(settings[1].line == 3);
}

TEST_CASE("[Editor][ShaderSteps] The panel lists the steps and hands back a changed shader") {
	EditorShaderStepsPanel *panel = heap_new(EditorShaderStepsPanel);

	panel->show_code(CANVAS, Shader::MODE_CANVAS_ITEM, true);
	CHECK(panel->get_step_count() == 0);
	CHECK(panel->get_status_text() == "No problems");

	const String with_pulse = ShaderSteps::with_step(CANVAS, "pulse", Shader::MODE_CANVAS_ITEM);
	SIGNAL_WATCH(panel, "code_edited");
	panel->add_step("pulse");
	SIGNAL_CHECK("code_edited", { { with_pulse } });
	SIGNAL_UNWATCH(panel, "code_edited");

	panel->show_code(with_pulse, Shader::MODE_CANVAS_ITEM, false);
	CHECK(panel->get_step_count() == 1);
	CHECK(panel->get_status_text() != "No problems");

	panel->show_code(ShaderSteps::with_step(with_pulse, "noise", Shader::MODE_CANVAS_ITEM), Shader::MODE_CANVAS_ITEM, true);
	CHECK(panel->get_step_count() == 2);
	panel->show_code(CANVAS, Shader::MODE_CANVAS_ITEM, true);
	CHECK(panel->get_step_count() == 0);

	heap_delete(panel);
}

} // namespace TestShaderSteps

#endif // TOOLS_ENABLED
