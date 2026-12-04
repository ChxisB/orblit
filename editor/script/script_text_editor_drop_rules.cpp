/**************************************************************************/
/*  script_text_editor_drop_rules.cpp                                     */

#include "script_text_editor_drop_rules.h"

#include "core/variant/variant.h"

namespace ScriptDropRules {

String quote(const String &in_text, bool in_single_quotes) {
	String escaped = in_text.c_escape();
	if (!in_single_quotes) {
		escaped = escaped.replace("\\'", "\'");
	}
	return escaped.quote(in_single_quotes ? "'" : "\"");
}

String path_text(const String &in_path, bool in_ascii_only, bool in_single_quotes) {
	for (const String &segment : in_path.split("/")) {
		const bool valid = in_ascii_only ? segment.is_valid_ascii_identifier() : segment.is_valid_unicode_identifier();
		if (!valid) {
			return quote(in_path, in_single_quotes);
		}
	}
	return in_path;
}

static String name_or_file(const String &in_name, const String &in_path) {
	return in_name.is_empty() ? in_path.get_file().get_basename() : in_name;
}

String constant_name(const String &in_resource_name, const String &in_resource_path, bool in_is_script) {
	const String name = name_or_file(in_resource_name, in_resource_path);
	if (in_is_script) {
		return name.to_pascal_case().validate_unicode_identifier();
	}
	return name.to_snake_case().to_upper().validate_unicode_identifier();
}

String variable_name(const String &in_name, const String &in_path) {
	return name_or_file(in_name, in_path).to_snake_case().validate_unicode_identifier();
}

String preload_call(const String &in_path, bool in_single_quotes) {
	return vformat("preload(%s)", quote(in_path, in_single_quotes));
}

String preload_constant(const String &in_constant_name, const String &in_path, bool in_single_quotes) {
	return vformat("const %s = ", in_constant_name) + preload_call(in_path, in_single_quotes);
}

String list_separator(bool in_on_empty_line, const Indent &in_indent) {
	if (!in_on_empty_line) {
		return ", ";
	}
	if (in_indent.spaces) {
		return "\n" + String(" ").repeat(in_indent.level);
	}
	return "\n" + String("\t").repeat(in_indent.level / in_indent.tab_size);
}

} // namespace ScriptDropRules
