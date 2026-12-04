/**************************************************************************/
/*  script_editor_rules.cpp                                               */

#include "editor/script/script_editor_rules.h"

#include "core/math/math_funcs.h"

namespace ScriptEditorRules {

List<String> expand_external_editor_flags(const String &in_flags, const String &in_file, const String &in_project_dir, bool *out_has_file_flag) {
	List<String> args;
	int start = 0;
	int length = 0;
	bool quoted = false;

	// The loop also visits the terminating character, which ends the last argument.
	for (int at = 0; at < in_flags.size(); at++) {
		const char32_t letter = in_flags[at];
		if (letter == '"' && (at == 0 || in_flags[at - 1] != '\\')) {
			start += quoted ? 0 : 1;
			quoted = !quoted;
			continue;
		}
		const bool ends_argument = letter == '\0' || (!quoted && letter == ' ');
		if (!ends_argument) {
			length++;
			continue;
		}

		String arg = in_flags.substr(start, length);
		*out_has_file_flag = *out_has_file_flag || arg.contains("{file}");
		// The paths are inserted here and not before splitting, so spaces and quotes in them cannot split an argument.
		arg = arg.replacen("{project}", in_project_dir);
		args.push_back(arg.replacen("{file}", in_file));

		start = at + 1;
		length = 0;
	}
	return args;
}

int position_after_removal(int in_pos, int in_first, int in_length) {
	if (in_pos >= in_first + in_length) {
		return in_pos - in_length;
	}
	return in_pos >= in_first ? in_first : in_pos;
}

int clamp_history_position(int in_pos, int in_count) {
	return in_count == 0 ? -1 : CLAMP(in_pos, -1, in_count - 1);
}

} //namespace ScriptEditorRules
