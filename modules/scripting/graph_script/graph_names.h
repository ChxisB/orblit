/**************************************************************************/
/*  graph_names.h                                                         */

#pragma once

#include "graph_step_kinds.h"

#include "core/variant/variant.h"

class GraphScript;

// The names a step parameter may hold, so the editor offers a list and the compile suggests a
// fix for a typo. Every function here answers and changes nothing.
namespace GraphNames {

// The text the document gives a source, such as "input_action".
const char *get_source_name(GraphNameSource in_source);

// The names the project and the engine know, sorted. The members are those of in_class and the
// classes above it. A script's own names and files are not listed here, so those give none.
PackedStringArray get_names(GraphNameSource in_source, const StringName &in_class);

// What a parameter of one step may hold, sorted, with the script's own names. Empty for a free
// text parameter, a file and a step that does not exist.
PackedStringArray get_parameter_names(const GraphScript &in_script, const String &in_function, int in_step_arg, const String &in_parameter);

// The name in the list most like in_name_arg, or an empty string when none is close enough.
String find_closest(const String &in_name_arg, const PackedStringArray &in_names);

// Adds the closest name to in_text as a question, so a typo shows its fix.
String with_closest(const String &in_text, const String &in_name_arg, const PackedStringArray &in_names);

} // namespace GraphNames
