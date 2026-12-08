/**************************************************************************/
/*  indent_guides.h                                                       */

#pragma once

#include "core/containers/vector.h"

// The depth rules behind the vertical lines drawn through the indent of a code editor.
class IndentGuides {
public:
	// The block that holds the caret. A level of -1 means the caret is in no block.
	struct Span {
		int level = -1;
		int first = 0;
		int last = 0;
	};

	// in_indents_arg holds the indent of each line in columns, or -1 for a blank line.
	// The result is the depth of each line in whole indent units. A blank line takes
	// the smaller depth of the code lines around it, so a guide runs through it.
	[[nodiscard]] static Vector<int> get_depths(const Vector<int> &in_indents_arg, int in_unit);

	// The run of lines around in_line that sit at least as deep as in_line.
	[[nodiscard]] static Span get_active_span(const Vector<int> &in_depths, int in_line);
};
