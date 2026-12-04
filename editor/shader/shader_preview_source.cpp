/**************************************************************************/
/*  shader_preview_source.cpp                                             */

#include "shader_preview_source.h"

#include "core/string/regex.h"
#include "systems/rendering/shader_language.h"

namespace ShaderPreviewSource {
namespace {

struct PerShaderType {
	const char *type;
	const char *spatial;
	const char *canvas_item;
};

// The line that shows a value of each type in place of the rest of the shader.
const PerShaderType OUTPUTS[] = {
	{ "bool", "ALBEDO = vec3(float(%s)); ALPHA = 1.0;", "COLOR = vec4(vec3(float(%s)), 1.0);" },
	{ "int", "ALBEDO = vec3(float(%s)); ALPHA = 1.0;", "COLOR = vec4(vec3(float(%s)), 1.0);" },
	{ "float", "ALBEDO = vec3(%s); ALPHA = 1.0;", "COLOR = vec4(vec3(%s), 1.0);" },
	{ "vec2", "ALBEDO = vec3(%s.rg, 0.0); ALPHA = 1.0;", "COLOR = vec4(%s, 0.0, 1.0);" },
	{ "vec3", "ALBEDO = %s; ALPHA = 1.0;", "COLOR = vec4(%s, 1.0);" },
	{ "vec4", "vec4 __sp_v4 = %s; ALBEDO = __sp_v4.rgb; ALPHA = __sp_v4.a;", "COLOR = %s;" },
};

// Built-ins that fragment() can assign, listed by type. The shader never declares these.
const PerShaderType BUILTINS[] = {
	{ "float",
			"NORMAL_MAP_DEPTH DEPTH ALPHA ALPHA_SCISSOR_THRESHOLD ALPHA_HASH_SCALE ALPHA_ANTIALIASING_EDGE "
			"PREMUL_ALPHA_FACTOR METALLIC SPECULAR ROUGHNESS RIM RIM_TINT CLEARCOAT CLEARCOAT_ROUGHNESS "
			"ANISOTROPY SSS_STRENGTH SSS_TRANSMITTANCE_DEPTH SSS_TRANSMITTANCE_BOOST AO AO_LIGHT_AFFECT",
			"NORMAL_MAP_DEPTH" },
	{ "vec2", "ALPHA_TEXTURE_COORDINATE ANISOTROPY_FLOW", "SHADOW_VERTEX VERTEX" },
	{ "vec3",
			"NORMAL NORMAL_MAP LIGHT_VERTEX TANGENT BINORMAL ALBEDO BACKLIGHT EMISSION BENT_NORMAL_MAP",
			"NORMAL NORMAL_MAP LIGHT_VERTEX" },
	{ "vec4", "FOG RADIANCE IRRADIANCE SSS_TRANSMITTANCE_COLOR", "COLOR" },
};

// How far a statement is followed past its first line.
constexpr int MAX_STATEMENT_LINES = 20;

struct Statement {
	String variable;
	int last_line = 0;
};

// Walks up from `line` and hands `visit` each line that has more blocks open than closed below it.
// `visit` returns false to stop, and may reset the balance.
template <typename Visit>
void walk_up_open_blocks(const PackedStringArray &lines, int line, Visit visit) {
	int balance = 0;
	for (int i = line; i >= 0; i--) {
		const String text = lines[i].get_slice("//", 0).strip_edges();
		if (text.is_empty()) {
			continue;
		}
		balance += text.count("}") - text.count("{");
		if (balance < 0 && !visit(text, balance)) {
			return;
		}
	}
}

String enclosing_function(const PackedStringArray &lines, int line) {
	const Ref<RegEx> header = RegEx::create_from_string(R"(void\s+(\w+)\s*\()");
	String name;
	walk_up_open_blocks(lines, line, [&](const String &text, int &) {
		const Ref<RegExMatch> found = header->search(text);
		if (found.is_valid()) {
			name = found->get_string(1);
		}
		return found.is_null();
	});
	return name;
}

bool is_inside_loop(const PackedStringArray &lines, int line) {
	const Ref<RegEx> loop = RegEx::create_from_string(R"(\b(for|while|do)\b)");
	const Ref<RegEx> function = RegEx::create_from_string(R"(\b(?!for\b|while\b|do\b|if\b|else\b|return\b|switch\b)\w+\s+\w+\s*\()");
	bool looped = false;
	walk_up_open_blocks(lines, line, [&](const String &text, int &balance) {
		looped = loop->search(text).is_valid();
		if (looped || function->search(text).is_valid()) {
			return false;
		}
		balance = 0;
		return true;
	});
	return looped;
}

bool closes_something(const String &text) {
	return text.is_empty() || text.ends_with(";") || text.ends_with("{") || text.ends_with("}");
}

// Finds the assignment that covers `line`. It may start above that line and end below it.
bool find_statement(const PackedStringArray &lines, int line, Statement &statement) {
	const Ref<RegEx> assignment = RegEx::create_from_string(R"(([\w.]+)\s*([+\-*/%]?=)(?!=))");

	int first = line;
	Ref<RegExMatch> found = assignment->search(lines[first]);
	while (found.is_null() && first > 0) {
		if (first < line && closes_something(lines[first].strip_edges())) {
			return false;
		}
		found = assignment->search(lines[--first]);
	}

	// An assignment inside a condition or a loop header has no value to show.
	const Ref<RegEx> flow_control = RegEx::create_from_string(R"(^(else\s+)?(if|while|for)\b)");
	if (found.is_null() || flow_control->search(lines[first].strip_edges()).is_valid()) {
		return false;
	}

	const int limit = MIN(first + MAX_STATEMENT_LINES, lines.size() - 1);
	int last = first;
	while (last < limit && !lines[last].strip_edges().ends_with(";")) {
		last++;
	}
	if (!lines[last].strip_edges().ends_with(";") || line > last) {
		return false;
	}

	statement.variable = found->get_string(1).get_slice(".", 0); // "color.rg" previews all of "color".
	statement.last_line = last;
	return true;
}

String declared_type(const PackedStringArray &lines, const Statement &statement, bool spatial) {
	for (const PerShaderType &group : BUILTINS) {
		if (String(spatial ? group.spatial : group.canvas_item).split(" ").has(statement.variable)) {
			return group.type;
		}
	}

	// A type keyword, then no semicolon or call before the name. This also reads "float a, b;".
	const Ref<RegEx> declaration = RegEx::create_from_string(R"(\b(float|vec2|vec3|vec4|int|bool)\b[^(;]*\b)" + statement.variable + R"(\b)");
	for (int i = statement.last_line; i >= 0; i--) {
		const Ref<RegExMatch> found = declaration->search(lines[i].get_slice("//", 0));
		if (found.is_valid()) {
			return found->get_string(1);
		}
	}
	return String();
}

// Closes the blocks that the cut left open.
String close_blocks(String code) {
	for (int open = code.count("{") - code.count("}"); open > 0; open--) {
		code += "\n}";
	}
	return code;
}

Result refuse(const char *reason) {
	return { String(), reason };
}

} // namespace

Result build(const String &source, int line, bool in_comment) {
	const String shader_type = ShaderLanguage::get_shader_type(source);
	const bool spatial = shader_type == "spatial";
	if (!spatial && shader_type != "canvas_item") {
		return refuse(TTRC("For previews, shader type must be CanvasItem or Spatial."));
	}

	const PackedStringArray lines = source.split("\n");
	// The source may be shorter than the editor text the line number came from.
	if (line >= lines.size() || enclosing_function(lines, line) != "fragment") {
		return refuse(TTRC("Previewed line must be inside fragment() function."));
	}
	if (is_inside_loop(lines, line)) {
		return refuse(TTRC("Preview not supported inside loops."));
	}
	Statement statement;
	if (in_comment || !find_statement(lines, line, statement)) {
		return refuse(TTRC("Previewed line must contain an assignment."));
	}

	const String type = declared_type(lines, statement, spatial);
	for (const PerShaderType &output : OUTPUTS) {
		if (type == output.type) {
			PackedStringArray kept = lines.slice(0, statement.last_line + 1);
			kept.append(String(spatial ? output.spatial : output.canvas_item).replace("%s", statement.variable));
			return { close_blocks(String("\n").join(kept)), String() };
		}
	}
	return refuse(TTRC("Preview only available for bool, int, float, vec2, vec3, vec4."));
}

} // namespace ShaderPreviewSource
