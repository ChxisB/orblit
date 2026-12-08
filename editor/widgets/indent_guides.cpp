/**************************************************************************/
/*  indent_guides.cpp                                                     */

#include "indent_guides.h"

#include "core/error/error_macros.h"
#include "core/math/math_funcs.h"

Vector<int> IndentGuides::get_depths(const Vector<int> &in_indents_arg, int in_unit) {
	RETURN_VALUE_IF(in_unit < 1, Vector<int>());

	const int count = in_indents_arg.size();
	Vector<int> depths;
	depths.resize(count);
	for (int i = 0; i < count; i++) {
		depths.write[i] = in_indents_arg[i] < 0 ? -1 : in_indents_arg[i] / in_unit;
	}

	int above = 0;
	int line = 0;
	while (line < count) {
		if (depths[line] >= 0) {
			above = depths[line++];
			continue;
		}
		int end = line;
		while (end < count && depths[end] < 0) {
			end++;
		}
		const int fill = MIN(above, end < count ? depths[end] : 0);
		for (; line < end; line++) {
			depths.write[line] = fill;
		}
	}
	return depths;
}

IndentGuides::Span IndentGuides::get_active_span(const Vector<int> &in_depths, int in_line) {
	Span span;
	if (in_line < 0 || in_line >= in_depths.size() || in_depths[in_line] < 1) {
		return span;
	}
	const int depth = in_depths[in_line];
	span.level = depth - 1;
	span.first = in_line;
	span.last = in_line;
	while (span.first > 0 && in_depths[span.first - 1] >= depth) {
		span.first--;
	}
	while (span.last < in_depths.size() - 1 && in_depths[span.last + 1] >= depth) {
		span.last++;
	}
	return span;
}
