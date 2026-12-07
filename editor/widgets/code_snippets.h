/**************************************************************************/
/*  code_snippets.h                                                       */

#pragma once

#include "core/containers/vector.h"
#include "core/math/vector2i.h"
#include "core/string/ustring.h"

// A group of text the code editors paste at the caret. The name is one word, so a person
// can type it and expand it. The group is empty for every editor, or names one, such as shader.
struct CodeSnippet {
	String name;
	String group;
	String description;
	String body;
};

// A part of an expanded snippet the person fills in. Both numbers count characters of the text.
struct CodeSnippetHole {
	int start = 0;
	int length = 0;
};

// What an expansion needs besides the snippet. The indent starts every line after the first.
// Each tab that starts a body line becomes the indent unit. The words fill placeholders.
struct CodeSnippetContext {
	Vector<String> args;
	String selection;
	String indent;
	String indent_unit;
};

struct CodeSnippetResult {
	String text;
	Vector<CodeSnippetHole> holes;
	// Where the caret ends after the last hole. It is the text length when the body has no marker.
	int end = 0;
};

// The body holds placeholders. {name} and {name=default} are filled by the words typed after
// the snippet name, in the order the names first appear. A name with no word becomes a hole
// that holds its default. {selection} is the selected text. |CURSOR| marks where the caret ends.
// {{ gives a literal brace, for text such as {{name}.
class CodeSnippets {
public:
	static Vector<CodeSnippet> get_built_in();

	// The project file maps a name to a group, a description and a body. The body is a
	// text or an array of lines. A bad entry is skipped with a warning.
	static Vector<CodeSnippet> read_file(const String &p_text);

	// The snippets of one group and of every group. A project snippet hides a built-in of the same name.
	static Vector<CodeSnippet> get_for_group(const String &p_group, const String &p_file_text);

	static bool is_valid_name(const String &p_name);

	// The text of a project file that also holds the snippet. It is empty when
	// p_file_text is not a JSON object, so the caller does not replace a file it cannot read.
	static String add_to_file(const String &p_file_text, const CodeSnippet &p_snippet);

	// shortcut: a name that appears twice is a hole only at its first place, and the other places
	// do not follow what the person types. Mirror them if people ask for it.
	// shortcut: the lines of a {selection} keep the indent they had.
	static CodeSnippetResult expand(const CodeSnippet &p_snippet, const CodeSnippetContext &p_context);

	// Removes p_indent from the start of every line and writes the rest of the indent as tabs, so a
	// block saved at one depth expands at any depth. The text is not escaped.
	static String dedent(const String &p_text, const String &p_indent, const String &p_indent_unit);

	// The column (x) and line (y) of a character of p_text.
	static Point2i get_position(const String &p_text, int p_index);
};
