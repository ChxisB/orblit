/**************************************************************************/
/*  script_text_editor_color_rules.h                                      */

#pragma once

#include "core/containers/vector.h"
#include "core/math/color.h"
#include "core/string/ustring.h"

// Finds Color constructors in one line of script text, and writes a color back as each form of
// constructor. Nothing here touches a widget, so the rules can be tested alone.
namespace ScriptColorRules {

// The values follow the order of constructor_texts(), so a form doubles as an index into it.
enum class Form {
	COMPONENTS,
	STRING,
	HSV,
	OK_HSL,
	BYTES,
	HEX,
};

struct Literal {
	int column = 0;
	int last_column = 0;
	Color color;
	Form form = Form::COMPONENTS;
};

// Only literals with plain numbers or one quoted string are returned. A call with an expression for
// an argument is left alone, because replacing it would change what the script computes.
Vector<Literal> find_literals(const String &in_line);

// The color as the text of every form, in the order of Form.
Vector<String> constructor_texts(const Color &in_color);

} // namespace ScriptColorRules
