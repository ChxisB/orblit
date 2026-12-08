/**************************************************************************/
/*  indent_guides.cpp                                                     */

#include "indent_guides.h"

#include "core/error/error_macros.h"
#include "core/math/math_funcs.h"

Vector<int> IndentGuides::get_depths(const Vector<int> &p_indents, int p_unit) {
	ERR_FAIL_COND_V(p_unit < 1, Vector<int>());

	const int count = p_indents.size();
	Vector<int> depths;
	depths.resize(count);
	for (int i = 0; i < count; i++) {
		depths.write[i] = p_indents[i] < 0 ? -1 : p_indents[i] / p_unit;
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

IndentGuides::Span IndentGuides::get_active_span(const Vector<int> &p_depths, int p_line) {
	Span span;
	if (p_line < 0 || p_line >= p_depths.size() || p_depths[p_line] < 1) {
		return span;
	}
	const int depth = p_depths[p_line];
	span.level = depth - 1;
	span.first = p_line;
	span.last = p_line;
	while (span.first > 0 && p_depths[span.first - 1] >= depth) {
		span.first--;
	}
	while (span.last < p_depths.size() - 1 && p_depths[span.last + 1] >= depth) {
		span.last++;
	}
	return span;
}
