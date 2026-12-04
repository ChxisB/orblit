/**************************************************************************/
/*  rich_text_label_visibility.cpp                                        */

#include "scene/resources/text_paragraph.h"
#include "scene/ui/rich_text_label.h"

/* Returns the last paragraph that holds character `in_char`, or
 * `in_line_count` when none does. That value sorts after every paragraph. */
int RichTextLabel::_find_line_with_char(int in_char, int in_line_count) const {
	for (int i = in_line_count - 1; i >= 0; i--) {
		const Line &paragraph = main->lines[i];
		if (paragraph.char_offset <= in_char && in_char < paragraph.char_offset + paragraph.char_count) {
			return i;
		}
	}
	return in_line_count;
}

/* Places paragraphs `in_first` up to `in_end` one under the other, from
 * `io_top`. On return `io_top` is the offset below the last one. */
void RichTextLabel::_stack_lines(int in_first, int in_end, float &io_top) {
	for (int i = in_first; i < in_end; i++) {
		main->lines[i].offset.y = io_top;
		io_top = _calculate_line_vertical_offset(main->lines[i]);
	}
}

/* With characters shown before shaping, a change of the visible count only
 * changes the shaped text of the paragraphs that hold the old and the new
 * last visible character. Those two are shaped again and the paragraphs
 * between and after them are moved. */
void RichTextLabel::_reflow_for_visible_characters(int in_previous_visible) {
	if (visible_chars_behavior != TextSystem::VC_CHARS_BEFORE_SHAPING || visible_characters == in_previous_visible) {
		return;
	}

	const int line_count = main->first_invalid_line.load();
	const int old_line = _find_line_with_char(in_previous_visible < 0 ? get_total_character_count() : in_previous_visible, line_count);
	const int new_line = _find_line_with_char(visible_characters < 0 ? get_total_character_count() : visible_characters, line_count);
	const int first = MIN(new_line, old_line);
	const int second = MAX(new_line, old_line);

	const int wrap_width = int(_get_text_rect().get_size().width - scroll_w);
	const auto shape_again = [&](int in_line, float in_top) {
		int char_offset = main->lines[in_line].char_offset;
		return _shape_line({ main, in_line, wrap_width, in_top }, _normal_font(theme_cache.normal_font_size), char_offset);
	};

	float top = first == 0 ? 0 : _calculate_line_vertical_offset(main->lines[first - 1]);
	if (first < line_count) {
		top = shape_again(first, top);
	}
	_stack_lines(first + 1, second, top);
	if (first != second && second < line_count) {
		top = shape_again(second, top);
	}
	_stack_lines(second + 1, line_count, top);
}

void RichTextLabel::set_visible_characters(int in_visible) {
	if (visible_characters == in_visible) {
		return;
	}
	_stop_thread();

	const int previous = visible_characters;
	visible_characters = in_visible;
	if (in_visible == -1) {
		visible_ratio = 1;
	} else {
		const int total = get_total_character_count();
		if (total > 0) {
			visible_ratio = float(in_visible) / float(total);
		}
	}

	_reflow_for_visible_characters(previous);
	_update_follow_vc();
	queue_redraw();
}

void RichTextLabel::set_visible_ratio(float in_ratio) {
	if (visible_ratio == in_ratio) {
		return;
	}
	_stop_thread();

	const int previous = visible_characters;
	if (in_ratio >= 1.0) {
		visible_characters = -1;
		visible_ratio = 1.0;
	} else if (in_ratio < 0.0) {
		visible_characters = 0;
		visible_ratio = 0.0;
	} else {
		visible_characters = get_total_character_count() * in_ratio;
		visible_ratio = in_ratio;
	}

	_reflow_for_visible_characters(previous);
	_update_follow_vc();
	queue_redraw();
}
