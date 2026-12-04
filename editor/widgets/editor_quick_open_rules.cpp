/**************************************************************************/
/*  editor_quick_open_rules.cpp                                           */

#include "editor_quick_open_rules.h"

#include "core/math/math_funcs.h"

namespace QuickOpenRules {

static constexpr int LIST_PAGE_ITEMS = 10;
static constexpr int GRID_PAGE_ROWS = 3;

Vector2i get_folder_highlight(const Vector2i &in_match, int in_dir_index) {
	if (in_match.x >= in_dir_index || in_match.y < 1) {
		return { -1, -1 };
	}
	return { in_match.x, MIN(in_match.x + in_match.y, in_dir_index) - in_match.x };
}

Vector2i get_file_name_highlight(const Vector2i &in_match, int in_dir_index) {
	const int end = in_match.x + in_match.y;
	if (end <= in_dir_index || in_match.y < 1) {
		return { -1, -1 };
	}
	const int name_start = in_dir_index + 1; // Past the slash.
	const int start = MAX(in_match.x, name_start);
	return { start - name_start, end - start };
}

// One item on or back, going round at either end.
static int quick_open_wrapped_step(int in_index, int in_step, int in_last) {
	const int edge = in_step < 0 ? 0 : in_last;
	if (in_index == edge) {
		return in_last - edge;
	}
	return in_index + in_step;
}

int step_list_selection(Key in_key, int in_index, int in_count) {
	const int last = in_count - 1;
	switch (in_key) {
		case Key::UP:
			return quick_open_wrapped_step(in_index, -1, last);
		case Key::DOWN:
			return quick_open_wrapped_step(in_index, 1, last);
		case Key::PAGEUP:
			return CLAMP(in_index - LIST_PAGE_ITEMS, 0, last);
		case Key::PAGEDOWN:
			return CLAMP(in_index + LIST_PAGE_ITEMS, 0, last);
		default:
			return in_index;
	}
}

int step_grid_selection(Key in_key, int in_index, int in_count, int in_columns) {
	const int last = in_count - 1;
	switch (in_key) {
		case Key::LEFT:
			return quick_open_wrapped_step(in_index, -1, last);
		case Key::RIGHT:
			return quick_open_wrapped_step(in_index, 1, last);
		case Key::UP:
			// Only the very first item goes round. The rest of the top row stops at it.
			return in_index == 0 ? last : CLAMP(in_index - in_columns, 0, last);
		case Key::DOWN:
			return in_index == last ? 0 : CLAMP(in_index + in_columns, 0, last);
		case Key::PAGEUP:
			return CLAMP(in_index - GRID_PAGE_ROWS * in_columns, 0, last);
		case Key::PAGEDOWN:
			return CLAMP(in_index + GRID_PAGE_ROWS * in_columns, 0, last);
		default:
			return in_index;
	}
}

bool is_scene_file(const String &in_path) {
	return in_path.has_extension("oscn") || in_path.has_extension("oscnb") || in_path.has_extension("oresb");
}

} // namespace QuickOpenRules
