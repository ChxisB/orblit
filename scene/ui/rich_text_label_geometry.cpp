/**************************************************************************/
/*  rich_text_label_geometry.cpp                                          */

#include "scene/resources/text_paragraph.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/scroll_bar.h"

/* A paragraph can wrap into several lines on screen. The public API counts
 * those wrapped lines from the top of the document. A paragraph is one entry
 * of `main->lines`. */

/* Distance from the top of one wrapped line to the top of the next. */
float RichTextLabel::_get_subline_pitch(const Ref<TextParagraph> &in_text, int in_subline) const {
	return in_text->get_line_ascent(in_subline) + in_text->get_line_descent(in_subline) + theme_cache.line_separation;
}

/* Finds the paragraph that holds wrapped line `in_line`. Returns its index,
 * or -1 when the line is past the end. `out_first_line` is the number of the
 * paragraph's first wrapped line. */
int RichTextLabel::_find_paragraph_of_line(int in_line, int &out_first_line) const {
	const int paragraph_count = main->first_invalid_line.load();
	int base_line = 0;
	for (int i = 0; i < paragraph_count; i++) {
		MutexLock lock(main->lines[i].text_buf->get_mutex());
		const int wrapped = main->lines[i].text_buf->get_line_count();
		if (in_line < base_line + wrapped) {
			out_first_line = base_line;
			return i;
		}
		base_line += wrapped;
	}
	return -1;
}

/* Finds the vertical offset of wrapped line `in_line`. The line just after a
 * paragraph is also taken to belong to it, and is placed below its last line. */
bool RichTextLabel::_find_line_top(int in_line, float &out_top) const {
	const int paragraph_count = main->first_invalid_line.load();
	int base_line = 0;
	for (int i = 0; i < paragraph_count; i++) {
		const Line &paragraph = main->lines[i];
		MutexLock lock(paragraph.text_buf->get_mutex());
		const int wrapped = paragraph.text_buf->get_line_count();
		if (base_line <= in_line && in_line <= base_line + wrapped) {
			float height_above = 0.f;
			for (int j = 0; j < in_line - base_line; j++) {
				height_above += _get_subline_pitch(paragraph.text_buf, j);
			}
			out_top = paragraph.offset.y + height_above;
			return true;
		}
		base_line += wrapped;
	}
	return false;
}

void RichTextLabel::scroll_to_line(int in_line) {
	if (in_line <= 0) {
		vscroll->set_value(0);
		queue_accessibility_update();
		return;
	}
	_validate_line_caches();

	float top = 0.f;
	vscroll->set_value(_find_line_top(in_line, top) ? top : vscroll->get_max());
	queue_accessibility_update();
}

float RichTextLabel::get_line_offset(int in_line) {
	_validate_line_caches();

	float top = 0.f;
	_find_line_top(in_line, top);
	return top;
}

Vector2i RichTextLabel::get_line_range(int in_line) {
	_validate_line_caches();

	int base_line = 0;
	const int paragraph_index = _find_paragraph_of_line(in_line, base_line);
	if (paragraph_index < 0) {
		return Vector2i();
	}

	const Line &paragraph = main->lines[paragraph_index];
	MutexLock lock(paragraph.text_buf->get_mutex());
	Vector2i range = paragraph.text_buf->get_line_range(in_line - base_line);
	if (paragraph.last_line) {
		range.y--; // The zero-width space added after the last line is not text.
	}
	return Vector2i(paragraph.char_offset, paragraph.char_offset) + range;
}

int RichTextLabel::get_line_height(int in_line) const {
	const_cast<RichTextLabel *>(this)->_validate_line_caches();

	int base_line = 0;
	const int paragraph_index = _find_paragraph_of_line(in_line, base_line);
	if (paragraph_index < 0) {
		return 0;
	}

	const Ref<TextParagraph> &line_text = main->lines[paragraph_index].text_buf;
	MutexLock lock(line_text->get_mutex());
	return _get_subline_pitch(line_text, in_line - base_line);
}

int RichTextLabel::get_line_width(int in_line) const {
	const_cast<RichTextLabel *>(this)->_validate_line_caches();

	int base_line = 0;
	const int paragraph_index = _find_paragraph_of_line(in_line, base_line);
	if (paragraph_index < 0) {
		return 0;
	}

	const Ref<TextParagraph> &line_text = main->lines[paragraph_index].text_buf;
	MutexLock lock(line_text->get_mutex());
	return line_text->get_line_width(in_line - base_line);
}

float RichTextLabel::get_selection_line_offset() const {
	if (!selection.active || !selection.from_frame || selection.from_line < 0 || selection.from_line >= int(selection.from_frame->lines.size())) {
		return -1.0;
	}

	const Line &paragraph = selection.from_frame->lines[selection.from_line];
	float offset = paragraph.offset.y;

	/* Skip the wrapped lines above the one that holds the start of the selection. */
	for (int i = 0; i < paragraph.text_buf->get_line_count(); i++) {
		const Vector2i range = paragraph.text_buf->get_line_range(i);
		if (range.x <= selection.from_char && range.y >= selection.from_char) {
			break;
		}
		offset += _get_subline_pitch(paragraph.text_buf, i);
	}

	/* A table cell sits inside a line of its parent frame, so those offsets add up. */
	for (const ItemFrame *frame = selection.from_frame; frame->parent_frame; frame = frame->parent_frame) {
		offset += frame->parent_frame->lines[frame->line].offset.y;
	}
	return offset;
}

int RichTextLabel::_find_paragraph_with_char(int in_char) const {
	const int paragraph_count = main->first_invalid_line.load();
	for (int i = 0; i < paragraph_count; i++) {
		const Line &paragraph = main->lines[i];
		if (paragraph.char_offset <= in_char && in_char < paragraph.char_offset + paragraph.char_count) {
			return i;
		}
	}
	return -1;
}

int RichTextLabel::get_character_paragraph(int in_char) {
	_validate_line_caches();
	return _find_paragraph_with_char(in_char);
}

int RichTextLabel::get_character_line(int in_char) {
	_validate_line_caches();

	const int paragraph_index = _find_paragraph_with_char(in_char);
	if (paragraph_index < 0) {
		return -1;
	}

	int lines_above = 0;
	for (int i = 0; i < paragraph_index; i++) {
		MutexLock lock(main->lines[i].text_buf->get_mutex());
		lines_above += main->lines[i].text_buf->get_line_count();
	}

	const Line &paragraph = main->lines[paragraph_index];
	MutexLock lock(paragraph.text_buf->get_mutex());
	const int wrapped = paragraph.text_buf->get_line_count();
	for (int i = 0; i < wrapped; i++) {
		const Vector2i range = paragraph.text_buf->get_line_range(i);
		if (paragraph.char_offset + range.x <= in_char && in_char < paragraph.char_offset + range.y) {
			return lines_above + i;
		}
		if (paragraph.char_offset + range.x > in_char && lines_above + i > 0) {
			return lines_above + i - 1; // Between two lines, for example a space dropped at a wrap.
		}
	}
	return lines_above + MAX(wrapped - 1, 0);
}

/* Characters that an item adds to the text, as the layout counts them. */
int RichTextLabel::_get_item_char_count(const Item *in_item) {
	switch (in_item->type) {
		case ITEM_TEXT:
			return static_cast<const ItemText *>(in_item)->text.length();
		case ITEM_NEWLINE:
		case ITEM_IMAGE:
			return 1;
		default:
			return 0;
	}
}

int RichTextLabel::get_total_character_count() const {
	// The `char_count` of the lines is not used. It leaves out hidden characters.
	int total = 0;
	for (Item *it = main; it; it = _get_next_item(it, true)) {
		total += _get_item_char_count(it);
	}
	return total;
}

String RichTextLabel::get_parsed_text() const {
	String txt;
	for (Item *it = main; it; it = _get_next_item(it, true)) {
		switch (it->type) {
			case ITEM_DROPCAP:
				txt += static_cast<const ItemDropcap *>(it)->text;
				break;
			case ITEM_INDENT:
			case ITEM_LIST:
				txt += "\t";
				break;
			default:
				txt += _get_item_text(it);
				break;
		}
	}
	return txt;
}

int RichTextLabel::get_content_height() const {
	const_cast<RichTextLabel *>(this)->_validate_line_caches();

	const int paragraph_count = main->first_invalid_line.load();
	if (paragraph_count == 0) {
		return 0;
	}

	const Line &last = main->lines[paragraph_count - 1];
	MutexLock lock(last.text_buf->get_mutex());
	const float bottom = last.offset.y + last.text_buf->get_size().y;
	const int wrapped = last.text_buf->get_line_count();
	if (theme_cache.line_separation < 0) {
		// A negative separation is not applied after the last line, so that the text is not cut off.
		return int(bottom + (wrapped - 1) * theme_cache.line_separation);
	}
	return int(bottom + wrapped * theme_cache.line_separation + theme_cache.paragraph_separation);
}

/* The width of the widest line if nothing wrapped, but at most the room that
 * the maximum size leaves next to the style. */
int RichTextLabel::_get_capped_natural_width(float in_style_width) const {
	const_cast<RichTextLabel *>(this)->_validate_line_caches();

	int natural_width = 0;
	const int paragraph_count = main->first_invalid_line.load();
	for (int i = 0; i < paragraph_count; i++) {
		MutexLock lock(main->lines[i].text_buf->get_mutex());
		natural_width = MAX(natural_width, int(Math::ceil(main->lines[i].offset.x + main->lines[i].text_buf->get_non_wrapped_size().x)));
	}

	const int room = MAX(int(get_combined_maximum_size().x - in_style_width), 1);
	return MIN(natural_width, room);
}

Size2 RichTextLabel::get_minimum_size() const {
	const Size2 style_size = theme_cache.normal_style->get_minimum_size();
	const bool wraps = autowrap_mode != TextSystem::AUTOWRAP_OFF;
	const bool wraps_to_max_width = wraps && get_combined_maximum_size().x > 0.0;

	Size2 min_size;
	if (fit_content) {
		if (!wraps_to_max_width) {
			min_size.x = get_content_width();
		}
		if (!resize_font_to_fit) {
			min_size.y = get_content_height();
		}
	}
	if (resize_font_to_fit) {
		min_size.height = MAX(min_size.height, theme_cache.normal_font->get_height(minimum_font_size));
	}
	if (wraps_to_max_width) {
		min_size.x = _get_capped_natural_width(style_size.width);
	}

	if (!wraps) {
		return style_size + min_size;
	}
	// A wrapping label can shrink to one pixel unless a maximum width gives it a natural width.
	return style_size + Size2(wraps_to_max_width ? MAX(1, min_size.x) : 1, min_size.height);
}
