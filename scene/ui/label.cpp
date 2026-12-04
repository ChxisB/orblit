/**************************************************************************/
/*  label.cpp                                                             */

#include "label.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/stage.h"
#include "scene/theme/theme_db.h"
#include "systems/display/accessibility_system.h"
#include "systems/rendering/rendering_system.h"
#include "systems/text/text_system.h"

// The glyphs of one shaped line, with the ellipsis that stands in for trimmed ones.
struct LineGlyphs {
	const Glyph *glyphs = nullptr;
	int count = 0;
	const Glyph *ellipsis = nullptr;
	int ellipsis_count = 0;
	int ellipsis_pos = -1;
	int trim_pos = -1;
	bool right_to_left = false;
	int paragraph_start = 0;
};

// Which glyphs the visible characters setting leaves out.
struct GlyphLimits {
	bool by_character = false;
	bool from_left = false;
	bool from_right = false;
	int characters = 0;
	int glyphs = 0;
	int total_glyphs = 0;

	bool hides(const Glyph &in_glyph, int in_paragraph_start, int in_drawn) const {
		return (by_character && in_glyph.end + in_paragraph_start > characters) ||
				(from_left && in_drawn >= glyphs) ||
				(from_right && in_drawn < total_glyphs - glyphs);
	}
};

static LineGlyphs _get_line_glyphs(const RID &in_line_rid) {
	LineGlyphs line;
	line.glyphs = TS->shaped_text_get_glyphs(in_line_rid);
	line.count = TS->shaped_text_get_glyph_count(in_line_rid);
	line.ellipsis_pos = TS->shaped_text_get_ellipsis_pos(in_line_rid);
	line.trim_pos = TS->shaped_text_get_trim_pos(in_line_rid);
	line.ellipsis = TS->shaped_text_get_ellipsis_glyphs(in_line_rid);
	line.ellipsis_count = TS->shaped_text_get_ellipsis_glyph_count(in_line_rid);
	return line;
}

template <typename Visitor>
static void _visit_repeats(const Glyph &in_glyph, Visitor &in_visit) {
	for (int i = 0; i < in_glyph.repeat; i++) {
		in_visit(in_glyph);
	}
}

// Calls visit for each glyph in drawing order, as many times as the glyph repeats.
// A right to left line leads with its ellipsis.
template <typename Visitor>
static void _for_each_glyph(const LineGlyphs &in_line, Visitor in_visit) {
	const bool has_ellipsis = in_line.ellipsis_pos >= 0;
	if (in_line.right_to_left && has_ellipsis) {
		for (int i = in_line.ellipsis_count - 1; i >= 0; i--) {
			_visit_repeats(in_line.ellipsis[i], in_visit);
		}
	}

	const bool trimmed = in_line.trim_pos >= 0;
	const int first = trimmed && in_line.right_to_left ? in_line.trim_pos : 0;
	const int last = trimmed && !in_line.right_to_left ? MIN(in_line.count, in_line.trim_pos) : in_line.count;
	for (int i = first; i < last; i++) {
		_visit_repeats(in_line.glyphs[i], in_visit);
	}

	if (!in_line.right_to_left && has_ellipsis) {
		for (int i = 0; i < in_line.ellipsis_count; i++) {
			_visit_repeats(in_line.ellipsis[i], in_visit);
		}
	}
}

// Automatic counting starts at the side the layout reads from.
static GlyphLimits _get_glyph_limits(int in_characters, TextSystem::VisibleCharactersBehavior in_behavior, bool in_rtl_layout, int in_total_glyphs) {
	const bool limited = in_characters >= 0;
	const bool automatic = in_behavior == TextSystem::VC_GLYPHS_AUTO;
	GlyphLimits limits;
	limits.by_character = limited && in_behavior == TextSystem::VC_CHARS_AFTER_SHAPING;
	limits.from_left = limited && (in_behavior == TextSystem::VC_GLYPHS_LTR || (automatic && !in_rtl_layout));
	limits.from_right = limited && (in_behavior == TextSystem::VC_GLYPHS_RTL || (automatic && in_rtl_layout));
	limits.characters = in_characters;
	limits.total_glyphs = in_total_glyphs;
	return limits;
}

// The x position and width of the character at an offset into the paragraph of the line.
static bool _try_measure_character(const RID &in_line_rid, int in_offset, float &out_x, float &out_width) {
	const Glyph *glyphs = TS->shaped_text_get_glyphs(in_line_rid);
	const int count = TS->shaped_text_get_glyph_count(in_line_rid);

	float x = 0.0f;
	for (int i = 0; i < count; i++) {
		const Glyph &glyph = glyphs[i];
		const bool is_space = (glyph.flags & TextSystem::GRAPHEME_IS_SPACE) == TextSystem::GRAPHEME_IS_SPACE;
		const bool is_character = glyph.count > 0 && (glyph.index != 0 || is_space);
		if (is_character && in_offset >= glyph.start && in_offset < glyph.end) {
			float width = 0.f;
			for (int k = 0; k < glyph.count; k++) {
				width += glyphs[i + k].advance;
			}
			out_x = x;
			out_width = width;
			return true;
		}
		x += glyph.advance * glyph.repeat;
	}
	return false;
}

static BitField<TextSystem::LineBreakFlag> _break_flags(TextSystem::AutowrapMode in_mode) {
	switch (in_mode) {
		case TextSystem::AUTOWRAP_WORD_SMART:
			return TextSystem::BREAK_WORD_BOUND | TextSystem::BREAK_ADAPTIVE | TextSystem::BREAK_MANDATORY;
		case TextSystem::AUTOWRAP_WORD:
			return TextSystem::BREAK_WORD_BOUND | TextSystem::BREAK_MANDATORY;
		case TextSystem::AUTOWRAP_ARBITRARY:
			return TextSystem::BREAK_GRAPHEME_BOUND | TextSystem::BREAK_MANDATORY;
		default:
			return TextSystem::BREAK_MANDATORY;
	}
}

Ref<Font> Label::_get_font() const {
	return (settings.is_valid() && settings->get_font().is_valid()) ? settings->get_font() : theme_cache.font;
}

int Label::_get_font_height() const {
	return _get_font()->get_height(get_rendered_font_size());
}

int Label::_get_base_font_size() const {
	return settings.is_valid() ? settings->get_font_size() : theme_cache.font_size;
}

int Label::_get_line_spacing() const {
	return settings.is_valid() ? settings->get_line_spacing() : theme_cache.line_spacing;
}

int Label::_get_paragraph_spacing() const {
	return settings.is_valid() ? settings->get_paragraph_spacing() : theme_cache.paragraph_spacing;
}

Label::LineExtent Label::_get_line_extent(const RID &in_line_rid, int in_font_height) {
	LineExtent extent;
	extent.ascent = TS->shaped_text_get_ascent(in_line_rid);
	extent.descent = TS->shaped_text_get_descent(in_line_rid);
	if (extent.ascent + extent.descent < in_font_height) {
		const double missing = in_font_height - (extent.ascent + extent.descent);
		extent.ascent += missing / 2;
		extent.descent += missing - (missing / 2);
	}
	return extent;
}

// True when text that does not fit is cut off, so the label need not grow for it.
bool Label::_trims_text() const {
	return clip || overrun_behavior != TextSystem::OVERRUN_NO_TRIMMING;
}

void Label::_dirty_lines() {
	for (Paragraph &paragraph : paragraphs) {
		paragraph.lines_dirty = true;
	}
}

void Label::_dirty_shaping() {
	for (Paragraph &paragraph : paragraphs) {
		paragraph.dirty = true;
	}
}

// Something outside the label can invalidate shaped text, such as a change to the font.
void Label::_dirty_unready_text() {
	for (Paragraph &paragraph : paragraphs) {
		if (!TS->shaped_text_is_ready(paragraph.text_rid)) {
			paragraph.dirty = true;
		}
		for (const RID &line_rid : paragraph.lines_rid) {
			if (!TS->shaped_text_is_ready(line_rid)) {
				paragraph.lines_dirty = true;
				break;
			}
		}
	}
}

void Label::_update_trimmed_sizes() {
	if (_trims_text()) {
		update_minimum_size();
	}
	update_desired_size();
}

void Label::set_autowrap_mode(TextSystem::AutowrapMode in_mode) {
	if (autowrap_mode == in_mode) {
		return;
	}
	autowrap_mode = in_mode;
	_dirty_lines();
	queue_redraw();
	update_configuration_warnings();
	_update_trimmed_sizes();
}

TextSystem::AutowrapMode Label::get_autowrap_mode() const {
	return autowrap_mode;
}

void Label::set_autowrap_trim_flags(BitField<TextSystem::LineBreakFlag> in_flags_arg) {
	if (autowrap_flags_trim == (in_flags_arg & TextSystem::BREAK_TRIM_MASK)) {
		return;
	}
	autowrap_flags_trim = in_flags_arg & TextSystem::BREAK_TRIM_MASK;
	_dirty_lines();
	queue_redraw();
	update_configuration_warnings();
	_update_trimmed_sizes();
}

BitField<TextSystem::LineBreakFlag> Label::get_autowrap_trim_flags() const {
	return autowrap_flags_trim;
}

void Label::set_justification_flags(BitField<TextSystem::JustificationFlag> in_flags_arg) {
	if (jst_flags == in_flags_arg) {
		return;
	}
	jst_flags = in_flags_arg;
	_dirty_lines();
	queue_redraw();
}

BitField<TextSystem::JustificationFlag> Label::get_justification_flags() const {
	return jst_flags;
}

void Label::set_uppercase(bool in_uppercase) {
	if (uppercase == in_uppercase) {
		return;
	}
	uppercase = in_uppercase;
	text_dirty = true;
	queue_accessibility_update();
	queue_redraw();
}

bool Label::is_uppercase() const {
	return uppercase;
}

int Label::get_line_height(int in_line) const {
	const Ref<Font> font = _get_font();
	const int font_size = get_rendered_font_size();
	const int font_height = font->get_height(font_size);
	if (in_line >= 0 && in_line < total_line_count) {
		const LineExtent extent = _get_line_extent(get_line_rid(in_line), font_height);
		return extent.ascent + extent.descent;
	}
	if (total_line_count == 0) {
		return font->get_height(font_size);
	}

	// With no line named, the tallest one.
	int tallest = font_height;
	for (const Paragraph &paragraph : paragraphs) {
		for (const RID &line_rid : paragraph.lines_rid) {
			tallest = MAX(tallest, TS->shaped_text_get_size(line_rid).y);
		}
	}
	return tallest;
}

int Label::_get_column_width(int &out_maximum_width) const {
	const Ref<StyleBox> style = theme_cache.normal_style;
	const int width = (get_size().width - style->get_minimum_size().width);
	const float combined_maximum_width = get_combined_maximum_size().x;

	out_maximum_width = -1;
	if (autowrap_mode == TextSystem::AUTOWRAP_OFF || !(combined_maximum_width > 0)) {
		return width;
	}
	out_maximum_width = MAX(int(combined_maximum_width - style->get_minimum_size().width), 1);
	if (width > 0 && !is_expanded_by_desired_size()) {
		return MIN(width, out_maximum_width);
	}
	return out_maximum_width;
}

void Label::_free_paragraphs() const {
	for (Paragraph &paragraph : paragraphs) {
		for (const RID &line_rid : paragraph.lines_rid) {
			TS->free_rid(line_rid);
		}
		paragraph.lines_rid.clear();
		TS->free_rid(paragraph.text_rid);
	}
	paragraphs.clear();
}

void Label::_split_paragraphs(const String &in_language) const {
	_free_paragraphs();

	String shown = uppercase ? TS->string_to_upper(xl_text, in_language) : xl_text;
	if (visible_chars >= 0 && visible_chars_behavior == TextSystem::VC_CHARS_BEFORE_SHAPING) {
		shown = shown.substr(0, visible_chars);
	}
	const String separator = paragraph_separator.c_unescape();
	int start = 0;
	for (const String &part : shown.split(separator)) {
		Paragraph paragraph;
		paragraph.text_rid = TS->create_shaped_text();
		// The zero width space gives an empty paragraph the height of a line.
		paragraph.text = part + String::chr(0x200B);
		paragraph.start = start;
		start += part.length() + separator.length();
		paragraphs.push_back(paragraph);
	}
	text_dirty = false;
}

void Label::_shape() const {
	const String &lang = language.is_empty() ? _get_locale() : language;
	const Ref<StyleBox> style = theme_cache.normal_style;
	int maximum_width = -1;
	const int width = _get_column_width(maximum_width);
	const int height = (get_size().height - style->get_minimum_size().height);

	if (text_dirty) {
		_split_paragraphs(lang);
	}

	if (!resize_font_to_fit || width <= 0 || height <= 0) {
		current_fitted_font_size = _get_base_font_size();
		_shape_internal();
		return;
	}

	// Binary search for the largest size that fits.
	int low = minimum_font_size;
	int high = maximum_font_size;
	int best = low;
	while (low <= high) {
		const int middle = low + (high - low) / 2;
		if (_shape_lines(middle, width, height)) {
			best = middle;
			low = middle + 1;
		} else {
			high = middle - 1;
		}
	}
	current_fitted_font_size = best;

	font_dirty = true;
	for (Paragraph &paragraph : paragraphs) {
		paragraph.lines_dirty = true;
	}
	_shape_internal();
}

bool Label::_try_shape_paragraph(Paragraph &r_paragraph, const String &in_language) const {
	if (r_paragraph.dirty) {
		TS->shaped_text_clear(r_paragraph.text_rid);
	}
	TextSystem::Direction direction = (TextSystem::Direction)text_direction;
	if (text_direction == Control::TEXT_DIRECTION_INHERITED) {
		direction = is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR;
	}
	TS->shaped_text_set_direction(r_paragraph.text_rid, direction);

	const Ref<Font> font = _get_font();
	const int font_size = get_rendered_font_size();
	RETURN_VALUE_IF(font.is_null(), false);

	if (r_paragraph.dirty) {
		TS->shaped_text_add_string(r_paragraph.text_rid, r_paragraph.text, font->get_rids(), font_size, font->get_opentype_features(), in_language);
	} else {
		const int spans = TS->shaped_get_span_count(r_paragraph.text_rid);
		for (int i = 0; i < spans; i++) {
			TS->shaped_set_span_update_font(r_paragraph.text_rid, i, font->get_rids(), font_size, font->get_opentype_features());
		}
	}
	TS->shaped_text_set_bidi_override(r_paragraph.text_rid, structured_text_parser(st_parser, st_args, r_paragraph.text));
	if (!tab_stops.is_empty()) {
		TS->shaped_text_tab_align(r_paragraph.text_rid, tab_stops);
	}
	r_paragraph.dirty = false;
	r_paragraph.lines_dirty = true;
	return true;
}

void Label::_break_lines(Paragraph &r_paragraph, int in_width) const {
	for (const RID &line_rid : r_paragraph.lines_rid) {
		TS->free_rid(line_rid);
	}
	r_paragraph.lines_rid.clear();

	const BitField<TextSystem::LineBreakFlag> flags = _break_flags(autowrap_mode) | autowrap_flags_trim;
	const PackedInt32Array breaks = TS->shaped_text_get_line_breaks(r_paragraph.text_rid, in_width, 0, flags);
	for (int i = 0; i < breaks.size(); i += 2) {
		const RID line = TS->shaped_text_substr(r_paragraph.text_rid, breaks[i], breaks[i + 1] - breaks[i]);
		if (!tab_stops.is_empty()) {
			TS->shaped_text_tab_align(line, tab_stops);
		}
		r_paragraph.lines_rid.push_back(line);
	}
}

// How many of the leading lines are stretched to the width when the alignment is fill.
int Label::_count_justified_lines(const Paragraph &in_paragraph, BitField<TextSystem::JustificationFlag> in_flags) const {
	const int count = in_paragraph.lines_rid.size();
	if (count == 1 && in_flags.has_flag(TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE)) {
		return count;
	}
	int justified = count;
	if (in_flags.has_flag(TextSystem::JUSTIFICATION_SKIP_LAST_LINE)) {
		justified = count - 1;
	}
	if (in_flags.has_flag(TextSystem::JUSTIFICATION_SKIP_LAST_LINE_WITH_VISIBLE_CHARS)) {
		for (int i = count - 1; i >= 0; i--) {
			if (TS->shaped_text_has_visible_chars(in_paragraph.lines_rid[i])) {
				return i;
			}
		}
	}
	return justified;
}

void Label::_trim_line(const RID &in_line_rid, int in_width, BitField<TextSystem::TextOverrunFlag> in_flags) const {
	TS->shaped_text_set_custom_ellipsis(in_line_rid, (el_char.length() > 0) ? el_char[0] : 0x2026);
	TS->shaped_text_overrun_trim_to_width(in_line_rid, in_width, in_flags);
}

BitField<TextSystem::JustificationFlag> Label::_get_active_justification() const {
	BitField<TextSystem::JustificationFlag> justification = jst_flags;
	if (!tab_stops.is_empty()) {
		justification.set_flag(TextSystem::JUSTIFICATION_AFTER_LAST_TAB);
	}
	return justification;
}

// Wrapped lines were broken to the width, so at most the last one in view is trimmed.
void Label::_fit_wrapped_lines(const Paragraph &in_paragraph, int in_width, int in_last_visible, bool in_lines_hidden) const {
	BitField<TextSystem::TextOverrunFlag> overrun = TextSystem::get_overrun_flags_from_behavior(overrun_behavior);
	if (in_lines_hidden) {
		overrun.set_flag(TextSystem::OVERRUN_ENFORCE_ELLIPSIS);
	}
	const Vector<RID> &lines = in_paragraph.lines_rid;
	if (horizontal_alignment != HORIZONTAL_ALIGNMENT_FILL) {
		// The ellipsis shows that more follows.
		if (in_lines_hidden && in_last_visible >= 0 && in_last_visible < lines.size()) {
			_trim_line(lines[in_last_visible], in_width, overrun);
		}
		return;
	}

	const BitField<TextSystem::JustificationFlag> justification = _get_active_justification();
	const int justified = _count_justified_lines(in_paragraph, justification);
	for (int i = 0; i < lines.size(); i++) {
		if (i < justified) {
			TS->shaped_text_fit_to_width(lines[i], in_width, justification);
		} else if (i == in_last_visible) {
			_trim_line(lines[i], in_width, overrun);
		}
	}
}

// Unwrapped lines can overflow, so every one of them is trimmed.
void Label::_fit_unwrapped_lines(const Paragraph &in_paragraph, int in_width) const {
	BitField<TextSystem::TextOverrunFlag> overrun = TextSystem::get_overrun_flags_from_behavior(overrun_behavior);
	const BitField<TextSystem::JustificationFlag> justification = _get_active_justification();
	const int justified = horizontal_alignment == HORIZONTAL_ALIGNMENT_FILL ? _count_justified_lines(in_paragraph, justification) : 0;
	const Vector<RID> &lines = in_paragraph.lines_rid;
	for (int i = 0; i < lines.size(); i++) {
		if (i >= justified) {
			_trim_line(lines[i], in_width, overrun);
			continue;
		}
		TS->shaped_text_fit_to_width(lines[i], in_width, justification);
		overrun.set_flag(TextSystem::OVERRUN_JUSTIFICATION_AWARE);
		_trim_line(lines[i], in_width, overrun);
		TS->shaped_text_fit_to_width(lines[i], in_width, justification | TextSystem::JUSTIFICATION_CONSTRAIN_ELLIPSIS);
	}
}

void Label::_shape_internal() const {
	const String &lang = language.is_empty() ? _get_locale() : language;
	int maximum_width = -1;
	const int width = _get_column_width(maximum_width);
	const bool wraps_at_maximum = maximum_width > 0;
	// A control is clamped to its minimum width of 1 before its first layout. That is not a column to wrap in.
	const int break_width = (wraps_at_maximum || width > 1) ? width : 0;

	total_line_count = 0;
	for (Paragraph &paragraph : paragraphs) {
		if ((paragraph.dirty || font_dirty) && !_try_shape_paragraph(paragraph, lang)) {
			return;
		}
		if (paragraph.lines_dirty) {
			_break_lines(paragraph, break_width);
		}
		total_line_count += paragraph.lines_rid.size();
	}
	dirty = false;
	font_dirty = false;

	if (xl_text.length() == 0) {
		minsize = Size2(1, get_line_height());
		return;
	}

	_measure_and_fit(width, maximum_width);
	_update_visible();

	if (autowrap_mode == TextSystem::AUTOWRAP_OFF || !clip || overrun_behavior == TextSystem::OVERRUN_NO_TRIMMING) {
		const_cast<Label *>(this)->update_minimum_size();
	}
}

// Takes the natural width from the lines, then fits them to the column.
void Label::_measure_and_fit(int in_width, int in_maximum_width) const {
	const int visible_lines = get_visible_line_count();
	const bool lines_hidden = visible_lines > 0 && visible_lines < total_line_count;
	const bool wraps = autowrap_mode != TextSystem::AUTOWRAP_OFF;
	const bool wraps_at_maximum = in_maximum_width > 0;

	if (!wraps || wraps_at_maximum) {
		minsize.width = 0.0f;
	}
	int first_line = 0;
	for (Paragraph &paragraph : paragraphs) {
		if (!wraps) {
			for (const RID &line_rid : paragraph.lines_rid) {
				minsize.width = MAX(minsize.width, TS->shaped_text_get_size(line_rid).x);
			}
		} else if (wraps_at_maximum) {
			minsize.width = MAX(minsize.width, TS->shaped_text_get_size(paragraph.text_rid).x);
		}

		// Lines are fitted after their natural width has been measured.
		if (paragraph.lines_dirty) {
			if (wraps) {
				_fit_wrapped_lines(paragraph, in_width, visible_lines - first_line - 1, lines_hidden);
			} else {
				_fit_unwrapped_lines(paragraph, in_width);
			}
			paragraph.lines_dirty = false;
		}
		first_line += paragraph.lines_rid.size();
	}
	if (wraps_at_maximum) {
		minsize.width = MIN(minsize.width, in_maximum_width);
	}
}

bool Label::_shape_lines(int in_font_size, int in_width_arg, int in_height_arg) const {
	font_dirty = true;
	for (Paragraph &paragraph : paragraphs) {
		paragraph.lines_dirty = true;
	}
	current_fitted_font_size = in_font_size;
	_shape_internal();

	if (autowrap_mode == TextSystem::AUTOWRAP_OFF && minsize.width > in_width_arg) {
		return false;
	}
	return minsize.height <= in_height_arg;
}

// Visits the lines from lines_skipped up to in_last_line, then ends each paragraph that holds one.
// A visit that returns true ends the walk.
template <typename OnLine, typename OnParagraphEnd>
void Label::_for_each_shown_line(int in_last_line, OnLine in_on_line, OnParagraphEnd in_on_paragraph_end) const {
	int first = 0;
	for (int p = 0; p < paragraphs.size(); p++) {
		const int count = paragraphs[p].lines_rid.size();
		if (first + count > lines_skipped) {
			const int end = MIN(count, in_last_line - first);
			if (end <= 0) {
				return;
			}
			for (int i = MAX(lines_skipped - first, 0); i < end; i++) {
				if (in_on_line(p, i)) {
					return;
				}
			}
			in_on_paragraph_end();
		}
		first += count;
	}
}

void Label::_update_visible() const {
	const int line_spacing = _get_line_spacing();
	const int paragraph_spacing = _get_paragraph_spacing();
	const int font_height = _get_font_height();
	int lines_visible = total_line_count;
	if (max_lines_visible >= 0 && lines_visible > max_lines_visible) {
		lines_visible = max_lines_visible;
	}

	minsize.height = 0;
	_for_each_shown_line(
			MIN(total_line_count, lines_visible + lines_skipped),
			[&](int in_paragraph, int in_line) {
				const LineExtent extent = _get_line_extent(paragraphs[in_paragraph].lines_rid[in_line], font_height);
				minsize.height += extent.ascent + extent.descent + line_spacing;
				return false;
			},
			[&]() { minsize.height += paragraph_spacing; });

	// No spacing follows the last line.
	if (minsize.height > 0) {
		minsize.height -= (line_spacing + paragraph_spacing);
	}
}

void Label::_ensure_shaped() const {
	if (dirty || font_dirty || text_dirty) {
		_shape();
		return;
	}
	for (const Paragraph &paragraph : paragraphs) {
		if (paragraph.lines_dirty || paragraph.dirty) {
			_shape();
			return;
		}
	}
}

bool Label::_try_find_line(int in_line, int &out_paragraph, int &out_paragraph_line) const {
	if (in_line < 0 || in_line >= total_line_count) {
		return false;
	}
	int remaining = in_line;
	for (int p = 0; p < paragraphs.size(); p++) {
		const int count = paragraphs[p].lines_rid.size();
		if (remaining < count) {
			out_paragraph = p;
			out_paragraph_line = remaining;
			return true;
		}
		remaining -= count;
	}
	return false;
}

RID Label::get_line_rid(int in_line) const {
	int paragraph = 0;
	int paragraph_line = 0;
	return _try_find_line(in_line, paragraph, paragraph_line) ? paragraphs[paragraph].lines_rid[paragraph_line] : RID();
}

Rect2 Label::get_line_rect(int in_line) const {
	int paragraph = 0;
	int paragraph_line = 0;
	return _try_find_line(in_line, paragraph, paragraph_line) ? _get_line_rect(paragraph, paragraph_line) : Rect2();
}

float Label::_get_line_x(int in_para, float in_line_width) const {
	if (horizontal_alignment == HORIZONTAL_ALIGNMENT_CENTER) {
		return int(get_size().width - in_line_width) / 2;
	}

	// Left and right swap in a right to left layout. Fill follows the text, and only when it wraps.
	bool flush_right = false;
	if (horizontal_alignment == HORIZONTAL_ALIGNMENT_FILL) {
		const bool rtl_text = TS->shaped_text_get_inferred_direction(paragraphs[in_para].text_rid) == TextSystem::DIRECTION_RTL;
		flush_right = rtl_text && autowrap_mode != TextSystem::AUTOWRAP_OFF;
	} else {
		flush_right = (horizontal_alignment == HORIZONTAL_ALIGNMENT_RIGHT) != is_layout_rtl();
	}

	const Ref<StyleBox> style = theme_cache.normal_style;
	if (flush_right) {
		return int(get_size().width - style->get_margin(SIDE_RIGHT) - in_line_width);
	}
	return style->get_offset().x;
}

// The horizontal offset and size of a line. get_layout_data gives the vertical position.
Rect2 Label::_get_line_rect(int in_para, int in_line) const {
	const RID line_rid = paragraphs[in_para].lines_rid[in_line];
	Size2 line_size = TS->shaped_text_get_size(line_rid);
	const LineExtent extent = _get_line_extent(line_rid, _get_font_height());
	line_size.y = extent.ascent + extent.descent;
	return Rect2(Vector2(_get_line_x(in_para, line_size.width), 0), line_size);
}

// Gives the top of the first line, the last line shown and the spacing between lines, and returns
// the number of glyphs in view. Only the vertical margin is in out_offset_arg.
int Label::get_layout_data(Vector2 &out_offset_arg, int &out_last_line, int &out_line_spacing) const {
	const Ref<StyleBox> style = theme_cache.normal_style;
	const int font_height = _get_font_height();
	const int line_spacing = _get_line_spacing();
	const int paragraph_spacing = _get_paragraph_spacing();
	const int lines_visible = get_visible_line_count();
	out_last_line = MIN(total_line_count, lines_visible + lines_skipped);

	int total_glyphs = 0;
	float total_height = 0;
	_for_each_shown_line(
			out_last_line,
			[&](int in_paragraph, int in_line) {
				const RID line_rid = paragraphs[in_paragraph].lines_rid[in_line];
				const LineExtent extent = _get_line_extent(line_rid, font_height);
				total_height += extent.ascent + extent.descent + line_spacing;
				total_glyphs += TS->shaped_text_get_glyph_count(line_rid) + TS->shaped_text_get_ellipsis_glyph_count(line_rid);
				return false;
			},
			[&]() { total_height += paragraph_spacing; });
	total_height += style->get_margin(SIDE_TOP) + style->get_margin(SIDE_BOTTOM);

	const Size2 size = get_size();
	int top = 0;
	int extra_spacing = 0;
	if (lines_visible > 0) {
		const float content = total_height - line_spacing - paragraph_spacing;
		if (vertical_alignment == VERTICAL_ALIGNMENT_CENTER) {
			top = (size.y - content) / 2;
		} else if (vertical_alignment == VERTICAL_ALIGNMENT_BOTTOM) {
			top = size.y - content;
		} else if (vertical_alignment == VERTICAL_ALIGNMENT_FILL && lines_visible > 1) {
			extra_spacing = (size.y - content) / (lines_visible - 1);
		}
	}
	out_offset_arg = { 0, style->get_offset().y + top };
	out_line_spacing = line_spacing + extra_spacing;

	return total_glyphs;
}

static bool _has_missing_glyph(const RID &in_text_rid) {
	const Glyph *glyphs = TS->shaped_text_get_glyphs(in_text_rid);
	const int64_t count = TS->shaped_text_get_glyph_count(in_text_rid);
	for (int64_t i = 0; i < count; i++) {
		if (glyphs[i].font_rid == RID() && glyphs[i].index != 0) {
			return true;
		}
	}
	return false;
}

// The widest outline any pass draws, stacked ones included.
int Label::_get_largest_outline() const {
	int largest = settings.is_valid() ? settings->get_outline_size() : theme_cache.font_outline_size;
	if (settings.is_null()) {
		return largest;
	}
	for (const LabelSettings::StackedOutlineData &outline : settings->get_stacked_outline_data()) {
		if (outline.size > 0) {
			largest += outline.size;
		}
	}
	for (const LabelSettings::StackedShadowData &shadow : settings->get_stacked_shadow_data()) {
		if (shadow.outline_size > 0) {
			largest = MAX(largest, shadow.outline_size);
		}
	}
	return largest;
}

void Label::_append_msdf_warning(PackedStringArray &r_warnings) const {
	const Ref<FontFile> font_file = _get_font();
	if (font_file.is_null() || !font_file->is_multichannel_signed_distance_field()) {
		return;
	}

	const float scale = (float)get_rendered_font_size() / (float)font_file->get_msdf_size();
	const float outline = (float)_get_largest_outline() / scale / 4.0;
	const float range = (float)font_file->get_msdf_pixel_range() / 2.0 - 1.0;
	const float needed_range = (outline + 1.0) * 2.0;
	if (outline > range) {
		r_warnings.push_back(vformat(RTR("MSDF font pixel range is too small, some outlines/shadows will not render. Set MSDF pixel range to be at least %d to render all outlines/shadows."), Math::ceil(needed_range)));
	}
}

PackedStringArray Label::get_configuration_warnings() const {
	PackedStringArray warnings = Control::get_configuration_warnings();

	// FIXME: An autowrapping label with no width has no size that can be resolved. See GH-83546.
	const bool can_warn = is_inside_stage() && get_stage()->get_edited_scene_root() != this;
	if (can_warn && autowrap_mode != TextSystem::AUTOWRAP_OFF && get_combined_maximum_size().width <= 0 && get_custom_minimum_size().width <= 0) {
		warnings.push_back(RTR("Labels with autowrapping enabled must have a positive custom minimum or maximum width configured to work correctly."));
	}

	// The theme font stands in when the settings give none.
	if (_get_font().is_valid()) {
		_ensure_shaped();
		for (const Paragraph &paragraph : paragraphs) {
			if (_has_missing_glyph(paragraph.text_rid)) {
				warnings.push_back(RTR("The current font does not support rendering one or more characters used in this Label's text."));
			}
		}
	}

	_append_msdf_warning(warnings);
	return warnings;
}

void Label::_append_stacked_layers(Vector<GlyphLayer> &r_layers, int in_outline_size) const {
	const Vector<LabelSettings::StackedShadowData> shadows = settings->get_stacked_shadow_data();
	for (int i = shadows.size() - 1; i >= 0; i--) {
		const LabelSettings::StackedShadowData &shadow = shadows[i];
		if (shadow.outline_size > 0) {
			r_layers.push_back({ shadow.color, shadow.outline_size, shadow.offset });
		}
		r_layers.push_back({ shadow.color, 0, shadow.offset });
	}

	// Stacked outlines add up, so the widest goes down first.
	const Vector<LabelSettings::StackedOutlineData> outlines = settings->get_stacked_outline_data();
	int width = in_outline_size;
	for (const LabelSettings::StackedOutlineData &outline : outlines) {
		width += MAX(outline.size, 0);
	}
	for (int i = outlines.size() - 1; i >= 0; i--) {
		const LabelSettings::StackedOutlineData &outline = outlines[i];
		if (outline.size <= 0) {
			continue;
		}
		if (outline.color.a != 0 && width > 0) {
			r_layers.push_back({ outline.color, width, Vector2() });
		}
		width -= outline.size;
	}
}

// Back to front: shadows, then outlines, then the text.
Vector<Label::GlyphLayer> Label::_get_glyph_layers() const {
	const bool has_settings = settings.is_valid();
	const Color font_color = has_settings ? settings->get_font_color() : theme_cache.font_color;
	const Color shadow_color = has_settings ? settings->get_shadow_color() : theme_cache.font_shadow_color;
	const Point2 shadow_offset = has_settings ? settings->get_shadow_offset() : theme_cache.font_shadow_offset;
	const Color outline_color = has_settings ? settings->get_outline_color() : theme_cache.font_outline_color;
	const int outline_size = has_settings ? settings->get_outline_size() : theme_cache.font_outline_size;
	const int shadow_outline_size = has_settings ? settings->get_shadow_size() : theme_cache.font_shadow_outline_size;

	Vector<GlyphLayer> layers;
	if (shadow_color.a != 0 && shadow_outline_size > 0) {
		layers.push_back({ shadow_color, shadow_outline_size, shadow_offset });
	}
	if (shadow_color.a > 0) {
		layers.push_back({ shadow_color, 0, shadow_offset });
	}
	if (has_settings) {
		_append_stacked_layers(layers, outline_size);
	}
	if (outline_size > 0 && outline_color.a != 0) {
		layers.push_back({ outline_color, outline_size, Vector2() });
	}
	layers.push_back({ font_color, 0, Vector2(), true });
	return layers;
}

void Label::_draw_label() {
	const RID ci = get_canvas_item();
	if (clip) {
		RenderingSystem::get_singleton()->canvas_item_set_clip(ci, true);
	}
	_dirty_unready_text();
	_ensure_shaped();

	const Vector<GlyphLayer> layers = _get_glyph_layers();
	const int font_height = _get_font_height();
	const int paragraph_spacing = _get_paragraph_spacing();

	const Ref<StyleBox> background = has_focus(true) ? theme_cache.focus_style : theme_cache.normal_style;
	background->draw(ci, Rect2(Point2(0, 0), get_size()));

	Vector2 ofs;
	int line_spacing;
	int last_line;
	const int total_glyphs = get_layout_data(ofs, last_line, line_spacing);

	GlyphLimits limits = _get_glyph_limits(visible_chars, visible_chars_behavior, is_layout_rtl(), total_glyphs);
	limits.glyphs = total_glyphs * visible_ratio;

	int drawn_before = 0;
	auto draw_line = [&](int in_paragraph, int in_line) {
		const Paragraph &paragraph = paragraphs[in_paragraph];
		const RID line_rid = paragraph.lines_rid[in_line];
		ofs.x = _get_line_rect(in_paragraph, in_line).position.x;
		const LineExtent extent = _get_line_extent(line_rid, font_height);

		LineGlyphs line = _get_line_glyphs(line_rid);
		line.right_to_left = TS->shaped_text_get_inferred_direction(paragraph.text_rid) == TextSystem::DIRECTION_RTL;
		line.paragraph_start = paragraph.start;
		ofs.y += extent.ascent;

		// Each layer covers the whole line before the next starts, so none paints over a later one.
		int drawn = drawn_before;
		for (const GlyphLayer &layer : layers) {
			Vector2 pen = ofs;
			drawn = drawn_before;
			_for_each_glyph(line, [&](const Glyph &in_glyph) {
				if (!limits.hides(in_glyph, line.paragraph_start, drawn)) {
					_draw_glyph(ci, in_glyph, layer, pen);
				}
				drawn++;
				pen.x += in_glyph.advance;
			});
		}

		drawn_before = drawn;
		ofs.y += extent.descent + line_spacing;
		return false;
	};
	_for_each_shown_line(last_line, draw_line, [&]() { ofs.y += paragraph_spacing; });
}

void Label::_draw_glyph(const RID &in_ci, const Glyph &in_glyph, const GlyphLayer &in_layer, const Vector2 &in_pen) {
	const Vector2 at = in_pen + Vector2(in_glyph.x_off, in_glyph.y_off) + in_layer.offset;
	if (in_glyph.font_rid == RID()) {
		const bool is_virtual = (in_glyph.flags & TextSystem::GRAPHEME_IS_VIRTUAL) == TextSystem::GRAPHEME_IS_VIRTUAL;
		const bool is_object = (in_glyph.flags & TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT) == TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT;
		if (in_layer.boxes_missing_glyphs && !is_virtual && !is_object) {
			TS->draw_hex_code_box(in_ci, in_glyph.font_size, at, in_glyph.index, in_layer.color);
		}
		return;
	}
	if (in_layer.outline_size > 0) {
		TS->font_draw_glyph_outline(in_glyph.font_rid, in_ci, in_glyph.font_size, in_layer.outline_size, at, in_glyph.index, in_layer.color);
	} else {
		TS->font_draw_glyph(in_glyph.font_rid, in_ci, in_glyph.font_size, at, in_glyph.index, in_layer.color);
	}
}

void Label::_apply_visible_ratio() {
	if (visible_ratio < 1) {
		visible_chars = get_total_character_count() * visible_ratio;
	}
}

void Label::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			const RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_STATIC_TEXT);
			AccessibilitySystem::get_singleton()->update_set_value(ae, xl_text);
			AccessibilitySystem::get_singleton()->update_set_text_align(ae, horizontal_alignment);
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			const String translated = atr(text);
			if (translated != xl_text) {
				xl_text = translated;
				_apply_visible_ratio();
			}
			// The language alone can change how characters look.
			text_dirty = true;
			queue_accessibility_update();
			queue_redraw();
			update_configuration_warnings();
		} break;

		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			queue_redraw();
		} break;

		case NOTIFICATION_DRAW: {
			_draw_label();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			font_dirty = true;
			queue_redraw();
			update_desired_size();
			update_configuration_warnings();
		} break;

		case NOTIFICATION_RESIZED: {
			_dirty_lines();
		} break;
	}
}

Rect2 Label::get_character_bounds(int in_pos_arg) const {
	_ensure_shaped();

	const int paragraph_spacing = _get_paragraph_spacing();
	const int font_height = _get_font_height();
	Vector2 ofs;
	int line_spacing;
	int last_line;
	get_layout_data(ofs, last_line, line_spacing);

	Rect2 bounds;
	auto find_in_line = [&](int in_paragraph, int in_line) {
		const Paragraph &paragraph = paragraphs[in_paragraph];
		const RID line_rid = paragraph.lines_rid[in_line];
		const Rect2 line_rect = _get_line_rect(in_paragraph, in_line);
		ofs.x = line_rect.position.x;

		float x = 0.0f;
		float width = 0.0f;
		if (_try_measure_character(line_rid, in_pos_arg - paragraph.start, x, width)) {
			bounds = Rect2(ofs + Vector2(x, 0), Vector2(width, line_rect.size.y));
			return true;
		}
		const LineExtent extent = _get_line_extent(line_rid, font_height);
		ofs.y += extent.ascent + extent.descent + line_spacing;
		return false;
	};
	_for_each_shown_line(last_line, find_in_line, [&]() { ofs.y += paragraph_spacing; });
	return bounds;
}

Size2 Label::get_minimum_size() const {
	_ensure_shaped();

	Size2 content = resize_font_to_fit ? Size2(1, 1) : minsize;
	const Ref<Font> font = _get_font();
	const int font_size = resize_font_to_fit ? minimum_font_size : _get_base_font_size();
	content.height = MAX(content.height, font->get_height(font_size));

	const Size2 style_size = theme_cache.normal_style->get_minimum_size();
	if (autowrap_mode == TextSystem::AUTOWRAP_OFF) {
		if (_trims_text() || resize_font_to_fit) {
			content.width = 1;
		}
		return content + style_size;
	}

	if (!clip && overrun_behavior != TextSystem::OVERRUN_NO_TRIMMING && max_lines_visible > 0) {
		content.height = MIN(content.height, (font->get_height(font_size) + _get_line_spacing()) * max_lines_visible);
	} else if (_trims_text()) {
		content.height = 1;
	}
	return Size2(1, content.height) + style_size;
}

Size2 Label::get_desired_size() const {
	const Size2 combined_maximum = get_combined_maximum_size();
	if (combined_maximum.width < 0) {
		return Size2();
	}

	_ensure_shaped();
	Size2 content = minsize + theme_cache.normal_style->get_minimum_size();
	content.width = MIN(content.width, int(combined_maximum.width));
	return content;
}

int Label::get_line_count() const {
	if (!is_inside_stage()) {
		return 1;
	}
	_ensure_shaped();
	return total_line_count;
}

// How many lines fit in the height, counting from lines_skipped.
int Label::get_visible_line_count() const {
	const Ref<StyleBox> style = theme_cache.normal_style;
	const int font_height = _get_font_height();
	const int line_spacing = _get_line_spacing();
	const int paragraph_spacing = _get_paragraph_spacing();

	int lines_visible = 0;
	float total_height = 0.0;
	int first = 0;
	for (const Paragraph &paragraph : paragraphs) {
		const int count = paragraph.lines_rid.size();
		if (first + count > lines_skipped) {
			for (int i = MAX(lines_skipped - first, 0); i < count; i++) {
				const LineExtent extent = _get_line_extent(paragraph.lines_rid[i], font_height);
				total_height += extent.ascent + extent.descent + line_spacing;
				if (total_height > Math::ceil(get_size().height - style->get_minimum_size().height + line_spacing)) {
					break;
				}
				lines_visible++;
			}
			total_height += paragraph_spacing;
		}
		first += count;
	}

	if (max_lines_visible >= 0 && lines_visible > max_lines_visible) {
		return max_lines_visible;
	}
	return lines_visible;
}

void Label::set_horizontal_alignment(HorizontalAlignment in_alignment) {
	RETURN_IF_BAD_INDEX((int)in_alignment, 4);
	if (horizontal_alignment == in_alignment) {
		return;
	}

	// Justified lines have to be shaped again, and so do lines that become justified.
	if (horizontal_alignment == HORIZONTAL_ALIGNMENT_FILL || in_alignment == HORIZONTAL_ALIGNMENT_FILL) {
		_dirty_lines();
	}
	horizontal_alignment = in_alignment;
	queue_accessibility_update();
	queue_redraw();
}

HorizontalAlignment Label::get_horizontal_alignment() const {
	return horizontal_alignment;
}

void Label::set_vertical_alignment(VerticalAlignment in_alignment) {
	RETURN_IF_BAD_INDEX((int)in_alignment, 4);
	if (vertical_alignment == in_alignment) {
		return;
	}
	vertical_alignment = in_alignment;
	queue_redraw();
}

VerticalAlignment Label::get_vertical_alignment() const {
	return vertical_alignment;
}

void Label::set_text(const String &in_string_arg) {
	if (text == in_string_arg) {
		return;
	}
	text = in_string_arg;
	xl_text = atr(in_string_arg);
	text_dirty = true;
	_apply_visible_ratio();
	queue_accessibility_update();
	queue_redraw();
	update_minimum_size();
	update_desired_size();
	update_configuration_warnings();
}

String Label::get_text() const {
	return text;
}

void Label::_invalidate() {
	font_dirty = true;
	queue_redraw();
	update_configuration_warnings();
}

void Label::_maximum_size_changed() {
	if (autowrap_mode == TextSystem::AUTOWRAP_OFF && overrun_behavior == TextSystem::OVERRUN_NO_TRIMMING) {
		return;
	}
	_dirty_lines();
	queue_redraw();
	update_minimum_size();
	update_desired_size();
	update_configuration_warnings();
}

void Label::set_label_settings(const Ref<LabelSettings> &in_settings) {
	if (settings == in_settings) {
		return;
	}
	const Callable invalidate = member_callable(this, &Label::_invalidate);
	if (settings.is_valid()) {
		settings->disconnect_changed(invalidate);
	}
	settings = in_settings;
	if (settings.is_valid()) {
		settings->connect_changed(invalidate, CONNECT_REFERENCE_COUNTED);
	}
	_invalidate();
	update_configuration_warnings();
}

Ref<LabelSettings> Label::get_label_settings() const {
	return settings;
}

void Label::set_text_direction(Control::TextDirection in_text_direction) {
	RETURN_IF((int)in_text_direction < -1 || (int)in_text_direction > 3);
	if (text_direction == in_text_direction) {
		return;
	}
	text_direction = in_text_direction;
	_dirty_shaping();
	queue_redraw();
}

Control::TextDirection Label::get_text_direction() const {
	return text_direction;
}

void Label::set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser) {
	if (st_parser == in_parser) {
		return;
	}
	st_parser = in_parser;
	_dirty_shaping();
	queue_redraw();
}

TextSystem::StructuredTextParser Label::get_structured_text_bidi_override() const {
	return st_parser;
}

void Label::set_structured_text_bidi_override_options(const Array &in_args) {
	if (st_args == in_args) {
		return;
	}
	st_args = Array(in_args);
	_dirty_shaping();
	queue_redraw();
}

Array Label::get_structured_text_bidi_override_options() const {
	return Array(st_args);
}

void Label::set_language(const String &in_language) {
	if (language == in_language) {
		return;
	}
	language = in_language;
	_dirty_shaping();
	queue_redraw();
}

String Label::get_language() const {
	return language;
}

void Label::set_paragraph_separator(const String &in_paragraph_separator) {
	if (paragraph_separator == in_paragraph_separator) {
		return;
	}
	paragraph_separator = in_paragraph_separator;
	text_dirty = true;
	queue_accessibility_update();
	queue_redraw();
}

String Label::get_paragraph_separator() const {
	return paragraph_separator;
}

void Label::set_resize_font_to_fit(bool in_enabled) {
	if (resize_font_to_fit == in_enabled) {
		return;
	}
	resize_font_to_fit = in_enabled;
	if (!in_enabled) {
		current_fitted_font_size = 0;
	}
	font_dirty = true;
	_dirty_lines();
	queue_redraw();
	update_minimum_size();
	update_configuration_warnings();
}

bool Label::is_resize_font_to_fit_enabled() const {
	return resize_font_to_fit;
}

void Label::set_minimum_font_size(int in_size_arg) {
	if (minimum_font_size == in_size_arg) {
		return;
	}
	minimum_font_size = in_size_arg;
	if (resize_font_to_fit) {
		_dirty_lines();
		queue_redraw();
		update_minimum_size();
	}
}

int Label::get_minimum_font_size() const {
	return minimum_font_size;
}

void Label::set_maximum_font_size(int in_size_arg) {
	if (maximum_font_size == in_size_arg) {
		return;
	}
	maximum_font_size = in_size_arg;
	if (resize_font_to_fit) {
		_dirty_lines();
		queue_redraw();
		update_minimum_size();
	}
}

int Label::get_maximum_font_size() const {
	return maximum_font_size;
}

int Label::get_rendered_font_size() const {
	return current_fitted_font_size > 0 ? current_fitted_font_size : _get_base_font_size();
}

void Label::set_clip_text(bool in_clip) {
	if (clip == in_clip) {
		return;
	}
	clip = in_clip;
	queue_redraw();
	update_minimum_size();
	update_desired_size();
}

bool Label::is_clipping_text() const {
	return clip;
}

void Label::set_tab_stops(const PackedFloat32Array &in_tab_stops) {
	if (tab_stops == in_tab_stops) {
		return;
	}
	tab_stops = in_tab_stops;
	_dirty_shaping();
	queue_redraw();
}

PackedFloat32Array Label::get_tab_stops() const {
	return tab_stops;
}

void Label::set_text_overrun_behavior(TextSystem::OverrunBehavior in_behavior) {
	if (overrun_behavior == in_behavior) {
		return;
	}
	overrun_behavior = in_behavior;
	_dirty_lines();
	queue_redraw();
	_update_trimmed_sizes();
}

TextSystem::OverrunBehavior Label::get_text_overrun_behavior() const {
	return overrun_behavior;
}

void Label::set_ellipsis_char(const String &in_char) {
	String ellipsis = in_char;
	if (ellipsis.length() > 1) {
		PRINT_WARNING("Ellipsis must be exactly one character long (" + itos(ellipsis.length()) + " characters given).");
		ellipsis = ellipsis.left(1);
	}
	if (el_char == ellipsis) {
		return;
	}
	el_char = ellipsis;
	_dirty_lines();
	queue_redraw();
	_update_trimmed_sizes();
}

String Label::get_ellipsis_char() const {
	return el_char;
}

void Label::set_visible_characters(int in_amount) {
	if (visible_chars == in_amount) {
		return;
	}
	visible_chars = in_amount;
	if (in_amount == -1 || get_total_character_count() == 0) {
		visible_ratio = 1.0;
	} else {
		visible_ratio = (float)in_amount / (float)get_total_character_count();
	}
	if (visible_chars_behavior == TextSystem::VC_CHARS_BEFORE_SHAPING) {
		text_dirty = true;
		queue_accessibility_update();
	}
	queue_redraw();
}

int Label::get_visible_characters() const {
	return visible_chars;
}

void Label::set_visible_ratio(float in_ratio) {
	if (visible_ratio == in_ratio) {
		return;
	}
	if (in_ratio >= 1.0) {
		visible_chars = -1;
		visible_ratio = 1.0;
	} else if (in_ratio < 0.0) {
		visible_chars = 0;
		visible_ratio = 0.0;
	} else {
		visible_chars = get_total_character_count() * in_ratio;
		visible_ratio = in_ratio;
	}

	if (visible_chars_behavior == TextSystem::VC_CHARS_BEFORE_SHAPING) {
		text_dirty = true;
		queue_accessibility_update();
	}
	queue_redraw();
}

float Label::get_visible_ratio() const {
	return visible_ratio;
}

TextSystem::VisibleCharactersBehavior Label::get_visible_characters_behavior() const {
	return visible_chars_behavior;
}

void Label::set_visible_characters_behavior(TextSystem::VisibleCharactersBehavior in_behavior) {
	if (visible_chars_behavior == in_behavior) {
		return;
	}
	if (visible_chars_behavior == TextSystem::VC_CHARS_BEFORE_SHAPING || in_behavior == TextSystem::VC_CHARS_BEFORE_SHAPING) {
		text_dirty = true;
		queue_accessibility_update();
	}
	visible_chars_behavior = in_behavior;
	queue_redraw();
}

void Label::set_lines_skipped(int in_lines) {
	RETURN_IF(in_lines < 0);
	if (lines_skipped == in_lines) {
		return;
	}
	lines_skipped = in_lines;
	_update_visible();
	queue_redraw();
}

int Label::get_lines_skipped() const {
	return lines_skipped;
}

void Label::set_max_lines_visible(int in_lines) {
	if (max_lines_visible == in_lines) {
		return;
	}
	max_lines_visible = in_lines;
	_update_visible();
	queue_redraw();
}

int Label::get_max_lines_visible() const {
	return max_lines_visible;
}

int Label::get_total_character_count() const {
	return xl_text.length();
}

void Label::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_horizontal_alignment", "alignment"), &Label::set_horizontal_alignment);
	ClassRegistry::bind_method(D_METHOD("get_horizontal_alignment"), &Label::get_horizontal_alignment);
	ClassRegistry::bind_method(D_METHOD("set_vertical_alignment", "alignment"), &Label::set_vertical_alignment);
	ClassRegistry::bind_method(D_METHOD("get_vertical_alignment"), &Label::get_vertical_alignment);
	ClassRegistry::bind_method(D_METHOD("set_text", "text"), &Label::set_text);
	ClassRegistry::bind_method(D_METHOD("get_text"), &Label::get_text);
	ClassRegistry::bind_method(D_METHOD("set_label_settings", "settings"), &Label::set_label_settings);
	ClassRegistry::bind_method(D_METHOD("get_label_settings"), &Label::get_label_settings);
	ClassRegistry::bind_method(D_METHOD("set_text_direction", "direction"), &Label::set_text_direction);
	ClassRegistry::bind_method(D_METHOD("get_text_direction"), &Label::get_text_direction);
	ClassRegistry::bind_method(D_METHOD("set_language", "language"), &Label::set_language);
	ClassRegistry::bind_method(D_METHOD("get_language"), &Label::get_language);
	ClassRegistry::bind_method(D_METHOD("set_paragraph_separator", "paragraph_separator"), &Label::set_paragraph_separator);
	ClassRegistry::bind_method(D_METHOD("get_paragraph_separator"), &Label::get_paragraph_separator);
	ClassRegistry::bind_method(D_METHOD("set_autowrap_mode", "autowrap_mode"), &Label::set_autowrap_mode);
	ClassRegistry::bind_method(D_METHOD("get_autowrap_mode"), &Label::get_autowrap_mode);
	ClassRegistry::bind_method(D_METHOD("set_autowrap_trim_flags", "autowrap_trim_flags"), &Label::set_autowrap_trim_flags);
	ClassRegistry::bind_method(D_METHOD("get_autowrap_trim_flags"), &Label::get_autowrap_trim_flags);
	ClassRegistry::bind_method(D_METHOD("set_justification_flags", "justification_flags"), &Label::set_justification_flags);
	ClassRegistry::bind_method(D_METHOD("get_justification_flags"), &Label::get_justification_flags);
	ClassRegistry::bind_method(D_METHOD("set_clip_text", "enable"), &Label::set_clip_text);
	ClassRegistry::bind_method(D_METHOD("is_clipping_text"), &Label::is_clipping_text);
	ClassRegistry::bind_method(D_METHOD("set_tab_stops", "tab_stops"), &Label::set_tab_stops);
	ClassRegistry::bind_method(D_METHOD("get_tab_stops"), &Label::get_tab_stops);
	ClassRegistry::bind_method(D_METHOD("set_text_overrun_behavior", "overrun_behavior"), &Label::set_text_overrun_behavior);
	ClassRegistry::bind_method(D_METHOD("get_text_overrun_behavior"), &Label::get_text_overrun_behavior);
	ClassRegistry::bind_method(D_METHOD("set_ellipsis_char", "char"), &Label::set_ellipsis_char);
	ClassRegistry::bind_method(D_METHOD("get_ellipsis_char"), &Label::get_ellipsis_char);
	ClassRegistry::bind_method(D_METHOD("set_uppercase", "enable"), &Label::set_uppercase);
	ClassRegistry::bind_method(D_METHOD("is_uppercase"), &Label::is_uppercase);
	ClassRegistry::bind_method(D_METHOD("get_line_height", "line"), &Label::get_line_height, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("get_line_count"), &Label::get_line_count);
	ClassRegistry::bind_method(D_METHOD("get_visible_line_count"), &Label::get_visible_line_count);
	ClassRegistry::bind_method(D_METHOD("get_total_character_count"), &Label::get_total_character_count);
	ClassRegistry::bind_method(D_METHOD("set_visible_characters", "amount"), &Label::set_visible_characters);
	ClassRegistry::bind_method(D_METHOD("get_visible_characters"), &Label::get_visible_characters);
	ClassRegistry::bind_method(D_METHOD("get_visible_characters_behavior"), &Label::get_visible_characters_behavior);
	ClassRegistry::bind_method(D_METHOD("set_visible_characters_behavior", "behavior"), &Label::set_visible_characters_behavior);
	ClassRegistry::bind_method(D_METHOD("set_visible_ratio", "ratio"), &Label::set_visible_ratio);
	ClassRegistry::bind_method(D_METHOD("get_visible_ratio"), &Label::get_visible_ratio);
	ClassRegistry::bind_method(D_METHOD("set_lines_skipped", "lines_skipped"), &Label::set_lines_skipped);
	ClassRegistry::bind_method(D_METHOD("get_lines_skipped"), &Label::get_lines_skipped);
	ClassRegistry::bind_method(D_METHOD("set_max_lines_visible", "lines_visible"), &Label::set_max_lines_visible);
	ClassRegistry::bind_method(D_METHOD("get_max_lines_visible"), &Label::get_max_lines_visible);
	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override", "parser"), &Label::set_structured_text_bidi_override);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override"), &Label::get_structured_text_bidi_override);
	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override_options", "args"), &Label::set_structured_text_bidi_override_options);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override_options"), &Label::get_structured_text_bidi_override_options);

	ClassRegistry::bind_method(D_METHOD("set_resize_font_to_fit", "enabled"), &Label::set_resize_font_to_fit);
	ClassRegistry::bind_method(D_METHOD("is_resize_font_to_fit_enabled"), &Label::is_resize_font_to_fit_enabled);
	ClassRegistry::bind_method(D_METHOD("set_minimum_font_size", "size"), &Label::set_minimum_font_size);
	ClassRegistry::bind_method(D_METHOD("get_minimum_font_size"), &Label::get_minimum_font_size);
	ClassRegistry::bind_method(D_METHOD("set_maximum_font_size", "size"), &Label::set_maximum_font_size);
	ClassRegistry::bind_method(D_METHOD("get_maximum_font_size"), &Label::get_maximum_font_size);
	ClassRegistry::bind_method(D_METHOD("get_rendered_font_size"), &Label::get_rendered_font_size);

	ClassRegistry::bind_method(D_METHOD("get_character_bounds", "pos"), &Label::get_character_bounds);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "text", PROPERTY_HINT_MULTILINE_TEXT), "set_text", "get_text");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "label_settings", PROPERTY_HINT_RESOURCE_TYPE, LabelSettings::get_static_class_name()), "set_label_settings", "get_label_settings");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "horizontal_alignment", PROPERTY_HINT_ENUM, "Left,Center,Right,Fill"), "set_horizontal_alignment", "get_horizontal_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "vertical_alignment", PROPERTY_HINT_ENUM, "Top,Center,Bottom,Fill"), "set_vertical_alignment", "get_vertical_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "autowrap_mode", PROPERTY_HINT_ENUM, "Off,Arbitrary,Word,Word (Smart)"), "set_autowrap_mode", "get_autowrap_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "autowrap_trim_flags", PROPERTY_HINT_FLAGS, vformat("Trim Spaces After Break:%d,Trim Spaces Before Break:%d", TextSystem::BREAK_TRIM_START_EDGE_SPACES, TextSystem::BREAK_TRIM_END_EDGE_SPACES)), "set_autowrap_trim_flags", "get_autowrap_trim_flags");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "justification_flags", PROPERTY_HINT_FLAGS, "Kashida Justification:1,Word Justification:2,Justify Only After Last Tab:8,Skip Last Line:32,Skip Last Line With Visible Characters:64,Do Not Skip Single Line:128"), "set_justification_flags", "get_justification_flags");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "paragraph_separator"), "set_paragraph_separator", "get_paragraph_separator");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "clip_text"), "set_clip_text", "is_clipping_text");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "text_overrun_behavior", PROPERTY_HINT_ENUM, "Trim Nothing,Trim Characters,Trim Words,Ellipsis (6+ Characters),Word Ellipsis (6+ Characters),Ellipsis (Always),Word Ellipsis (Always)"), "set_text_overrun_behavior", "get_text_overrun_behavior");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "ellipsis_char"), "set_ellipsis_char", "get_ellipsis_char");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "uppercase"), "set_uppercase", "is_uppercase");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT32_ARRAY, "tab_stops"), "set_tab_stops", "get_tab_stops");

	ADD_GROUP("Resize Font to Fit", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "resize_font_to_fit", PROPERTY_HINT_GROUP_ENABLE), "set_resize_font_to_fit", "is_resize_font_to_fit_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "minimum_font_size", PROPERTY_HINT_RANGE, "1,256,1,or_greater"), "set_minimum_font_size", "get_minimum_font_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "maximum_font_size", PROPERTY_HINT_RANGE, "1,256,1,or_greater"), "set_maximum_font_size", "get_maximum_font_size");

	ADD_GROUP("Displayed Text", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "lines_skipped", PROPERTY_HINT_RANGE, "0,999,1"), "set_lines_skipped", "get_lines_skipped");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_lines_visible", PROPERTY_HINT_RANGE, "-1,999,1"), "set_max_lines_visible", "get_max_lines_visible");
	// Note: "visible_characters" and "visible_ratio" should be set after "text" to be correctly applied.
	ADD_PROPERTY(PropertyInfo(Variant::INT, "visible_characters", PROPERTY_HINT_RANGE, "-1,128000,1"), "set_visible_characters", "get_visible_characters");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "visible_characters_behavior", PROPERTY_HINT_ENUM, "Characters Before Shaping,Characters After Shaping,Glyphs (Layout Direction),Glyphs (Left-to-Right),Glyphs (Right-to-Left)"), "set_visible_characters_behavior", "get_visible_characters_behavior");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "visible_ratio", PROPERTY_HINT_RANGE, "0,1,0.001"), "set_visible_ratio", "get_visible_ratio");

	ADD_GROUP("BiDi", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "text_direction", PROPERTY_HINT_ENUM, "Auto,Left-to-Right,Right-to-Left,Inherited"), "set_text_direction", "get_text_direction");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "language", PROPERTY_HINT_LOCALE_ID, ""), "set_language", "get_language");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "structured_text_bidi_override", PROPERTY_HINT_ENUM, "Default,URI,File,Email,List,None,Custom"), "set_structured_text_bidi_override", "get_structured_text_bidi_override");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "structured_text_bidi_override_options"), "set_structured_text_bidi_override_options", "get_structured_text_bidi_override_options");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, Label, normal_style, "normal");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, Label, focus_style, "focus");
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Label, line_spacing);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Label, paragraph_spacing);

	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, Label, font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, Label, font_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Label, font_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Label, font_shadow_color);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_CONSTANT, Label, font_shadow_offset.x, "shadow_offset_x");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_CONSTANT, Label, font_shadow_offset.y, "shadow_offset_y");
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Label, font_outline_color);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_CONSTANT, Label, font_outline_size, "outline_size");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_CONSTANT, Label, font_shadow_outline_size, "shadow_outline_size");
}

Label::Label(const String &in_text) {
	connect(SCENE_NAME(maximum_size_changed), member_callable(this, &Label::_maximum_size_changed));

	set_mouse_filter(MOUSE_FILTER_IGNORE);
	set_text(in_text);
	set_v_size_flags(SIZE_SHRINK_CENTER);
}

Label::~Label() {
	_free_paragraphs();
}
