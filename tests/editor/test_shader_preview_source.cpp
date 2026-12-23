/**************************************************************************/
/*  test_shader_preview_source.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_shader_preview_source);

#ifdef TOOLS_ENABLED

#include "editor/shader/shader_preview_source.h"

namespace TestShaderPreviewSource {

static const char *CANVAS = "shader_type canvas_item;\n"
							"uniform float a, b;\n"
							"void fragment() {\n"
							"\tif (b > 0.0) {\n"
							"\t\tvec2 p = fract(UV)\n"
							"\t\t\t\t* 2.0;\n"
							"\t}\n"
							"\tfor (int i = 0; i < 3; i++) {\n"
							"\t\ta = 1.0;\n"
							"\t}\n"
							"}\n";

TEST_CASE("[Editor] Shader preview cuts after the statement and writes its value") {
	// The statement starts on line 4 and the second half is picked.
	const ShaderPreviewSource::Result result = ShaderPreviewSource::build(CANVAS, 5, false);
	CHECK(result.error.is_empty());
	CHECK(result.code.ends_with("\t\t\t\t* 2.0;\nCOLOR = vec4(p, 0.0, 1.0);\n}\n}"));
}

TEST_CASE("[Editor] Shader preview writes built-in values without a declaration") {
	const ShaderPreviewSource::Result result = ShaderPreviewSource::build("shader_type spatial;\nvoid fragment() {\n\tALBEDO.r = 1.0;\n}\n", 2, false);
	CHECK(result.code == "shader_type spatial;\nvoid fragment() {\n\tALBEDO.r = 1.0;\nALBEDO = ALBEDO; ALPHA = 1.0;\n}");
}

TEST_CASE("[Editor] Shader preview says why a line cannot be shown") {
	CHECK(ShaderPreviewSource::build("shader_type sky;", 0, false).error.contains("CanvasItem or Spatial"));
	CHECK(ShaderPreviewSource::build(CANVAS, 1, false).error.contains("fragment()"));
	CHECK(ShaderPreviewSource::build(CANVAS, 8, false).error.contains("loops"));
	CHECK(ShaderPreviewSource::build(CANVAS, 3, false).error.contains("assignment"));
	CHECK(ShaderPreviewSource::build(CANVAS, 5, true).error.contains("assignment"));
	CHECK(ShaderPreviewSource::build(CANVAS, 100, false).error.contains("fragment()"));
}

} // namespace TestShaderPreviewSource

#endif // TOOLS_ENABLED
