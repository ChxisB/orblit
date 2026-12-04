/**************************************************************************/
/*  text_edit_line_cache.cpp                                              */

#include "scene/ui/text_edit.h"
#include "systems/display/accessibility_system.h"

/* Shaping a line and caching what is measured from it. */

namespace {

// A line that was the longest and shrank may no longer be the longest, so the maximum has to be found again later.
void track_maximum(int in_old_value, int in_new_value, int &out_max_value, bool &out_max_dirty) {
	if (in_old_value == out_max_value && in_new_value < in_old_value) {
		out_max_dirty = true;
		return;
	}
	out_max_value = MAX(in_new_value, out_max_value);
}

// The largest measure of the lines that are shown.
template <typename Lines, typename Measure>
int largest_of_visible_lines(const Lines &in_lines, Measure in_measure) {
	int largest = 0;
	for (const auto &line : in_lines) {
		if (!line.hidden) {
			largest = MAX(largest, in_measure(line));
		}
	}
	return largest;
}

} // namespace

int TextEdit::Text::get_max_width() const {
	if (max_line_width_dirty) {
		max_line_width = largest_of_visible_lines(text, [](const Line &in_line) { return in_line.width; });
		max_line_width_dirty = false;
	}
	return max_line_width;
}

int TextEdit::Text::get_line_height() const {
	if (max_line_height_dirty) {
		max_line_height = largest_of_visible_lines(text, [](const Line &in_line) { return in_line.height; });
		max_line_height_dirty = false;
	}
	return max_line_height;
}

Vector<float> TextEdit::_get_tab_stops(const Ref<Font> &in_font, int in_font_size, int in_tab_size) {
	const float space_width = in_font->get_char_size(' ', in_font_size).width + in_font->get_spacing(TextSystem::SPACING_SPACE);
	Vector<float> stops;
	stops.push_back(MAX(1, space_width * in_tab_size));
	return stops;
}

void TextEdit::Text::invalidate_cache(int in_line, bool in_text_changed) {
	RETURN_IF_BAD_INDEX(in_line, (int)text.size());

	Line &text_line = text[in_line];
	_free_accessibility_elements(text_line);
	if (font.is_null()) {
		return; // Not in tree?
	}

	// A change of the text builds the shaped text again. Any other change keeps it and refreshes what depends on the font.
	if (in_text_changed) {
		text_line.data_buf->clear();
		_configure_paragraph(text_line);
		_shape_text(text_line);
		_apply_bidi_override(text_line);
	} else {
		_configure_paragraph(text_line);
		_apply_bidi_override(text_line);
		_refresh_shaped_fonts(text_line);
		_resize_inline_objects(text_line);
	}

	if (tab_size > 0) {
		text_line.data_buf->tab_align(_get_tab_stops(font, font_size, tab_size));
	}
	_update_row_count(text_line);
	_update_height(text_line);
	_update_width(in_line, text_line);
}

void TextEdit::Text::invalidate_all_lines() {
	for (int i = 0; i < (int)text.size(); i++) {
		invalidate_cache(i, false);
	}
}

void TextEdit::Text::invalidate_font() {
	_refresh_all_lines(false);
}

void TextEdit::Text::invalidate_all() {
	_refresh_all_lines(true);
}

void TextEdit::Text::_refresh_all_lines(bool in_text_changed) {
	if (!is_dirty) {
		return;
	}

	max_line_width_dirty = true;
	max_line_height_dirty = true;
	if (font.is_valid() && font_size > 0) {
		font_height = font->get_height(font_size);
	}

	for (int i = 0; i < (int)text.size(); i++) {
		invalidate_cache(i, in_text_changed);
	}
	is_dirty = false;
}

void TextEdit::Text::_free_accessibility_elements(Line &out_line) {
	for (const RID element : out_line.accessibility_text_root_element) {
		if (element.is_valid()) {
			AccessibilitySystem::get_singleton()->free_element(element);
		}
	}
	out_line.accessibility_text_root_element.clear();
}

// Gives the shaped text the layout settings of the editor.
void TextEdit::Text::_configure_paragraph(Line &out_line) {
	BitField<TextSystem::LineBreakFlag> flags = brk_flags;
	if (indent_wrapped_lines) {
		flags.set_flag(TextSystem::BREAK_TRIM_INDENT);
	}

	out_line.data_buf->set_width(width);
	out_line.data_buf->set_direction((TextSystem::Direction)direction);
	out_line.data_buf->set_break_flags(flags);
	out_line.data_buf->set_preserve_control(draw_control_chars);
	out_line.data_buf->set_custom_punctuation(get_enabled_word_separators());
	out_line.indent_ofs = -1.0;
}

Vector2 TextEdit::Text::_get_inline_object_size(float in_width_ratio) const {
	return Vector2(font_height * in_width_ratio, font_height);
}

// Returns what the inline object parser found in a text, or no objects when it has no usable answer.
Array TextEdit::Text::_find_inline_objects(const String &in_text) const {
	if (!inline_object_parser.is_valid()) {
		return Array();
	}
	const Variant parsed = inline_object_parser.call(in_text);
	return parsed.is_array() ? Array(parsed) : Array();
}

// Adds the text to the shaped text. Inline objects take the place of the parts that the parser reports.
void TextEdit::Text::_shape_text(Line &out_line) {
	const String &shown_text = out_line.ime_data.is_empty() ? out_line.data : out_line.ime_data;

	int plain_from = 0;
	for (const Variant &object : _find_inline_objects(shown_text)) {
		if (!_is_inline_info_valid(object)) {
			continue;
		}
		const Dictionary info = object;
		const int column = info["column"];
		const float width_ratio = info["width_ratio"];
		out_line.data_buf->add_string(shown_text.substr(plain_from, column - plain_from), font, font_size, language);
		out_line.data_buf->add_object(info, _get_inline_object_size(width_ratio), INLINE_ALIGNMENT_CENTER, 0);
		plain_from = column;
	}
	out_line.data_buf->add_string(shown_text.substr(plain_from), font, font_size, language);
}

void TextEdit::Text::_apply_bidi_override(Line &out_line) {
	const Array &bidi = out_line.ime_data.is_empty() ? out_line.bidi_override : out_line.ime_bidi_override;
	if (!bidi.is_empty()) {
		TS->shaped_text_set_bidi_override(out_line.data_buf->get_rid(), bidi);
	}
}

void TextEdit::Text::_refresh_shaped_fonts(Line &out_line) {
	const RID shaped = out_line.data_buf->get_rid();
	const int span_count = TS->shaped_get_span_count(shaped);
	for (int span = 0; span < span_count; span++) {
		TS->shaped_set_span_update_font(shaped, span, font->get_rids(), font_size, font->get_opentype_features());
	}
}

void TextEdit::Text::_resize_inline_objects(Line &out_line) {
	for (int row = 0; row < out_line.data_buf->get_line_count(); row++) {
		for (const Variant &object : out_line.data_buf->get_line_objects(row)) {
			if (!_is_inline_info_valid(object)) {
				continue;
			}
			const Dictionary info = object;
			const float width_ratio = info["width_ratio"];
			out_line.data_buf->resize_object(info, _get_inline_object_size(width_ratio), INLINE_ALIGNMENT_CENTER, 0);
		}
	}
}

/* Cached measures of a line. */

void TextEdit::Text::_update_row_count(Line &out_line) {
	const int old_row_count = out_line.line_count;
	out_line.line_count = out_line.data_buf->get_line_count();
	if (!out_line.hidden) {
		total_visible_line_count += out_line.line_count - old_row_count;
	}
}

void TextEdit::Text::_update_height(Line &out_line) {
	const int old_height = out_line.height;
	int tallest_row = font_height;
	for (int row = 0; row < out_line.line_count; row++) {
		tallest_row = MAX(tallest_row, (int)out_line.data_buf->get_line_size(row).y);
	}
	out_line.height = tallest_row;

	if (!out_line.hidden) {
		track_maximum(old_height, out_line.height, max_line_height, max_line_height_dirty);
	}
}

void TextEdit::Text::_update_width(int in_line, Line &out_line) {
	const int old_width = out_line.width;
	out_line.width = get_line_width(in_line);

	if (!out_line.hidden) {
		track_maximum(old_width, out_line.width, max_line_width, max_line_width_dirty);
	}
}
