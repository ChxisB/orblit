/**************************************************************************/
/*  text_line.cpp                                                         */

#include "text_line.h"

#include "core/object/class_registry.h"

void TextLine::register_members() {
	ClassRegistry::bind_method(D_METHOD("clear"), &TextLine::clear);
	ClassRegistry::bind_method(D_METHOD("duplicate"), &TextLine::duplicate);

	ClassRegistry::bind_method(D_METHOD("set_direction", "direction"), &TextLine::set_direction);
	ClassRegistry::bind_method(D_METHOD("get_direction"), &TextLine::get_direction);
	ClassRegistry::bind_method(D_METHOD("get_inferred_direction"), &TextLine::get_inferred_direction);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "direction", PROPERTY_HINT_ENUM, "Auto,Left-to-right,Right-to-left"), "set_direction", "get_direction");
	// If compiling the editor with TextSystemFallback only,
	// `--doctool` would change the default value to `TextSystem::DIRECTION_LTR`.
	// Force it so that it's consistent regardless of the backend.
	ADD_PROPERTY_DEFAULT("direction", TextSystem::DIRECTION_AUTO);

	ClassRegistry::bind_method(D_METHOD("set_orientation", "orientation"), &TextLine::set_orientation);
	ClassRegistry::bind_method(D_METHOD("get_orientation"), &TextLine::get_orientation);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "orientation", PROPERTY_HINT_ENUM, "Horizontal,Orientation"), "set_orientation", "get_orientation");

	ClassRegistry::bind_method(D_METHOD("set_preserve_invalid", "enabled"), &TextLine::set_preserve_invalid);
	ClassRegistry::bind_method(D_METHOD("get_preserve_invalid"), &TextLine::get_preserve_invalid);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "preserve_invalid"), "set_preserve_invalid", "get_preserve_invalid");

	ClassRegistry::bind_method(D_METHOD("set_preserve_control", "enabled"), &TextLine::set_preserve_control);
	ClassRegistry::bind_method(D_METHOD("get_preserve_control"), &TextLine::get_preserve_control);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "preserve_control"), "set_preserve_control", "get_preserve_control");

	ClassRegistry::bind_method(D_METHOD("set_bidi_override", "override"), &TextLine::set_bidi_override);

	ClassRegistry::bind_method(D_METHOD("add_string", "text", "font", "font_size", "language", "meta"), &TextLine::add_string, DEFVAL(""), DEFVAL(Variant()));
	ClassRegistry::bind_method(D_METHOD("add_object", "key", "size", "inline_align", "length", "baseline"), &TextLine::add_object, DEFVAL(INLINE_ALIGNMENT_CENTER), DEFVAL(1), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("resize_object", "key", "size", "inline_align", "baseline"), &TextLine::resize_object, DEFVAL(INLINE_ALIGNMENT_CENTER), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("has_object", "key"), &TextLine::has_object);

	ClassRegistry::bind_method(D_METHOD("set_width", "width"), &TextLine::set_width);
	ClassRegistry::bind_method(D_METHOD("get_width"), &TextLine::get_width);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "width"), "set_width", "get_width");

	ClassRegistry::bind_method(D_METHOD("set_horizontal_alignment", "alignment"), &TextLine::set_horizontal_alignment);
	ClassRegistry::bind_method(D_METHOD("get_horizontal_alignment"), &TextLine::get_horizontal_alignment);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "alignment", PROPERTY_HINT_ENUM, "Left,Center,Right,Fill"), "set_horizontal_alignment", "get_horizontal_alignment");

	ClassRegistry::bind_method(D_METHOD("tab_align", "tab_stops"), &TextLine::tab_align);

	ClassRegistry::bind_method(D_METHOD("set_flags", "flags"), &TextLine::set_flags);
	ClassRegistry::bind_method(D_METHOD("get_flags"), &TextLine::get_flags);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "flags", PROPERTY_HINT_FLAGS, "Kashida Justification,Word Justification,Trim Edge Spaces After Justification,Justify Only After Last Tab,Constrain Ellipsis"), "set_flags", "get_flags");

	ClassRegistry::bind_method(D_METHOD("set_text_overrun_behavior", "overrun_behavior"), &TextLine::set_text_overrun_behavior);
	ClassRegistry::bind_method(D_METHOD("get_text_overrun_behavior"), &TextLine::get_text_overrun_behavior);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "text_overrun_behavior", PROPERTY_HINT_ENUM, "Trim Nothing,Trim Characters,Trim Words,Ellipsis (6+ Characters),Word Ellipsis (6+ Characters),Ellipsis (Always),Word Ellipsis (Always)"), "set_text_overrun_behavior", "get_text_overrun_behavior");

	ClassRegistry::bind_method(D_METHOD("set_ellipsis_char", "char"), &TextLine::set_ellipsis_char);
	ClassRegistry::bind_method(D_METHOD("get_ellipsis_char"), &TextLine::get_ellipsis_char);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "ellipsis_char"), "set_ellipsis_char", "get_ellipsis_char");

	ClassRegistry::bind_method(D_METHOD("get_objects"), &TextLine::get_objects);
	ClassRegistry::bind_method(D_METHOD("get_object_rect", "key"), &TextLine::get_object_rect);

	ClassRegistry::bind_method(D_METHOD("get_size"), &TextLine::get_size);

	ClassRegistry::bind_method(D_METHOD("get_rid"), &TextLine::get_rid);

	ClassRegistry::bind_method(D_METHOD("get_line_ascent"), &TextLine::get_line_ascent);
	ClassRegistry::bind_method(D_METHOD("get_line_descent"), &TextLine::get_line_descent);
	ClassRegistry::bind_method(D_METHOD("get_line_width"), &TextLine::get_line_width);
	ClassRegistry::bind_method(D_METHOD("get_line_underline_position"), &TextLine::get_line_underline_position);
	ClassRegistry::bind_method(D_METHOD("get_line_underline_thickness"), &TextLine::get_line_underline_thickness);

	ClassRegistry::bind_method(D_METHOD("draw", "canvas", "pos", "color", "oversampling"), &TextLine::draw, DEFVAL(Color(1, 1, 1)), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_outline", "canvas", "pos", "outline_size", "color", "oversampling"), &TextLine::draw_outline, DEFVAL(1), DEFVAL(Color(1, 1, 1)), DEFVAL(0.0));

	ClassRegistry::bind_method(D_METHOD("hit_test", "coords"), &TextLine::hit_test);
}

void TextLine::_shape() const {
	// When a shaped text is invalidated by an external source, we want to reshape it.
	if (!TS->shaped_text_is_ready(rid)) {
		dirty = true;
	}

	if (dirty) {
		if (!tab_stops.is_empty()) {
			TS->shaped_text_tab_align(rid, tab_stops);
		}

		BitField<TextSystem::TextOverrunFlag> overrun_flags = TextSystem::OVERRUN_NO_TRIM;
		if (overrun_behavior != TextSystem::OVERRUN_NO_TRIMMING) {
			overrun_flags = TextSystem::get_overrun_flags_from_behavior(overrun_behavior);

			if (alignment == HORIZONTAL_ALIGNMENT_FILL) {
				TS->shaped_text_fit_to_width(rid, width, flags);
				overrun_flags.set_flag(TextSystem::OVERRUN_JUSTIFICATION_AWARE);
				TS->shaped_text_set_custom_ellipsis(rid, (el_char.length() > 0) ? el_char[0] : 0x2026);
				TS->shaped_text_overrun_trim_to_width(rid, width, overrun_flags);
			} else {
				TS->shaped_text_set_custom_ellipsis(rid, (el_char.length() > 0) ? el_char[0] : 0x2026);
				TS->shaped_text_overrun_trim_to_width(rid, width, overrun_flags);
			}
		} else if (alignment == HORIZONTAL_ALIGNMENT_FILL) {
			TS->shaped_text_fit_to_width(rid, width, flags);
		}
		dirty = false;
	}
}

RID TextLine::get_rid() const {
	return rid;
}

void TextLine::clear() {
	TS->shaped_text_clear(rid);
}

Ref<TextLine> TextLine::duplicate() const {
	Ref<TextLine> copy;
	copy.instantiate();
	if (rid.is_valid()) {
		TS->free_rid(copy->rid);
		copy->rid = TS->shaped_text_duplicate(rid);
	}
	copy->dirty = true;
	copy->width = width;
	copy->flags = flags;
	copy->alignment = alignment;
	copy->el_char = el_char;
	copy->overrun_behavior = overrun_behavior;
	copy->tab_stops = tab_stops;

	return copy;
}

void TextLine::set_preserve_invalid(bool in_enabled) {
	TS->shaped_text_set_preserve_invalid(rid, in_enabled);
	dirty = true;
}

bool TextLine::get_preserve_invalid() const {
	return TS->shaped_text_get_preserve_invalid(rid);
}

void TextLine::set_preserve_control(bool in_enabled) {
	TS->shaped_text_set_preserve_control(rid, in_enabled);
	dirty = true;
}

bool TextLine::get_preserve_control() const {
	return TS->shaped_text_get_preserve_control(rid);
}

void TextLine::set_direction(TextSystem::Direction in_direction) {
	TS->shaped_text_set_direction(rid, in_direction);
	dirty = true;
}

TextSystem::Direction TextLine::get_direction() const {
	return TS->shaped_text_get_direction(rid);
}

TextSystem::Direction TextLine::get_inferred_direction() const {
	return TS->shaped_text_get_inferred_direction(rid);
}

void TextLine::set_orientation(TextSystem::Orientation in_orientation) {
	TS->shaped_text_set_orientation(rid, in_orientation);
	dirty = true;
}

TextSystem::Orientation TextLine::get_orientation() const {
	return TS->shaped_text_get_orientation(rid);
}

void TextLine::set_bidi_override(const Array &in_override) {
	TS->shaped_text_set_bidi_override(rid, in_override);
	dirty = true;
}

bool TextLine::add_string(const String &in_text, const Ref<Font> &in_font, int in_font_size, const String &in_language, const Variant &in_meta) {
	RETURN_VALUE_IF(in_font.is_null(), false);
	bool res = TS->shaped_text_add_string(rid, in_text, in_font->get_rids(), in_font_size, in_font->get_opentype_features(), in_language, in_meta);
	dirty = true;
	return res;
}

bool TextLine::add_object(Variant in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align, int in_length_arg, float in_baseline) {
	bool res = TS->shaped_text_add_object(rid, in_key, in_size_arg, in_inline_align, in_length_arg, in_baseline);
	dirty = true;
	return res;
}

bool TextLine::resize_object(Variant in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align, float in_baseline) {
	_shape();
	return TS->shaped_text_resize_object(rid, in_key, in_size_arg, in_inline_align, in_baseline);
}

bool TextLine::has_object(Variant in_key) const {
	_shape();
	return TS->shaped_text_has_object(rid, in_key);
}

Array TextLine::get_objects() const {
	return TS->shaped_text_get_objects(rid);
}

Rect2 TextLine::get_object_rect(Variant in_key) const {
	Vector2 ofs;

	float length = TS->shaped_text_get_width(rid);
	if (width > 0) {
		switch (alignment) {
			case HORIZONTAL_ALIGNMENT_FILL:
			case HORIZONTAL_ALIGNMENT_LEFT:
				break;
			case HORIZONTAL_ALIGNMENT_CENTER: {
				if (length <= width) {
					if (TS->shaped_text_get_orientation(rid) == TextSystem::ORIENTATION_HORIZONTAL) {
						ofs.x += Math::floor((width - length) / 2.0);
					} else {
						ofs.y += Math::floor((width - length) / 2.0);
					}
				} else if (TS->shaped_text_get_inferred_direction(rid) == TextSystem::DIRECTION_RTL) {
					if (TS->shaped_text_get_orientation(rid) == TextSystem::ORIENTATION_HORIZONTAL) {
						ofs.x += width - length;
					} else {
						ofs.y += width - length;
					}
				}
			} break;
			case HORIZONTAL_ALIGNMENT_RIGHT: {
				if (TS->shaped_text_get_orientation(rid) == TextSystem::ORIENTATION_HORIZONTAL) {
					ofs.x += width - length;
				} else {
					ofs.y += width - length;
				}
			} break;
		}
	}
	if (TS->shaped_text_get_orientation(rid) == TextSystem::ORIENTATION_HORIZONTAL) {
		ofs.y += TS->shaped_text_get_ascent(rid);
	} else {
		ofs.x += TS->shaped_text_get_ascent(rid);
	}

	Rect2 rect = TS->shaped_text_get_object_rect(rid, in_key);
	rect.position += ofs;

	return rect;
}

void TextLine::set_horizontal_alignment(HorizontalAlignment in_alignment) {
	if (alignment != in_alignment) {
		if (alignment == HORIZONTAL_ALIGNMENT_FILL || in_alignment == HORIZONTAL_ALIGNMENT_FILL) {
			alignment = in_alignment;
			dirty = true;
		} else {
			alignment = in_alignment;
		}
	}
}

HorizontalAlignment TextLine::get_horizontal_alignment() const {
	return alignment;
}

void TextLine::tab_align(const Vector<float> &in_tab_stops) {
	tab_stops = in_tab_stops;
	dirty = true;
}

void TextLine::set_flags(BitField<TextSystem::JustificationFlag> in_flags_arg) {
	if (flags != in_flags_arg) {
		flags = in_flags_arg;
		dirty = true;
	}
}

BitField<TextSystem::JustificationFlag> TextLine::get_flags() const {
	return flags;
}

void TextLine::set_text_overrun_behavior(TextSystem::OverrunBehavior in_behavior) {
	if (overrun_behavior != in_behavior) {
		overrun_behavior = in_behavior;
		dirty = true;
	}
}

TextSystem::OverrunBehavior TextLine::get_text_overrun_behavior() const {
	return overrun_behavior;
}

void TextLine::set_ellipsis_char(const String &in_char) {
	String c = in_char;
	if (c.length() > 1) {
		PRINT_WARNING("Ellipsis must be exactly one character long (" + itos(c.length()) + " characters given).");
		c = c.left(1);
	}
	if (el_char == c) {
		return;
	}
	el_char = c;
	dirty = true;
}

String TextLine::get_ellipsis_char() const {
	return el_char;
}

void TextLine::set_width(float in_width_arg) {
	if (width == in_width_arg) {
		return;
	}
	width = in_width_arg;
	if (alignment == HORIZONTAL_ALIGNMENT_FILL || overrun_behavior != TextSystem::OVERRUN_NO_TRIMMING) {
		dirty = true;
	}
}

float TextLine::get_width() const {
	return width;
}

Size2 TextLine::get_size() const {
	_shape();
	return TS->shaped_text_get_size(rid);
}

float TextLine::get_line_ascent() const {
	_shape();
	return TS->shaped_text_get_ascent(rid);
}

float TextLine::get_line_descent() const {
	_shape();
	return TS->shaped_text_get_descent(rid);
}

float TextLine::get_line_width() const {
	_shape();
	return TS->shaped_text_get_width(rid);
}

float TextLine::get_line_underline_position() const {
	_shape();
	return TS->shaped_text_get_underline_position(rid);
}

float TextLine::get_line_underline_thickness() const {
	_shape();
	return TS->shaped_text_get_underline_thickness(rid);
}

void TextLine::draw(RID in_canvas, const Vector2 &in_pos_arg, const Color &in_color, float in_oversampling) const {
	_shape();

	Vector2 ofs = in_pos_arg;

	float length = TS->shaped_text_get_width(rid);
	if (width > 0) {
		switch (alignment) {
			case HORIZONTAL_ALIGNMENT_FILL:
			case HORIZONTAL_ALIGNMENT_LEFT:
				break;
			case HORIZONTAL_ALIGNMENT_CENTER: {
				if (length <= width) {
					if (TS->shaped_text_get_orientation(rid) == TextSystem::ORIENTATION_HORIZONTAL) {
						ofs.x += Math::floor((width - length) / 2.0);
					} else {
						ofs.y += Math::floor((width - length) / 2.0);
					}
				} else if (TS->shaped_text_get_inferred_direction(rid) == TextSystem::DIRECTION_RTL) {
					if (TS->shaped_text_get_orientation(rid) == TextSystem::ORIENTATION_HORIZONTAL) {
						ofs.x += width - length;
					} else {
						ofs.y += width - length;
					}
				}
			} break;
			case HORIZONTAL_ALIGNMENT_RIGHT: {
				if (TS->shaped_text_get_orientation(rid) == TextSystem::ORIENTATION_HORIZONTAL) {
					ofs.x += width - length;
				} else {
					ofs.y += width - length;
				}
			} break;
		}
	}

	float clip_l;
	if (TS->shaped_text_get_orientation(rid) == TextSystem::ORIENTATION_HORIZONTAL) {
		ofs.y += TS->shaped_text_get_ascent(rid);
		clip_l = MAX(0, in_pos_arg.x - ofs.x);
	} else {
		ofs.x += TS->shaped_text_get_ascent(rid);
		clip_l = MAX(0, in_pos_arg.y - ofs.y);
	}
	return TS->shaped_text_draw(rid, in_canvas, ofs, clip_l, clip_l + width, in_color, in_oversampling);
}

void TextLine::draw_outline(RID in_canvas, const Vector2 &in_pos_arg, int in_outline_size, const Color &in_color, float in_oversampling) const {
	_shape();

	Vector2 ofs = in_pos_arg;

	float length = TS->shaped_text_get_width(rid);
	if (width > 0) {
		switch (alignment) {
			case HORIZONTAL_ALIGNMENT_FILL:
			case HORIZONTAL_ALIGNMENT_LEFT:
				break;
			case HORIZONTAL_ALIGNMENT_CENTER: {
				if (length <= width) {
					if (TS->shaped_text_get_orientation(rid) == TextSystem::ORIENTATION_HORIZONTAL) {
						ofs.x += Math::floor((width - length) / 2.0);
					} else {
						ofs.y += Math::floor((width - length) / 2.0);
					}
				} else if (TS->shaped_text_get_inferred_direction(rid) == TextSystem::DIRECTION_RTL) {
					if (TS->shaped_text_get_orientation(rid) == TextSystem::ORIENTATION_HORIZONTAL) {
						ofs.x += width - length;
					} else {
						ofs.y += width - length;
					}
				}
			} break;
			case HORIZONTAL_ALIGNMENT_RIGHT: {
				if (TS->shaped_text_get_orientation(rid) == TextSystem::ORIENTATION_HORIZONTAL) {
					ofs.x += width - length;
				} else {
					ofs.y += width - length;
				}
			} break;
		}
	}

	float clip_l;
	if (TS->shaped_text_get_orientation(rid) == TextSystem::ORIENTATION_HORIZONTAL) {
		ofs.y += TS->shaped_text_get_ascent(rid);
		clip_l = MAX(0, in_pos_arg.x - ofs.x);
	} else {
		ofs.x += TS->shaped_text_get_ascent(rid);
		clip_l = MAX(0, in_pos_arg.y - ofs.y);
	}
	return TS->shaped_text_draw_outline(rid, in_canvas, ofs, clip_l, clip_l + width, in_outline_size, in_color, in_oversampling);
}

int TextLine::hit_test(float in_coords) const {
	_shape();

	return TS->shaped_text_hit_test_position(rid, in_coords);
}

TextLine::TextLine(const String &in_text, const Ref<Font> &in_font, int in_font_size, const String &in_language, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation) {
	rid = TS->create_shaped_text(in_direction, in_orientation);
	if (in_font.is_valid()) {
		TS->shaped_text_add_string(rid, in_text, in_font->get_rids(), in_font_size, in_font->get_opentype_features(), in_language);
	}
}

TextLine::TextLine() {
	rid = TS->create_shaped_text();
}

TextLine::~TextLine() {
	TS->free_rid(rid);
}
