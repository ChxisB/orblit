/**************************************************************************/
/*  shader_steps.h                                                        */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"
#include "scene/resources/shader.h"

// A step is a block in fragment() between "// step:<id> <name>" and "// step end".
// The code is the only record of the steps, so hand edits survive.
class ShaderSteps final {
public:
	struct Kind {
		const char *id;
		const char *name;
		const char *body;
	};

	struct Step {
		String id;
		String name;
		int first_line = 0;
		int last_line = 0;
		bool enabled = true;
	};

	struct Setting {
		String name;
		int line = 0;
	};

	static const Kind KINDS[6];

	static bool supports(Shader::Mode in_mode) { return in_mode == Shader::MODE_SPATIAL || in_mode == Shader::MODE_CANVAS_ITEM; }
	static Vector<Step> read(const String &in_code);
	static Vector<Setting> read_settings(const String &in_code);

	// Each returns the changed code, or the code as it was when there is nothing to do.
	static String with_step(const String &in_code, const String &in_id, Shader::Mode in_mode);
	static String with_enabled(const String &in_code, int in_index, bool in_enabled);
	static String with_moved(const String &in_code, int in_index, int in_by);
	static String without(const String &in_code, int in_index);
};
