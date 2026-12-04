/**************************************************************************/
/*  font.cpp                                                              */

#include "font.h"

#include "core/config/engine.h"
#include "core/containers/hash_map.h"
#include "core/io/image_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/resources/text_line.h"
#include "scene/resources/text_paragraph.h"
#include "scene/resources/theme.h"
#include "scene/theme/theme_db.h"
#include "systems/rendering/rendering_system.h"

/*************************************************************************/
/*  Font                                                                 */
/*************************************************************************/

void Font::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_fallbacks", "fallbacks"), &Font::set_fallbacks);
	ClassRegistry::bind_method(D_METHOD("get_fallbacks"), &Font::get_fallbacks);

	// Output.
	ClassRegistry::bind_method(D_METHOD("find_variation", "variation_coordinates", "face_index", "strength", "transform", "spacing_top", "spacing_bottom", "spacing_space", "spacing_glyph", "baseline_offset", "palette_index", "custom_colors"), &Font::find_variation, DEFVAL(0), DEFVAL(0.0), DEFVAL(Transform2D()), DEFVAL(0), DEFVAL(0), DEFVAL(0), DEFVAL(0), DEFVAL(0.0), DEFVAL(0), DEFVAL(Vector<Color>()));
	ClassRegistry::bind_method(D_METHOD("get_rids"), &Font::get_rids);

	// Font metrics.
	ClassRegistry::bind_method(D_METHOD("get_height", "font_size"), &Font::get_height, DEFVAL(DEFAULT_FONT_SIZE));
	ClassRegistry::bind_method(D_METHOD("get_ascent", "font_size"), &Font::get_ascent, DEFVAL(DEFAULT_FONT_SIZE));
	ClassRegistry::bind_method(D_METHOD("get_descent", "font_size"), &Font::get_descent, DEFVAL(DEFAULT_FONT_SIZE));
	ClassRegistry::bind_method(D_METHOD("get_underline_position", "font_size"), &Font::get_underline_position, DEFVAL(DEFAULT_FONT_SIZE));
	ClassRegistry::bind_method(D_METHOD("get_underline_thickness", "font_size"), &Font::get_underline_thickness, DEFVAL(DEFAULT_FONT_SIZE));

	ClassRegistry::bind_method(D_METHOD("get_font_name"), &Font::get_font_name);
	ClassRegistry::bind_method(D_METHOD("get_font_style_name"), &Font::get_font_style_name);
	ClassRegistry::bind_method(D_METHOD("get_ot_name_strings"), &Font::get_ot_name_strings);
	ClassRegistry::bind_method(D_METHOD("get_font_style"), &Font::get_font_style);
	ClassRegistry::bind_method(D_METHOD("get_font_weight"), &Font::get_font_weight);
	ClassRegistry::bind_method(D_METHOD("get_font_stretch"), &Font::get_font_stretch);

	ClassRegistry::bind_method(D_METHOD("get_palette_count"), &Font::get_palette_count);
	ClassRegistry::bind_method(D_METHOD("get_palette_name", "index"), &Font::get_palette_name);
	ClassRegistry::bind_method(D_METHOD("get_palette_colors", "index"), &Font::get_palette_colors);

	ClassRegistry::bind_method(D_METHOD("get_spacing", "spacing"), &Font::get_spacing);
	ClassRegistry::bind_method(D_METHOD("get_opentype_features"), &Font::get_opentype_features);

	// Drawing string.
	ClassRegistry::bind_method(D_METHOD("set_cache_capacity", "single_line", "multi_line"), &Font::set_cache_capacity);

	ClassRegistry::bind_method(D_METHOD("get_string_size", "text", "alignment", "width", "font_size", "justification_flags", "direction", "orientation"), &Font::get_string_size, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL));
	ClassRegistry::bind_method(D_METHOD("get_multiline_string_size", "text", "alignment", "width", "font_size", "max_lines", "brk_flags", "justification_flags", "direction", "orientation"), &Font::get_multiline_string_size, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(-1), DEFVAL(TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL));

	ClassRegistry::bind_method(D_METHOD("draw_string", "canvas_item", "pos", "text", "alignment", "width", "font_size", "modulate", "justification_flags", "direction", "orientation", "oversampling"), &Font::draw_string, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_multiline_string", "canvas_item", "pos", "text", "alignment", "width", "font_size", "max_lines", "modulate", "brk_flags", "justification_flags", "direction", "orientation", "oversampling"), &Font::draw_multiline_string, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(-1), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL), DEFVAL(0.0));

	ClassRegistry::bind_method(D_METHOD("draw_string_outline", "canvas_item", "pos", "text", "alignment", "width", "font_size", "size", "modulate", "justification_flags", "direction", "orientation", "oversampling"), &Font::draw_string_outline, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(1), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_multiline_string_outline", "canvas_item", "pos", "text", "alignment", "width", "font_size", "max_lines", "size", "modulate", "brk_flags", "justification_flags", "direction", "orientation", "oversampling"), &Font::draw_multiline_string_outline, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(-1), DEFVAL(1), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL), DEFVAL(0.0));

	// Drawing char.
	ClassRegistry::bind_method(D_METHOD("get_char_size", "char", "font_size"), &Font::get_char_size);
	ClassRegistry::bind_method(D_METHOD("draw_char", "canvas_item", "pos", "char", "font_size", "modulate", "oversampling"), &Font::draw_char, DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_char_outline", "canvas_item", "pos", "char", "font_size", "size", "modulate", "oversampling"), &Font::draw_char_outline, DEFVAL(-1), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(0.0));

	// Helper functions.
	ClassRegistry::bind_method(D_METHOD("has_char", "char"), &Font::has_char);
	ClassRegistry::bind_method(D_METHOD("get_supported_chars"), &Font::get_supported_chars);

	ClassRegistry::bind_method(D_METHOD("is_language_supported", "language"), &Font::is_language_supported);
	ClassRegistry::bind_method(D_METHOD("is_script_supported", "script"), &Font::is_script_supported);

	ClassRegistry::bind_method(D_METHOD("get_supported_feature_list"), &Font::get_supported_feature_list);
	ClassRegistry::bind_method(D_METHOD("get_supported_variation_list"), &Font::get_supported_variation_list);
	ClassRegistry::bind_method(D_METHOD("get_face_count"), &Font::get_face_count);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "fallbacks", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("Font")), "set_fallbacks", "get_fallbacks");
}

void Font::_update_rids_fb(const Font *in_f, int in_depth) const {
	RETURN_IF(in_depth > MAX_FALLBACK_DEPTH);
	if (in_f != nullptr) {
		RID rid = in_f->_get_rid();
		if (rid.is_valid()) {
			rids.push_back(rid);
		}
		const TypedArray<Font> &_fallbacks = in_f->get_fallbacks();
		for (int i = 0; i < _fallbacks.size(); i++) {
			Ref<Font> fb_font = _fallbacks[i];
			_update_rids_fb(fb_font.ptr(), in_depth + 1);
		}
	}
}

void Font::_update_rids() const {
	rids.clear();
	_update_rids_fb(this, 0);
	dirty_rids = false;
}

void Font::_invalidate_rids() {
	rids.clear();
	dirty_rids = true;

	cache.clear();
	cache_wrap.clear();

	emit_changed();
}

bool Font::_is_cyclic(const Ref<Font> &in_f, int in_depth) const {
	RETURN_VALUE_IF(in_depth > MAX_FALLBACK_DEPTH, true);
	if (in_f.is_null()) {
		return false;
	}
	if (in_f == this) {
		return true;
	}
	for (int i = 0; i < in_f->fallbacks.size(); i++) {
		const Ref<Font> &f = in_f->fallbacks[i];
		if (_is_cyclic(f, in_depth + 1)) {
			return true;
		}
	}
	return false;
}

bool Font::_is_base_cyclic(const Ref<Font> &in_f, int in_depth) const {
	RETURN_VALUE_IF(in_depth > MAX_FALLBACK_DEPTH, true);
	if (in_f.is_null()) {
		return false;
	}
	if (in_f == this) {
		return true;
	}
	Ref<FontVariation> fv = in_f;
	if (fv.is_valid()) {
		return _is_base_cyclic(fv->get_base_font(), in_depth + 1);
	}
	Ref<SystemFont> fs = in_f;
	if (fs.is_valid()) {
		return _is_base_cyclic(fs->get_base_font(), in_depth + 1);
	}
	return false;
}

void Font::reset_state() {
	_invalidate_rids();
}

// Fallbacks.
void Font::set_fallbacks(const TypedArray<Font> &in_fallbacks) {
	for (int i = 0; i < in_fallbacks.size(); i++) {
		const Ref<Font> &f = in_fallbacks[i];
		RETURN_IF_MSG(_is_cyclic(f, 0), "Cyclic font fallback.");
	}
	for (int i = 0; i < fallbacks.size(); i++) {
		Ref<Font> f = fallbacks[i];
		if (f.is_valid()) {
			f->disconnect_changed(member_callable(this, &Font::_invalidate_rids));
		}
	}
	fallbacks = in_fallbacks;
	for (int i = 0; i < fallbacks.size(); i++) {
		Ref<Font> f = fallbacks[i];
		if (f.is_valid()) {
			f->connect_changed(member_callable(this, &Font::_invalidate_rids), CONNECT_REFERENCE_COUNTED);
		}
	}
	_invalidate_rids();
}

TypedArray<Font> Font::get_fallbacks() const {
	return fallbacks;
}

// Output.
TypedArray<RID> Font::get_rids() const {
	if (dirty_rids) {
		_update_rids();
	}
	return rids;
}

// Drawing string.
real_t Font::get_height(int in_font_size) const {
	if (dirty_rids) {
		_update_rids();
	}

	real_t ret = 0.f;
	for (int i = 0; i < rids.size(); i++) {
		ret = MAX(ret, TS->font_get_ascent(rids.get(i), in_font_size) + TS->font_get_descent(rids.get(i), in_font_size));
	}
	return ret + get_spacing(TextSystem::SPACING_BOTTOM) + get_spacing(TextSystem::SPACING_TOP);
}

real_t Font::get_ascent(int in_font_size) const {
	if (dirty_rids) {
		_update_rids();
	}
	real_t ret = 0.f;
	for (int i = 0; i < rids.size(); i++) {
		ret = MAX(ret, TS->font_get_ascent(rids.get(i), in_font_size));
	}
	return ret + get_spacing(TextSystem::SPACING_TOP);
}

real_t Font::get_descent(int in_font_size) const {
	if (dirty_rids) {
		_update_rids();
	}
	real_t ret = 0.f;
	for (int i = 0; i < rids.size(); i++) {
		ret = MAX(ret, TS->font_get_descent(rids.get(i), in_font_size));
	}
	return ret + get_spacing(TextSystem::SPACING_BOTTOM);
}

real_t Font::get_underline_position(int in_font_size) const {
	if (dirty_rids) {
		_update_rids();
	}
	real_t ret = 0.f;
	for (int i = 0; i < rids.size(); i++) {
		ret = MAX(ret, TS->font_get_underline_position(rids.get(i), in_font_size));
	}
	return ret + get_spacing(TextSystem::SPACING_TOP);
}

real_t Font::get_underline_thickness(int in_font_size) const {
	if (dirty_rids) {
		_update_rids();
	}
	real_t ret = 0.f;
	for (int i = 0; i < rids.size(); i++) {
		ret = MAX(ret, TS->font_get_underline_thickness(rids.get(i), in_font_size));
	}
	return ret;
}

String Font::get_font_name() const {
	return TS->font_get_name(_get_rid());
}

int64_t Font::get_palette_count() const {
	return TS->font_get_palette_count(_get_rid());
}

String Font::get_palette_name(int64_t in_index) const {
	return TS->font_get_palette_name(_get_rid(), in_index);
}

Vector<Color> Font::get_palette_colors(int64_t in_index) const {
	return TS->font_get_palette_colors(_get_rid(), in_index);
}

Dictionary Font::get_ot_name_strings() const {
	return TS->font_get_ot_name_strings(_get_rid());
}

String Font::get_font_style_name() const {
	return TS->font_get_style_name(_get_rid());
}

BitField<TextSystem::FontStyle> Font::get_font_style() const {
	return TS->font_get_style(_get_rid());
}

int Font::get_font_weight() const {
	return TS->font_get_weight(_get_rid());
}

int Font::get_font_stretch() const {
	return TS->font_get_stretch(_get_rid());
}

Dictionary Font::get_opentype_features() const {
	return Dictionary();
}

// Drawing string.
void Font::set_cache_capacity(int in_single_line, int in_multi_line) {
	cache.set_capacity(in_single_line);
	cache_wrap.set_capacity(in_multi_line);
}

Size2 Font::get_string_size(const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation) const {
	bool fill = (in_alignment == HORIZONTAL_ALIGNMENT_FILL);
	ShapedTextKey key = ShapedTextKey(in_text, in_font_size, fill ? in_width_arg : 0.0, fill ? in_jst_flags : BitField(TextSystem::JUSTIFICATION_NONE), TextSystem::BREAK_NONE, in_direction, in_orientation);

	Ref<TextLine> buffer;
	if (cache.has(key)) {
		buffer = cache.get(key);
	} else {
		buffer.instantiate();
		buffer->set_direction(in_direction);
		buffer->set_orientation(in_orientation);
		buffer->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_CHAR);
		buffer->add_string(in_text, Ref<Font>(this), in_font_size);
		cache.insert(key, buffer);
	}

	buffer->set_width(in_width_arg);
	buffer->set_horizontal_alignment(in_alignment);
	if (in_alignment == HORIZONTAL_ALIGNMENT_FILL) {
		buffer->set_flags(in_jst_flags);
	}

	return buffer->get_size();
}

Size2 Font::get_multiline_string_size(const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, int in_max_lines, BitField<TextSystem::LineBreakFlag> in_brk_flags, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation) const {
	ShapedTextKey key = ShapedTextKey(in_text, in_font_size, in_width_arg, in_jst_flags, in_brk_flags, in_direction, in_orientation);

	Ref<TextParagraph> lines_buffer;
	if (cache_wrap.has(key)) {
		lines_buffer = cache_wrap.get(key);
	} else {
		lines_buffer.instantiate();
		lines_buffer->set_direction(in_direction);
		lines_buffer->set_orientation(in_orientation);
		lines_buffer->add_string(in_text, Ref<Font>(this), in_font_size);
		lines_buffer->set_width(in_width_arg);
		lines_buffer->set_break_flags(in_brk_flags);
		lines_buffer->set_justification_flags(in_jst_flags);
		lines_buffer->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_CHAR);
		cache_wrap.insert(key, lines_buffer);
	}

	lines_buffer->set_alignment(in_alignment);
	lines_buffer->set_max_lines_visible(in_max_lines);

	return lines_buffer->get_size();
}

void Font::draw_string(RID in_canvas_item, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, const Color &in_modulate, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation, float in_oversampling) const {
	bool fill = (in_alignment == HORIZONTAL_ALIGNMENT_FILL);
	ShapedTextKey key = ShapedTextKey(in_text, in_font_size, fill ? in_width_arg : 0.0, fill ? in_jst_flags : BitField(TextSystem::JUSTIFICATION_NONE), TextSystem::BREAK_NONE, in_direction, in_orientation);

	Ref<TextLine> buffer;
	if (cache.has(key)) {
		buffer = cache.get(key);
	} else {
		buffer.instantiate();
		buffer->set_direction(in_direction);
		buffer->set_orientation(in_orientation);
		buffer->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_CHAR);
		buffer->add_string(in_text, Ref<Font>(this), in_font_size);
		cache.insert(key, buffer);
	}

	Vector2 ofs = in_pos_arg;
	if (in_orientation == TextSystem::ORIENTATION_HORIZONTAL) {
		ofs.y -= buffer->get_line_ascent();
	} else {
		ofs.x -= buffer->get_line_ascent();
	}

	buffer->set_width(in_width_arg);
	buffer->set_horizontal_alignment(in_alignment);
	if (in_alignment == HORIZONTAL_ALIGNMENT_FILL) {
		buffer->set_flags(in_jst_flags);
	}

	buffer->draw(in_canvas_item, ofs, in_modulate, in_oversampling);
}

void Font::draw_multiline_string(RID in_canvas_item, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, int in_max_lines, const Color &in_modulate, BitField<TextSystem::LineBreakFlag> in_brk_flags, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation, float in_oversampling) const {
	ShapedTextKey key = ShapedTextKey(in_text, in_font_size, in_width_arg, in_jst_flags, in_brk_flags, in_direction, in_orientation);

	Ref<TextParagraph> lines_buffer;
	if (cache_wrap.has(key)) {
		lines_buffer = cache_wrap.get(key);
	} else {
		lines_buffer.instantiate();
		lines_buffer->set_direction(in_direction);
		lines_buffer->set_orientation(in_orientation);
		lines_buffer->add_string(in_text, Ref<Font>(this), in_font_size);
		lines_buffer->set_width(in_width_arg);
		lines_buffer->set_break_flags(in_brk_flags);
		lines_buffer->set_justification_flags(in_jst_flags);
		lines_buffer->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_CHAR);
		cache_wrap.insert(key, lines_buffer);
	}

	Vector2 ofs = in_pos_arg;
	if (in_orientation == TextSystem::ORIENTATION_HORIZONTAL) {
		ofs.y -= lines_buffer->get_line_ascent(0);
	} else {
		ofs.x -= lines_buffer->get_line_ascent(0);
	}

	lines_buffer->set_alignment(in_alignment);
	lines_buffer->set_max_lines_visible(in_max_lines);

	lines_buffer->draw(in_canvas_item, ofs, in_modulate, in_modulate, in_oversampling);
}

void Font::draw_string_outline(RID in_canvas_item, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, int in_size_arg, const Color &in_modulate, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation, float in_oversampling) const {
	bool fill = (in_alignment == HORIZONTAL_ALIGNMENT_FILL);
	ShapedTextKey key = ShapedTextKey(in_text, in_font_size, fill ? in_width_arg : 0.0, fill ? in_jst_flags : BitField(TextSystem::JUSTIFICATION_NONE), TextSystem::BREAK_NONE, in_direction, in_orientation);

	Ref<TextLine> buffer;
	if (cache.has(key)) {
		buffer = cache.get(key);
	} else {
		buffer.instantiate();
		buffer->set_direction(in_direction);
		buffer->set_orientation(in_orientation);
		buffer->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_CHAR);
		buffer->add_string(in_text, Ref<Font>(this), in_font_size);
		cache.insert(key, buffer);
	}

	Vector2 ofs = in_pos_arg;
	if (in_orientation == TextSystem::ORIENTATION_HORIZONTAL) {
		ofs.y -= buffer->get_line_ascent();
	} else {
		ofs.x -= buffer->get_line_ascent();
	}

	buffer->set_width(in_width_arg);
	buffer->set_horizontal_alignment(in_alignment);
	if (in_alignment == HORIZONTAL_ALIGNMENT_FILL) {
		buffer->set_flags(in_jst_flags);
	}

	buffer->draw_outline(in_canvas_item, ofs, in_size_arg, in_modulate, in_oversampling);
}

void Font::draw_multiline_string_outline(RID in_canvas_item, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, int in_max_lines, int in_size_arg, const Color &in_modulate, BitField<TextSystem::LineBreakFlag> in_brk_flags, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation, float in_oversampling) const {
	ShapedTextKey key = ShapedTextKey(in_text, in_font_size, in_width_arg, in_jst_flags, in_brk_flags, in_direction, in_orientation);

	Ref<TextParagraph> lines_buffer;
	if (cache_wrap.has(key)) {
		lines_buffer = cache_wrap.get(key);
	} else {
		lines_buffer.instantiate();
		lines_buffer->set_direction(in_direction);
		lines_buffer->set_orientation(in_orientation);
		lines_buffer->add_string(in_text, Ref<Font>(this), in_font_size);
		lines_buffer->set_width(in_width_arg);
		lines_buffer->set_break_flags(in_brk_flags);
		lines_buffer->set_justification_flags(in_jst_flags);
		lines_buffer->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_CHAR);
		cache_wrap.insert(key, lines_buffer);
	}

	Vector2 ofs = in_pos_arg;
	if (in_orientation == TextSystem::ORIENTATION_HORIZONTAL) {
		ofs.y -= lines_buffer->get_line_ascent(0);
	} else {
		ofs.x -= lines_buffer->get_line_ascent(0);
	}

	lines_buffer->set_alignment(in_alignment);
	lines_buffer->set_max_lines_visible(in_max_lines);

	lines_buffer->draw_outline(in_canvas_item, ofs, in_size_arg, in_modulate, in_modulate, in_oversampling);
}

// Drawing char.
Size2 Font::get_char_size(char32_t in_char, int in_font_size) const {
	if (dirty_rids) {
		_update_rids();
	}
	for (int i = 0; i < rids.size(); i++) {
		if (TS->font_has_char(rids.get(i), in_char)) {
			int32_t glyph = TS->font_get_glyph_index(rids.get(i), in_font_size, in_char, 0);
			return Size2(TS->font_get_glyph_advance(rids.get(i), in_font_size, glyph).x, get_height(in_font_size));
		}
	}
	return Size2();
}

real_t Font::draw_char(RID in_canvas_item, const Point2 &in_pos_arg, char32_t in_char, int in_font_size, const Color &in_modulate, float in_oversampling) const {
	if (dirty_rids) {
		_update_rids();
	}
	for (int i = 0; i < rids.size(); i++) {
		if (TS->font_has_char(rids.get(i), in_char)) {
			int32_t glyph = TS->font_get_glyph_index(rids.get(i), in_font_size, in_char, 0);
			TS->font_draw_glyph(rids.get(i), in_canvas_item, in_font_size, in_pos_arg, glyph, in_modulate, in_oversampling);
			return TS->font_get_glyph_advance(rids.get(i), in_font_size, glyph).x;
		}
	}
	return 0.f;
}

real_t Font::draw_char_outline(RID in_canvas_item, const Point2 &in_pos_arg, char32_t in_char, int in_font_size, int in_size_arg, const Color &in_modulate, float in_oversampling) const {
	if (dirty_rids) {
		_update_rids();
	}
	for (int i = 0; i < rids.size(); i++) {
		if (TS->font_has_char(rids.get(i), in_char)) {
			int32_t glyph = TS->font_get_glyph_index(rids.get(i), in_font_size, in_char, 0);
			TS->font_draw_glyph_outline(rids.get(i), in_canvas_item, in_font_size, in_size_arg, in_pos_arg, glyph, in_modulate, in_oversampling);
			return TS->font_get_glyph_advance(rids.get(i), in_font_size, glyph).x;
		}
	}
	return 0.f;
}

// Helper functions.
bool Font::has_char(char32_t in_char) const {
	if (dirty_rids) {
		_update_rids();
	}
	for (int i = 0; i < rids.size(); i++) {
		if (TS->font_has_char(rids.get(i), in_char)) {
			return true;
		}
	}
	return false;
}

String Font::get_supported_chars() const {
	if (dirty_rids) {
		_update_rids();
	}
	String chars;
	for (int i = 0; i < rids.size(); i++) {
		String data_chars = TS->font_get_supported_chars(rids.get(i));
		for (int j = 0; j < data_chars.length(); j++) {
			if (chars.find_char(data_chars[j]) == -1) {
				chars += data_chars[j];
			}
		}
	}
	return chars;
}

bool Font::is_language_supported(const String &in_language) const {
	return TS->font_is_language_supported(_get_rid(), in_language);
}

bool Font::is_script_supported(const String &in_script) const {
	return TS->font_is_script_supported(_get_rid(), in_script);
}

Dictionary Font::get_supported_feature_list() const {
	return TS->font_supported_feature_list(_get_rid());
}

Dictionary Font::get_supported_variation_list() const {
	return TS->font_supported_variation_list(_get_rid());
}

int64_t Font::get_face_count() const {
	return TS->font_get_face_count(_get_rid());
}

Font::Font() {
	cache.set_capacity(64);
	cache_wrap.set_capacity(16);
}

Font::~Font() {
}

/*************************************************************************/
/*  FontFile                                                             */
/*************************************************************************/

_FORCE_INLINE_ void FontFile::_clear_cache() {
	for (int i = 0; i < cache.size(); i++) {
		if (cache[i].is_valid()) {
			TS->free_rid(cache[i]);
			cache.write[i] = RID();
		}
	}
}

_FORCE_INLINE_ bool FontFile::_ensure_rid(int in_cache_index, int in_make_linked_from) const {
	if (unlikely(in_cache_index >= cache.size())) {
		RETURN_VALUE_IF(cache.resize(in_cache_index + 1) != OK, false);
	}
	if (unlikely(!cache[in_cache_index].is_valid())) {
		if (in_make_linked_from >= 0 && in_make_linked_from != in_cache_index && in_make_linked_from < cache.size()) {
			cache.write[in_cache_index] = TS->create_font_linked_variation(cache[in_make_linked_from]);
		} else {
			cache.write[in_cache_index] = TS->create_font();
			TS->font_set_data_ptr(cache[in_cache_index], data_ptr, data_size);
			TS->font_set_antialiasing(cache[in_cache_index], antialiasing);
			TS->font_set_generate_mipmaps(cache[in_cache_index], mipmaps);
			TS->font_set_disable_embedded_bitmaps(cache[in_cache_index], disable_embedded_bitmaps);
			TS->font_set_multichannel_signed_distance_field(cache[in_cache_index], msdf);
			TS->font_set_msdf_pixel_range(cache[in_cache_index], msdf_pixel_range);
			TS->font_set_msdf_size(cache[in_cache_index], msdf_size);
			TS->font_set_fixed_size(cache[in_cache_index], fixed_size);
			TS->font_set_fixed_size_scale_mode(cache[in_cache_index], fixed_size_scale_mode);
			TS->font_set_force_autohinter(cache[in_cache_index], force_autohinter);
			TS->font_set_modulate_color_glyphs(cache[in_cache_index], modulate_color_glyphs);
			TS->font_set_allow_system_fallback(cache[in_cache_index], allow_system_fallback);
			TS->font_set_hinting(cache[in_cache_index], hinting);
			TS->font_set_subpixel_positioning(cache[in_cache_index], subpixel_positioning);
			TS->font_set_keep_rounding_remainders(cache[in_cache_index], keep_rounding_remainders);
			TS->font_set_oversampling(cache[in_cache_index], oversampling_override);
			for (const KeyValue<String, bool> &E : script_support_overrides) {
				TS->font_set_script_support_override(cache[in_cache_index], E.key, E.value);
			}
			for (const KeyValue<String, bool> &E : language_support_overrides) {
				TS->font_set_language_support_override(cache[in_cache_index], E.key, E.value);
			}
			TS->font_set_opentype_feature_overrides(cache[in_cache_index], feature_overrides);
		}
	}
	return true;
}

void FontFile::register_members() {
	ClassRegistry::bind_method(D_METHOD("load_bitmap_font", "path"), &FontFile::load_bitmap_font);
	ClassRegistry::bind_method(D_METHOD("load_dynamic_font", "path"), &FontFile::load_dynamic_font);

	ClassRegistry::bind_method(D_METHOD("set_data", "data"), &FontFile::set_data);
	ClassRegistry::bind_method(D_METHOD("get_data"), &FontFile::get_data);

	ClassRegistry::bind_method(D_METHOD("set_font_name", "name"), &FontFile::set_font_name);
	ClassRegistry::bind_method(D_METHOD("set_font_style_name", "name"), &FontFile::set_font_style_name);
	ClassRegistry::bind_method(D_METHOD("set_font_style", "style"), &FontFile::set_font_style);
	ClassRegistry::bind_method(D_METHOD("set_font_weight", "weight"), &FontFile::set_font_weight);
	ClassRegistry::bind_method(D_METHOD("set_font_stretch", "stretch"), &FontFile::set_font_stretch);

	ClassRegistry::bind_method(D_METHOD("set_antialiasing", "antialiasing"), &FontFile::set_antialiasing);
	ClassRegistry::bind_method(D_METHOD("get_antialiasing"), &FontFile::get_antialiasing);

	ClassRegistry::bind_method(D_METHOD("set_disable_embedded_bitmaps", "disable_embedded_bitmaps"), &FontFile::set_disable_embedded_bitmaps);
	ClassRegistry::bind_method(D_METHOD("get_disable_embedded_bitmaps"), &FontFile::get_disable_embedded_bitmaps);

	ClassRegistry::bind_method(D_METHOD("set_generate_mipmaps", "generate_mipmaps"), &FontFile::set_generate_mipmaps);
	ClassRegistry::bind_method(D_METHOD("get_generate_mipmaps"), &FontFile::get_generate_mipmaps);

	ClassRegistry::bind_method(D_METHOD("set_multichannel_signed_distance_field", "msdf"), &FontFile::set_multichannel_signed_distance_field);
	ClassRegistry::bind_method(D_METHOD("is_multichannel_signed_distance_field"), &FontFile::is_multichannel_signed_distance_field);

	ClassRegistry::bind_method(D_METHOD("set_msdf_pixel_range", "msdf_pixel_range"), &FontFile::set_msdf_pixel_range);
	ClassRegistry::bind_method(D_METHOD("get_msdf_pixel_range"), &FontFile::get_msdf_pixel_range);

	ClassRegistry::bind_method(D_METHOD("set_msdf_size", "msdf_size"), &FontFile::set_msdf_size);
	ClassRegistry::bind_method(D_METHOD("get_msdf_size"), &FontFile::get_msdf_size);

	ClassRegistry::bind_method(D_METHOD("set_fixed_size", "fixed_size"), &FontFile::set_fixed_size);
	ClassRegistry::bind_method(D_METHOD("get_fixed_size"), &FontFile::get_fixed_size);

	ClassRegistry::bind_method(D_METHOD("set_fixed_size_scale_mode", "fixed_size_scale_mode"), &FontFile::set_fixed_size_scale_mode);
	ClassRegistry::bind_method(D_METHOD("get_fixed_size_scale_mode"), &FontFile::get_fixed_size_scale_mode);

	ClassRegistry::bind_method(D_METHOD("set_allow_system_fallback", "allow_system_fallback"), &FontFile::set_allow_system_fallback);
	ClassRegistry::bind_method(D_METHOD("is_allow_system_fallback"), &FontFile::is_allow_system_fallback);

	ClassRegistry::bind_method(D_METHOD("set_force_autohinter", "force_autohinter"), &FontFile::set_force_autohinter);
	ClassRegistry::bind_method(D_METHOD("is_force_autohinter"), &FontFile::is_force_autohinter);

	ClassRegistry::bind_method(D_METHOD("set_modulate_color_glyphs", "modulate"), &FontFile::set_modulate_color_glyphs);
	ClassRegistry::bind_method(D_METHOD("is_modulate_color_glyphs"), &FontFile::is_modulate_color_glyphs);

	ClassRegistry::bind_method(D_METHOD("set_hinting", "hinting"), &FontFile::set_hinting);
	ClassRegistry::bind_method(D_METHOD("get_hinting"), &FontFile::get_hinting);

	ClassRegistry::bind_method(D_METHOD("set_subpixel_positioning", "subpixel_positioning"), &FontFile::set_subpixel_positioning);
	ClassRegistry::bind_method(D_METHOD("get_subpixel_positioning"), &FontFile::get_subpixel_positioning);

	ClassRegistry::bind_method(D_METHOD("set_keep_rounding_remainders", "keep_rounding_remainders"), &FontFile::set_keep_rounding_remainders);
	ClassRegistry::bind_method(D_METHOD("get_keep_rounding_remainders"), &FontFile::get_keep_rounding_remainders);

	ClassRegistry::bind_method(D_METHOD("set_oversampling", "oversampling"), &FontFile::set_oversampling);
	ClassRegistry::bind_method(D_METHOD("get_oversampling"), &FontFile::get_oversampling);

	ClassRegistry::bind_method(D_METHOD("get_cache_count"), &FontFile::get_cache_count);
	ClassRegistry::bind_method(D_METHOD("clear_cache"), &FontFile::clear_cache);
	ClassRegistry::bind_method(D_METHOD("remove_cache", "cache_index"), &FontFile::remove_cache);

	ClassRegistry::bind_method(D_METHOD("get_size_cache_list", "cache_index"), &FontFile::get_size_cache_list);
	ClassRegistry::bind_method(D_METHOD("clear_size_cache", "cache_index"), &FontFile::clear_size_cache);
	ClassRegistry::bind_method(D_METHOD("remove_size_cache", "cache_index", "size"), &FontFile::remove_size_cache);

	ClassRegistry::bind_method(D_METHOD("set_variation_coordinates", "cache_index", "variation_coordinates"), &FontFile::set_variation_coordinates);
	ClassRegistry::bind_method(D_METHOD("get_variation_coordinates", "cache_index"), &FontFile::get_variation_coordinates);

	ClassRegistry::bind_method(D_METHOD("set_embolden", "cache_index", "strength"), &FontFile::set_embolden);
	ClassRegistry::bind_method(D_METHOD("get_embolden", "cache_index"), &FontFile::get_embolden);

	ClassRegistry::bind_method(D_METHOD("set_transform", "cache_index", "transform"), &FontFile::set_transform);
	ClassRegistry::bind_method(D_METHOD("get_transform", "cache_index"), &FontFile::get_transform);

	ClassRegistry::bind_method(D_METHOD("set_extra_spacing", "cache_index", "spacing", "value"), &FontFile::set_extra_spacing);
	ClassRegistry::bind_method(D_METHOD("get_extra_spacing", "cache_index", "spacing"), &FontFile::get_extra_spacing);

	ClassRegistry::bind_method(D_METHOD("set_extra_baseline_offset", "cache_index", "baseline_offset"), &FontFile::set_extra_baseline_offset);
	ClassRegistry::bind_method(D_METHOD("get_extra_baseline_offset", "cache_index"), &FontFile::get_extra_baseline_offset);

	ClassRegistry::bind_method(D_METHOD("set_face_index", "cache_index", "face_index"), &FontFile::set_face_index);
	ClassRegistry::bind_method(D_METHOD("get_face_index", "cache_index"), &FontFile::get_face_index);

	ClassRegistry::bind_method(D_METHOD("set_cache_ascent", "cache_index", "size", "ascent"), &FontFile::set_cache_ascent);
	ClassRegistry::bind_method(D_METHOD("get_cache_ascent", "cache_index", "size"), &FontFile::get_cache_ascent);

	ClassRegistry::bind_method(D_METHOD("set_cache_descent", "cache_index", "size", "descent"), &FontFile::set_cache_descent);
	ClassRegistry::bind_method(D_METHOD("get_cache_descent", "cache_index", "size"), &FontFile::get_cache_descent);

	ClassRegistry::bind_method(D_METHOD("set_cache_underline_position", "cache_index", "size", "underline_position"), &FontFile::set_cache_underline_position);
	ClassRegistry::bind_method(D_METHOD("get_cache_underline_position", "cache_index", "size"), &FontFile::get_cache_underline_position);

	ClassRegistry::bind_method(D_METHOD("set_cache_underline_thickness", "cache_index", "size", "underline_thickness"), &FontFile::set_cache_underline_thickness);
	ClassRegistry::bind_method(D_METHOD("get_cache_underline_thickness", "cache_index", "size"), &FontFile::get_cache_underline_thickness);

	ClassRegistry::bind_method(D_METHOD("set_cache_scale", "cache_index", "size", "scale"), &FontFile::set_cache_scale);
	ClassRegistry::bind_method(D_METHOD("get_cache_scale", "cache_index", "size"), &FontFile::get_cache_scale);

	ClassRegistry::bind_method(D_METHOD("get_texture_count", "cache_index", "size"), &FontFile::get_texture_count);
	ClassRegistry::bind_method(D_METHOD("clear_textures", "cache_index", "size"), &FontFile::clear_textures);
	ClassRegistry::bind_method(D_METHOD("remove_texture", "cache_index", "size", "texture_index"), &FontFile::remove_texture);

	ClassRegistry::bind_method(D_METHOD("set_texture_image", "cache_index", "size", "texture_index", "image"), &FontFile::set_texture_image);
	ClassRegistry::bind_method(D_METHOD("get_texture_image", "cache_index", "size", "texture_index"), &FontFile::get_texture_image);

	ClassRegistry::bind_method(D_METHOD("set_texture_offsets", "cache_index", "size", "texture_index", "offset"), &FontFile::set_texture_offsets);
	ClassRegistry::bind_method(D_METHOD("get_texture_offsets", "cache_index", "size", "texture_index"), &FontFile::get_texture_offsets);

	ClassRegistry::bind_method(D_METHOD("get_glyph_list", "cache_index", "size"), &FontFile::get_glyph_list);
	ClassRegistry::bind_method(D_METHOD("clear_glyphs", "cache_index", "size"), &FontFile::clear_glyphs);
	ClassRegistry::bind_method(D_METHOD("remove_glyph", "cache_index", "size", "glyph"), &FontFile::remove_glyph);

	ClassRegistry::bind_method(D_METHOD("set_glyph_advance", "cache_index", "size", "glyph", "advance"), &FontFile::set_glyph_advance);
	ClassRegistry::bind_method(D_METHOD("get_glyph_advance", "cache_index", "size", "glyph"), &FontFile::get_glyph_advance);

	ClassRegistry::bind_method(D_METHOD("set_glyph_offset", "cache_index", "size", "glyph", "offset"), &FontFile::set_glyph_offset);
	ClassRegistry::bind_method(D_METHOD("get_glyph_offset", "cache_index", "size", "glyph"), &FontFile::get_glyph_offset);

	ClassRegistry::bind_method(D_METHOD("set_glyph_size", "cache_index", "size", "glyph", "gl_size"), &FontFile::set_glyph_size);
	ClassRegistry::bind_method(D_METHOD("get_glyph_size", "cache_index", "size", "glyph"), &FontFile::get_glyph_size);

	ClassRegistry::bind_method(D_METHOD("set_glyph_uv_rect", "cache_index", "size", "glyph", "uv_rect"), &FontFile::set_glyph_uv_rect);
	ClassRegistry::bind_method(D_METHOD("get_glyph_uv_rect", "cache_index", "size", "glyph"), &FontFile::get_glyph_uv_rect);

	ClassRegistry::bind_method(D_METHOD("set_glyph_texture_idx", "cache_index", "size", "glyph", "texture_idx"), &FontFile::set_glyph_texture_idx);
	ClassRegistry::bind_method(D_METHOD("get_glyph_texture_idx", "cache_index", "size", "glyph"), &FontFile::get_glyph_texture_idx);

	ClassRegistry::bind_method(D_METHOD("get_kerning_list", "cache_index", "size"), &FontFile::get_kerning_list);
	ClassRegistry::bind_method(D_METHOD("clear_kerning_map", "cache_index", "size"), &FontFile::clear_kerning_map);
	ClassRegistry::bind_method(D_METHOD("remove_kerning", "cache_index", "size", "glyph_pair"), &FontFile::remove_kerning);

	ClassRegistry::bind_method(D_METHOD("set_kerning", "cache_index", "size", "glyph_pair", "kerning"), &FontFile::set_kerning);
	ClassRegistry::bind_method(D_METHOD("get_kerning", "cache_index", "size", "glyph_pair"), &FontFile::get_kerning);

	ClassRegistry::bind_method(D_METHOD("render_range", "cache_index", "size", "start", "end"), &FontFile::render_range);
	ClassRegistry::bind_method(D_METHOD("render_glyph", "cache_index", "size", "index"), &FontFile::render_glyph);

	ClassRegistry::bind_method(D_METHOD("set_language_support_override", "language", "supported"), &FontFile::set_language_support_override);
	ClassRegistry::bind_method(D_METHOD("get_language_support_override", "language"), &FontFile::get_language_support_override);
	ClassRegistry::bind_method(D_METHOD("remove_language_support_override", "language"), &FontFile::remove_language_support_override);
	ClassRegistry::bind_method(D_METHOD("get_language_support_overrides"), &FontFile::get_language_support_overrides);

	ClassRegistry::bind_method(D_METHOD("set_script_support_override", "script", "supported"), &FontFile::set_script_support_override);
	ClassRegistry::bind_method(D_METHOD("get_script_support_override", "script"), &FontFile::get_script_support_override);
	ClassRegistry::bind_method(D_METHOD("remove_script_support_override", "script"), &FontFile::remove_script_support_override);
	ClassRegistry::bind_method(D_METHOD("get_script_support_overrides"), &FontFile::get_script_support_overrides);

	ClassRegistry::bind_method(D_METHOD("set_opentype_feature_overrides", "overrides"), &FontFile::set_opentype_feature_overrides);
	ClassRegistry::bind_method(D_METHOD("get_opentype_feature_overrides"), &FontFile::get_opentype_feature_overrides);

	ClassRegistry::bind_method(D_METHOD("get_glyph_index", "size", "char", "variation_selector"), &FontFile::get_glyph_index);
	ClassRegistry::bind_method(D_METHOD("get_char_from_glyph_index", "size", "glyph_index"), &FontFile::get_char_from_glyph_index);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_data", "get_data");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "generate_mipmaps", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_generate_mipmaps", "get_generate_mipmaps");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "disable_embedded_bitmaps", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_disable_embedded_bitmaps", "get_disable_embedded_bitmaps");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "antialiasing", PROPERTY_HINT_ENUM, "None,Grayscale,LCD Subpixel", PROPERTY_USAGE_STORAGE), "set_antialiasing", "get_antialiasing");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "font_name", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_font_name", "get_font_name");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "style_name", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_font_style_name", "get_font_style_name");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "font_style", PROPERTY_HINT_FLAGS, "Bold,Italic,Fixed Size", PROPERTY_USAGE_STORAGE), "set_font_style", "get_font_style");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "font_weight", PROPERTY_HINT_RANGE, "100,999,25", PROPERTY_USAGE_STORAGE), "set_font_weight", "get_font_weight");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "font_stretch", PROPERTY_HINT_RANGE, "50,200,25", PROPERTY_USAGE_STORAGE), "set_font_stretch", "get_font_stretch");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "subpixel_positioning", PROPERTY_HINT_ENUM, "Disabled,Auto,One Half of a Pixel,One Quarter of a Pixel", PROPERTY_USAGE_STORAGE), "set_subpixel_positioning", "get_subpixel_positioning");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "keep_rounding_remainders", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_keep_rounding_remainders", "get_keep_rounding_remainders");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "multichannel_signed_distance_field", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_multichannel_signed_distance_field", "is_multichannel_signed_distance_field");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "msdf_pixel_range", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_msdf_pixel_range", "get_msdf_pixel_range");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "msdf_size", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_msdf_size", "get_msdf_size");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_system_fallback", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_allow_system_fallback", "is_allow_system_fallback");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "force_autohinter", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_force_autohinter", "is_force_autohinter");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "modulate_color_glyphs", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_modulate_color_glyphs", "is_modulate_color_glyphs");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "hinting", PROPERTY_HINT_ENUM, "None,Light,Normal", PROPERTY_USAGE_STORAGE), "set_hinting", "get_hinting");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "fixed_size", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_fixed_size", "get_fixed_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "fixed_size_scale_mode", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_fixed_size_scale_mode", "get_fixed_size_scale_mode");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "opentype_feature_overrides", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_opentype_feature_overrides", "get_opentype_feature_overrides");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "oversampling", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_oversampling", "get_oversampling");
}

void FontFile::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (in_property.name == "fallbacks") {
		in_property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

/* The stored properties of a FontFile. Each table lists one level of the "cache/..." paths. */

struct FontOverrideProperty {
	const char *prefix;
	void (*set)(FontFile &, const String &, bool);
	bool (*get)(const FontFile &, const String &);
	Vector<String> (*list)(const FontFile &);
};

static const FontOverrideProperty FONT_OVERRIDE_PROPERTIES[] = {
	{ "language_support_override",
			[](FontFile &io_font, const String &in_key, bool in_value) { io_font.set_language_support_override(in_key, in_value); },
			[](const FontFile &in_font, const String &in_key) { return in_font.get_language_support_override(in_key); },
			[](const FontFile &in_font) { return in_font.get_language_support_overrides(); } },
	{ "script_support_override",
			[](FontFile &io_font, const String &in_key, bool in_value) { io_font.set_script_support_override(in_key, in_value); },
			[](const FontFile &in_font, const String &in_key) { return in_font.get_script_support_override(in_key); },
			[](const FontFile &in_font) { return in_font.get_script_support_overrides(); } },
};

// "cache/<index>/<name>".
struct FontCacheProperty {
	const char *name;
	Variant::Type type;
	PropertyHint hint;
	const char *hint_string;
	void (*set)(FontFile &, int, const Variant &);
	Variant (*get)(const FontFile &, int);
};

template <TextSystem::SpacingType SPACING>
static constexpr FontCacheProperty _make_spacing_property(const char *in_name) {
	return { in_name, Variant::INT, PROPERTY_HINT_NONE, "",
		[](FontFile &io_font, int in_cache, const Variant &in_value) { io_font.set_extra_spacing(in_cache, SPACING, in_value); },
		[](const FontFile &in_font, int in_cache) { return Variant(in_font.get_extra_spacing(in_cache, SPACING)); } };
}

static const FontCacheProperty FONT_CACHE_PROPERTIES[] = {
	{ "variation_coordinates", Variant::DICTIONARY, PROPERTY_HINT_NONE, "",
			[](FontFile &io_font, int in_cache, const Variant &in_value) { io_font.set_variation_coordinates(in_cache, in_value); },
			[](const FontFile &in_font, int in_cache) { return Variant(in_font.get_variation_coordinates(in_cache)); } },
	{ "face_index", Variant::INT, PROPERTY_HINT_RANGE, "0,32767,1",
			[](FontFile &io_font, int in_cache, const Variant &in_value) { io_font.set_face_index(in_cache, in_value); },
			[](const FontFile &in_font, int in_cache) { return Variant(in_font.get_face_index(in_cache)); } },
	{ "embolden", Variant::FLOAT, PROPERTY_HINT_NONE, "",
			[](FontFile &io_font, int in_cache, const Variant &in_value) { io_font.set_embolden(in_cache, in_value); },
			[](const FontFile &in_font, int in_cache) { return Variant(in_font.get_embolden(in_cache)); } },
	{ "transform", Variant::TRANSFORM2D, PROPERTY_HINT_NONE, "",
			[](FontFile &io_font, int in_cache, const Variant &in_value) { io_font.set_transform(in_cache, in_value); },
			[](const FontFile &in_font, int in_cache) { return Variant(in_font.get_transform(in_cache)); } },
	_make_spacing_property<TextSystem::SPACING_TOP>("spacing_top"),
	_make_spacing_property<TextSystem::SPACING_BOTTOM>("spacing_bottom"),
	_make_spacing_property<TextSystem::SPACING_SPACE>("spacing_space"),
	_make_spacing_property<TextSystem::SPACING_GLYPH>("spacing_glyph"),
	{ "baseline_offset", Variant::FLOAT, PROPERTY_HINT_NONE, "",
			[](FontFile &io_font, int in_cache, const Variant &in_value) { io_font.set_extra_baseline_offset(in_cache, in_value); },
			[](const FontFile &in_font, int in_cache) { return Variant(in_font.get_extra_baseline_offset(in_cache)); } },
};

// "cache/<index>/<size>/<outline>/<name>". The metrics go by size alone, and are listed without outline.
struct FontMetricProperty {
	const char *name;
	void (*set)(FontFile &, int, int, const Variant &);
	real_t (*get)(const FontFile &, int, int);
};

static const FontMetricProperty FONT_METRIC_PROPERTIES[] = {
	{ "ascent",
			[](FontFile &io_font, int in_cache, int in_size, const Variant &in_value) { io_font.set_cache_ascent(in_cache, in_size, in_value); },
			[](const FontFile &in_font, int in_cache, int in_size) { return in_font.get_cache_ascent(in_cache, in_size); } },
	{ "descent",
			[](FontFile &io_font, int in_cache, int in_size, const Variant &in_value) { io_font.set_cache_descent(in_cache, in_size, in_value); },
			[](const FontFile &in_font, int in_cache, int in_size) { return in_font.get_cache_descent(in_cache, in_size); } },
	{ "underline_position",
			[](FontFile &io_font, int in_cache, int in_size, const Variant &in_value) { io_font.set_cache_underline_position(in_cache, in_size, in_value); },
			[](const FontFile &in_font, int in_cache, int in_size) { return in_font.get_cache_underline_position(in_cache, in_size); } },
	{ "underline_thickness",
			[](FontFile &io_font, int in_cache, int in_size, const Variant &in_value) { io_font.set_cache_underline_thickness(in_cache, in_size, in_value); },
			[](const FontFile &in_font, int in_cache, int in_size) { return in_font.get_cache_underline_thickness(in_cache, in_size); } },
	{ "scale",
			[](FontFile &io_font, int in_cache, int in_size, const Variant &in_value) { io_font.set_cache_scale(in_cache, in_size, in_value); },
			[](const FontFile &in_font, int in_cache, int in_size) { return in_font.get_cache_scale(in_cache, in_size); } },
};

// ".../textures/<index>/<name>" and ".../glyphs/<index>/<name>".
struct FontItemProperty {
	const char *name;
	Variant::Type type;
	void (*set)(FontFile &, int, const Vector2i &, int, const Variant &);
	Variant (*get)(const FontFile &, int, const Vector2i &, int);
};

static const FontItemProperty FONT_TEXTURE_PROPERTIES[] = {
	{ "offsets", Variant::PACKED_INT32_ARRAY,
			[](FontFile &io_font, int in_cache, const Vector2i &in_size, int in_index, const Variant &in_value) { io_font.set_texture_offsets(in_cache, in_size, in_index, in_value); },
			[](const FontFile &in_font, int in_cache, const Vector2i &in_size, int in_index) { return Variant(in_font.get_texture_offsets(in_cache, in_size, in_index)); } },
	{ "image", Variant::OBJECT,
			[](FontFile &io_font, int in_cache, const Vector2i &in_size, int in_index, const Variant &in_value) { io_font.set_texture_image(in_cache, in_size, in_index, in_value); },
			[](const FontFile &in_font, int in_cache, const Vector2i &in_size, int in_index) { return Variant(in_font.get_texture_image(in_cache, in_size, in_index)); } },
};

// The advance comes first: outlined glyphs share it, so it is only listed without outline.
static const FontItemProperty FONT_GLYPH_PROPERTIES[] = {
	{ "advance", Variant::VECTOR2,
			[](FontFile &io_font, int in_cache, const Vector2i &in_size, int in_glyph, const Variant &in_value) { io_font.set_glyph_advance(in_cache, in_size.x, in_glyph, in_value); },
			[](const FontFile &in_font, int in_cache, const Vector2i &in_size, int in_glyph) { return Variant(in_font.get_glyph_advance(in_cache, in_size.x, in_glyph)); } },
	{ "offset", Variant::VECTOR2,
			[](FontFile &io_font, int in_cache, const Vector2i &in_size, int in_glyph, const Variant &in_value) { io_font.set_glyph_offset(in_cache, in_size, in_glyph, in_value); },
			[](const FontFile &in_font, int in_cache, const Vector2i &in_size, int in_glyph) { return Variant(in_font.get_glyph_offset(in_cache, in_size, in_glyph)); } },
	{ "size", Variant::VECTOR2,
			[](FontFile &io_font, int in_cache, const Vector2i &in_size, int in_glyph, const Variant &in_value) { io_font.set_glyph_size(in_cache, in_size, in_glyph, in_value); },
			[](const FontFile &in_font, int in_cache, const Vector2i &in_size, int in_glyph) { return Variant(in_font.get_glyph_size(in_cache, in_size, in_glyph)); } },
	{ "uv_rect", Variant::RECT2,
			[](FontFile &io_font, int in_cache, const Vector2i &in_size, int in_glyph, const Variant &in_value) { io_font.set_glyph_uv_rect(in_cache, in_size, in_glyph, in_value); },
			[](const FontFile &in_font, int in_cache, const Vector2i &in_size, int in_glyph) { return Variant(in_font.get_glyph_uv_rect(in_cache, in_size, in_glyph)); } },
	{ "texture_idx", Variant::INT,
			[](FontFile &io_font, int in_cache, const Vector2i &in_size, int in_glyph, const Variant &in_value) { io_font.set_glyph_texture_idx(in_cache, in_size, in_glyph, in_value); },
			[](const FontFile &in_font, int in_cache, const Vector2i &in_size, int in_glyph) { return Variant(in_font.get_glyph_texture_idx(in_cache, in_size, in_glyph)); } },
};

template <typename T, int N>
static const T *_find_font_property(const T (&in_table)[N], const String &in_name) {
	for (const T &property : in_table) {
		if (in_name == property.name) {
			return &property;
		}
	}
	return nullptr;
}

static const FontItemProperty *_find_font_item_property(const String &in_group, const String &in_name) {
	if (in_group == "textures") {
		return _find_font_property(FONT_TEXTURE_PROPERTIES, in_name);
	}
	return in_group == "glyphs" ? _find_font_property(FONT_GLYPH_PROPERTIES, in_name) : nullptr;
}

static const FontOverrideProperty *_find_font_override(const Vector<String> &in_parts) {
	if (in_parts.size() != 2) {
		return nullptr;
	}
	for (const FontOverrideProperty &property : FONT_OVERRIDE_PROPERTIES) {
		if (in_parts[0] == property.prefix) {
			return &property;
		}
	}
	return nullptr;
}

// Paths of five parts and up, which name something of one size.
static bool _try_set_font_size_property(FontFile &io_font, const Vector<String> &in_parts, const Variant &in_value) {
	const int cache_index = in_parts[1].to_int();
	const Vector2i size(in_parts[2].to_int(), in_parts[3].to_int());
	const FontMetricProperty *metric = _find_font_property(FONT_METRIC_PROPERTIES, in_parts[4]);
	if (metric) {
		metric->set(io_font, cache_index, size.x, in_value);
		return true;
	}
	if (in_parts.size() != 7) {
		return false;
	}
	if (in_parts[4] == "kerning_overrides") {
		io_font.set_kerning(cache_index, size.x, Vector2i(in_parts[5].to_int(), in_parts[6].to_int()), in_value);
		return true;
	}
	const FontItemProperty *item = _find_font_item_property(in_parts[4], in_parts[6]);
	if (!item) {
		return false;
	}
	item->set(io_font, cache_index, size, in_parts[5].to_int(), in_value);
	return true;
}

static bool _try_get_font_size_property(const FontFile &in_font, const Vector<String> &in_parts, Variant &out_value) {
	const int cache_index = in_parts[1].to_int();
	const Vector2i size(in_parts[2].to_int(), in_parts[3].to_int());
	const FontMetricProperty *metric = _find_font_property(FONT_METRIC_PROPERTIES, in_parts[4]);
	if (metric) {
		out_value = metric->get(in_font, cache_index, size.x);
		return true;
	}
	if (in_parts.size() != 7) {
		return false;
	}
	if (in_parts[4] == "kerning_overrides") {
		out_value = in_font.get_kerning(cache_index, size.x, Vector2i(in_parts[5].to_int(), in_parts[6].to_int()));
		return true;
	}
	const FontItemProperty *item = _find_font_item_property(in_parts[4], in_parts[6]);
	if (!item) {
		return false;
	}
	out_value = item->get(in_font, cache_index, size, in_parts[5].to_int());
	return true;
}

bool FontFile::_set(const StringName &in_name_arg, const Variant &in_value) {
	const Vector<String> parts = in_name_arg.string().split("/");
	const FontOverrideProperty *support = _find_font_override(parts);
	if (support) {
		support->set(*this, parts[1], in_value);
		return true;
	}
	if (parts.size() < 3 || parts[0] != "cache") {
		return false;
	}
	if (parts.size() == 3) {
		const FontCacheProperty *property = _find_font_property(FONT_CACHE_PROPERTIES, parts[2]);
		if (!property) {
			return false;
		}
		property->set(*this, parts[1].to_int(), in_value);
		return true;
	}
	return parts.size() >= 5 && _try_set_font_size_property(*this, parts, in_value);
}

bool FontFile::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const Vector<String> parts = in_name_arg.string().split("/");
	const FontOverrideProperty *support = _find_font_override(parts);
	if (support) {
		out_ret = support->get(*this, parts[1]);
		return true;
	}
	if (parts.size() < 3 || parts[0] != "cache") {
		return false;
	}
	if (parts.size() == 3) {
		const FontCacheProperty *property = _find_font_property(FONT_CACHE_PROPERTIES, parts[2]);
		if (!property) {
			return false;
		}
		out_ret = property->get(*this, parts[1].to_int());
		return true;
	}
	return parts.size() >= 5 && _try_get_font_size_property(*this, parts, out_ret);
}

// Listed properties are saved and not shown in the inspector.
static void _push_stored_property(List<PropertyInfo> *out_list, PropertyInfo in_info) {
	in_info.usage = PROPERTY_USAGE_STORAGE;
	out_list->push_back(in_info);
}

struct FontSizeEntry {
	const FontFile &font;
	int cache_index = 0;
	Vector2i size;
	String prefix;
};

static void _list_font_textures_and_glyphs(const FontSizeEntry &in_entry, List<PropertyInfo> *out_list) {
	const int textures = in_entry.font.get_texture_count(in_entry.cache_index, in_entry.size);
	for (int i = 0; i < textures; i++) {
		const String prefix = in_entry.prefix + "textures/" + itos(i) + "/";
		for (const FontItemProperty &property : FONT_TEXTURE_PROPERTIES) {
			const bool image = property.type == Variant::OBJECT;
			_push_stored_property(out_list, PropertyInfo(property.type, prefix + property.name, image ? PROPERTY_HINT_RESOURCE_TYPE : PROPERTY_HINT_NONE, image ? String(Image::get_static_class_name()) : String()));
		}
	}
	const PackedInt32Array glyphs = in_entry.font.get_glyph_list(in_entry.cache_index, in_entry.size);
	for (int i = 0; i < glyphs.size(); i++) {
		const String prefix = in_entry.prefix + "glyphs/" + itos(glyphs[i]) + "/";
		for (const FontItemProperty &property : FONT_GLYPH_PROPERTIES) {
			if (in_entry.size.y == 0 || &property != &FONT_GLYPH_PROPERTIES[0]) {
				_push_stored_property(out_list, PropertyInfo(property.type, prefix + property.name));
			}
		}
	}
}

// Metrics and kerning are listed once per size, with the glyphs that have no outline.
static void _list_font_size(const FontSizeEntry &in_entry, List<PropertyInfo> *out_list) {
	const bool plain = in_entry.size.y == 0;
	if (plain) {
		for (const FontMetricProperty &property : FONT_METRIC_PROPERTIES) {
			_push_stored_property(out_list, PropertyInfo(Variant::FLOAT, in_entry.prefix + property.name));
		}
	}
	_list_font_textures_and_glyphs(in_entry, out_list);
	if (!plain) {
		return;
	}
	const TypedArray<Vector2i> pairs = in_entry.font.get_kerning_list(in_entry.cache_index, in_entry.size.x);
	for (int i = 0; i < pairs.size(); i++) {
		const Vector2i pair = pairs[i];
		_push_stored_property(out_list, PropertyInfo(Variant::VECTOR2, in_entry.prefix + "kerning_overrides/" + itos(pair.x) + "/" + itos(pair.y)));
	}
}

static void _list_font_cache(const FontFile &in_font, int in_cache, List<PropertyInfo> *out_list) {
	const String prefix = "cache/" + itos(in_cache) + "/";
	const TypedArray<Vector2i> sizes = in_font.get_size_cache_list(in_cache);
	for (const FontCacheProperty &property : FONT_CACHE_PROPERTIES) {
		_push_stored_property(out_list, PropertyInfo(property.type, prefix + property.name, property.hint, property.hint_string));
	}
	for (int i = 0; i < sizes.size(); i++) {
		const Vector2i size = sizes[i];
		_list_font_size({ in_font, in_cache, size, prefix + itos(size.x) + "/" + itos(size.y) + "/" }, out_list);
	}
}

void FontFile::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (const FontOverrideProperty &property : FONT_OVERRIDE_PROPERTIES) {
		for (const String &key : property.list(*this)) {
			_push_stored_property(in_list_arg, PropertyInfo(Variant::BOOL, String(property.prefix) + "/" + key));
		}
	}
	for (int i = 0; i < cache.size(); i++) {
		_list_font_cache(*this, i, in_list_arg);
	}
}

void FontFile::reset_state() {
	_clear_cache();
	data.clear();
	data_ptr = nullptr;
	data_size = 0;
	cache.clear();

	antialiasing = TextSystem::FONT_ANTIALIASING_GRAY;
	mipmaps = false;
	disable_embedded_bitmaps = true;
	msdf = false;
	force_autohinter = false;
	modulate_color_glyphs = false;
	allow_system_fallback = true;
	hinting = TextSystem::HINTING_LIGHT;
	subpixel_positioning = TextSystem::SUBPIXEL_POSITIONING_DISABLED;
	keep_rounding_remainders = true;
	oversampling_override = 0.0;
	msdf_pixel_range = 14;
	msdf_size = 128;
	fixed_size = 0;
	fixed_size_scale_mode = TextSystem::FIXED_SIZE_SCALE_DISABLE;

	Font::reset_state();
}

/*************************************************************************/

// OEM encoding mapping for 0x80..0xFF range.
static const char32_t _oem_to_unicode[][129] = {
	U"\u20ac\ufffe\u201a\ufffe\u201e\u2026\u2020\u2021\ufffe\u2030\u0160\u2039\u015a\u0164\u017d\u0179\ufffe\u2018\u2019\u201c\u201d\u2022\u2013\u2014\ufffe\u2122\u0161\u203a\u015b\u0165\u017e\u017a\xa0\u02c7\u02d8\u0141\xa4\u0104\xa6\xa7\xa8\xa9\u015e\xab\xac\xad\xae\u017b\xb0\xb1\u02db\u0142\xb4\xb5\xb6\xb7\xb8\u0105\u015f\xbb\u013d\u02dd\u013e\u017c\u0154\xc1\xc2\u0102\xc4\u0139\u0106\xc7\u010c\xc9\u0118\xcb\u011a\xcd\xce\u010e\u0110\u0143\u0147\xd3\xd4\u0150\xd6\xd7\u0158\u016e\xda\u0170\xdc\xdd\u0162\xdf\u0155\xe1\xe2\u0103\xe4\u013a\u0107\xe7\u010d\xe9\u0119\xeb\u011b\xed\xee\u010f\u0111\u0144\u0148\xf3\xf4\u0151\xf6\xf7\u0159\u016f\xfa\u0171\xfc\xfd\u0163\u02d9", // 1250 - Latin 2
	U"\u0402\u0403\u201a\u0453\u201e\u2026\u2020\u2021\u20ac\u2030\u0409\u2039\u040a\u040c\u040b\u040f\u0452\u2018\u2019\u201c\u201d\u2022\u2013\u2014\ufffe\u2122\u0459\u203a\u045a\u045c\u045b\u045f\xa0\u040e\u045e\u0408\xa4\u0490\xa6\xa7\u0401\xa9\u0404\xab\xac\xad\xae\u0407\xb0\xb1\u0406\u0456\u0491\xb5\xb6\xb7\u0451\u2116\u0454\xbb\u0458\u0405\u0455\u0457\u0410\u0411\u0412\u0413\u0414\u0415\u0416\u0417\u0418\u0419\u041a\u041b\u041c\u041d\u041e\u041f\u0420\u0421\u0422\u0423\u0424\u0425\u0426\u0427\u0428\u0429\u042a\u042b\u042c\u042d\u042e\u042f\u0430\u0431\u0432\u0433\u0434\u0435\u0436\u0437\u0438\u0439\u043a\u043b\u043c\u043d\u043e\u043f\u0440\u0441\u0442\u0443\u0444\u0445\u0446\u0447\u0448\u0449\u044a\u044b\u044c\u044d\u044e\u044f", // 1251 - Cyrillic
	U"\u20ac\ufffe\u201a\u0192\u201e\u2026\u2020\u2021\u02c6\u2030\u0160\u2039\u0152\ufffe\u017d\ufffe\ufffe\u2018\u2019\u201c\u201d\u2022\u2013\u2014\u02dc\u2122\u0161\u203a\u0153\ufffe\u017e\u0178\xa0\xa1\xa2\xa3\xa4\xa5\xa6\xa7\xa8\xa9\xaa\xab\xac\xad\xae\xaf\xb0\xb1\xb2\xb3\xb4\xb5\xb6\xb7\xb8\xb9\xba\xbb\xbc\xbd\xbe\xbf\xc0\xc1\xc2\xc3\xc4\xc5\xc6\xc7\xc8\xc9\xca\xcb\xcc\xcd\xce\xcf\xd0\xd1\xd2\xd3\xd4\xd5\xd6\xd7\xd8\xd9\xda\xdb\xdc\xdd\xde\xdf\xe0\xe1\xe2\xe3\xe4\xe5\xe6\xe7\xe8\xe9\xea\xeb\xec\xed\xee\xef\xf0\xf1\xf2\xf3\xf4\xf5\xf6\xf7\xf8\xf9\xfa\xfb\xfc\xfd\xfe\xff", // 1252 - Latin 1
	U"\u20ac\ufffe\u201a\u0192\u201e\u2026\u2020\u2021\ufffe\u2030\ufffe\u2039\ufffe\ufffe\ufffe\ufffe\ufffe\u2018\u2019\u201c\u201d\u2022\u2013\u2014\ufffe\u2122\ufffe\u203a\ufffe\ufffe\ufffe\ufffe\xa0\u0385\u0386\xa3\xa4\xa5\xa6\xa7\xa8\xa9\ufffe\xab\xac\xad\xae\u2015\xb0\xb1\xb2\xb3\u0384\xb5\xb6\xb7\u0388\u0389\u038a\xbb\u038c\xbd\u038e\u038f\u0390\u0391\u0392\u0393\u0394\u0395\u0396\u0397\u0398\u0399\u039a\u039b\u039c\u039d\u039e\u039f\u03a0\u03a1\ufffe\u03a3\u03a4\u03a5\u03a6\u03a7\u03a8\u03a9\u03aa\u03ab\u03ac\u03ad\u03ae\u03af\u03b0\u03b1\u03b2\u03b3\u03b4\u03b5\u03b6\u03b7\u03b8\u03b9\u03ba\u03bb\u03bc\u03bd\u03be\u03bf\u03c0\u03c1\u03c2\u03c3\u03c4\u03c5\u03c6\u03c7\u03c8\u03c9\u03ca\u03cb\u03cc\u03cd\u03ce\ufffe", // 1253 - Greek
	U"\u20ac\ufffe\u201a\u0192\u201e\u2026\u2020\u2021\u02c6\u2030\u0160\u2039\u0152\ufffe\ufffe\ufffe\ufffe\u2018\u2019\u201c\u201d\u2022\u2013\u2014\u02dc\u2122\u0161\u203a\u0153\ufffe\ufffe\u0178\xa0\xa1\xa2\xa3\xa4\xa5\xa6\xa7\xa8\xa9\xaa\xab\xac\xad\xae\xaf\xb0\xb1\xb2\xb3\xb4\xb5\xb6\xb7\xb8\xb9\xba\xbb\xbc\xbd\xbe\xbf\xc0\xc1\xc2\xc3\xc4\xc5\xc6\xc7\xc8\xc9\xca\xcb\xcc\xcd\xce\xcf\u011e\xd1\xd2\xd3\xd4\xd5\xd6\xd7\xd8\xd9\xda\xdb\xdc\u0130\u015e\xdf\xe0\xe1\xe2\xe3\xe4\xe5\xe6\xe7\xe8\xe9\xea\xeb\xec\xed\xee\xef\u011f\xf1\xf2\xf3\xf4\xf5\xf6\xf7\xf8\xf9\xfa\xfb\xfc\u0131\u015f\xff", // 1254 - Turkish
	U"\u20ac\ufffe\u201a\u0192\u201e\u2026\u2020\u2021\u02c6\u2030\ufffe\u2039\ufffe\ufffe\ufffe\ufffe\ufffe\u2018\u2019\u201c\u201d\u2022\u2013\u2014\u02dc\u2122\ufffe\u203a\ufffe\ufffe\ufffe\ufffe\xa0\xa1\xa2\xa3\u20aa\xa5\xa6\xa7\xa8\xa9\xd7\xab\xac\xad\xae\xaf\xb0\xb1\xb2\xb3\xb4\xb5\xb6\xb7\xb8\xb9\xf7\xbb\xbc\xbd\xbe\xbf\u05b0\u05b1\u05b2\u05b3\u05b4\u05b5\u05b6\u05b7\u05b8\u05b9\ufffe\u05bb\u05bc\u05bd\u05be\u05bf\u05c0\u05c1\u05c2\u05c3\u05f0\u05f1\u05f2\u05f3\u05f4\ufffe\ufffe\ufffe\ufffe\ufffe\ufffe\ufffe\u05d0\u05d1\u05d2\u05d3\u05d4\u05d5\u05d6\u05d7\u05d8\u05d9\u05da\u05db\u05dc\u05dd\u05de\u05df\u05e0\u05e1\u05e2\u05e3\u05e4\u05e5\u05e6\u05e7\u05e8\u05e9\u05ea\ufffe\ufffe\u200e\u200f\ufffe", // 1255 - Hebrew
	U"\u20ac\u067e\u201a\u0192\u201e\u2026\u2020\u2021\u02c6\u2030\u0679\u2039\u0152\u0686\u0698\u0688\u06af\u2018\u2019\u201c\u201d\u2022\u2013\u2014\u06a9\u2122\u0691\u203a\u0153\u200c\u200d\u06ba\xa0\u060c\xa2\xa3\xa4\xa5\xa6\xa7\xa8\xa9\u06be\xab\xac\xad\xae\xaf\xb0\xb1\xb2\xb3\xb4\xb5\xb6\xb7\xb8\xb9\u061b\xbb\xbc\xbd\xbe\u061f\u06c1\u0621\u0622\u0623\u0624\u0625\u0626\u0627\u0628\u0629\u062a\u062b\u062c\u062d\u062e\u062f\u0630\u0631\u0632\u0633\u0634\u0635\u0636\xd7\u0637\u0638\u0639\u063a\u0640\u0641\u0642\u0643\xe0\u0644\xe2\u0645\u0646\u0647\u0648\xe7\xe8\xe9\xea\xeb\u0649\u064a\xee\xef\u064b\u064c\u064d\u064e\xf4\u064f\u0650\xf7\u0651\xf9\u0652\xfb\xfc\u200e\u200f\u06d2", // 1256 - Arabic
	U"\u20ac\ufffe\u201a\ufffe\u201e\u2026\u2020\u2021\ufffe\u2030\ufffe\u2039\ufffe\xa8\u02c7\xb8\ufffe\u2018\u2019\u201c\u201d\u2022\u2013\u2014\ufffe\u2122\ufffe\u203a\ufffe\xaf\u02db\ufffe\xa0\ufffe\xa2\xa3\xa4\ufffe\xa6\xa7\xd8\xa9\u0156\xab\xac\xad\xae\xc6\xb0\xb1\xb2\xb3\xb4\xb5\xb6\xb7\xf8\xb9\u0157\xbb\xbc\xbd\xbe\xe6\u0104\u012e\u0100\u0106\xc4\xc5\u0118\u0112\u010c\xc9\u0179\u0116\u0122\u0136\u012a\u013b\u0160\u0143\u0145\xd3\u014c\xd5\xd6\xd7\u0172\u0141\u015a\u016a\xdc\u017b\u017d\xdf\u0105\u012f\u0101\u0107\xe4\xe5\u0119\u0113\u010d\xe9\u017a\u0117\u0123\u0137\u012b\u013c\u0161\u0144\u0146\xf3\u014d\xf5\xf6\xf7\u0173\u0142\u015b\u016b\xfc\u017c\u017e\u02d9", // 1257 - Baltic
	U"\u20ac\ufffe\u201a\u0192\u201e\u2026\u2020\u2021\u02c6\u2030\ufffe\u2039\u0152\ufffe\ufffe\ufffe\ufffe\u2018\u2019\u201c\u201d\u2022\u2013\u2014\u02dc\u2122\ufffe\u203a\u0153\ufffe\ufffe\u0178\xa0\xa1\xa2\xa3\xa4\xa5\xa6\xa7\xa8\xa9\xaa\xab\xac\xad\xae\xaf\xb0\xb1\xb2\xb3\xb4\xb5\xb6\xb7\xb8\xb9\xba\xbb\xbc\xbd\xbe\xbf\xc0\xc1\xc2\u0102\xc4\xc5\xc6\xc7\xc8\xc9\xca\xcb\u0300\xcd\xce\xcf\u0110\xd1\u0309\xd3\xd4\u01a0\xd6\xd7\xd8\xd9\xda\xdb\xdc\u01af\u0303\xdf\xe0\xe1\xe2\u0103\xe4\xe5\xe6\xe7\xe8\xe9\xea\xeb\u0301\xed\xee\xef\u0111\xf1\u0323\xf3\xf4\u01a1\xf6\xf7\xf8\xf9\xfa\xfb\xfc\u01b0\u20ab\xff", // 1258 - Vietnamese
};

static constexpr int32_t BITMAP_FONT_MAX_CODE_POINT = 0x10FFFF;

/* Bitmap font pages. A texture is cut from one channel of a page, or all four. */

typedef uint8_t (*BitmapByteMap)(uint8_t);

static uint8_t _keep_byte(uint8_t in_value) {
	return in_value;
}

// A 4 bit channel keeps the outline in the low half of its range and the glyph above it.
static uint8_t _glyph_from_4bit(uint8_t in_value) {
	return in_value > 0x7F ? in_value : 0;
}

static uint8_t _outline_from_4bit(uint8_t in_value) {
	return in_value > 0x7F ? 0 : uint8_t(in_value * 2);
}

// Packed pages split the range at a sixteenth. Glyph values from 0x8F up are fully opaque.
static uint8_t _glyph_from_packed_4bit(uint8_t in_value) {
	return in_value > 0x0F ? uint8_t(MIN((in_value - 0x0F) * 2, 0xFF)) : 0;
}

static uint8_t _outline_from_packed_4bit(uint8_t in_value) {
	return in_value > 0x0F ? 0 : uint8_t(in_value * 2);
}

// White luminance, with one byte of each page pixel as alpha.
template <BitmapByteMap MAP>
static Ref<Image> _make_coverage_image(const Ref<Image> &in_page, int in_channel) {
	const bool gray = in_page->get_format() == Image::FORMAT_L8;
	const int stride = gray ? 1 : 4;
	const Vector<uint8_t> source = in_page->get_data();
	const uint8_t *read = source.ptr() + (gray ? 0 : in_channel);
	const int pixels = in_page->get_width() * in_page->get_height();
	Vector<uint8_t> coverage;
	coverage.resize(pixels * 2);
	uint8_t *write = coverage.ptrw();
	for (int i = 0; i < pixels; i++) {
		write[i * 2] = 255;
		write[i * 2 + 1] = MAP(read[i * stride]);
	}
	return Image::create_from_data(in_page->get_width(), in_page->get_height(), false, Image::FORMAT_LA8, coverage);
}

// Every byte of an RGBA page, mapped.
template <BitmapByteMap MAP>
static Ref<Image> _make_color_image(const Ref<Image> &in_page) {
	Vector<uint8_t> color = in_page->get_data();
	color.resize(in_page->get_width() * in_page->get_height() * 4);
	uint8_t *write = color.ptrw();
	for (int i = 0; i < color.size(); i++) {
		write[i] = MAP(write[i]);
	}
	return Image::create_from_data(in_page->get_width(), in_page->get_height(), false, Image::FORMAT_RGBA8, color);
}

/* Bitmap fonts in the AngelCode BMFont format. */

// What a channel of a page holds, as BMFont numbers it.
enum BitmapChannel {
	BITMAP_CHANNEL_GLYPH = 0,
	BITMAP_CHANNEL_OUTLINE = 1,
	BITMAP_CHANNEL_GLYPH_AND_OUTLINE = 2,
	BITMAP_CHANNEL_ONE = 4,
};

// How the pixels of a page become glyph and outline textures.
enum class BitmapPageLayout {
	UNSUPPORTED,
	COLOR,
	COLOR_AND_OUTLINE_4BIT,
	PACKED_8BIT,
	PACKED_4BIT,
	GRAY,
	GRAY_AND_OUTLINE,
	GRAY_AND_OUTLINE_4BIT,
};

// One "char" record, from either form of the file.
struct BitmapGlyph {
	char32_t code = 0;
	Rect2 uv_rect;
	Vector2 offset;
	real_t advance = 0;
	int page = -1;
	uint8_t channel = 15;
};

// The character sets of non-Unicode fonts, in the row order of _oem_to_unicode.
struct BitmapCharset {
	const char *name;
	uint8_t id;
};

static constexpr BitmapCharset BITMAP_CHARSETS[] = {
	{ "EASTEUROPE", 0xEE },
	{ "RUSSIAN", 0xCC },
	{ "ANSI", 0x00 },
	{ "GREEK", 0xA1 },
	{ "TURKISH", 0xA2 },
	{ "HEBREW", 0xB1 },
	{ "ARABIC", 0xB2 },
	{ "BALTIC", 0xBA },
	{ "VIETNAMESE", 0xA3 },
};
static constexpr int BITMAP_CHARSET_ANSI = 2;
static constexpr int BITMAP_CHARSET_NONE = int(std_size(BITMAP_CHARSETS));

// A "chnl" bit of a packed glyph, as the offset of that channel's texture in its page.
static int _get_packed_channel(uint8_t in_channel) {
	switch (in_channel) {
		case 1: // Blue.
			return 2;
		case 2: // Green.
			return 1;
		case 8: // Alpha.
			return 3;
		default: // Red.
			return 0;
	}
}

static int _skip_spaces(const String &in_line, int in_from) {
	int pos = in_from;
	while (pos < in_line.size() && in_line[pos] == ' ') {
		pos++;
	}
	return pos;
}

// Splits `key=value key="two words"` pairs, starting at in_from.
static HashMap<String, String> _parse_bitmap_pairs(const String &in_line, int in_from) {
	HashMap<String, String> pairs;
	int pos = _skip_spaces(in_line, in_from);
	while (pos < in_line.size()) {
		const int equals = in_line.find_char('=', pos);
		if (equals == -1) {
			break;
		}
		const bool quoted = in_line[equals + 1] == '"';
		const int start = equals + (quoted ? 2 : 1);
		int end = in_line.find_char(quoted ? '"' : ' ', start);
		if (end == -1 && quoted) {
			break;
		}
		if (end == -1) {
			end = in_line.size();
		}
		// An unquoted value keeps the space that ends it.
		pairs[in_line.substr(pos, equals - pos)] = in_line.substr(start, end - start + (quoted ? 0 : 1));
		pos = _skip_spaces(in_line, quoted ? end + 1 : end);
	}
	return pairs;
}

// Leaves the value as it is when the line does not name the key.
template <typename T>
static void _read_bitmap_number(const HashMap<String, String> &in_keys, const char *in_key, T &io_value) {
	const String *text = in_keys.getptr(in_key);
	if (text) {
		io_value = T(text->to_int());
	}
}

// Reads one BMFont file into a font. The binary and the text form share all but the parsing.
class BitmapFontLoader {
	FontFile &font;
	const String &path;
	List<String> *image_files = nullptr;

	int base_size = 16;
	int height = 0;
	int ascent = 0;
	int outline = 0;
	BitField<TextSystem::FontStyle> style = 0;
	String font_name;

	bool packed = false;
	uint8_t channels[4] = {}; // Red, green, blue, alpha.
	int glyph_channel = -1;
	int outline_channel = -1;
	int combined_channel = -1;

	bool unicode = false;
	int charset = BITMAP_CHARSET_NONE;

	void _set_base_size(int64_t in_size) {
		base_size = int(in_size);
		if (base_size == 0) {
			base_size = 16;
		}
	}

	void _set_charset_by_id(uint8_t in_id) {
		for (int i = 0; i < BITMAP_CHARSET_NONE; i++) {
			if (BITMAP_CHARSETS[i].id == in_id) {
				charset = i;
				return;
			}
		}
		PRINT_WARNING(vformat("Unknown BMFont OEM encoding %x, parsing as Unicode (should be 0x00 - Latin 1, 0xB2 - Arabic, 0xBA - Baltic, 0xEE - Latin 2, 0xA1 - Greek, 0xB1 - Hebrew, 0xCC - Cyrillic, 0xA2 - Turkish, 0xA3 - Vietnamese).", in_id));
	}

	void _set_charset_by_name(const String &in_name) {
		if (in_name.is_empty() || in_name == "ASCII") {
			charset = BITMAP_CHARSET_ANSI;
			return;
		}
		for (int i = 0; i < BITMAP_CHARSET_NONE; i++) {
			if (in_name == BITMAP_CHARSETS[i].name) {
				charset = i;
				return;
			}
		}
		PRINT_WARNING(vformat("Unknown BMFont OEM encoding %s, parsing as Unicode (should be ANSI, ASCII, ARABIC, BALTIC, EASTEUROPE, GREEK, HEBREW, RUSSIAN, TURKISH or VIETNAMESE).", in_name));
	}

	// The first channel of each content is the one glyphs are cut from.
	void _find_channels() {
		for (int i = 0; i < 4; i++) {
			if (channels[i] == BITMAP_CHANNEL_GLYPH && glyph_channel == -1) {
				glyph_channel = i;
			}
			if (channels[i] == BITMAP_CHANNEL_OUTLINE && outline_channel == -1) {
				outline_channel = i;
				outline = outline == 0 ? 1 : outline;
			}
			if (channels[i] == BITMAP_CHANNEL_GLYPH_AND_OUTLINE && combined_channel == -1) {
				combined_channel = i;
			}
		}
	}

	// In a non-Unicode font, codes from 0x80 up index the character set's table.
	[[nodiscard]] int64_t _to_unicode(int64_t in_code) const {
		if (unicode || charset == BITMAP_CHARSET_NONE || in_code < 0x80) {
			return in_code;
		}
		if (in_code > 0xFF) {
			PRINT_WARNING(vformat("Invalid BMFont OEM character %x (should be 0x00-0xFF).", in_code));
			return 0;
		}
		return _oem_to_unicode[charset][in_code - 0x80];
	}

	void _add_glyph(const BitmapGlyph &in_glyph) {
		const char32_t code = char32_t(_to_unicode(in_glyph.code));
		if (code > BITMAP_FONT_MAX_CODE_POINT) {
			PRINT_WARNING(vformat("Invalid BMFont character %x (should be at most %x).", uint32_t(code), BITMAP_FONT_MAX_CODE_POINT));
			return;
		}
		const real_t advance = in_glyph.advance < 0 ? in_glyph.uv_rect.size.x + 1 : in_glyph.advance;
		const int texture = packed ? in_glyph.page * 4 + _get_packed_channel(in_glyph.channel) : in_glyph.page;
		font.set_glyph_advance(0, base_size, code, Vector2(advance, 0));
		const int levels = outline > 0 ? 2 : 1;
		for (int level = 0; level < levels; level++) {
			const Vector2i size(base_size, level);
			font.set_glyph_offset(0, size, code, in_glyph.offset);
			font.set_glyph_size(0, size, code, in_glyph.uv_rect.size);
			font.set_glyph_uv_rect(0, size, code, in_glyph.uv_rect);
			font.set_glyph_texture_idx(0, size, code, texture);
		}
	}

	// False, with a warning, for a pair past the Unicode range.
	[[nodiscard]] bool _try_map_kerning(Vector2i &io_pair) const {
		io_pair.x = int(_to_unicode(io_pair.x));
		io_pair.y = int(_to_unicode(io_pair.y));
		if (io_pair.x < 0 || io_pair.x > BITMAP_FONT_MAX_CODE_POINT || io_pair.y < 0 || io_pair.y > BITMAP_FONT_MAX_CODE_POINT) {
			PRINT_WARNING(vformat("Invalid BMFont kerning pair %x, %x.", uint32_t(io_pair.x), uint32_t(io_pair.y)));
			return false;
		}
		return true;
	}

	[[nodiscard]] bool _are_all_channels(BitmapChannel in_content) const {
		return channels[0] == in_content && channels[1] == in_content && channels[2] == in_content && channels[3] == in_content;
	}

	[[nodiscard]] BitmapPageLayout _get_page_layout() const {
		if (packed) {
			if (channels[3] == BITMAP_CHANNEL_GLYPH) {
				return BitmapPageLayout::PACKED_8BIT;
			}
			return channels[3] == BITMAP_CHANNEL_GLYPH_AND_OUTLINE && outline > 0 ? BitmapPageLayout::PACKED_4BIT : BitmapPageLayout::UNSUPPORTED;
		}
		if (_are_all_channels(BITMAP_CHANNEL_GLYPH)) {
			return BitmapPageLayout::COLOR;
		}
		if (_are_all_channels(BITMAP_CHANNEL_GLYPH_AND_OUTLINE) && outline > 0) {
			return BitmapPageLayout::COLOR_AND_OUTLINE_4BIT;
		}
		if (glyph_channel >= 0 && outline_channel >= 0 && outline > 0) {
			return BitmapPageLayout::GRAY_AND_OUTLINE;
		}
		if (combined_channel >= 0 && outline > 0) {
			return BitmapPageLayout::GRAY_AND_OUTLINE_4BIT;
		}
		return glyph_channel >= 0 ? BitmapPageLayout::GRAY : BitmapPageLayout::UNSUPPORTED;
	}

	// Some tools write color fonts as four "one" channels. The color of such a page is meant to be solid white.
	[[nodiscard]] bool _is_white_color_page(const Ref<Image> &in_image) const {
		return !packed && channels[0] == BITMAP_CHANNEL_ONE && channels[1] == BITMAP_CHANNEL_ONE && channels[2] == BITMAP_CHANNEL_ONE && channels[3] == BITMAP_CHANNEL_GLYPH && in_image->get_format() == Image::FORMAT_RGBA8;
	}

	// Level 0 holds glyphs and level 1 their outlines.
	void _set_texture(int in_level, int in_index, const Ref<Image> &in_image) {
		font.set_texture_image(0, Vector2i(base_size, in_level), in_index, in_image);
	}

	// A packed page is four pages, one per channel.
	template <BitmapByteMap MAP>
	void _set_packed_textures(int in_level, int in_page, const Ref<Image> &in_image) {
		for (int channel = 0; channel < 4; channel++) {
			_set_texture(in_level, in_page * 4 + channel, _make_coverage_image<MAP>(in_image, channel));
		}
	}

	void _set_textures(BitmapPageLayout in_layout, int in_page, const Ref<Image> &in_image) {
		switch (in_layout) {
			case BitmapPageLayout::COLOR:
				outline = 0;
				_set_texture(0, in_page, in_image);
				break;
			case BitmapPageLayout::COLOR_AND_OUTLINE_4BIT:
				_set_texture(0, in_page, _make_color_image<_glyph_from_4bit>(in_image));
				_set_texture(1, in_page, _make_color_image<_outline_from_4bit>(in_image));
				break;
			case BitmapPageLayout::PACKED_8BIT:
				outline = 0;
				_set_packed_textures<_keep_byte>(0, in_page, in_image);
				break;
			case BitmapPageLayout::PACKED_4BIT:
				_set_packed_textures<_glyph_from_packed_4bit>(0, in_page, in_image);
				_set_packed_textures<_outline_from_packed_4bit>(1, in_page, in_image);
				break;
			case BitmapPageLayout::GRAY:
				outline = 0;
				_set_texture(0, in_page, _make_coverage_image<_keep_byte>(in_image, glyph_channel));
				break;
			case BitmapPageLayout::GRAY_AND_OUTLINE:
				_set_texture(0, in_page, _make_coverage_image<_keep_byte>(in_image, glyph_channel));
				_set_texture(1, in_page, _make_coverage_image<_keep_byte>(in_image, outline_channel));
				break;
			case BitmapPageLayout::GRAY_AND_OUTLINE_4BIT:
				_set_texture(0, in_page, _make_coverage_image<_glyph_from_4bit>(in_image, combined_channel));
				_set_texture(1, in_page, _make_coverage_image<_outline_from_4bit>(in_image, combined_channel));
				break;
			case BitmapPageLayout::UNSUPPORTED:
				break;
		}
	}

	Error _store_page(int in_page, const Ref<Image> &in_image) {
		const BitmapPageLayout layout = _get_page_layout();
		RETURN_VALUE_IF_MSG(layout == BitmapPageLayout::UNSUPPORTED, ERR_CANT_CREATE, "Unsupported BMFont texture format.");
		const bool takes_gray = layout == BitmapPageLayout::GRAY || layout == BitmapPageLayout::GRAY_AND_OUTLINE || layout == BitmapPageLayout::GRAY_AND_OUTLINE_4BIT;
		const Image::Format format = in_image->get_format();
		RETURN_VALUE_IF_MSG(format != Image::FORMAT_RGBA8 && !(takes_gray && format == Image::FORMAT_L8), ERR_FILE_CANT_READ, "Unsupported BMFont texture format.");
		_set_textures(layout, in_page, in_image);
		return OK;
	}

	// The image stays null without a rendering system, as there is nowhere to put a texture.
	Error _load_page_image(const String &in_name, Ref<Image> &out_image) {
		if (RenderingSystem::get_singleton() == nullptr) {
			return OK;
		}
		const String file = path.get_base_dir().path_join(in_name);
		out_image.instantiate();
		const Error error = ImageLoader::load_image(file, out_image);
		RETURN_VALUE_IF_MSG(error != OK, ERR_FILE_CANT_READ, vformat("Can't load font texture: %s.", file));
		if (image_files) {
			image_files->push_back(file);
		}
		return OK;
	}

	/* The binary form is a run of typed and sized blocks. */

	Error _read_info_block(FileAccess &in_file, uint32_t in_size) {
		RETURN_VALUE_IF_MSG(in_size < 15, ERR_CANT_CREATE, "Invalid BMFont info block size.");
		_set_base_size(Math::abs(int16_t(in_file.get_16())));
		const uint8_t flags = in_file.get_8();
		if (flags & (1 << 4)) {
			style.set_flag(TextSystem::FONT_BOLD);
		}
		if (flags & (1 << 5)) {
			style.set_flag(TextSystem::FONT_ITALIC);
		}
		unicode = flags & (1 << 6);
		const uint8_t charset_id = in_file.get_8();
		if (!unicode) {
			_set_charset_by_id(charset_id);
		}
		// Height stretch, antialiasing, padding and spacing have no use here.
		in_file.seek(in_file.get_position() + 9);
		outline = in_file.get_8();
		const Vector<uint8_t> name = in_file.get_buffer(int64_t(in_size - 14));
		font_name = String::utf8((const char *)name.ptr(), name.size());
		font.set_fixed_size(base_size);
		return OK;
	}

	Error _read_common_block(FileAccess &in_file, uint32_t in_size) {
		RETURN_VALUE_IF_MSG(in_size != 15, ERR_CANT_CREATE, "Invalid BMFont common block size.");
		height = in_file.get_16();
		ascent = in_file.get_16();
		// Texture scale and page count have no use here.
		in_file.seek(in_file.get_position() + 6);
		packed = in_file.get_8() & 0x01;
		channels[3] = in_file.get_8(); // The file stores alpha first.
		channels[0] = in_file.get_8();
		channels[1] = in_file.get_8();
		channels[2] = in_file.get_8();
		_find_channels();
		return OK;
	}

	// Page file names, each ended by a zero byte.
	Error _read_pages_block(FileAccess &in_file, uint32_t in_size) {
		const Vector<uint8_t> names = in_file.get_buffer(int64_t(in_size));
		int page = 0;
		int start = 0;
		for (int i = 0; i < names.size(); i++) {
			if (names[i] != 0) {
				continue;
			}
			Ref<Image> image;
			Error error = _load_page_image(String::utf8((const char *)names.ptr() + start, i - start), image);
			if (error == OK && image.is_valid()) {
				error = _store_page(page, image);
			}
			if (error != OK) {
				return error;
			}
			page++;
			start = i + 1;
		}
		return OK;
	}

	void _read_chars_block(FileAccess &in_file, int in_count) {
		for (int i = 0; i < in_count; i++) {
			BitmapGlyph glyph;
			glyph.code = in_file.get_32();
			glyph.uv_rect.position.x = int16_t(in_file.get_16());
			glyph.uv_rect.position.y = int16_t(in_file.get_16());
			glyph.uv_rect.size.x = int16_t(in_file.get_16());
			glyph.uv_rect.size.y = int16_t(in_file.get_16());
			glyph.offset.x = int16_t(in_file.get_16());
			glyph.offset.y = int16_t(in_file.get_16()) - ascent;
			glyph.advance = int16_t(in_file.get_16());
			glyph.page = in_file.get_8();
			glyph.channel = in_file.get_8();
			_add_glyph(glyph);
		}
	}

	void _read_kerning_block(FileAccess &in_file, int in_count) {
		for (int i = 0; i < in_count; i++) {
			Vector2i pair;
			pair.x = in_file.get_32();
			pair.y = in_file.get_32();
			const int16_t amount = in_file.get_16();
			if (_try_map_kerning(pair)) {
				font.set_kerning(0, base_size, pair, Vector2(amount, 0));
			}
		}
	}

	Error _read_block(FileAccess &in_file, uint8_t in_type, uint32_t in_size) {
		switch (in_type) {
			case 1:
				return _read_info_block(in_file, in_size);
			case 2:
				return _read_common_block(in_file, in_size);
			case 3:
				return _read_pages_block(in_file, in_size);
			case 4:
				_read_chars_block(in_file, in_size / 20);
				return OK;
			case 5:
				_read_kerning_block(in_file, in_size / 10);
				return OK;
			default:
				RETURN_VALUE_AFTER_ERROR_MSG(ERR_CANT_CREATE, "Invalid BMFont block type.");
		}
	}

	Error _read_binary(FileAccess &in_file) {
		uint8_t type = in_file.get_8();
		uint32_t size = in_file.get_32();
		while (!in_file.eof_reached()) {
			const uint64_t start = in_file.get_position();
			// A size taken from the file decides how much each block reads and allocates, so it must fit the file first.
			RETURN_VALUE_IF_MSG(start + size > in_file.get_length(), ERR_FILE_CORRUPT, "Invalid BMFont block size.");
			const Error error = _read_block(in_file, type, size);
			if (error != OK) {
				return error;
			}
			in_file.seek(start + size);
			type = in_file.get_8();
			size = in_file.get_32();
		}
		return OK;
	}

	/* The text form is one tag and its pairs per line. */

	void _read_info_line(const HashMap<String, String> &in_keys) {
		const String *size = in_keys.getptr("size");
		if (size) {
			_set_base_size(Math::abs(size->to_int()));
		}
		_read_bitmap_number(in_keys, "outline", outline);
		int bold = 0;
		int italic = 0;
		_read_bitmap_number(in_keys, "bold", bold);
		_read_bitmap_number(in_keys, "italic", italic);
		if (bold) {
			style.set_flag(TextSystem::FONT_BOLD);
		}
		if (italic) {
			style.set_flag(TextSystem::FONT_ITALIC);
		}
		const String *face = in_keys.getptr("face");
		if (face) {
			font_name = *face;
		}
		_read_bitmap_number(in_keys, "unicode", unicode);
		if (!unicode) {
			const String *name = in_keys.getptr("charset");
			if (name) {
				_set_charset_by_name(name->to_upper());
			} else {
				charset = BITMAP_CHARSET_ANSI;
			}
		}
		font.set_fixed_size(base_size);
	}

	void _read_common_line(const HashMap<String, String> &in_keys) {
		_read_bitmap_number(in_keys, "lineHeight", height);
		_read_bitmap_number(in_keys, "base", ascent);
		const String *packing = in_keys.getptr("packed");
		if (packing) {
			packed = packing->to_int() == 1;
		}
		_read_bitmap_number(in_keys, "redChnl", channels[0]);
		_read_bitmap_number(in_keys, "greenChnl", channels[1]);
		_read_bitmap_number(in_keys, "blueChnl", channels[2]);
		_read_bitmap_number(in_keys, "alphaChnl", channels[3]);
		_find_channels();
	}

	Error _read_page_line(const HashMap<String, String> &in_keys) {
		int page = 0;
		_read_bitmap_number(in_keys, "id", page);
		const String *name = in_keys.getptr("file");
		if (!name) {
			return OK;
		}
		Ref<Image> image;
		const Error error = _load_page_image(*name, image);
		if (error != OK || image.is_null()) {
			return error;
		}
		if (_is_white_color_page(image)) {
			outline = 0;
			_set_texture(0, page, image);
			return OK;
		}
		return _store_page(page, image);
	}

	void _read_char_line(const HashMap<String, String> &in_keys) {
		BitmapGlyph glyph;
		_read_bitmap_number(in_keys, "id", glyph.code);
		_read_bitmap_number(in_keys, "x", glyph.uv_rect.position.x);
		_read_bitmap_number(in_keys, "y", glyph.uv_rect.position.y);
		_read_bitmap_number(in_keys, "width", glyph.uv_rect.size.x);
		_read_bitmap_number(in_keys, "height", glyph.uv_rect.size.y);
		_read_bitmap_number(in_keys, "xoffset", glyph.offset.x);
		const String *y_offset = in_keys.getptr("yoffset");
		if (y_offset) {
			glyph.offset.y = y_offset->to_int() - ascent;
		}
		_read_bitmap_number(in_keys, "page", glyph.page);
		_read_bitmap_number(in_keys, "xadvance", glyph.advance);
		_read_bitmap_number(in_keys, "chnl", glyph.channel);
		_add_glyph(glyph);
	}

	void _read_kerning_line(const HashMap<String, String> &in_keys) {
		Vector2i pair;
		_read_bitmap_number(in_keys, "first", pair.x);
		_read_bitmap_number(in_keys, "second", pair.y);
		const String *amount = in_keys.getptr("amount");
		if (_try_map_kerning(pair) && amount) {
			font.set_kerning(0, base_size, pair, Vector2(amount->to_int(), 0));
		}
	}

	Error _read_line(const String &in_line) {
		const int space = in_line.find_char(' ');
		const String tag = in_line.substr(0, space);
		const HashMap<String, String> keys = _parse_bitmap_pairs(in_line, space + 1);
		if (tag == "info") {
			_read_info_line(keys);
		} else if (tag == "common") {
			_read_common_line(keys);
		} else if (tag == "page") {
			return _read_page_line(keys);
		} else if (tag == "char") {
			_read_char_line(keys);
		} else if (tag == "kerning") {
			_read_kerning_line(keys);
		}
		return OK;
	}

	Error _read_text(FileAccess &in_file) {
		do {
			const Error error = _read_line(in_file.get_line());
			if (error != OK) {
				return error;
			}
		} while (!in_file.eof_reached());
		return OK;
	}

	void _apply_metrics() {
		font.set_font_name(font_name);
		font.set_font_style(style);
		if (style & TextSystem::FONT_BOLD) {
			font.set_font_weight(700);
		}
		font.set_cache_ascent(0, base_size, ascent);
		font.set_cache_descent(0, base_size, height - ascent);
	}

public:
	BitmapFontLoader(FontFile &io_font, const String &in_path, List<String> *out_image_files) :
			font(io_font), path(in_path), image_files(out_image_files) {}

	Error load(FileAccess &in_file) {
		uint8_t magic[4] = {};
		in_file.get_buffer(magic, 4);
		Error error = OK;
		if (magic[0] == 'B' && magic[1] == 'M' && magic[2] == 'F') {
			RETURN_VALUE_IF_MSG(magic[3] != 3, ERR_CANT_CREATE, vformat("Version %d of BMFont is not supported (should be 3).", int(magic[3])));
			error = _read_binary(in_file);
		} else {
			in_file.seek(0);
			error = _read_text(in_file);
		}
		if (error == OK) {
			_apply_metrics();
		}
		return error;
	}
};

Error FontFile::load_bitmap_font(const String &in_path) {
	return _load_bitmap_font(in_path, nullptr);
}

Error FontFile::_load_bitmap_font(const String &in_path, List<String> *out_image_files) {
	reset_state();

	antialiasing = TextSystem::FONT_ANTIALIASING_NONE;
	mipmaps = false;
	disable_embedded_bitmaps = true;
	msdf = false;
	force_autohinter = false;
	modulate_color_glyphs = false;
	allow_system_fallback = true;
	hinting = TextSystem::HINTING_NONE;

	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(file.is_null(), ERR_CANT_CREATE, vformat("Cannot open font from file: %s.", in_path));
	return BitmapFontLoader(*this, in_path, out_image_files).load(*file.ptr());
}

Error FontFile::load_dynamic_font(const String &in_path) {
	reset_state();

	Vector<uint8_t> font_data = FileAccess::get_file_as_bytes(in_path);
	set_data(font_data);

	return OK;
}

void FontFile::set_data_ptr(const uint8_t *in_data_arg, size_t in_size_arg) {
	data.clear();
	data_ptr = in_data_arg;
	data_size = in_size_arg;

	for (int i = 0; i < cache.size(); i++) {
		if (cache[i].is_valid()) {
			TS->font_set_data_ptr(cache[i], data_ptr, data_size);
		}
	}
}

void FontFile::set_data(const PackedByteArray &in_data_arg) {
	data = in_data_arg;
	data_ptr = data.ptr();
	data_size = data.size();

	for (int i = 0; i < cache.size(); i++) {
		if (cache[i].is_valid()) {
			TS->font_set_data_ptr(cache[i], data_ptr, data_size);
		}
	}
}

PackedByteArray FontFile::get_data() const {
	if (unlikely((size_t)data.size() != data_size)) {
		data.resize(data_size);
		memcpy(data.ptrw(), data_ptr, data_size);
	}
	return data;
}

void FontFile::set_font_name(const String &in_name_arg) {
	RETURN_IF(!_ensure_rid(0));
	TS->font_set_name(cache[0], in_name_arg);
}

void FontFile::set_font_style_name(const String &in_name_arg) {
	RETURN_IF(!_ensure_rid(0));
	TS->font_set_style_name(cache[0], in_name_arg);
}

void FontFile::set_font_style(BitField<TextSystem::FontStyle> in_style) {
	RETURN_IF(!_ensure_rid(0));
	TS->font_set_style(cache[0], in_style);
}

void FontFile::set_font_weight(int in_weight) {
	RETURN_IF(!_ensure_rid(0));
	TS->font_set_weight(cache[0], in_weight);
}

void FontFile::set_font_stretch(int in_stretch) {
	RETURN_IF(!_ensure_rid(0));
	TS->font_set_stretch(cache[0], in_stretch);
}

void FontFile::set_antialiasing(TextSystem::FontAntialiasing in_antialiasing) {
	if (antialiasing != in_antialiasing) {
		antialiasing = in_antialiasing;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_antialiasing(cache[i], antialiasing);
		}
		emit_changed();
	}
}

TextSystem::FontAntialiasing FontFile::get_antialiasing() const {
	return antialiasing;
}

void FontFile::set_disable_embedded_bitmaps(bool in_disable_embedded_bitmaps) {
	if (disable_embedded_bitmaps != in_disable_embedded_bitmaps) {
		disable_embedded_bitmaps = in_disable_embedded_bitmaps;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_disable_embedded_bitmaps(cache[i], disable_embedded_bitmaps);
		}
		emit_changed();
	}
}

bool FontFile::get_disable_embedded_bitmaps() const {
	return disable_embedded_bitmaps;
}

void FontFile::set_generate_mipmaps(bool in_generate_mipmaps) {
	if (mipmaps != in_generate_mipmaps) {
		mipmaps = in_generate_mipmaps;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_generate_mipmaps(cache[i], mipmaps);
		}
		emit_changed();
	}
}

bool FontFile::get_generate_mipmaps() const {
	return mipmaps;
}

void FontFile::set_multichannel_signed_distance_field(bool in_msdf) {
	if (msdf != in_msdf) {
		msdf = in_msdf;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_multichannel_signed_distance_field(cache[i], msdf);
		}
		emit_changed();
	}
}

bool FontFile::is_multichannel_signed_distance_field() const {
	return msdf;
}

void FontFile::set_msdf_pixel_range(int in_msdf_pixel_range) {
	if (msdf_pixel_range != in_msdf_pixel_range) {
		msdf_pixel_range = in_msdf_pixel_range;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_msdf_pixel_range(cache[i], msdf_pixel_range);
		}
		emit_changed();
	}
}

int FontFile::get_msdf_pixel_range() const {
	return msdf_pixel_range;
}

void FontFile::set_msdf_size(int in_msdf_size) {
	if (msdf_size != in_msdf_size) {
		msdf_size = in_msdf_size;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_msdf_size(cache[i], msdf_size);
		}
		emit_changed();
	}
}

int FontFile::get_msdf_size() const {
	return msdf_size;
}

void FontFile::set_fixed_size(int in_fixed_size) {
	if (fixed_size != in_fixed_size) {
		fixed_size = in_fixed_size;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_fixed_size(cache[i], fixed_size);
		}
		emit_changed();
	}
}

int FontFile::get_fixed_size() const {
	return fixed_size;
}

void FontFile::set_fixed_size_scale_mode(TextSystem::FixedSizeScaleMode in_fixed_size_scale_mode) {
	if (fixed_size_scale_mode != in_fixed_size_scale_mode) {
		fixed_size_scale_mode = in_fixed_size_scale_mode;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_fixed_size_scale_mode(cache[i], fixed_size_scale_mode);
		}
		emit_changed();
	}
}

TextSystem::FixedSizeScaleMode FontFile::get_fixed_size_scale_mode() const {
	return fixed_size_scale_mode;
}

void FontFile::set_allow_system_fallback(bool in_allow_system_fallback) {
	if (allow_system_fallback != in_allow_system_fallback) {
		allow_system_fallback = in_allow_system_fallback;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_allow_system_fallback(cache[i], allow_system_fallback);
		}
		emit_changed();
	}
}

bool FontFile::is_allow_system_fallback() const {
	return allow_system_fallback;
}

void FontFile::set_force_autohinter(bool in_force_autohinter) {
	if (force_autohinter != in_force_autohinter) {
		force_autohinter = in_force_autohinter;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_force_autohinter(cache[i], force_autohinter);
		}
		emit_changed();
	}
}

bool FontFile::is_force_autohinter() const {
	return force_autohinter;
}

void FontFile::set_modulate_color_glyphs(bool in_modulate) {
	if (modulate_color_glyphs != in_modulate) {
		modulate_color_glyphs = in_modulate;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_modulate_color_glyphs(cache[i], modulate_color_glyphs);
		}
		emit_changed();
	}
}

bool FontFile::is_modulate_color_glyphs() const {
	return modulate_color_glyphs;
}

void FontFile::set_hinting(TextSystem::Hinting in_hinting) {
	if (hinting != in_hinting) {
		hinting = in_hinting;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_hinting(cache[i], hinting);
		}
		emit_changed();
	}
}

TextSystem::Hinting FontFile::get_hinting() const {
	return hinting;
}

void FontFile::set_subpixel_positioning(TextSystem::SubpixelPositioning in_subpixel) {
	if (subpixel_positioning != in_subpixel) {
		subpixel_positioning = in_subpixel;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_subpixel_positioning(cache[i], subpixel_positioning);
		}
		emit_changed();
	}
}

TextSystem::SubpixelPositioning FontFile::get_subpixel_positioning() const {
	return subpixel_positioning;
}

void FontFile::set_keep_rounding_remainders(bool in_keep_rounding_remainders) {
	if (keep_rounding_remainders != in_keep_rounding_remainders) {
		keep_rounding_remainders = in_keep_rounding_remainders;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_keep_rounding_remainders(cache[i], keep_rounding_remainders);
		}
		emit_changed();
	}
}

bool FontFile::get_keep_rounding_remainders() const {
	return keep_rounding_remainders;
}

void FontFile::set_oversampling(real_t in_oversampling) {
	if (oversampling_override != in_oversampling) {
		oversampling_override = in_oversampling;
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_set_oversampling(cache[i], oversampling_override);
		}
		emit_changed();
	}
}

real_t FontFile::get_oversampling() const {
	return oversampling_override;
}

/* A cache entry draws its own glyphs, or links to one with the same glyphs and lays them out differently. */

struct FontVariationRequest {
	const Dictionary &coordinates;
	const Vector<Color> &custom_colors;
	int face_index = 0;
	float strength = 0;
	Transform2D transform;
	int64_t palette_index = 0;
	int spacing[TextSystem::SPACING_MAX] = {};
	float baseline_offset = 0;
};

// The value an axis takes. A tag can be keyed by its number or by its name, and the name wins.
static real_t _get_axis_value(const Dictionary &in_coordinates, const Variant &in_tag, const Vector3 &in_axis) {
	real_t value = in_axis.z;
	if (in_coordinates.has(in_tag)) {
		const real_t asked = in_coordinates[in_tag];
		value = CLAMP(asked, in_axis.x, in_axis.y);
	}
	const Variant name = TS->tag_to_name(in_tag);
	if (in_coordinates.has(name)) {
		const real_t asked = in_coordinates[name];
		value = CLAMP(asked, in_axis.x, in_axis.y);
	}
	return value;
}

static bool _has_same_glyphs(const RID &in_font, const FontVariationRequest &in_request, const Dictionary &in_axes) {
	if (TS->font_get_face_index(in_font) != in_request.face_index || TS->font_get_embolden(in_font) != in_request.strength) {
		return false;
	}
	if (TS->font_get_transform(in_font) != in_request.transform || TS->font_get_used_palette(in_font) != in_request.palette_index || TS->font_get_palette_custom_colors(in_font) != in_request.custom_colors) {
		return false;
	}
	const Dictionary stored = TS->font_get_variation_coordinates(in_font);
	for (const Variant *tag = in_axes.next(nullptr); tag; tag = in_axes.next(tag)) {
		const Vector3 axis = in_axes[*tag];
		if (_get_axis_value(stored, *tag, axis) != _get_axis_value(in_request.coordinates, *tag, axis)) {
			return false;
		}
	}
	return true;
}

static bool _has_same_layout(const RID &in_font, const FontVariationRequest &in_request) {
	for (int i = 0; i < TextSystem::SPACING_MAX; i++) {
		if (TS->font_get_spacing(in_font, TextSystem::SpacingType(i)) != in_request.spacing[i]) {
			return false;
		}
	}
	return TS->font_get_baseline_offset(in_font) == in_request.baseline_offset;
}

static void _set_variation_glyphs(const RID &in_font, const FontVariationRequest &in_request) {
	TS->font_set_variation_coordinates(in_font, in_request.coordinates);
	TS->font_set_face_index(in_font, in_request.face_index);
	TS->font_set_embolden(in_font, in_request.strength);
	TS->font_set_transform(in_font, in_request.transform);
}

static void _set_variation_layout(const RID &in_font, const FontVariationRequest &in_request) {
	for (int i = 0; i < TextSystem::SPACING_MAX; i++) {
		TS->font_set_spacing(in_font, TextSystem::SpacingType(i), in_request.spacing[i]);
	}
	TS->font_set_baseline_offset(in_font, in_request.baseline_offset);
	TS->font_set_used_palette(in_font, in_request.palette_index);
	TS->font_set_palette_custom_colors(in_font, in_request.custom_colors);
}

RID FontFile::find_variation(const Dictionary &in_variation_coordinates, int in_face_index, float in_strength, Transform2D in_transform, int in_spacing_top, int in_spacing_bottom, int in_spacing_space, int in_spacing_glyph, float in_baseline_offset, int64_t in_palette_index, const Vector<Color> &in_custom_colors) const {
	FontVariationRequest request = { in_variation_coordinates, in_custom_colors, in_face_index, in_strength, in_transform, in_palette_index, {}, in_baseline_offset };
	request.spacing[TextSystem::SPACING_TOP] = in_spacing_top;
	request.spacing[TextSystem::SPACING_BOTTOM] = in_spacing_bottom;
	request.spacing[TextSystem::SPACING_SPACE] = in_spacing_space;
	request.spacing[TextSystem::SPACING_GLYPH] = in_spacing_glyph;

	// Asking for the axes makes the first cache entry, so it comes before the search.
	const Dictionary axes = get_supported_variation_list();
	int linked_from = -1;
	for (int i = 0; i < cache.size(); i++) {
		if (!cache[i].is_valid() || !_has_same_glyphs(cache[i], request, axes)) {
			continue;
		}
		if (_has_same_layout(cache[i], request)) {
			return cache[i];
		}
		linked_from = i;
	}

	const int index = cache.size();
	RETURN_VALUE_IF(!_ensure_rid(index, linked_from), RID());
	if (linked_from < 0) {
		_set_variation_glyphs(cache[index], request);
	}
	_set_variation_layout(cache[index], request);
	return cache[index];
}

RID FontFile::_get_rid() const {
	RETURN_VALUE_IF(!_ensure_rid(0), RID());
	return cache[0];
}

int FontFile::get_cache_count() const {
	return cache.size();
}

void FontFile::clear_cache() {
	_clear_cache();
	cache.clear();
	emit_changed();
}

void FontFile::remove_cache(int in_cache_index) {
	RETURN_IF_BAD_INDEX(in_cache_index, cache.size());
	if (cache[in_cache_index].is_valid()) {
		TS->free_rid(cache.write[in_cache_index]);
	}
	cache.remove_at(in_cache_index);
	emit_changed();
}

TypedArray<Vector2i> FontFile::get_size_cache_list(int in_cache_index) const {
	RETURN_VALUE_IF(in_cache_index < 0, Array());
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), Array());
	return TS->font_get_size_cache_list(cache[in_cache_index]);
}

void FontFile::clear_size_cache(int in_cache_index) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_clear_size_cache(cache[in_cache_index]);
}

void FontFile::remove_size_cache(int in_cache_index, const Vector2i &in_size_arg) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_remove_size_cache(cache[in_cache_index], in_size_arg);
}

void FontFile::set_variation_coordinates(int in_cache_index, const Dictionary &in_variation_coordinates) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_variation_coordinates(cache[in_cache_index], in_variation_coordinates);
}

Dictionary FontFile::get_variation_coordinates(int in_cache_index) const {
	RETURN_VALUE_IF(in_cache_index < 0, Dictionary());
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), Dictionary());
	return TS->font_get_variation_coordinates(cache[in_cache_index]);
}

void FontFile::set_embolden(int in_cache_index, float in_strength) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_embolden(cache[in_cache_index], in_strength);
}

float FontFile::get_embolden(int in_cache_index) const {
	RETURN_VALUE_IF(in_cache_index < 0, 0.f);
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), 0.f);
	return TS->font_get_embolden(cache[in_cache_index]);
}

void FontFile::set_transform(int in_cache_index, Transform2D in_transform) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_transform(cache[in_cache_index], in_transform);
}

Transform2D FontFile::get_transform(int in_cache_index) const {
	RETURN_VALUE_IF(in_cache_index < 0, Transform2D());
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), Transform2D());
	return TS->font_get_transform(cache[in_cache_index]);
}

void FontFile::set_extra_spacing(int in_cache_index, TextSystem::SpacingType in_spacing, int64_t in_value) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_spacing(cache[in_cache_index], in_spacing, in_value);
}

int64_t FontFile::get_extra_spacing(int in_cache_index, TextSystem::SpacingType in_spacing) const {
	RETURN_VALUE_IF(in_cache_index < 0, 0);
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), 0);
	return TS->font_get_spacing(cache[in_cache_index], in_spacing);
}

float FontFile::get_extra_baseline_offset(int in_cache_index) const {
	RETURN_VALUE_IF(in_cache_index < 0, 0);
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), 0);
	return TS->font_get_baseline_offset(cache[in_cache_index]);
}

void FontFile::set_extra_baseline_offset(int in_cache_index, float in_baseline_offset) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_baseline_offset(cache[in_cache_index], in_baseline_offset);
}

void FontFile::set_face_index(int in_cache_index, int64_t in_index) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(in_index < 0);
	RETURN_IF(in_index >= 0x7FFF);

	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_face_index(cache[in_cache_index], in_index);
}

int64_t FontFile::get_face_index(int in_cache_index) const {
	RETURN_VALUE_IF(in_cache_index < 0, 0);
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), 0);
	return TS->font_get_face_index(cache[in_cache_index]);
}

void FontFile::set_cache_ascent(int in_cache_index, int in_size_arg, real_t in_ascent) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_ascent(cache[in_cache_index], in_size_arg, in_ascent);
}

real_t FontFile::get_cache_ascent(int in_cache_index, int in_size_arg) const {
	RETURN_VALUE_IF(in_cache_index < 0, 0.f);
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), 0.f);
	return TS->font_get_ascent(cache[in_cache_index], in_size_arg);
}

void FontFile::set_cache_descent(int in_cache_index, int in_size_arg, real_t in_descent) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_descent(cache[in_cache_index], in_size_arg, in_descent);
}

real_t FontFile::get_cache_descent(int in_cache_index, int in_size_arg) const {
	RETURN_VALUE_IF(in_cache_index < 0, 0.f);
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), 0.f);
	return TS->font_get_descent(cache[in_cache_index], in_size_arg);
}

void FontFile::set_cache_underline_position(int in_cache_index, int in_size_arg, real_t in_underline_position) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_underline_position(cache[in_cache_index], in_size_arg, in_underline_position);
}

real_t FontFile::get_cache_underline_position(int in_cache_index, int in_size_arg) const {
	RETURN_VALUE_IF(in_cache_index < 0, 0.f);
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), 0.f);
	return TS->font_get_underline_position(cache[in_cache_index], in_size_arg);
}

void FontFile::set_cache_underline_thickness(int in_cache_index, int in_size_arg, real_t in_underline_thickness) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_underline_thickness(cache[in_cache_index], in_size_arg, in_underline_thickness);
}

real_t FontFile::get_cache_underline_thickness(int in_cache_index, int in_size_arg) const {
	RETURN_VALUE_IF(in_cache_index < 0, 0.f);
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), 0.f);
	return TS->font_get_underline_thickness(cache[in_cache_index], in_size_arg);
}

void FontFile::set_cache_scale(int in_cache_index, int in_size_arg, real_t in_scale) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_scale(cache[in_cache_index], in_size_arg, in_scale);
}

real_t FontFile::get_cache_scale(int in_cache_index, int in_size_arg) const {
	RETURN_VALUE_IF(in_cache_index < 0, 0.f);
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), 0.f);
	return TS->font_get_scale(cache[in_cache_index], in_size_arg);
}

int FontFile::get_texture_count(int in_cache_index, const Vector2i &in_size_arg) const {
	RETURN_VALUE_IF(in_cache_index < 0, 0);
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), 0);
	return TS->font_get_texture_count(cache[in_cache_index], in_size_arg);
}

void FontFile::clear_textures(int in_cache_index, const Vector2i &in_size_arg) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_clear_textures(cache[in_cache_index], in_size_arg);
}

void FontFile::remove_texture(int in_cache_index, const Vector2i &in_size_arg, int in_texture_index) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_remove_texture(cache[in_cache_index], in_size_arg, in_texture_index);
}

void FontFile::set_texture_image(int in_cache_index, const Vector2i &in_size_arg, int in_texture_index, const Ref<Image> &in_image_arg) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_texture_image(cache[in_cache_index], in_size_arg, in_texture_index, in_image_arg);
}

Ref<Image> FontFile::get_texture_image(int in_cache_index, const Vector2i &in_size_arg, int in_texture_index) const {
	RETURN_VALUE_IF(in_cache_index < 0, Ref<Image>());
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), Ref<Image>());
	return TS->font_get_texture_image(cache[in_cache_index], in_size_arg, in_texture_index);
}

void FontFile::set_texture_offsets(int in_cache_index, const Vector2i &in_size_arg, int in_texture_index, const PackedInt32Array &in_offset_arg) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_texture_offsets(cache[in_cache_index], in_size_arg, in_texture_index, in_offset_arg);
}

PackedInt32Array FontFile::get_texture_offsets(int in_cache_index, const Vector2i &in_size_arg, int in_texture_index) const {
	RETURN_VALUE_IF(in_cache_index < 0, PackedInt32Array());
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), PackedInt32Array());
	return TS->font_get_texture_offsets(cache[in_cache_index], in_size_arg, in_texture_index);
}

PackedInt32Array FontFile::get_glyph_list(int in_cache_index, const Vector2i &in_size_arg) const {
	RETURN_VALUE_IF(in_cache_index < 0, PackedInt32Array());
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), PackedInt32Array());
	return TS->font_get_glyph_list(cache[in_cache_index], in_size_arg);
}

void FontFile::clear_glyphs(int in_cache_index, const Vector2i &in_size_arg) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_clear_glyphs(cache[in_cache_index], in_size_arg);
}

void FontFile::remove_glyph(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_remove_glyph(cache[in_cache_index], in_size_arg, in_glyph);
}

void FontFile::set_glyph_advance(int in_cache_index, int in_size_arg, int32_t in_glyph, const Vector2 &in_advance) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_glyph_advance(cache[in_cache_index], in_size_arg, in_glyph, in_advance);
}

Vector2 FontFile::get_glyph_advance(int in_cache_index, int in_size_arg, int32_t in_glyph) const {
	RETURN_VALUE_IF(in_cache_index < 0, Vector2());
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), Vector2());
	return TS->font_get_glyph_advance(cache[in_cache_index], in_size_arg, in_glyph);
}

void FontFile::set_glyph_offset(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph, const Vector2 &in_offset_arg) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_glyph_offset(cache[in_cache_index], in_size_arg, in_glyph, in_offset_arg);
}

Vector2 FontFile::get_glyph_offset(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph) const {
	RETURN_VALUE_IF(in_cache_index < 0, Vector2());
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), Vector2());
	return TS->font_get_glyph_offset(cache[in_cache_index], in_size_arg, in_glyph);
}

void FontFile::set_glyph_size(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph, const Vector2 &in_gl_size) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_glyph_size(cache[in_cache_index], in_size_arg, in_glyph, in_gl_size);
}

Vector2 FontFile::get_glyph_size(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph) const {
	RETURN_VALUE_IF(in_cache_index < 0, Vector2());
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), Vector2());
	return TS->font_get_glyph_size(cache[in_cache_index], in_size_arg, in_glyph);
}

void FontFile::set_glyph_uv_rect(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph, const Rect2 &in_uv_rect) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_glyph_uv_rect(cache[in_cache_index], in_size_arg, in_glyph, in_uv_rect);
}

Rect2 FontFile::get_glyph_uv_rect(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph) const {
	RETURN_VALUE_IF(in_cache_index < 0, Rect2());
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), Rect2());
	return TS->font_get_glyph_uv_rect(cache[in_cache_index], in_size_arg, in_glyph);
}

void FontFile::set_glyph_texture_idx(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph, int in_texture_idx) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_glyph_texture_idx(cache[in_cache_index], in_size_arg, in_glyph, in_texture_idx);
}

int FontFile::get_glyph_texture_idx(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph) const {
	RETURN_VALUE_IF(in_cache_index < 0, 0);
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), 0);
	return TS->font_get_glyph_texture_idx(cache[in_cache_index], in_size_arg, in_glyph);
}

TypedArray<Vector2i> FontFile::get_kerning_list(int in_cache_index, int in_size_arg) const {
	RETURN_VALUE_IF(in_cache_index < 0, Array());
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), Array());
	return TS->font_get_kerning_list(cache[in_cache_index], in_size_arg);
}

void FontFile::clear_kerning_map(int in_cache_index, int in_size_arg) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_clear_kerning_map(cache[in_cache_index], in_size_arg);
}

void FontFile::remove_kerning(int in_cache_index, int in_size_arg, const Vector2i &in_glyph_pair) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_remove_kerning(cache[in_cache_index], in_size_arg, in_glyph_pair);
}

void FontFile::set_kerning(int in_cache_index, int in_size_arg, const Vector2i &in_glyph_pair, const Vector2 &in_kerning) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_set_kerning(cache[in_cache_index], in_size_arg, in_glyph_pair, in_kerning);
}

Vector2 FontFile::get_kerning(int in_cache_index, int in_size_arg, const Vector2i &in_glyph_pair) const {
	RETURN_VALUE_IF(in_cache_index < 0, Vector2());
	RETURN_VALUE_IF(!_ensure_rid(in_cache_index), Vector2());
	return TS->font_get_kerning(cache[in_cache_index], in_size_arg, in_glyph_pair);
}

void FontFile::render_range(int in_cache_index, const Vector2i &in_size_arg, char32_t in_start, char32_t in_end_arg) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_render_range(cache[in_cache_index], in_size_arg, in_start, in_end_arg);
}

void FontFile::render_glyph(int in_cache_index, const Vector2i &in_size_arg, int32_t in_index) {
	RETURN_IF(in_cache_index < 0);
	RETURN_IF(!_ensure_rid(in_cache_index));
	TS->font_render_glyph(cache[in_cache_index], in_size_arg, in_index);
}

void FontFile::set_language_support_override(const String &in_language, bool in_supported) {
	language_support_overrides[in_language] = in_supported;
	for (int i = 0; i < cache.size(); i++) {
		CONTINUE_IF(!_ensure_rid(i));
		TS->font_set_language_support_override(cache[i], in_language, in_supported);
	}
}

bool FontFile::get_language_support_override(const String &in_language) const {
	if (language_support_overrides.has(in_language)) {
		return language_support_overrides[in_language];
	} else {
		return false;
	}
}

void FontFile::remove_language_support_override(const String &in_language) {
	if (language_support_overrides.has(in_language)) {
		language_support_overrides.erase(in_language);
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_remove_language_support_override(cache[i], in_language);
		}
	}
}

Vector<String> FontFile::get_language_support_overrides() const {
	PackedStringArray out;
	for (const KeyValue<String, bool> &E : language_support_overrides) {
		out.push_back(E.key);
	}
	return out;
}

void FontFile::set_script_support_override(const String &in_script, bool in_supported) {
	script_support_overrides[in_script] = in_supported;
	for (int i = 0; i < cache.size(); i++) {
		CONTINUE_IF(!_ensure_rid(i));
		TS->font_set_script_support_override(cache[i], in_script, in_supported);
	}
}

bool FontFile::get_script_support_override(const String &in_script) const {
	if (script_support_overrides.has(in_script)) {
		return script_support_overrides[in_script];
	} else {
		return false;
	}
}

void FontFile::remove_script_support_override(const String &in_script) {
	if (script_support_overrides.has(in_script)) {
		script_support_overrides.erase(in_script);
		for (int i = 0; i < cache.size(); i++) {
			CONTINUE_IF(!_ensure_rid(i));
			TS->font_remove_script_support_override(cache[i], in_script);
		}
	}
}

Vector<String> FontFile::get_script_support_overrides() const {
	PackedStringArray out;
	for (const KeyValue<String, bool> &E : script_support_overrides) {
		out.push_back(E.key);
	}
	return out;
}

void FontFile::set_opentype_feature_overrides(const Dictionary &in_overrides) {
	feature_overrides = in_overrides;
	for (int i = 0; i < cache.size(); i++) {
		CONTINUE_IF(!_ensure_rid(i));
		TS->font_set_opentype_feature_overrides(cache[i], in_overrides);
	}
}

Dictionary FontFile::get_opentype_feature_overrides() const {
	return feature_overrides;
}

int32_t FontFile::get_glyph_index(int in_size_arg, char32_t in_char, char32_t in_variation_selector) const {
	RETURN_VALUE_IF(!_ensure_rid(0), 0);
	return TS->font_get_glyph_index(cache[0], in_size_arg, in_char, in_variation_selector);
}

char32_t FontFile::get_char_from_glyph_index(int in_size_arg, int32_t in_glyph_index) const {
	RETURN_VALUE_IF(!_ensure_rid(0), 0);
	return TS->font_get_char_from_glyph_index(cache[0], in_size_arg, in_glyph_index);
}

FontFile::FontFile() {
}

FontFile::~FontFile() {
	_clear_cache();
}

/*************************************************************************/
/*  FontVariation                                                        */
/*************************************************************************/

/* Fonts built on other fonts drop their RIDs when one of those changes. */

// Edits to in_font invalidate the RIDs that in_user cached.
template <typename T>
static void _watch_font(Font *in_user, const Ref<T> &in_font) {
	if (in_font.is_valid()) {
		in_font->connect_changed(member_callable(in_user, &Font::_invalidate_rids), Object::CONNECT_REFERENCE_COUNTED);
	}
}

// Stops watching io_font and lets go of it.
template <typename T>
static void _release_font(Font *in_user, Ref<T> &io_font) {
	if (io_font.is_valid()) {
		io_font->disconnect_changed(member_callable(in_user, &Font::_invalidate_rids));
		io_font.unref();
	}
}

// The "font" item of the first theme that has one for in_user's class. A font that leads back to in_user is passed over.
static Ref<Font> _find_theme_font(const Font &in_user, const Vector<Ref<Theme>> &in_themes) {
	const StringName item = "font";
	Vector<StringName> types;
	ThemeDB::get_singleton()->get_native_type_dependencies(in_user.get_class_name(), types);
	for (const Ref<Theme> &theme : in_themes) {
		if (theme.is_null()) {
			continue;
		}
		for (const StringName &type : types) {
			if (!theme->has_font(item, type)) {
				continue;
			}
			const Ref<Font> font = theme->get_font(item, type);
			if (!in_user._is_base_cyclic(font, 0)) {
				return font;
			}
		}
	}
	const Ref<Font> fallback = ThemeDB::get_singleton()->get_default_theme_context()->get_fallback_theme()->get_font(item, StringName());
	return in_user._is_base_cyclic(fallback, 0) ? Ref<Font>() : fallback;
}

void FontVariation::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_base_font", "font"), &FontVariation::set_base_font);
	ClassRegistry::bind_method(D_METHOD("get_base_font"), &FontVariation::get_base_font);

	ClassRegistry::bind_method(D_METHOD("set_variation_opentype", "coords"), &FontVariation::set_variation_opentype);
	ClassRegistry::bind_method(D_METHOD("get_variation_opentype"), &FontVariation::get_variation_opentype);

	ClassRegistry::bind_method(D_METHOD("set_variation_embolden", "strength"), &FontVariation::set_variation_embolden);
	ClassRegistry::bind_method(D_METHOD("get_variation_embolden"), &FontVariation::get_variation_embolden);

	ClassRegistry::bind_method(D_METHOD("set_variation_face_index", "face_index"), &FontVariation::set_variation_face_index);
	ClassRegistry::bind_method(D_METHOD("get_variation_face_index"), &FontVariation::get_variation_face_index);

	ClassRegistry::bind_method(D_METHOD("set_variation_transform", "transform"), &FontVariation::set_variation_transform);
	ClassRegistry::bind_method(D_METHOD("get_variation_transform"), &FontVariation::get_variation_transform);

	ClassRegistry::bind_method(D_METHOD("set_opentype_features", "features"), &FontVariation::set_opentype_features);

	ClassRegistry::bind_method(D_METHOD("set_spacing", "spacing", "value"), &FontVariation::set_spacing);

	ClassRegistry::bind_method(D_METHOD("set_baseline_offset", "baseline_offset"), &FontVariation::set_baseline_offset);
	ClassRegistry::bind_method(D_METHOD("get_baseline_offset"), &FontVariation::get_baseline_offset);

	ClassRegistry::bind_method(D_METHOD("get_palette_index"), &FontVariation::get_palette_index);
	ClassRegistry::bind_method(D_METHOD("set_palette_index", "palette_index"), &FontVariation::set_palette_index);

	ClassRegistry::bind_method(D_METHOD("get_palette_custom_colors"), &FontVariation::get_palette_custom_colors);
	ClassRegistry::bind_method(D_METHOD("set_palette_custom_colors", "colors"), &FontVariation::set_palette_custom_colors);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "base_font", PROPERTY_HINT_RESOURCE_TYPE, Font::get_static_class_name()), "set_base_font", "get_base_font");

	ADD_GROUP("Variation", "variation_");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "variation_opentype"), "set_variation_opentype", "get_variation_opentype");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "variation_face_index", PROPERTY_HINT_RANGE, "0,32767,1"), "set_variation_face_index", "get_variation_face_index");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "variation_embolden", PROPERTY_HINT_RANGE, "-2,2,0.01"), "set_variation_embolden", "get_variation_embolden");
	ADD_PROPERTY(PropertyInfo(Variant::TRANSFORM2D, "variation_transform", PROPERTY_HINT_NONE, "suffix:px"), "set_variation_transform", "get_variation_transform");

	ADD_GROUP("OpenType Features", "opentype_");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "opentype_features"), "set_opentype_features", "get_opentype_features");

	ADD_GROUP("Extra Spacing", "spacing_");
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "spacing_glyph", PROPERTY_HINT_NONE, "suffix:px"), "set_spacing", "get_spacing", TextSystem::SPACING_GLYPH);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "spacing_space", PROPERTY_HINT_NONE, "suffix:px"), "set_spacing", "get_spacing", TextSystem::SPACING_SPACE);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "spacing_top", PROPERTY_HINT_NONE, "suffix:px"), "set_spacing", "get_spacing", TextSystem::SPACING_TOP);
	ADD_PROPERTYI(PropertyInfo(Variant::INT, "spacing_bottom", PROPERTY_HINT_NONE, "suffix:px"), "set_spacing", "get_spacing", TextSystem::SPACING_BOTTOM);

	ADD_GROUP("Baseline", "baseline_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "baseline_offset", PROPERTY_HINT_RANGE, "-2,2,0.005"), "set_baseline_offset", "get_baseline_offset");

	ADD_GROUP("Palette", "palette_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "palette_index", PROPERTY_HINT_NONE, ""), "set_palette_index", "get_palette_index");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_COLOR_ARRAY, "palette_custom_colors", PROPERTY_HINT_NONE, ""), "set_palette_custom_colors", "get_palette_custom_colors");
}

void FontVariation::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "palette_custom_colors") {
		const Ref<Font> font = _get_base_font_or_default();
		if (font.is_null() || font->get_palette_count() == 0 || font->get_palette_colors(0).is_empty()) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (in_property.name == "palette_index") {
		_validate_palette_index(in_property);
	}
}

// The palette is picked by name from the ones the base font has.
void FontVariation::_validate_palette_index(PropertyInfo &io_property) const {
	const Ref<Font> font = _get_base_font_or_default();
	io_property.hint_string = String();
	if (font.is_null()) {
		io_property.hint = PROPERTY_HINT_NONE;
		io_property.usage = PROPERTY_USAGE_NO_EDITOR;
		return;
	}
	io_property.hint = PROPERTY_HINT_ENUM;
	const int64_t count = font->get_palette_count();
	if (count == 0) {
		io_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
	for (int64_t i = 0; i < count; i++) {
		if (!io_property.hint_string.is_empty()) {
			io_property.hint_string += ",";
		}
		io_property.hint_string += font->get_palette_name(i);
	}
}

void FontVariation::_update_rids() const {
	Ref<Font> f = _get_base_font_or_default();

	rids.clear();
	if (fallbacks.is_empty() && f.is_valid()) {
		RID rid = _get_rid();
		if (rid.is_valid()) {
			rids.push_back(rid);
		}

		const TypedArray<Font> &base_fallbacks = f->get_fallbacks();
		for (int i = 0; i < base_fallbacks.size(); i++) {
			Ref<Font> fb_font = base_fallbacks[i];
			_update_rids_fb(fb_font.ptr(), 0);
		}
	} else {
		_update_rids_fb(this, 0);
	}
	dirty_rids = false;
}

void FontVariation::reset_state() {
	_release_font(this, base_font);
	_release_font(this, theme_font);

	variation = Variation();
	opentype_features = Dictionary();

	for (int i = 0; i < TextSystem::SPACING_MAX; i++) {
		extra_spacing[i] = 0;
	}
	baseline_offset = 0.0;
	palette_index = 0;
	custom_colors.clear();

	Font::reset_state();
}

void FontVariation::set_base_font(const Ref<Font> &in_font) {
	RETURN_IF_MSG(_is_base_cyclic(in_font, 0), "Cyclic font base.");
	if (base_font != in_font) {
		_release_font(this, base_font);
		base_font = in_font;
		_watch_font(this, base_font);
		_invalidate_rids();
		notify_property_list_changed();
	}
}

Ref<Font> FontVariation::get_base_font() const {
	return base_font;
}

Ref<Font> FontVariation::_get_base_font_or_default() const {
	Font *self = static_cast<Font *>(const_cast<FontVariation *>(this));
	_release_font(self, theme_font);
	if (base_font.is_valid()) {
		return base_font;
	}
	Vector<Ref<Theme>> themes = ThemeDB::get_singleton()->get_default_theme_context()->get_themes();
	if (Engine::get_singleton()->is_editor_hint()) {
		themes.insert(0, ThemeDB::get_singleton()->get_project_theme());
	}
	theme_font = _find_theme_font(*this, themes);
	_watch_font(self, theme_font);
	return theme_font;
}

void FontVariation::set_variation_opentype(const Dictionary &in_coords) {
	if (!variation.opentype.recursive_equal(in_coords, 1)) {
		variation.opentype = in_coords.duplicate();
		_invalidate_rids();
	}
}

Dictionary FontVariation::get_variation_opentype() const {
	return variation.opentype.duplicate();
}

void FontVariation::set_variation_embolden(float in_strength) {
	if (variation.embolden != in_strength) {
		variation.embolden = in_strength;
		_invalidate_rids();
	}
}

float FontVariation::get_variation_embolden() const {
	return variation.embolden;
}

void FontVariation::set_variation_transform(Transform2D in_transform) {
	if (variation.transform != in_transform) {
		variation.transform = in_transform;
		_invalidate_rids();
	}
}

Transform2D FontVariation::get_variation_transform() const {
	return variation.transform;
}

void FontVariation::set_variation_face_index(int in_face_index) {
	if (variation.face_index != in_face_index) {
		variation.face_index = in_face_index;
		_invalidate_rids();
	}
}

int FontVariation::get_variation_face_index() const {
	return variation.face_index;
}

void FontVariation::set_opentype_features(const Dictionary &in_features) {
	if (!opentype_features.recursive_equal(in_features, 1)) {
		opentype_features = in_features.duplicate();
		_invalidate_rids();
	}
}

Dictionary FontVariation::get_opentype_features() const {
	return opentype_features.duplicate();
}

void FontVariation::set_spacing(TextSystem::SpacingType in_spacing, int in_value) {
	RETURN_IF_BAD_INDEX((int)in_spacing, TextSystem::SPACING_MAX);
	if (extra_spacing[in_spacing] != in_value) {
		extra_spacing[in_spacing] = in_value;
		_invalidate_rids();
	}
}

int FontVariation::get_spacing(TextSystem::SpacingType in_spacing) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_spacing, TextSystem::SPACING_MAX, 0);
	return extra_spacing[in_spacing];
}

void FontVariation::set_baseline_offset(float in_baseline_offset) {
	if (baseline_offset != in_baseline_offset) {
		baseline_offset = in_baseline_offset;
		_invalidate_rids();
	}
}

float FontVariation::get_baseline_offset() const {
	return baseline_offset;
}

void FontVariation::set_palette_index(int64_t in_palette_index) {
	if (palette_index != in_palette_index) {
		palette_index = in_palette_index;
		_invalidate_rids();
	}
}

int64_t FontVariation::get_palette_index() const {
	return palette_index;
}

void FontVariation::set_palette_custom_colors(const Vector<Color> &in_colors) {
	if (custom_colors != in_colors) {
		custom_colors = in_colors;
		_invalidate_rids();
	}
}

Vector<Color> FontVariation::get_palette_custom_colors() const {
	return custom_colors;
}

RID FontVariation::find_variation(const Dictionary &in_variation_coordinates, int in_face_index, float in_strength, Transform2D in_transform, int in_spacing_top, int in_spacing_bottom, int in_spacing_space, int in_spacing_glyph, float in_baseline_offset, int64_t in_palette_index, const Vector<Color> &in_custom_colors) const {
	Ref<Font> f = _get_base_font_or_default();
	if (f.is_valid()) {
		return f->find_variation(in_variation_coordinates, in_face_index, in_strength, in_transform, in_spacing_top, in_spacing_bottom, in_spacing_space, in_spacing_glyph, in_baseline_offset, in_palette_index, in_custom_colors);
	}
	return RID();
}

RID FontVariation::_get_rid() const {
	Ref<Font> f = _get_base_font_or_default();
	if (f.is_valid()) {
		return f->find_variation(variation.opentype, variation.face_index, variation.embolden, variation.transform, extra_spacing[TextSystem::SPACING_TOP], extra_spacing[TextSystem::SPACING_BOTTOM], extra_spacing[TextSystem::SPACING_SPACE], extra_spacing[TextSystem::SPACING_GLYPH], baseline_offset, palette_index, custom_colors);
	}
	return RID();
}

FontVariation::FontVariation() {
	for (int i = 0; i < TextSystem::SPACING_MAX; i++) {
		extra_spacing[i] = 0;
	}
}

FontVariation::~FontVariation() {
}

/*************************************************************************/
/*  SystemFont                                                           */
/*************************************************************************/

void SystemFont::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_antialiasing", "antialiasing"), &SystemFont::set_antialiasing);
	ClassRegistry::bind_method(D_METHOD("get_antialiasing"), &SystemFont::get_antialiasing);

	ClassRegistry::bind_method(D_METHOD("set_disable_embedded_bitmaps", "disable_embedded_bitmaps"), &SystemFont::set_disable_embedded_bitmaps);
	ClassRegistry::bind_method(D_METHOD("get_disable_embedded_bitmaps"), &SystemFont::get_disable_embedded_bitmaps);

	ClassRegistry::bind_method(D_METHOD("set_generate_mipmaps", "generate_mipmaps"), &SystemFont::set_generate_mipmaps);
	ClassRegistry::bind_method(D_METHOD("get_generate_mipmaps"), &SystemFont::get_generate_mipmaps);

	ClassRegistry::bind_method(D_METHOD("set_allow_system_fallback", "allow_system_fallback"), &SystemFont::set_allow_system_fallback);
	ClassRegistry::bind_method(D_METHOD("is_allow_system_fallback"), &SystemFont::is_allow_system_fallback);

	ClassRegistry::bind_method(D_METHOD("set_force_autohinter", "force_autohinter"), &SystemFont::set_force_autohinter);
	ClassRegistry::bind_method(D_METHOD("is_force_autohinter"), &SystemFont::is_force_autohinter);

	ClassRegistry::bind_method(D_METHOD("set_modulate_color_glyphs", "modulate"), &SystemFont::set_modulate_color_glyphs);
	ClassRegistry::bind_method(D_METHOD("is_modulate_color_glyphs"), &SystemFont::is_modulate_color_glyphs);

	ClassRegistry::bind_method(D_METHOD("set_hinting", "hinting"), &SystemFont::set_hinting);
	ClassRegistry::bind_method(D_METHOD("get_hinting"), &SystemFont::get_hinting);

	ClassRegistry::bind_method(D_METHOD("set_subpixel_positioning", "subpixel_positioning"), &SystemFont::set_subpixel_positioning);
	ClassRegistry::bind_method(D_METHOD("get_subpixel_positioning"), &SystemFont::get_subpixel_positioning);

	ClassRegistry::bind_method(D_METHOD("set_keep_rounding_remainders", "keep_rounding_remainders"), &SystemFont::set_keep_rounding_remainders);
	ClassRegistry::bind_method(D_METHOD("get_keep_rounding_remainders"), &SystemFont::get_keep_rounding_remainders);

	ClassRegistry::bind_method(D_METHOD("set_multichannel_signed_distance_field", "msdf"), &SystemFont::set_multichannel_signed_distance_field);
	ClassRegistry::bind_method(D_METHOD("is_multichannel_signed_distance_field"), &SystemFont::is_multichannel_signed_distance_field);

	ClassRegistry::bind_method(D_METHOD("set_msdf_pixel_range", "msdf_pixel_range"), &SystemFont::set_msdf_pixel_range);
	ClassRegistry::bind_method(D_METHOD("get_msdf_pixel_range"), &SystemFont::get_msdf_pixel_range);

	ClassRegistry::bind_method(D_METHOD("set_msdf_size", "msdf_size"), &SystemFont::set_msdf_size);
	ClassRegistry::bind_method(D_METHOD("get_msdf_size"), &SystemFont::get_msdf_size);

	ClassRegistry::bind_method(D_METHOD("set_oversampling", "oversampling"), &SystemFont::set_oversampling);
	ClassRegistry::bind_method(D_METHOD("get_oversampling"), &SystemFont::get_oversampling);

	ClassRegistry::bind_method(D_METHOD("get_font_names"), &SystemFont::get_font_names);
	ClassRegistry::bind_method(D_METHOD("set_font_names", "names"), &SystemFont::set_font_names);

	ClassRegistry::bind_method(D_METHOD("get_font_italic"), &SystemFont::get_font_italic);
	ClassRegistry::bind_method(D_METHOD("set_font_italic", "italic"), &SystemFont::set_font_italic);
	ClassRegistry::bind_method(D_METHOD("set_font_weight", "weight"), &SystemFont::set_font_weight);
	ClassRegistry::bind_method(D_METHOD("set_font_stretch", "stretch"), &SystemFont::set_font_stretch);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "font_names"), "set_font_names", "get_font_names");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "font_italic"), "set_font_italic", "get_font_italic");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "font_weight", PROPERTY_HINT_RANGE, "100,999,25"), "set_font_weight", "get_font_weight");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "font_stretch", PROPERTY_HINT_RANGE, "50,200,25"), "set_font_stretch", "get_font_stretch");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "antialiasing", PROPERTY_HINT_ENUM, "None,Grayscale,LCD Subpixel", PROPERTY_USAGE_STORAGE), "set_antialiasing", "get_antialiasing");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "generate_mipmaps"), "set_generate_mipmaps", "get_generate_mipmaps");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "disable_embedded_bitmaps"), "set_disable_embedded_bitmaps", "get_disable_embedded_bitmaps");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_system_fallback"), "set_allow_system_fallback", "is_allow_system_fallback");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "force_autohinter"), "set_force_autohinter", "is_force_autohinter");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "modulate_color_glyphs"), "set_modulate_color_glyphs", "is_modulate_color_glyphs");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "hinting", PROPERTY_HINT_ENUM, "None,Light,Normal"), "set_hinting", "get_hinting");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "subpixel_positioning", PROPERTY_HINT_ENUM, "Disabled,Auto,One Half of a Pixel,One Quarter of a Pixel"), "set_subpixel_positioning", "get_subpixel_positioning");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "keep_rounding_remainders"), "set_keep_rounding_remainders", "get_keep_rounding_remainders");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "multichannel_signed_distance_field"), "set_multichannel_signed_distance_field", "is_multichannel_signed_distance_field");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "msdf_pixel_range"), "set_msdf_pixel_range", "get_msdf_pixel_range");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "msdf_size"), "set_msdf_size", "get_msdf_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "oversampling"), "set_oversampling", "get_oversampling");
}

void SystemFont::_update_rids() const {
	Ref<Font> f = _get_base_font_or_default();

	rids.clear();
	if (fallbacks.is_empty() && f.is_valid()) {
		RID rid = _get_rid();
		if (rid.is_valid()) {
			rids.push_back(rid);
		}

		const TypedArray<Font> &base_fallbacks = f->get_fallbacks();
		for (int i = 0; i < base_fallbacks.size(); i++) {
			Ref<Font> fb_font = base_fallbacks[i];
			_update_rids_fb(fb_font.ptr(), 0);
		}
	} else {
		_update_rids_fb(this, 0);
	}
	dirty_rids = false;
}

// The points a face earns for matching the request. A face that earns them all needs no variation.
static constexpr int FACE_NAME_SCORE = 80;
static constexpr int FACE_SLANT_SCORE = 30;
static constexpr int FACE_WEIGHT_SCORE = 20;
static constexpr int FACE_STRETCH_SCORE = 20;
static constexpr int FACE_FULL_SCORE = FACE_NAME_SCORE + FACE_SLANT_SCORE + FACE_WEIGHT_SCORE + FACE_STRETCH_SCORE;

// Scores the face the file has selected.
int SystemFont::_score_face(const FontFile &in_file, const String &in_name) const {
	int score = in_file.get_font_name().to_upper() == in_name.to_upper() ? FACE_NAME_SCORE : 0;
	score += FACE_WEIGHT_SCORE - Math::abs(in_file.get_font_weight() - weight) / 50;
	score += FACE_STRETCH_SCORE - Math::abs(in_file.get_font_stretch() - stretch) / 10;
	const bool slanted = bool(in_file.get_font_style() & TextSystem::FONT_ITALIC);
	return slanted == italic ? score + FACE_SLANT_SCORE : score;
}

// A collection holds many faces. Keeps those that score best, selects the first and returns that score.
int SystemFont::_pick_faces(FontFile &io_file, const String &in_name) {
	int best_score = 0;
	for (int i = 0; i < io_file.get_face_count(); i++) {
		io_file.set_face_index(0, i);
		const int score = _score_face(io_file, in_name);
		if (score > best_score) {
			face_indices.clear();
		}
		if (score >= best_score) {
			best_score = score;
			face_indices.push_back(i);
		}
	}
	if (face_indices.is_empty()) {
		face_indices.push_back(0);
	}
	io_file.set_face_index(0, face_indices[0]);
	return best_score;
}

// A variable font reaches the requested style through its coordinates.
void SystemFont::_set_style_coordinates(const FontFile &in_file) {
	const Dictionary axes = in_file.get_supported_variation_list();
	if (axes.has(TS->name_to_tag("width"))) {
		ftr_stretch = stretch;
	}
	if (axes.has(TS->name_to_tag("weight"))) {
		ftr_weight = weight;
	}
	if (italic && axes.has(TS->name_to_tag("italic"))) {
		ftr_italic = 1;
	}
}

void SystemFont::_apply_rendering_settings(FontFile &io_file) const {
	io_file.set_antialiasing(antialiasing);
	io_file.set_generate_mipmaps(mipmaps);
	io_file.set_disable_embedded_bitmaps(disable_embedded_bitmaps);
	io_file.set_force_autohinter(force_autohinter);
	io_file.set_modulate_color_glyphs(modulate_color_glyphs);
	io_file.set_allow_system_fallback(allow_system_fallback);
	io_file.set_hinting(hinting);
	io_file.set_subpixel_positioning(subpixel_positioning);
	io_file.set_keep_rounding_remainders(keep_rounding_remainders);
	io_file.set_oversampling(oversampling_override);
	io_file.set_multichannel_signed_distance_field(msdf);
	io_file.set_msdf_pixel_range(msdf_pixel_range);
	io_file.set_msdf_size(msdf_size);
}

// Makes the installed font closest to the request the base. False when the system has none of that name.
bool SystemFont::_try_load_system_font(const String &in_name) {
	if (in_name.is_empty()) {
		return false;
	}
	const String path = OS::get_singleton()->get_system_font_path(in_name, weight, stretch, italic);
	if (path.is_empty()) {
		return false;
	}
	Ref<FontFile> file;
	file.instantiate();
	if (file->load_dynamic_font(path) != OK) {
		return false;
	}
	if (_pick_faces(*file.ptr(), in_name) != FACE_FULL_SCORE) {
		_set_style_coordinates(*file.ptr());
	}
	_apply_rendering_settings(*file.ptr());
	base_font = file;
	return true;
}

void SystemFont::_update_base_font() {
	_release_font(this, base_font);
	face_indices.clear();
	ftr_weight = 0;
	ftr_stretch = 0;
	ftr_italic = 0;
	for (const String &entry_name : names) {
		if (_try_load_system_font(entry_name)) {
			break;
		}
	}
	_watch_font(this, base_font);
	_invalidate_rids();
}

void SystemFont::reset_state() {
	_release_font(this, base_font);
	_release_font(this, theme_font);

	names.clear();
	face_indices.clear();
	ftr_weight = 0;
	ftr_stretch = 0;
	ftr_italic = 0;
	italic = false;
	weight = 400;
	stretch = 100;
	antialiasing = TextSystem::FONT_ANTIALIASING_GRAY;
	mipmaps = false;
	disable_embedded_bitmaps = true;
	force_autohinter = false;
	modulate_color_glyphs = false;
	allow_system_fallback = true;
	hinting = TextSystem::HINTING_LIGHT;
	subpixel_positioning = TextSystem::SUBPIXEL_POSITIONING_DISABLED;
	keep_rounding_remainders = true;
	oversampling_override = 0.0;
	msdf = false;

	Font::reset_state();
}

Ref<Font> SystemFont::_get_base_font_or_default() const {
	Font *self = static_cast<Font *>(const_cast<SystemFont *>(this));
	_release_font(self, theme_font);
	if (base_font.is_valid()) {
		return base_font;
	}
	theme_font = _find_theme_font(*this, ThemeDB::get_singleton()->get_default_theme_context()->get_themes());
	_watch_font(self, theme_font);
	return theme_font;
}

void SystemFont::set_antialiasing(TextSystem::FontAntialiasing in_antialiasing) {
	if (antialiasing != in_antialiasing) {
		antialiasing = in_antialiasing;
		if (base_font.is_valid()) {
			base_font->set_antialiasing(antialiasing);
		}
		emit_changed();
	}
}

TextSystem::FontAntialiasing SystemFont::get_antialiasing() const {
	return antialiasing;
}

void SystemFont::set_disable_embedded_bitmaps(bool in_disable_embedded_bitmaps) {
	if (disable_embedded_bitmaps != in_disable_embedded_bitmaps) {
		disable_embedded_bitmaps = in_disable_embedded_bitmaps;
		if (base_font.is_valid()) {
			base_font->set_disable_embedded_bitmaps(disable_embedded_bitmaps);
		}
		emit_changed();
	}
}

bool SystemFont::get_disable_embedded_bitmaps() const {
	return disable_embedded_bitmaps;
}

void SystemFont::set_generate_mipmaps(bool in_generate_mipmaps) {
	if (mipmaps != in_generate_mipmaps) {
		mipmaps = in_generate_mipmaps;
		if (base_font.is_valid()) {
			base_font->set_generate_mipmaps(mipmaps);
		}
		emit_changed();
	}
}

bool SystemFont::get_generate_mipmaps() const {
	return mipmaps;
}

void SystemFont::set_allow_system_fallback(bool in_allow_system_fallback) {
	if (allow_system_fallback != in_allow_system_fallback) {
		allow_system_fallback = in_allow_system_fallback;
		if (base_font.is_valid()) {
			base_font->set_allow_system_fallback(allow_system_fallback);
		}
		emit_changed();
	}
}

bool SystemFont::is_allow_system_fallback() const {
	return allow_system_fallback;
}

void SystemFont::set_force_autohinter(bool in_force_autohinter) {
	if (force_autohinter != in_force_autohinter) {
		force_autohinter = in_force_autohinter;
		if (base_font.is_valid()) {
			base_font->set_force_autohinter(force_autohinter);
		}
		emit_changed();
	}
}

bool SystemFont::is_force_autohinter() const {
	return force_autohinter;
}

void SystemFont::set_modulate_color_glyphs(bool in_modulate) {
	if (modulate_color_glyphs != in_modulate) {
		modulate_color_glyphs = in_modulate;
		if (base_font.is_valid()) {
			base_font->set_modulate_color_glyphs(modulate_color_glyphs);
		}
		emit_changed();
	}
}

bool SystemFont::is_modulate_color_glyphs() const {
	return modulate_color_glyphs;
}

void SystemFont::set_hinting(TextSystem::Hinting in_hinting) {
	if (hinting != in_hinting) {
		hinting = in_hinting;
		if (base_font.is_valid()) {
			base_font->set_hinting(hinting);
		}
		emit_changed();
	}
}

TextSystem::Hinting SystemFont::get_hinting() const {
	return hinting;
}

void SystemFont::set_subpixel_positioning(TextSystem::SubpixelPositioning in_subpixel) {
	if (subpixel_positioning != in_subpixel) {
		subpixel_positioning = in_subpixel;
		if (base_font.is_valid()) {
			base_font->set_subpixel_positioning(subpixel_positioning);
		}
		emit_changed();
	}
}

TextSystem::SubpixelPositioning SystemFont::get_subpixel_positioning() const {
	return subpixel_positioning;
}

void SystemFont::set_keep_rounding_remainders(bool in_keep_rounding_remainders) {
	if (keep_rounding_remainders != in_keep_rounding_remainders) {
		keep_rounding_remainders = in_keep_rounding_remainders;
		if (base_font.is_valid()) {
			base_font->set_keep_rounding_remainders(keep_rounding_remainders);
		}
		emit_changed();
	}
}

bool SystemFont::get_keep_rounding_remainders() const {
	return keep_rounding_remainders;
}

void SystemFont::set_oversampling(real_t in_oversampling) {
	if (oversampling_override != in_oversampling) {
		oversampling_override = in_oversampling;
		if (base_font.is_valid()) {
			base_font->set_oversampling(oversampling_override);
		}
		emit_changed();
	}
}

real_t SystemFont::get_oversampling() const {
	return oversampling_override;
}

void SystemFont::set_multichannel_signed_distance_field(bool in_msdf) {
	if (msdf != in_msdf) {
		msdf = in_msdf;
		if (base_font.is_valid()) {
			base_font->set_multichannel_signed_distance_field(msdf);
		}
		emit_changed();
	}
}

bool SystemFont::is_multichannel_signed_distance_field() const {
	return msdf;
}

void SystemFont::set_msdf_pixel_range(int in_msdf_pixel_range) {
	if (msdf_pixel_range != in_msdf_pixel_range) {
		msdf_pixel_range = in_msdf_pixel_range;
		if (base_font.is_valid()) {
			base_font->set_msdf_pixel_range(msdf_pixel_range);
		}
		emit_changed();
	}
}

int SystemFont::get_msdf_pixel_range() const {
	return msdf_pixel_range;
}

void SystemFont::set_msdf_size(int in_msdf_size) {
	if (msdf_size != in_msdf_size) {
		msdf_size = in_msdf_size;
		if (base_font.is_valid()) {
			base_font->set_msdf_size(msdf_size);
		}
		emit_changed();
	}
}

int SystemFont::get_msdf_size() const {
	return msdf_size;
}

void SystemFont::set_font_names(const PackedStringArray &in_names) {
	if (names != in_names) {
		names = in_names;
		_update_base_font();
	}
}

PackedStringArray SystemFont::get_font_names() const {
	return names;
}

void SystemFont::set_font_italic(bool in_italic) {
	if (italic != in_italic) {
		italic = in_italic;
		_update_base_font();
	}
}

bool SystemFont::get_font_italic() const {
	return italic;
}

void SystemFont::set_font_weight(int in_weight) {
	if (weight != in_weight) {
		weight = CLAMP(in_weight, 100, 999);
		_update_base_font();
	}
}

int SystemFont::get_font_weight() const {
	return weight;
}

void SystemFont::set_font_stretch(int in_stretch) {
	if (stretch != in_stretch) {
		stretch = CLAMP(in_stretch, 50, 200);
		_update_base_font();
	}
}

int SystemFont::get_font_stretch() const {
	return stretch;
}

int SystemFont::get_spacing(TextSystem::SpacingType in_spacing) const {
	if (base_font.is_valid()) {
		return base_font->get_spacing(in_spacing);
	} else {
		return 0;
	}
}

// Asks for a coordinate the style needs, unless the caller named one.
static void _add_style_coordinate(Dictionary &io_coordinates, const char *in_axis, int in_value) {
	const int64_t tag = TS->name_to_tag(in_axis);
	if (in_value > 0 && !io_coordinates.has(tag)) {
		io_coordinates[tag] = in_value;
	}
}

RID SystemFont::find_variation(const Dictionary &in_variation_coordinates, int in_face_index, float in_strength, Transform2D in_transform, int in_spacing_top, int in_spacing_bottom, int in_spacing_space, int in_spacing_glyph, float in_baseline_offset, int64_t in_palette_index, const Vector<Color> &in_custom_colors) const {
	const Ref<Font> font = _get_base_font_or_default();
	if (font.is_null()) {
		return RID();
	}
	// A Dictionary is shared, so add the style to a copy.
	Dictionary coordinates = in_variation_coordinates.duplicate();
	_add_style_coordinate(coordinates, "weight", ftr_weight);
	_add_style_coordinate(coordinates, "width", ftr_stretch);
	_add_style_coordinate(coordinates, "italic", ftr_italic);
	const int face = face_indices.is_empty() ? 0 : face_indices[CLAMP(in_face_index, 0, face_indices.size() - 1)];
	return font->find_variation(coordinates, face, in_strength, in_transform, in_spacing_top, in_spacing_bottom, in_spacing_space, in_spacing_glyph, in_baseline_offset, in_palette_index, in_custom_colors);
}

RID SystemFont::_get_rid() const {
	const Ref<Font> font = _get_base_font_or_default();
	if (font.is_null()) {
		return RID();
	}
	// With faces picked, this is the plain variation of the first one.
	return face_indices.is_empty() ? font->_get_rid() : find_variation(Dictionary());
}

int64_t SystemFont::get_face_count() const {
	return face_indices.size();
}

SystemFont::SystemFont() {
	/* NOP */
}

SystemFont::~SystemFont() {
}
