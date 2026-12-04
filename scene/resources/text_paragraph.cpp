/**************************************************************************/
/*  text_paragraph.cpp                                                    */

#include "text_paragraph.h"

#include "core/object/class_registry.h"

void TextParagraph::register_members() {
	ClassRegistry::bind_method(D_METHOD("clear"), &TextParagraph::clear);
	ClassRegistry::bind_method(D_METHOD("duplicate"), &TextParagraph::duplicate);

	ClassRegistry::bind_method(D_METHOD("set_direction", "direction"), &TextParagraph::set_direction);
	ClassRegistry::bind_method(D_METHOD("get_direction"), &TextParagraph::get_direction);
	ClassRegistry::bind_method(D_METHOD("get_inferred_direction"), &TextParagraph::get_inferred_direction);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "direction", PROPERTY_HINT_ENUM, "Auto,Left-to-right,Right-to-left"), "set_direction", "get_direction");
	// If compiling the editor with TextSystemFallback only,
	// `--doctool` would change the default value to `TextSystem::DIRECTION_LTR`.
	// Force it so that it's consistent regardless of the backend.
	ADD_PROPERTY_DEFAULT("direction", TextSystem::DIRECTION_AUTO);

	ClassRegistry::bind_method(D_METHOD("set_custom_punctuation", "custom_punctuation"), &TextParagraph::set_custom_punctuation);
	ClassRegistry::bind_method(D_METHOD("get_custom_punctuation"), &TextParagraph::get_custom_punctuation);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "custom_punctuation"), "set_custom_punctuation", "get_custom_punctuation");

	ClassRegistry::bind_method(D_METHOD("set_orientation", "orientation"), &TextParagraph::set_orientation);
	ClassRegistry::bind_method(D_METHOD("get_orientation"), &TextParagraph::get_orientation);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "orientation", PROPERTY_HINT_ENUM, "Horizontal,Orientation"), "set_orientation", "get_orientation");

	ClassRegistry::bind_method(D_METHOD("set_preserve_invalid", "enabled"), &TextParagraph::set_preserve_invalid);
	ClassRegistry::bind_method(D_METHOD("get_preserve_invalid"), &TextParagraph::get_preserve_invalid);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "preserve_invalid"), "set_preserve_invalid", "get_preserve_invalid");

	ClassRegistry::bind_method(D_METHOD("set_preserve_control", "enabled"), &TextParagraph::set_preserve_control);
	ClassRegistry::bind_method(D_METHOD("get_preserve_control"), &TextParagraph::get_preserve_control);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "preserve_control"), "set_preserve_control", "get_preserve_control");

	ClassRegistry::bind_method(D_METHOD("set_bidi_override", "override"), &TextParagraph::set_bidi_override);

	ClassRegistry::bind_method(D_METHOD("set_dropcap", "text", "font", "font_size", "dropcap_margins", "language"), &TextParagraph::set_dropcap, DEFVAL(Rect2()), DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("clear_dropcap"), &TextParagraph::clear_dropcap);

	ClassRegistry::bind_method(D_METHOD("add_string", "text", "font", "font_size", "language", "meta"), &TextParagraph::add_string, DEFVAL(""), DEFVAL(Variant()));
	ClassRegistry::bind_method(D_METHOD("add_object", "key", "size", "inline_align", "length", "baseline"), &TextParagraph::add_object, DEFVAL(INLINE_ALIGNMENT_CENTER), DEFVAL(1), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("resize_object", "key", "size", "inline_align", "baseline"), &TextParagraph::resize_object, DEFVAL(INLINE_ALIGNMENT_CENTER), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("has_object", "key"), &TextParagraph::has_object);

	ClassRegistry::bind_method(D_METHOD("set_alignment", "alignment"), &TextParagraph::set_alignment);
	ClassRegistry::bind_method(D_METHOD("get_alignment"), &TextParagraph::get_alignment);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "alignment", PROPERTY_HINT_ENUM, "Left,Center,Right,Fill"), "set_alignment", "get_alignment");

	ClassRegistry::bind_method(D_METHOD("tab_align", "tab_stops"), &TextParagraph::tab_align);

	ClassRegistry::bind_method(D_METHOD("set_break_flags", "flags"), &TextParagraph::set_break_flags);
	ClassRegistry::bind_method(D_METHOD("get_break_flags"), &TextParagraph::get_break_flags);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "break_flags", PROPERTY_HINT_FLAGS, "Mandatory,Word Bound,Grapheme Bound,Adaptive,Trim Spaces"), "set_break_flags", "get_break_flags");

	ClassRegistry::bind_method(D_METHOD("set_justification_flags", "flags"), &TextParagraph::set_justification_flags);
	ClassRegistry::bind_method(D_METHOD("get_justification_flags"), &TextParagraph::get_justification_flags);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "justification_flags", PROPERTY_HINT_FLAGS, "Kashida Justification:1,Word Justification:2,Trim Edge Spaces After Justification:4,Justify Only After Last Tab:8,Constrain Ellipsis:16,Skip Last Line:32,Skip Last Line With Visible Characters:64,Do Not Skip Single Line:128"), "set_justification_flags", "get_justification_flags");

	ClassRegistry::bind_method(D_METHOD("set_text_overrun_behavior", "overrun_behavior"), &TextParagraph::set_text_overrun_behavior);
	ClassRegistry::bind_method(D_METHOD("get_text_overrun_behavior"), &TextParagraph::get_text_overrun_behavior);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "text_overrun_behavior", PROPERTY_HINT_ENUM, "Trim Nothing,Trim Characters,Trim Words,Ellipsis (6+ Characters),Word Ellipsis (6+ Characters),Ellipsis (Always),Word Ellipsis (Always)"), "set_text_overrun_behavior", "get_text_overrun_behavior");

	ClassRegistry::bind_method(D_METHOD("set_ellipsis_char", "char"), &TextParagraph::set_ellipsis_char);
	ClassRegistry::bind_method(D_METHOD("get_ellipsis_char"), &TextParagraph::get_ellipsis_char);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "ellipsis_char"), "set_ellipsis_char", "get_ellipsis_char");

	ClassRegistry::bind_method(D_METHOD("set_width", "width"), &TextParagraph::set_width);
	ClassRegistry::bind_method(D_METHOD("get_width"), &TextParagraph::get_width);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "width"), "set_width", "get_width");

	ClassRegistry::bind_method(D_METHOD("get_non_wrapped_size"), &TextParagraph::get_non_wrapped_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &TextParagraph::get_size);

	ClassRegistry::bind_method(D_METHOD("get_rid"), &TextParagraph::get_rid);
	ClassRegistry::bind_method(D_METHOD("get_line_rid", "line"), &TextParagraph::get_line_rid);
	ClassRegistry::bind_method(D_METHOD("get_dropcap_rid"), &TextParagraph::get_dropcap_rid);

	ClassRegistry::bind_method(D_METHOD("get_range"), &TextParagraph::get_range);

	ClassRegistry::bind_method(D_METHOD("get_line_count"), &TextParagraph::get_line_count);

	ClassRegistry::bind_method(D_METHOD("set_max_lines_visible", "max_lines_visible"), &TextParagraph::set_max_lines_visible);
	ClassRegistry::bind_method(D_METHOD("get_max_lines_visible"), &TextParagraph::get_max_lines_visible);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_lines_visible"), "set_max_lines_visible", "get_max_lines_visible");

	ClassRegistry::bind_method(D_METHOD("set_line_spacing", "line_spacing"), &TextParagraph::set_line_spacing);
	ClassRegistry::bind_method(D_METHOD("get_line_spacing"), &TextParagraph::get_line_spacing);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "line_spacing"), "set_line_spacing", "get_line_spacing");

	ClassRegistry::bind_method(D_METHOD("get_line_objects", "line"), &TextParagraph::get_line_objects);
	ClassRegistry::bind_method(D_METHOD("get_line_object_rect", "line", "key"), &TextParagraph::get_line_object_rect);
	ClassRegistry::bind_method(D_METHOD("get_line_size", "line"), &TextParagraph::get_line_size);
	ClassRegistry::bind_method(D_METHOD("get_line_range", "line"), &TextParagraph::get_line_range);
	ClassRegistry::bind_method(D_METHOD("get_line_ascent", "line"), &TextParagraph::get_line_ascent);
	ClassRegistry::bind_method(D_METHOD("get_line_descent", "line"), &TextParagraph::get_line_descent);
	ClassRegistry::bind_method(D_METHOD("get_line_width", "line"), &TextParagraph::get_line_width);
	ClassRegistry::bind_method(D_METHOD("get_line_underline_position", "line"), &TextParagraph::get_line_underline_position);
	ClassRegistry::bind_method(D_METHOD("get_line_underline_thickness", "line"), &TextParagraph::get_line_underline_thickness);

	ClassRegistry::bind_method(D_METHOD("get_dropcap_size"), &TextParagraph::get_dropcap_size);
	ClassRegistry::bind_method(D_METHOD("get_dropcap_lines"), &TextParagraph::get_dropcap_lines);

	ClassRegistry::bind_method(D_METHOD("draw", "canvas", "pos", "color", "dc_color", "oversampling"), &TextParagraph::draw, DEFVAL(Color(1, 1, 1)), DEFVAL(Color(1, 1, 1)), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_outline", "canvas", "pos", "outline_size", "color", "dc_color", "oversampling"), &TextParagraph::draw_outline, DEFVAL(1), DEFVAL(Color(1, 1, 1)), DEFVAL(Color(1, 1, 1)), DEFVAL(0.0));

	ClassRegistry::bind_method(D_METHOD("draw_line", "canvas", "pos", "line", "color", "oversampling"), &TextParagraph::draw_line, DEFVAL(Color(1, 1, 1)), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_line_outline", "canvas", "pos", "line", "outline_size", "color", "oversampling"), &TextParagraph::draw_line_outline, DEFVAL(1), DEFVAL(Color(1, 1, 1)), DEFVAL(0.0));

	ClassRegistry::bind_method(D_METHOD("draw_dropcap", "canvas", "pos", "color", "oversampling"), &TextParagraph::draw_dropcap, DEFVAL(Color(1, 1, 1)), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_dropcap_outline", "canvas", "pos", "outline_size", "color", "oversampling"), &TextParagraph::draw_dropcap_outline, DEFVAL(1), DEFVAL(Color(1, 1, 1)), DEFVAL(0.0));

	ClassRegistry::bind_method(D_METHOD("hit_test", "coords"), &TextParagraph::hit_test);
}

void TextParagraph::_shape_lines() const {
	// When a shaped text is invalidated by an external source, we want to reshape it.
	if (!TS->shaped_text_is_ready(rid) || !TS->shaped_text_is_ready(dropcap_rid)) {
		lines_dirty = true;
	}

	for (const RID &line_rid : lines_rid) {
		if (!TS->shaped_text_is_ready(line_rid)) {
			lines_dirty = true;
			break;
		}
	}

	if (lines_dirty) {
		for (const RID &line_rid : lines_rid) {
			TS->free_rid(line_rid);
		}
		lines_rid.clear();

		if (!tab_stops.is_empty()) {
			TS->shaped_text_tab_align(rid, tab_stops);
		}

		float h_offset = 0.f;
		float v_offset = 0.f;
		int start = 0;
		dropcap_lines = 0;

		if (TS->shaped_text_get_orientation(dropcap_rid) == TextSystem::ORIENTATION_HORIZONTAL) {
			h_offset = TS->shaped_text_get_size(dropcap_rid).x + dropcap_margins.size.x + dropcap_margins.position.x;
			v_offset = TS->shaped_text_get_size(dropcap_rid).y + dropcap_margins.size.y + dropcap_margins.position.y;
		} else {
			h_offset = TS->shaped_text_get_size(dropcap_rid).y + dropcap_margins.size.y + dropcap_margins.position.y;
			v_offset = TS->shaped_text_get_size(dropcap_rid).x + dropcap_margins.size.x + dropcap_margins.position.x;
		}

		Size2i range = TS->shaped_text_get_range(rid);
		if (h_offset > 0) {
			// Dropcap, flow around.
			PackedInt32Array line_breaks = TS->shaped_text_get_line_breaks(rid, width - h_offset, 0, brk_flags);
			for (int i = 0; i < line_breaks.size(); i = i + 2) {
				RID line = TS->shaped_text_substr(rid, line_breaks[i], line_breaks[i + 1] - line_breaks[i]);
				float h = (TS->shaped_text_get_orientation(line) == TextSystem::ORIENTATION_HORIZONTAL) ? TS->shaped_text_get_size(line).y : TS->shaped_text_get_size(line).x;
				h += line_spacing;
				if (!tab_stops.is_empty()) {
					TS->shaped_text_tab_align(line, tab_stops);
				}
				start = (i < line_breaks.size() - 2) ? line_breaks[i + 2] : range.y;
				lines_rid.push_back(line);
				if (v_offset < h) {
					break;
				}
				dropcap_lines++;
				v_offset -= h;
			}
		}
		// Use fixed for the rest of lines.
		if (start == 0 || start < range.y) {
			PackedInt32Array line_breaks = TS->shaped_text_get_line_breaks(rid, width, start, brk_flags);
			for (int i = 0; i < line_breaks.size(); i = i + 2) {
				RID line = TS->shaped_text_substr(rid, line_breaks[i], line_breaks[i + 1] - line_breaks[i]);
				if (!tab_stops.is_empty()) {
					TS->shaped_text_tab_align(line, tab_stops);
				}
				lines_rid.push_back(line);
			}
		}

		BitField<TextSystem::TextOverrunFlag> overrun_flags = TextSystem::get_overrun_flags_from_behavior(overrun_behavior);

		bool autowrap_enabled = brk_flags.has_flag(TextSystem::BREAK_WORD_BOUND) || brk_flags.has_flag(TextSystem::BREAK_GRAPHEME_BOUND);

		// Fill after min_size calculation.
		if (autowrap_enabled) {
			int visible_lines = (max_lines_visible >= 0) ? MIN(max_lines_visible, (int)lines_rid.size()) : (int)lines_rid.size();
			bool lines_hidden = visible_lines > 0 && visible_lines < (int)lines_rid.size();
			if (lines_hidden) {
				overrun_flags.set_flag(TextSystem::OVERRUN_ENFORCE_ELLIPSIS);
			}
			if (alignment == HORIZONTAL_ALIGNMENT_FILL) {
				int jst_to_line = visible_lines;
				if (lines_rid.size() == 1 && jst_flags.has_flag(TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE)) {
					jst_to_line = lines_rid.size();
				} else {
					if (jst_flags.has_flag(TextSystem::JUSTIFICATION_SKIP_LAST_LINE)) {
						jst_to_line = visible_lines - 1;
					}
					if (jst_flags.has_flag(TextSystem::JUSTIFICATION_SKIP_LAST_LINE_WITH_VISIBLE_CHARS)) {
						for (int i = visible_lines - 1; i >= 0; i--) {
							if (TS->shaped_text_has_visible_chars(lines_rid[i])) {
								jst_to_line = i;
								break;
							}
						}
					}
				}
				for (int i = 0; i < (int)lines_rid.size(); i++) {
					float line_w = (i <= dropcap_lines) ? (width - h_offset) : width;
					if (i < jst_to_line) {
						TS->shaped_text_fit_to_width(lines_rid[i], line_w, jst_flags);
					} else if (i == (visible_lines - 1)) {
						TS->shaped_text_set_custom_ellipsis(lines_rid[visible_lines - 1], (el_char.length() > 0) ? el_char[0] : 0x2026);
						TS->shaped_text_overrun_trim_to_width(lines_rid[visible_lines - 1], line_w, overrun_flags);
					}
				}
			} else if (lines_hidden) {
				TS->shaped_text_set_custom_ellipsis(lines_rid[visible_lines - 1], (el_char.length() > 0) ? el_char[0] : 0x2026);
				TS->shaped_text_overrun_trim_to_width(lines_rid[visible_lines - 1], (visible_lines - 1 <= dropcap_lines) ? (width - h_offset) : width, overrun_flags);
			}
		} else {
			// Autowrap disabled.
			int jst_to_line = lines_rid.size();
			if (lines_rid.size() == 1 && jst_flags.has_flag(TextSystem::JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE)) {
				jst_to_line = lines_rid.size();
			} else {
				if (jst_flags.has_flag(TextSystem::JUSTIFICATION_SKIP_LAST_LINE)) {
					jst_to_line = lines_rid.size() - 1;
				}
				if (jst_flags.has_flag(TextSystem::JUSTIFICATION_SKIP_LAST_LINE_WITH_VISIBLE_CHARS)) {
					for (int i = lines_rid.size() - 1; i >= 0; i--) {
						if (TS->shaped_text_has_visible_chars(lines_rid[i])) {
							jst_to_line = i;
							break;
						}
					}
				}
			}
			for (int i = 0; i < (int)lines_rid.size(); i++) {
				float line_w = (i <= dropcap_lines) ? (width - h_offset) : width;
				if (i < jst_to_line && alignment == HORIZONTAL_ALIGNMENT_FILL) {
					TS->shaped_text_fit_to_width(lines_rid[i], line_w, jst_flags);
					overrun_flags.set_flag(TextSystem::OVERRUN_JUSTIFICATION_AWARE);
					TS->shaped_text_set_custom_ellipsis(lines_rid[i], (el_char.length() > 0) ? el_char[0] : 0x2026);
					TS->shaped_text_overrun_trim_to_width(lines_rid[i], line_w, overrun_flags);
					TS->shaped_text_fit_to_width(lines_rid[i], line_w, jst_flags | TextSystem::JUSTIFICATION_CONSTRAIN_ELLIPSIS);
				} else {
					TS->shaped_text_set_custom_ellipsis(lines_rid[i], (el_char.length() > 0) ? el_char[0] : 0x2026);
					TS->shaped_text_overrun_trim_to_width(lines_rid[i], line_w, overrun_flags);
				}
			}
		}
		lines_dirty = false;
	}
}

RID TextParagraph::get_rid() const {
	return rid;
}

RID TextParagraph::get_line_rid(int in_line) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	RETURN_VALUE_IF(in_line < 0 || in_line >= (int)lines_rid.size(), RID());
	return lines_rid[in_line];
}

RID TextParagraph::get_dropcap_rid() const {
	return dropcap_rid;
}

void TextParagraph::clear() {
	_THREAD_SAFE_METHOD_

	for (const RID &line_rid : lines_rid) {
		TS->free_rid(line_rid);
	}
	lines_rid.clear();
	TS->shaped_text_clear(rid);
	TS->shaped_text_clear(dropcap_rid);
}

Ref<TextParagraph> TextParagraph::duplicate() const {
	Ref<TextParagraph> copy;
	copy.instantiate();
	if (dropcap_rid.is_valid()) {
		TS->free_rid(copy->dropcap_rid);
		copy->dropcap_rid = TS->shaped_text_duplicate(dropcap_rid);
	}
	copy->dropcap_lines = dropcap_lines;
	copy->dropcap_margins = dropcap_margins;
	if (rid.is_valid()) {
		TS->free_rid(copy->rid);
		copy->rid = TS->shaped_text_duplicate(rid);
	}
	copy->lines_dirty = true;
	copy->line_spacing = line_spacing;
	copy->width = width;
	copy->max_lines_visible = max_lines_visible;
	copy->brk_flags = brk_flags;
	copy->jst_flags = jst_flags;
	copy->el_char = el_char;
	copy->overrun_behavior = overrun_behavior;
	copy->alignment = alignment;
	copy->tab_stops = tab_stops;

	return copy;
}

void TextParagraph::set_preserve_invalid(bool in_enabled) {
	_THREAD_SAFE_METHOD_

	TS->shaped_text_set_preserve_invalid(rid, in_enabled);
	TS->shaped_text_set_preserve_invalid(dropcap_rid, in_enabled);
	lines_dirty = true;
}

bool TextParagraph::get_preserve_invalid() const {
	_THREAD_SAFE_METHOD_

	return TS->shaped_text_get_preserve_invalid(rid);
}

void TextParagraph::set_preserve_control(bool in_enabled) {
	_THREAD_SAFE_METHOD_

	TS->shaped_text_set_preserve_control(rid, in_enabled);
	TS->shaped_text_set_preserve_control(dropcap_rid, in_enabled);
	lines_dirty = true;
}

bool TextParagraph::get_preserve_control() const {
	_THREAD_SAFE_METHOD_

	return TS->shaped_text_get_preserve_control(rid);
}

void TextParagraph::set_direction(TextSystem::Direction in_direction) {
	_THREAD_SAFE_METHOD_

	TS->shaped_text_set_direction(rid, in_direction);
	TS->shaped_text_set_direction(dropcap_rid, in_direction);
	lines_dirty = true;
}

TextSystem::Direction TextParagraph::get_direction() const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	return TS->shaped_text_get_direction(rid);
}

TextSystem::Direction TextParagraph::get_inferred_direction() const {
	_THREAD_SAFE_METHOD_

	const_cast<TextParagraph *>(this)->_shape_lines();
	return TS->shaped_text_get_inferred_direction(rid);
}

void TextParagraph::set_custom_punctuation(const String &in_punct) {
	_THREAD_SAFE_METHOD_

	TS->shaped_text_set_custom_punctuation(rid, in_punct);
	lines_dirty = true;
}

String TextParagraph::get_custom_punctuation() const {
	_THREAD_SAFE_METHOD_

	return TS->shaped_text_get_custom_punctuation(rid);
}

void TextParagraph::set_orientation(TextSystem::Orientation in_orientation) {
	_THREAD_SAFE_METHOD_

	TS->shaped_text_set_orientation(rid, in_orientation);
	TS->shaped_text_set_orientation(dropcap_rid, in_orientation);
	lines_dirty = true;
}

TextSystem::Orientation TextParagraph::get_orientation() const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	return TS->shaped_text_get_orientation(rid);
}

bool TextParagraph::set_dropcap(const String &in_text, const Ref<Font> &in_font, int in_font_size, const Rect2 &in_dropcap_margins, const String &in_language) {
	_THREAD_SAFE_METHOD_
	RETURN_VALUE_IF(in_font.is_null(), false);
	TS->shaped_text_clear(dropcap_rid);
	dropcap_margins = in_dropcap_margins;
	bool res = TS->shaped_text_add_string(dropcap_rid, in_text, in_font->get_rids(), in_font_size, in_font->get_opentype_features(), in_language);
	lines_dirty = true;
	return res;
}

void TextParagraph::clear_dropcap() {
	_THREAD_SAFE_METHOD_
	dropcap_margins = Rect2();
	TS->shaped_text_clear(dropcap_rid);
	lines_dirty = true;
}

bool TextParagraph::add_string(const String &in_text, const Ref<Font> &in_font, int in_font_size, const String &in_language, const Variant &in_meta) {
	_THREAD_SAFE_METHOD_
	RETURN_VALUE_IF(in_font.is_null(), false);
	bool res = TS->shaped_text_add_string(rid, in_text, in_font->get_rids(), in_font_size, in_font->get_opentype_features(), in_language, in_meta);
	lines_dirty = true;
	return res;
}

void TextParagraph::set_bidi_override(const Array &in_override) {
	_THREAD_SAFE_METHOD_

	TS->shaped_text_set_bidi_override(rid, in_override);
	lines_dirty = true;
}

bool TextParagraph::add_object(Variant in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align, int in_length_arg, float in_baseline) {
	_THREAD_SAFE_METHOD_

	bool res = TS->shaped_text_add_object(rid, in_key, in_size_arg, in_inline_align, in_length_arg, in_baseline);
	lines_dirty = true;
	return res;
}

bool TextParagraph::resize_object(Variant in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align, float in_baseline) {
	_THREAD_SAFE_METHOD_

	bool res = TS->shaped_text_resize_object(rid, in_key, in_size_arg, in_inline_align, in_baseline);
	lines_dirty = true;
	return res;
}

bool TextParagraph::has_object(Variant in_key) const {
	_THREAD_SAFE_METHOD_

	return TS->shaped_text_has_object(rid, in_key);
}

void TextParagraph::set_alignment(HorizontalAlignment in_alignment) {
	_THREAD_SAFE_METHOD_

	if (alignment != in_alignment) {
		if (alignment == HORIZONTAL_ALIGNMENT_FILL || in_alignment == HORIZONTAL_ALIGNMENT_FILL) {
			alignment = in_alignment;
			lines_dirty = true;
		} else {
			alignment = in_alignment;
		}
	}
}

HorizontalAlignment TextParagraph::get_alignment() const {
	return alignment;
}

void TextParagraph::tab_align(const Vector<float> &in_tab_stops) {
	_THREAD_SAFE_METHOD_

	tab_stops = in_tab_stops;
	lines_dirty = true;
}

void TextParagraph::set_justification_flags(BitField<TextSystem::JustificationFlag> in_flags_arg) {
	_THREAD_SAFE_METHOD_

	if (jst_flags != in_flags_arg) {
		jst_flags = in_flags_arg;
		lines_dirty = true;
	}
}

BitField<TextSystem::JustificationFlag> TextParagraph::get_justification_flags() const {
	return jst_flags;
}

void TextParagraph::set_break_flags(BitField<TextSystem::LineBreakFlag> in_flags_arg) {
	_THREAD_SAFE_METHOD_

	if (brk_flags != in_flags_arg) {
		brk_flags = in_flags_arg;
		lines_dirty = true;
	}
}

BitField<TextSystem::LineBreakFlag> TextParagraph::get_break_flags() const {
	return brk_flags;
}

void TextParagraph::set_text_overrun_behavior(TextSystem::OverrunBehavior in_behavior) {
	_THREAD_SAFE_METHOD_

	if (overrun_behavior != in_behavior) {
		overrun_behavior = in_behavior;
		lines_dirty = true;
	}
}

TextSystem::OverrunBehavior TextParagraph::get_text_overrun_behavior() const {
	return overrun_behavior;
}

void TextParagraph::set_ellipsis_char(const String &in_char) {
	String c = in_char;
	if (c.length() > 1) {
		PRINT_WARNING("Ellipsis must be exactly one character long (" + itos(c.length()) + " characters given).");
		c = c.left(1);
	}
	if (el_char == c) {
		return;
	}
	el_char = c;
	lines_dirty = true;
}

String TextParagraph::get_ellipsis_char() const {
	return el_char;
}

void TextParagraph::set_width(float in_width_arg) {
	_THREAD_SAFE_METHOD_

	if (width != in_width_arg) {
		width = in_width_arg;
		lines_dirty = true;
	}
}

float TextParagraph::get_width() const {
	return width;
}

Size2 TextParagraph::get_non_wrapped_size() const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	return TS->shaped_text_get_size(rid);
}

Size2 TextParagraph::get_size() const {
	_THREAD_SAFE_METHOD_

	_shape_lines();

	float h_offset = 0.f;
	float v_offset = 0.f;
	if (TS->shaped_text_get_orientation(dropcap_rid) == TextSystem::ORIENTATION_HORIZONTAL) {
		h_offset = TS->shaped_text_get_size(dropcap_rid).x + dropcap_margins.size.x + dropcap_margins.position.x;
		v_offset = TS->shaped_text_get_size(dropcap_rid).y + dropcap_margins.size.y + dropcap_margins.position.y;
	} else {
		h_offset = TS->shaped_text_get_size(dropcap_rid).y + dropcap_margins.size.y + dropcap_margins.position.y;
		v_offset = TS->shaped_text_get_size(dropcap_rid).x + dropcap_margins.size.x + dropcap_margins.position.x;
	}

	Size2 size;
	int visible_lines = (max_lines_visible >= 0) ? MIN(max_lines_visible, (int)lines_rid.size()) : (int)lines_rid.size();
	for (int i = 0; i < visible_lines; i++) {
		Size2 lsize = TS->shaped_text_get_size(lines_rid[i]);
		if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
			if (h_offset > 0 && i <= dropcap_lines) {
				lsize.x += h_offset;
			}
			size.x = MAX(size.x, lsize.x);
			size.y += lsize.y;
			if (i != visible_lines - 1) {
				size.y += line_spacing;
			}
		} else {
			if (h_offset > 0 && i <= dropcap_lines) {
				lsize.y += h_offset;
			}
			size.x += lsize.x;
			size.y = MAX(size.y, lsize.y);
			if (i != visible_lines - 1) {
				size.x += line_spacing;
			}
		}
	}
	if (h_offset > 0) {
		if (TS->shaped_text_get_orientation(dropcap_rid) == TextSystem::ORIENTATION_HORIZONTAL) {
			size.y = MAX(size.y, v_offset);
		} else {
			size.x = MAX(size.x, v_offset);
		}
	}
	return size;
}

Vector2i TextParagraph::get_range() const {
	_THREAD_SAFE_METHOD_

	return TS->shaped_text_get_range(rid);
}

int TextParagraph::get_line_count() const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	return (int)lines_rid.size();
}

void TextParagraph::set_max_lines_visible(int in_lines) {
	_THREAD_SAFE_METHOD_

	if (in_lines != max_lines_visible) {
		max_lines_visible = in_lines;
		lines_dirty = true;
	}
}

int TextParagraph::get_max_lines_visible() const {
	return max_lines_visible;
}

void TextParagraph::set_line_spacing(float in_spacing) {
	_THREAD_SAFE_METHOD_

	if (line_spacing != in_spacing) {
		line_spacing = in_spacing;
		lines_dirty = true;
	}
}

float TextParagraph::get_line_spacing() const {
	return line_spacing;
}

Array TextParagraph::get_line_objects(int in_line) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	RETURN_VALUE_IF(in_line < 0 || in_line >= (int)lines_rid.size(), Array());
	return TS->shaped_text_get_objects(lines_rid[in_line]);
}

Rect2 TextParagraph::get_line_object_rect(int in_line, Variant in_key) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	RETURN_VALUE_IF(in_line < 0 || in_line >= (int)lines_rid.size(), Rect2());

	Vector2 ofs;

	float h_offset = 0.f;
	if (TS->shaped_text_get_orientation(dropcap_rid) == TextSystem::ORIENTATION_HORIZONTAL) {
		h_offset = TS->shaped_text_get_size(dropcap_rid).x + dropcap_margins.size.x + dropcap_margins.position.x;
	} else {
		h_offset = TS->shaped_text_get_size(dropcap_rid).y + dropcap_margins.size.y + dropcap_margins.position.y;
	}

	for (int i = 0; i <= in_line; i++) {
		float l_width = width > 0 ? width : get_size().x;
		if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
			ofs.x = 0.f;
			ofs.y += TS->shaped_text_get_ascent(lines_rid[i]);
			if (i <= dropcap_lines) {
				if (TS->shaped_text_get_inferred_direction(dropcap_rid) == TextSystem::DIRECTION_LTR) {
					ofs.x -= h_offset;
				}
				l_width -= h_offset;
			}
		} else {
			ofs.y = 0.f;
			ofs.x += TS->shaped_text_get_ascent(lines_rid[i]);
			if (i <= dropcap_lines) {
				if (TS->shaped_text_get_inferred_direction(dropcap_rid) == TextSystem::DIRECTION_LTR) {
					ofs.y -= h_offset;
				}
				l_width -= h_offset;
			}
		}
		float length = TS->shaped_text_get_width(lines_rid[i]);
		if (l_width > 0) {
			switch (alignment) {
				case HORIZONTAL_ALIGNMENT_FILL:
					if (TS->shaped_text_get_inferred_direction(lines_rid[i]) == TextSystem::DIRECTION_RTL) {
						if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
							ofs.x += l_width - length;
						} else {
							ofs.y += l_width - length;
						}
					}
					break;
				case HORIZONTAL_ALIGNMENT_LEFT:
					break;
				case HORIZONTAL_ALIGNMENT_CENTER: {
					if (length <= l_width) {
						if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
							ofs.x += Math::floor((l_width - length) / 2.0);
						} else {
							ofs.y += Math::floor((l_width - length) / 2.0);
						}
					} else if (TS->shaped_text_get_inferred_direction(lines_rid[i]) == TextSystem::DIRECTION_RTL) {
						if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
							ofs.x += l_width - length;
						} else {
							ofs.y += l_width - length;
						}
					}
				} break;
				case HORIZONTAL_ALIGNMENT_RIGHT: {
					if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
						ofs.x += l_width - length;
					} else {
						ofs.y += l_width - length;
					}
				} break;
			}
		}
		if (i != in_line) {
			if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
				ofs.x = 0.f;
				ofs.y += TS->shaped_text_get_descent(lines_rid[i]) + line_spacing;
			} else {
				ofs.y = 0.f;
				ofs.x += TS->shaped_text_get_descent(lines_rid[i]) + line_spacing;
			}
		}
	}

	Rect2 rect = TS->shaped_text_get_object_rect(lines_rid[in_line], in_key);
	rect.position += ofs;

	return rect;
}

Size2 TextParagraph::get_line_size(int in_line) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	RETURN_VALUE_IF(in_line < 0 || in_line >= (int)lines_rid.size(), Size2());
	return TS->shaped_text_get_size(lines_rid[in_line]);
}

Vector2i TextParagraph::get_line_range(int in_line) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	RETURN_VALUE_IF(in_line < 0 || in_line >= (int)lines_rid.size(), Vector2i());
	return TS->shaped_text_get_range(lines_rid[in_line]);
}

float TextParagraph::get_line_ascent(int in_line) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	RETURN_VALUE_IF(in_line < 0 || in_line >= (int)lines_rid.size(), 0.f);
	return TS->shaped_text_get_ascent(lines_rid[in_line]);
}

float TextParagraph::get_line_descent(int in_line) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	RETURN_VALUE_IF(in_line < 0 || in_line >= (int)lines_rid.size(), 0.f);
	return TS->shaped_text_get_descent(lines_rid[in_line]);
}

float TextParagraph::get_line_width(int in_line) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	RETURN_VALUE_IF(in_line < 0 || in_line >= (int)lines_rid.size(), 0.f);
	return TS->shaped_text_get_width(lines_rid[in_line]);
}

float TextParagraph::get_line_underline_position(int in_line) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	RETURN_VALUE_IF(in_line < 0 || in_line >= (int)lines_rid.size(), 0.f);
	return TS->shaped_text_get_underline_position(lines_rid[in_line]);
}

float TextParagraph::get_line_underline_thickness(int in_line) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	RETURN_VALUE_IF(in_line < 0 || in_line >= (int)lines_rid.size(), 0.f);
	return TS->shaped_text_get_underline_thickness(lines_rid[in_line]);
}

Size2 TextParagraph::get_dropcap_size() const {
	_THREAD_SAFE_METHOD_

	return TS->shaped_text_get_size(dropcap_rid) + dropcap_margins.size + dropcap_margins.position;
}

int TextParagraph::get_dropcap_lines() const {
	return dropcap_lines;
}

void TextParagraph::draw(RID in_canvas, const Vector2 &in_pos_arg, const Color &in_color, const Color &in_dc_color, float in_oversampling) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	Vector2 ofs = in_pos_arg;
	float h_offset = 0.f;
	if (TS->shaped_text_get_orientation(dropcap_rid) == TextSystem::ORIENTATION_HORIZONTAL) {
		h_offset = TS->shaped_text_get_size(dropcap_rid).x + dropcap_margins.size.x + dropcap_margins.position.x;
	} else {
		h_offset = TS->shaped_text_get_size(dropcap_rid).y + dropcap_margins.size.y + dropcap_margins.position.y;
	}

	if (h_offset > 0) {
		// Draw dropcap.
		float l_width = width > 0 ? width : get_size().x;
		Vector2 dc_off = ofs;
		if (TS->shaped_text_get_inferred_direction(dropcap_rid) == TextSystem::DIRECTION_RTL) {
			if (TS->shaped_text_get_orientation(dropcap_rid) == TextSystem::ORIENTATION_HORIZONTAL) {
				dc_off.x += l_width - h_offset;
			} else {
				dc_off.y += l_width - h_offset;
			}
		}
		TS->shaped_text_draw(dropcap_rid, in_canvas, dc_off + Vector2(0, TS->shaped_text_get_ascent(dropcap_rid) + dropcap_margins.size.y + dropcap_margins.position.y / 2), -1, -1, in_dc_color, in_oversampling);
	}

	int lines_visible = (max_lines_visible >= 0) ? MIN(max_lines_visible, (int)lines_rid.size()) : (int)lines_rid.size();

	for (int i = 0; i < lines_visible; i++) {
		float l_width = width > 0 ? width : get_size().x;
		if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
			ofs.x = in_pos_arg.x;
			ofs.y += TS->shaped_text_get_ascent(lines_rid[i]);
			if (i <= dropcap_lines) {
				if (TS->shaped_text_get_inferred_direction(dropcap_rid) == TextSystem::DIRECTION_LTR) {
					ofs.x -= h_offset;
				}
				l_width -= h_offset;
			}
		} else {
			ofs.y = in_pos_arg.y;
			ofs.x += TS->shaped_text_get_ascent(lines_rid[i]);
			if (i <= dropcap_lines) {
				if (TS->shaped_text_get_inferred_direction(dropcap_rid) == TextSystem::DIRECTION_LTR) {
					ofs.y -= h_offset;
				}
				l_width -= h_offset;
			}
		}
		float line_width = TS->shaped_text_get_width(lines_rid[i]);
		if (l_width > 0) {
			switch (alignment) {
				case HORIZONTAL_ALIGNMENT_FILL:
					if (TS->shaped_text_get_inferred_direction(lines_rid[i]) == TextSystem::DIRECTION_RTL) {
						if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
							ofs.x += l_width - line_width;
						} else {
							ofs.y += l_width - line_width;
						}
					}
					break;
				case HORIZONTAL_ALIGNMENT_LEFT:
					break;
				case HORIZONTAL_ALIGNMENT_CENTER: {
					if (line_width <= l_width) {
						if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
							ofs.x += Math::floor((l_width - line_width) / 2.0);
						} else {
							ofs.y += Math::floor((l_width - line_width) / 2.0);
						}
					} else if (TS->shaped_text_get_inferred_direction(lines_rid[i]) == TextSystem::DIRECTION_RTL) {
						if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
							ofs.x += l_width - line_width;
						} else {
							ofs.y += l_width - line_width;
						}
					}
				} break;
				case HORIZONTAL_ALIGNMENT_RIGHT: {
					if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
						ofs.x += l_width - line_width;
					} else {
						ofs.y += l_width - line_width;
					}
				} break;
			}
		}
		float clip_l;
		if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
			clip_l = MAX(0, in_pos_arg.x - ofs.x);
		} else {
			clip_l = MAX(0, in_pos_arg.y - ofs.y);
		}
		TS->shaped_text_draw(lines_rid[i], in_canvas, ofs, clip_l, clip_l + l_width, in_color, in_oversampling);
		if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
			ofs.x = in_pos_arg.x;
			ofs.y += TS->shaped_text_get_descent(lines_rid[i]) + line_spacing;
		} else {
			ofs.y = in_pos_arg.y;
			ofs.x += TS->shaped_text_get_descent(lines_rid[i]) + line_spacing;
		}
	}
}

void TextParagraph::draw_outline(RID in_canvas, const Vector2 &in_pos_arg, int in_outline_size, const Color &in_color, const Color &in_dc_color, float in_oversampling) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	Vector2 ofs = in_pos_arg;

	float h_offset = 0.f;
	if (TS->shaped_text_get_orientation(dropcap_rid) == TextSystem::ORIENTATION_HORIZONTAL) {
		h_offset = TS->shaped_text_get_size(dropcap_rid).x + dropcap_margins.size.x + dropcap_margins.position.x;
	} else {
		h_offset = TS->shaped_text_get_size(dropcap_rid).y + dropcap_margins.size.y + dropcap_margins.position.y;
	}

	if (h_offset > 0) {
		// Draw dropcap.
		float l_width = width > 0 ? width : get_size().x;
		Vector2 dc_off = ofs;
		if (TS->shaped_text_get_inferred_direction(dropcap_rid) == TextSystem::DIRECTION_RTL) {
			if (TS->shaped_text_get_orientation(dropcap_rid) == TextSystem::ORIENTATION_HORIZONTAL) {
				dc_off.x += l_width - h_offset;
			} else {
				dc_off.y += l_width - h_offset;
			}
		}
		TS->shaped_text_draw_outline(dropcap_rid, in_canvas, dc_off + Vector2(dropcap_margins.position.x, TS->shaped_text_get_ascent(dropcap_rid) + dropcap_margins.position.y), -1, -1, in_outline_size, in_dc_color, in_oversampling);
	}

	for (int i = 0; i < (int)lines_rid.size(); i++) {
		float l_width = width > 0 ? width : get_size().x;
		if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
			ofs.x = in_pos_arg.x;
			ofs.y += TS->shaped_text_get_ascent(lines_rid[i]);
			if (i <= dropcap_lines) {
				if (TS->shaped_text_get_inferred_direction(dropcap_rid) == TextSystem::DIRECTION_LTR) {
					ofs.x -= h_offset;
				}
				l_width -= h_offset;
			}
		} else {
			ofs.y = in_pos_arg.y;
			ofs.x += TS->shaped_text_get_ascent(lines_rid[i]);
			if (i <= dropcap_lines) {
				if (TS->shaped_text_get_inferred_direction(dropcap_rid) == TextSystem::DIRECTION_LTR) {
					ofs.y -= h_offset;
				}
				l_width -= h_offset;
			}
		}
		float length = TS->shaped_text_get_width(lines_rid[i]);
		if (l_width > 0) {
			switch (alignment) {
				case HORIZONTAL_ALIGNMENT_FILL:
					if (TS->shaped_text_get_inferred_direction(lines_rid[i]) == TextSystem::DIRECTION_RTL) {
						if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
							ofs.x += l_width - length;
						} else {
							ofs.y += l_width - length;
						}
					}
					break;
				case HORIZONTAL_ALIGNMENT_LEFT:
					break;
				case HORIZONTAL_ALIGNMENT_CENTER: {
					if (length <= l_width) {
						if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
							ofs.x += Math::floor((l_width - length) / 2.0);
						} else {
							ofs.y += Math::floor((l_width - length) / 2.0);
						}
					} else if (TS->shaped_text_get_inferred_direction(lines_rid[i]) == TextSystem::DIRECTION_RTL) {
						if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
							ofs.x += l_width - length;
						} else {
							ofs.y += l_width - length;
						}
					}
				} break;
				case HORIZONTAL_ALIGNMENT_RIGHT: {
					if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
						ofs.x += l_width - length;
					} else {
						ofs.y += l_width - length;
					}
				} break;
			}
		}
		float clip_l;
		if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
			clip_l = MAX(0, in_pos_arg.x - ofs.x);
		} else {
			clip_l = MAX(0, in_pos_arg.y - ofs.y);
		}
		TS->shaped_text_draw_outline(lines_rid[i], in_canvas, ofs, clip_l, clip_l + l_width, in_outline_size, in_color, in_oversampling);
		if (TS->shaped_text_get_orientation(lines_rid[i]) == TextSystem::ORIENTATION_HORIZONTAL) {
			ofs.x = in_pos_arg.x;
			ofs.y += TS->shaped_text_get_descent(lines_rid[i]) + line_spacing;
		} else {
			ofs.y = in_pos_arg.y;
			ofs.x += TS->shaped_text_get_descent(lines_rid[i]) + line_spacing;
		}
	}
}

int TextParagraph::hit_test(const Point2 &in_coords) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	Vector2 ofs;
	if (TS->shaped_text_get_orientation(rid) == TextSystem::ORIENTATION_HORIZONTAL) {
		if (ofs.y < 0) {
			return 0;
		}
	} else {
		if (ofs.x < 0) {
			return 0;
		}
	}
	for (const RID &line_rid : lines_rid) {
		if (TS->shaped_text_get_orientation(line_rid) == TextSystem::ORIENTATION_HORIZONTAL) {
			if ((in_coords.y >= ofs.y) && (in_coords.y <= ofs.y + TS->shaped_text_get_size(line_rid).y)) {
				return TS->shaped_text_hit_test_position(line_rid, in_coords.x);
			}
			ofs.y += TS->shaped_text_get_size(line_rid).y + line_spacing;
		} else {
			if ((in_coords.x >= ofs.x) && (in_coords.x <= ofs.x + TS->shaped_text_get_size(line_rid).x)) {
				return TS->shaped_text_hit_test_position(line_rid, in_coords.y);
			}
			ofs.y += TS->shaped_text_get_size(line_rid).x + line_spacing;
		}
	}
	return TS->shaped_text_get_range(rid).y;
}

bool TextParagraph::is_dirty() {
	return lines_dirty;
}

void TextParagraph::draw_dropcap(RID in_canvas, const Vector2 &in_pos_arg, const Color &in_color, float in_oversampling) const {
	_THREAD_SAFE_METHOD_

	Vector2 ofs = in_pos_arg;
	float h_offset = 0.f;
	if (TS->shaped_text_get_orientation(dropcap_rid) == TextSystem::ORIENTATION_HORIZONTAL) {
		h_offset = TS->shaped_text_get_size(dropcap_rid).x + dropcap_margins.size.x + dropcap_margins.position.x;
	} else {
		h_offset = TS->shaped_text_get_size(dropcap_rid).y + dropcap_margins.size.y + dropcap_margins.position.y;
	}

	if (h_offset > 0) {
		// Draw dropcap.
		float l_width = width > 0 ? width : get_size().x;
		if (TS->shaped_text_get_inferred_direction(dropcap_rid) == TextSystem::DIRECTION_RTL) {
			if (TS->shaped_text_get_orientation(dropcap_rid) == TextSystem::ORIENTATION_HORIZONTAL) {
				ofs.x += l_width - h_offset;
			} else {
				ofs.y += l_width - h_offset;
			}
		}
		TS->shaped_text_draw(dropcap_rid, in_canvas, ofs + Vector2(dropcap_margins.position.x, TS->shaped_text_get_ascent(dropcap_rid) + dropcap_margins.position.y), -1, -1, in_color, in_oversampling);
	}
}

void TextParagraph::draw_dropcap_outline(RID in_canvas, const Vector2 &in_pos_arg, int in_outline_size, const Color &in_color, float in_oversampling) const {
	_THREAD_SAFE_METHOD_

	Vector2 ofs = in_pos_arg;
	float h_offset = 0.f;
	if (TS->shaped_text_get_orientation(dropcap_rid) == TextSystem::ORIENTATION_HORIZONTAL) {
		h_offset = TS->shaped_text_get_size(dropcap_rid).x + dropcap_margins.size.x + dropcap_margins.position.x;
	} else {
		h_offset = TS->shaped_text_get_size(dropcap_rid).y + dropcap_margins.size.y + dropcap_margins.position.y;
	}

	if (h_offset > 0) {
		// Draw dropcap.
		float l_width = width > 0 ? width : get_size().x;
		if (TS->shaped_text_get_inferred_direction(dropcap_rid) == TextSystem::DIRECTION_RTL) {
			if (TS->shaped_text_get_orientation(dropcap_rid) == TextSystem::ORIENTATION_HORIZONTAL) {
				ofs.x += l_width - h_offset;
			} else {
				ofs.y += l_width - h_offset;
			}
		}
		TS->shaped_text_draw_outline(dropcap_rid, in_canvas, ofs + Vector2(dropcap_margins.position.x, TS->shaped_text_get_ascent(dropcap_rid) + dropcap_margins.position.y), -1, -1, in_outline_size, in_color, in_oversampling);
	}
}

void TextParagraph::draw_line(RID in_canvas, const Vector2 &in_pos_arg, int in_line, const Color &in_color, float in_oversampling) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	RETURN_IF(in_line < 0 || in_line >= (int)lines_rid.size());

	Vector2 ofs = in_pos_arg;

	if (TS->shaped_text_get_orientation(lines_rid[in_line]) == TextSystem::ORIENTATION_HORIZONTAL) {
		ofs.y += TS->shaped_text_get_ascent(lines_rid[in_line]);
	} else {
		ofs.x += TS->shaped_text_get_ascent(lines_rid[in_line]);
	}
	return TS->shaped_text_draw(lines_rid[in_line], in_canvas, ofs, -1, -1, in_color, in_oversampling);
}

void TextParagraph::draw_line_outline(RID in_canvas, const Vector2 &in_pos_arg, int in_line, int in_outline_size, const Color &in_color, float in_oversampling) const {
	_THREAD_SAFE_METHOD_

	_shape_lines();
	RETURN_IF(in_line < 0 || in_line >= (int)lines_rid.size());

	Vector2 ofs = in_pos_arg;
	if (TS->shaped_text_get_orientation(lines_rid[in_line]) == TextSystem::ORIENTATION_HORIZONTAL) {
		ofs.y += TS->shaped_text_get_ascent(lines_rid[in_line]);
	} else {
		ofs.x += TS->shaped_text_get_ascent(lines_rid[in_line]);
	}
	return TS->shaped_text_draw_outline(lines_rid[in_line], in_canvas, ofs, -1, -1, in_outline_size, in_color, in_oversampling);
}

TextParagraph::TextParagraph(const String &in_text, const Ref<Font> &in_font, int in_font_size, const String &in_language, float in_width_arg, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation) {
	rid = TS->create_shaped_text(in_direction, in_orientation);
	if (in_font.is_valid()) {
		TS->shaped_text_add_string(rid, in_text, in_font->get_rids(), in_font_size, in_font->get_opentype_features(), in_language);
	}
	width = in_width_arg;
}

TextParagraph::TextParagraph() {
	rid = TS->create_shaped_text();
	dropcap_rid = TS->create_shaped_text();
}

TextParagraph::~TextParagraph() {
	for (const RID &line_rid : lines_rid) {
		TS->free_rid(line_rid);
	}
	lines_rid.clear();
	TS->free_rid(rid);
	TS->free_rid(dropcap_rid);
}
