/**************************************************************************/
/*  todo_scanner.h                                                        */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// One marked comment. The line counts from one.
struct TodoItem {
	String marker;
	String text;
	String path;
	int line = 0;
};

// Finds the comments that start with a marker word: TODO, FIXME, BUG, HACK, XXX or NOTE.
class TodoScanner {
public:
	// The marker words, in the order the dock lists them.
	static Vector<String> get_markers();

	// p_delimiters are the comment delimiters of the script's language. A single entry
	// such as "//" is a line comment. An entry such as "/* */" is a block.
	// shortcut: strings are not parsed, so a "//" inside a string starts a comment.
	// Add string handling if a project lists markers that sit in text.
	static Vector<TodoItem> scan_text(const String &p_path, const String &p_text, const Vector<String> &p_delimiters);
};
