/**************************************************************************/
/*  code_symbols.h                                                        */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// A named block in C-like source: a type, a namespace or a function.
struct CodeSymbol {
	String name;
	// Lines count from zero.
	int line = 0;
	int end_line = 0;
	// The index of the symbol that holds this one, or -1.
	int parent = -1;
};

class CodeSymbols {
public:
	// Symbols come in source order.
	// shortcut: this reads braces, not the grammar. Raw strings, operator names and
	// a call that takes a braced argument are not understood. Use a real parser if
	// a language needs more than a path of names.
	[[nodiscard]] static Vector<CodeSymbol> scan(const String &in_text);

	// The symbols that hold in_line, outermost first, as indexes into in_symbols.
	[[nodiscard]] static Vector<int> get_chain(const Vector<CodeSymbol> &in_symbols, int in_line);
};
