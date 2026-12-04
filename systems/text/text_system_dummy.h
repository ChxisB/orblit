/**************************************************************************/
/*  text_system_dummy.h                                                   */

#pragma once

#include "systems/text/text_system_extension.h"

/*************************************************************************/

class TextSystemDummy : public TextSystemExtension {
	ORBLIT_CLASS(TextSystemDummy, TextSystemExtension);
	_THREAD_SAFE_CLASS_

public:
	virtual bool has_feature(Feature in_feature) const override { return false; }
	virtual String get_name() const override { return "Dummy"; }
	virtual String get_short_name() const override { return "dummy"; }
	virtual int64_t get_features() const override { return 0; }
	virtual void free_rid(const RID &in_rid) override {}
	virtual bool has(const RID &in_rid) override { return false; }

	virtual RID create_font() override { return RID(); }
	virtual void font_set_fixed_size(const RID &in_font_rid, int64_t in_fixed_size) override {}
	virtual int64_t font_get_fixed_size(const RID &in_font_rid) const override { return 0; }
	virtual void font_set_fixed_size_scale_mode(const RID &in_font_rid, TextSystem::FixedSizeScaleMode in_fixed_size_scale_mode) override {}
	virtual TextSystem::FixedSizeScaleMode font_get_fixed_size_scale_mode(const RID &in_font_rid) const override { return FIXED_SIZE_SCALE_DISABLE; }
	virtual TypedArray<Vector2i> font_get_size_cache_list(const RID &in_font_rid) const override { return TypedArray<Vector2i>(); }
	virtual TypedArray<Dictionary> font_get_size_cache_info(const RID &in_font_rid) const override { return TypedArray<Dictionary>(); }
	virtual void font_clear_size_cache(const RID &in_font_rid) override {}
	virtual void font_remove_size_cache(const RID &in_font_rid, const Vector2i &in_size_arg) override {}
	virtual void font_set_ascent(const RID &in_font_rid, int64_t in_size_arg, double in_ascent) override {}
	virtual double font_get_ascent(const RID &in_font_rid, int64_t in_size_arg) const override { return 0; }
	virtual void font_set_descent(const RID &in_font_rid, int64_t in_size_arg, double in_descent) override {}
	virtual double font_get_descent(const RID &in_font_rid, int64_t in_size_arg) const override { return 0; }
	virtual void font_set_underline_position(const RID &in_font_rid, int64_t in_size_arg, double in_underline_position) override {}
	virtual double font_get_underline_position(const RID &in_font_rid, int64_t in_size_arg) const override { return 0; }
	virtual void font_set_underline_thickness(const RID &in_font_rid, int64_t in_size_arg, double in_underline_thickness) override {}
	virtual double font_get_underline_thickness(const RID &in_font_rid, int64_t in_size_arg) const override { return 0; }
	virtual void font_set_scale(const RID &in_font_rid, int64_t in_size_arg, double in_scale) override {}
	virtual double font_get_scale(const RID &in_font_rid, int64_t in_size_arg) const override { return 0; }
	virtual int64_t font_get_texture_count(const RID &in_font_rid, const Vector2i &in_size_arg) const override { return 0; }
	virtual void font_clear_textures(const RID &in_font_rid, const Vector2i &in_size_arg) override {}
	virtual void font_remove_texture(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) override {}
	virtual void font_set_texture_image(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index, const Ref<Image> &in_image_arg) override {}
	virtual Ref<Image> font_get_texture_image(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) const override { return Ref<Image>(); }
	virtual PackedInt32Array font_get_glyph_list(const RID &in_font_rid, const Vector2i &in_size_arg) const override { return PackedInt32Array(); }
	virtual void font_clear_glyphs(const RID &in_font_rid, const Vector2i &in_size_arg) override {}
	virtual void font_remove_glyph(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) override {}
	virtual Vector2 font_get_glyph_advance(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph) const override { return Vector2(); }
	virtual void font_set_glyph_advance(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph, const Vector2 &in_advance) override {}
	virtual Vector2 font_get_glyph_offset(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const override { return Vector2(); }
	virtual void font_set_glyph_offset(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Vector2 &in_offset_arg) override {}
	virtual Vector2 font_get_glyph_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const override { return Vector2(); }
	virtual void font_set_glyph_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Vector2 &in_gl_size) override {}
	virtual Rect2 font_get_glyph_uv_rect(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const override { return Rect2(); }
	virtual void font_set_glyph_uv_rect(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Rect2 &in_uv_rect) override {}
	virtual int64_t font_get_glyph_texture_idx(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const override { return 0; }
	virtual void font_set_glyph_texture_idx(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, int64_t in_texture_idx) override {}
	virtual RID font_get_glyph_texture_rid(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const override { return RID(); }
	virtual Size2 font_get_glyph_texture_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const override { return Size2(); }
	virtual int64_t font_get_glyph_index(const RID &in_font_rid, int64_t in_size_arg, int64_t in_char, int64_t in_variation_selector) const override { return 0; }
	virtual int64_t font_get_char_from_glyph_index(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph_index) const override { return 0; }
	virtual bool font_has_char(const RID &in_font_rid, int64_t in_char) const override { return false; }
	virtual String font_get_supported_chars(const RID &in_font_rid) const override { return String(); }
	virtual PackedInt32Array font_get_supported_glyphs(const RID &in_font_rid) const override { return PackedInt32Array(); }
	virtual void font_draw_glyph(const RID &in_font_rid, const RID &in_canvas, int64_t in_size_arg, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color, float in_oversampling) const override {}
	virtual void font_draw_glyph_outline(const RID &in_font_rid, const RID &in_canvas, int64_t in_size_arg, int64_t in_outline_size, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color, float in_oversampling) const override {}

	virtual RID create_shaped_text(TextSystem::Direction in_direction, TextSystem::Orientation in_orientation) override { return RID(); }
	virtual void shaped_text_clear(const RID &in_shaped) override {}
	virtual RID shaped_text_duplicate(const RID &in_shaped) override { return RID(); }
	virtual bool shaped_text_add_string(const RID &in_shaped, const String &in_text, const TypedArray<RID> &in_fonts, int64_t in_size_arg, const Dictionary &in_opentype_features, const String &in_language, const Variant &in_meta) override { return false; }
	virtual bool shaped_text_add_object(const RID &in_shaped, const Variant &in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align, int64_t in_length_arg, double in_baseline) override { return false; }
	virtual bool shaped_text_resize_object(const RID &in_shaped, const Variant &in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align, double in_baseline) override { return false; }
	virtual bool shaped_text_has_object(const RID &in_shaped, const Variant &in_key) const override { return false; }
	virtual int64_t shaped_get_span_count(const RID &in_shaped) const override { return 0; }
	virtual Variant shaped_get_span_meta(const RID &in_shaped, int64_t in_index) const override { return Variant(); }
	virtual Variant shaped_get_span_embedded_object(const RID &in_shaped, int64_t in_index) const override { return Variant(); }
	virtual void shaped_set_span_update_font(const RID &in_shaped, int64_t in_index, const TypedArray<RID> &in_fonts, int64_t in_size_arg, const Dictionary &in_opentype_features) override {}
	virtual RID shaped_text_substr(const RID &in_shaped, int64_t in_start, int64_t in_length_arg) const override { return RID(); }
	virtual RID shaped_text_get_parent(const RID &in_shaped) const override { return RID(); }
	virtual bool shaped_text_shape(const RID &in_shaped) override { return false; }
	virtual bool shaped_text_is_ready(const RID &in_shaped) const override { return false; }
	virtual const Glyph *shaped_text_get_glyphs(const RID &in_shaped) const override { return nullptr; }
	virtual const Glyph *shaped_text_sort_logical(const RID &in_shaped) override { return nullptr; }
	virtual int64_t shaped_text_get_glyph_count(const RID &in_shaped) const override { return 0; }
	virtual Vector2i shaped_text_get_range(const RID &in_shaped) const override { return Vector2i(); }
	virtual int64_t shaped_text_get_trim_pos(const RID &in_shaped) const override { return -1; }
	virtual int64_t shaped_text_get_ellipsis_pos(const RID &in_shaped) const override { return -1; }
	virtual const Glyph *shaped_text_get_ellipsis_glyphs(const RID &in_shaped) const override { return nullptr; }
	virtual int64_t shaped_text_get_ellipsis_glyph_count(const RID &in_shaped) const override { return -1; }
	virtual Array shaped_text_get_objects(const RID &in_shaped) const override { return Array(); }
	virtual Rect2 shaped_text_get_object_rect(const RID &in_shaped, const Variant &in_key) const override { return Rect2(); }
	virtual Vector2i shaped_text_get_object_range(const RID &in_shaped, const Variant &in_key) const override { return Vector2i(); }
	virtual int64_t shaped_text_get_object_glyph(const RID &in_shaped, const Variant &in_key) const override { return -1; }
	virtual Size2 shaped_text_get_size(const RID &in_shaped) const override { return Size2(); }
	virtual double shaped_text_get_ascent(const RID &in_shaped) const override { return 0; }
	virtual double shaped_text_get_descent(const RID &in_shaped) const override { return 0; }
	virtual double shaped_text_get_width(const RID &in_shaped) const override { return 0; }
	virtual double shaped_text_get_underline_position(const RID &in_shaped) const override { return 0; }
	virtual double shaped_text_get_underline_thickness(const RID &in_shaped) const override { return 0; }
};
