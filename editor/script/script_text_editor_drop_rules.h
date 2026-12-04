/**************************************************************************/
/*  script_text_editor_drop_rules.h                                       */

#pragma once

#include "core/string/ustring.h"

// How the text that a drop leaves in a script is written. The editor looks up the resources and
// nodes. These rules only turn names and paths into text.
namespace ScriptDropRules {

// Puts a path or a name in quotes of the style the project uses. A double quoted text needs no
// escape for a single quote, and the other way round.
String quote(const String &in_text, bool in_single_quotes);

// The text of a path as it must stand in a script. A path with a segment that is no identifier is
// quoted. Node paths of the plain drop need identifiers made of ASCII only.
String path_text(const String &in_path, bool in_ascii_only, bool in_single_quotes);

// The name of a constant for a preloaded resource. A script becomes a class like name, anything
// else an upper case constant. An unnamed resource takes the name of its file.
String constant_name(const String &in_resource_name, const String &in_resource_path, bool in_is_script);

// The name of a variable for a resource or a node. An unnamed one takes the name of its file.
String variable_name(const String &in_name, const String &in_path);

// preload("path"), and a constant that holds it.
String preload_call(const String &in_path, bool in_single_quotes);
String preload_constant(const String &in_constant_name, const String &in_path, bool in_single_quotes);

// What goes between the parts of a dropped list. On an empty line each part gets a line of its own
// at the indent of that line.
struct Indent {
	int level = 0;
	int tab_size = 4;
	bool spaces = true;
};

String list_separator(bool in_on_empty_line, const Indent &in_indent);

} // namespace ScriptDropRules
