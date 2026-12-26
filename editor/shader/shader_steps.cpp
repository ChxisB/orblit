/**************************************************************************/
/*  shader_steps.cpp                                                      */

#include "shader_steps.h"

static const char *SHADER_STEP_START = "// step:";
static const char *SHADER_STEP_END = "// step end";
static const char *SHADER_STEP_OFF = "//~";

// $C is the colour being built and $R runs from 0 in the middle to 1 at the rim.
const ShaderSteps::Kind ShaderSteps::KINDS[6] = {
	{ "color", TTRC("Start color"), "$C = vec3(0.2, 0.6, 1.0);" },
	{ "noise", TTRC("Noise"),
			"{\n"
			"	vec2 cell = floor(UV * 8.0);\n"
			"	vec2 part = smoothstep(vec2(0.0), vec2(1.0), fract(UV * 8.0));\n"
			"	vec2 seed = vec2(12.9898, 78.233);\n"
			"	vec4 corner = vec4(dot(cell, seed), dot(cell + vec2(1.0, 0.0), seed), dot(cell + vec2(0.0, 1.0), seed), dot(cell + vec2(1.0), seed));\n"
			"	corner = fract(sin(corner) * 43758.5453);\n"
			"	$C *= 0.4 + mix(mix(corner.x, corner.y, part.x), mix(corner.z, corner.w, part.x), part.y);\n"
			"}" },
	{ "swirl", TTRC("Swirl"),
			"{\n"
			"	vec2 offset = UV - vec2(0.5);\n"
			"	float turn = atan(offset.y, offset.x) + length(offset) * 12.0 - TIME;\n"
			"	$C *= 0.7 + 0.3 * sin(turn * 3.0);\n"
			"}" },
	{ "rim", TTRC("Rim glow"), "$C = mix($C, vec3(0.4, 0.8, 1.0), pow($R, 3.0));" },
	{ "pulse", TTRC("Pulse"), "$C *= 0.75 + 0.25 * sin(TIME * 3.0);" },
	{ "code", TTRC("Your code"),
			"{\n"
			"	// Write your own lines here.\n"
			"}" },
};

static String _shader_step_block(const ShaderSteps::Kind &in_kind, Shader::Mode in_mode) {
	const bool flat = in_mode == Shader::MODE_CANVAS_ITEM;
	const String body = String(in_kind.body)
								.replace("$C", flat ? "COLOR.rgb" : "ALBEDO")
								.replace("$R", flat ? "clamp(length(UV - vec2(0.5)) * 2.0, 0.0, 1.0)" : "1.0 - clamp(dot(NORMAL, VIEW), 0.0, 1.0)");
	return vformat("\t// step:%s %s\n\t%s\n\t// step end\n", in_kind.id, in_kind.name, body.replace("\n", "\n\t"));
}

// Blanks comments and keeps every position, so braces and words can be searched.
static String _shader_step_mask(const String &in_code) {
	String masked = in_code;
	int at = 0;
	while (true) {
		const int line_at = in_code.find("//", at);
		const int block_at = in_code.find("/*", at);
		if (line_at < 0 && block_at < 0) {
			return masked;
		}
		const bool is_block = line_at < 0 || (block_at >= 0 && block_at < line_at);
		const int start = is_block ? block_at : line_at;
		const int close = is_block ? in_code.find("*/", start + 2) : in_code.find("\n", start);
		at = close < 0 ? in_code.length() : close + (is_block ? 2 : 0);
		for (int i = start; i < at; i++) {
			if (in_code[i] != '\n') {
				masked.ptrw()[i] = ' ';
			}
		}
	}
}

// The position of the brace that closes the block opened after in_from, or -1.
static int _shader_step_find_close(const String &in_masked, int in_from) {
	const int open = in_masked.find("{", in_from);
	if (open < 0) {
		return -1;
	}
	int depth = 0;
	for (int i = open; i < in_masked.length(); i++) {
		depth += in_masked[i] == '{' ? 1 : (in_masked[i] == '}' ? -1 : 0);
		if (depth == 0) {
			return i;
		}
	}
	return -1;
}

static ShaderSteps::Step _shader_step_from_marker(const String &in_marker, int in_line) {
	const String rest = in_marker.trim_prefix(SHADER_STEP_START);
	ShaderSteps::Step step;
	step.id = rest.get_slice(" ", 0);
	step.name = rest.substr(step.id.length()).strip_edges();
	if (step.name.is_empty()) {
		step.name = step.id;
	}
	step.first_line = in_line;
	return step;
}

static bool _shader_step_is_off(const PackedStringArray &in_lines, const ShaderSteps::Step &in_step) {
	bool has_off_line = false;
	for (int i = in_step.first_line + 1; i < in_step.last_line; i++) {
		const String line = in_lines[i].strip_edges();
		if (!line.is_empty() && !line.begins_with(SHADER_STEP_OFF)) {
			return false;
		}
		has_off_line = has_off_line || !line.is_empty();
	}
	return has_off_line;
}

Vector<ShaderSteps::Step> ShaderSteps::read(const String &in_code) {
	const PackedStringArray lines = in_code.split("\n");
	Vector<Step> steps;
	Step step;
	bool is_open = false;
	for (int i = 0; i < lines.size(); i++) {
		const String line = lines[i].strip_edges();
		if (line.begins_with(SHADER_STEP_START)) {
			step = _shader_step_from_marker(line, i);
			is_open = true;
		} else if (is_open && line == SHADER_STEP_END) {
			step.last_line = i;
			step.enabled = !_shader_step_is_off(lines, step);
			steps.push_back(step);
			is_open = false;
		}
	}
	return steps;
}

Vector<ShaderSteps::Setting> ShaderSteps::read_settings(const String &in_code) {
	const PackedStringArray lines = _shader_step_mask(in_code).split("\n");
	Vector<Setting> settings;
	for (int i = 0; i < lines.size(); i++) {
		const String line = lines[i].replace("\t", " ").strip_edges();
		if (!line.begins_with("uniform ") && !line.contains(" uniform ")) {
			continue;
		}
		const String head = line.get_slice(":", 0).get_slice("=", 0).get_slice(";", 0).strip_edges();
		const String name = head.get_slice(" ", head.get_slice_count(" ") - 1).get_slice("[", 0);
		settings.push_back({ name, i });
	}
	return settings;
}

String ShaderSteps::with_step(const String &in_code, const String &in_id, Shader::Mode in_mode) {
	const String masked = _shader_step_mask(in_code);
	const int fragment = masked.find("void fragment");
	const int close = fragment < 0 ? -1 : _shader_step_find_close(masked, fragment);
	for (const Kind &kind : KINDS) {
		if (in_id != kind.id) {
			continue;
		}
		if (fragment < 0) {
			return in_code.strip_edges(false, true) + "\n\nvoid fragment() {\n" + _shader_step_block(kind, in_mode) + "}\n";
		}
		if (close >= 0) {
			return in_code.substr(0, close).strip_edges(false, true) + "\n" + _shader_step_block(kind, in_mode) + in_code.substr(close);
		}
	}
	return in_code;
}

String ShaderSteps::with_enabled(const String &in_code, int in_index, bool in_enabled) {
	const Vector<Step> steps = read(in_code);
	if (in_index < 0 || in_index >= steps.size() || steps[in_index].enabled == in_enabled) {
		return in_code;
	}
	PackedStringArray lines = in_code.split("\n");
	for (int i = steps[in_index].first_line + 1; i < steps[in_index].last_line; i++) {
		const String body = lines[i].strip_edges(true, false);
		if (body.is_empty()) {
			continue;
		}
		const String indent = lines[i].substr(0, lines[i].length() - body.length());
		const String changed = in_enabled ? body.trim_prefix(SHADER_STEP_OFF).trim_prefix(" ") : String(SHADER_STEP_OFF) + " " + body;
		lines.set(i, indent + changed);
	}
	return String("\n").join(lines);
}

String ShaderSteps::with_moved(const String &in_code, int in_index, int in_by) {
	const Vector<Step> steps = read(in_code);
	const int other = in_index + in_by;
	if (in_by == 0 || in_index < 0 || other < 0 || in_index >= steps.size() || other >= steps.size()) {
		return in_code;
	}
	const Step &upper = steps[MIN(in_index, other)];
	const Step &lower = steps[MAX(in_index, other)];
	const PackedStringArray lines = in_code.split("\n");
	PackedStringArray moved = lines.slice(0, upper.first_line);
	moved.append_array(lines.slice(lower.first_line, lower.last_line + 1));
	moved.append_array(lines.slice(upper.last_line + 1, lower.first_line));
	moved.append_array(lines.slice(upper.first_line, upper.last_line + 1));
	moved.append_array(lines.slice(lower.last_line + 1));
	return String("\n").join(moved);
}

String ShaderSteps::without(const String &in_code, int in_index) {
	const Vector<Step> steps = read(in_code);
	if (in_index < 0 || in_index >= steps.size()) {
		return in_code;
	}
	PackedStringArray lines = in_code.split("\n");
	for (int i = steps[in_index].last_line; i >= steps[in_index].first_line; i--) {
		lines.remove_at(i);
	}
	return String("\n").join(lines);
}
