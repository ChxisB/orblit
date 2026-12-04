/**************************************************************************/
/*  text_system_extension.h                                               */

#pragma once

#include "core/object/orblit_virtual.gen.h"
#include "core/os/thread_safe.h"
#include "core/variant/native_ptr.h"
#include "core/variant/typed_array.h"
#include "systems/text/text_system.h"

class TextSystemExtension : public TextSystem {
	ORBLIT_CLASS(TextSystemExtension, TextSystem);

protected:
	_THREAD_SAFE_CLASS_

	static void register_members();

public:
	virtual bool has_feature(Feature in_feature) const override;
	virtual String get_name() const override;
	virtual String get_short_name() const override;
	virtual int64_t get_features() const override;
	ORBLIT_VIRTUAL1RC_REQUIRED(bool, _has_feature, Feature);
	ORBLIT_VIRTUAL0RC_REQUIRED(String, _get_name);
	ORBLIT_VIRTUAL0RC(String, _get_short_name);
	ORBLIT_VIRTUAL0RC_REQUIRED(int64_t, _get_features);

	virtual void free_rid(const RID &in_rid) override;
	virtual bool has(const RID &in_rid) override;
	virtual bool load_support_data(const String &in_filename) override;
	ORBLIT_VIRTUAL1_REQUIRED(_free_rid, RID);
	ORBLIT_VIRTUAL1R_REQUIRED(bool, _has, RID);
	ORBLIT_VIRTUAL1R(bool, _load_support_data, const String &);

	virtual String get_support_data_filename() const override;
	virtual String get_support_data_info() const override;
	virtual bool save_support_data(const String &in_filename) const override;
	virtual PackedByteArray get_support_data() const override;
	ORBLIT_VIRTUAL0RC(String, _get_support_data_filename);
	ORBLIT_VIRTUAL0RC(String, _get_support_data_info);
	ORBLIT_VIRTUAL1RC(bool, _save_support_data, const String &);
	ORBLIT_VIRTUAL0RC(PackedByteArray, _get_support_data);
	virtual bool is_locale_using_support_data(const String &in_locale) const override;
	ORBLIT_VIRTUAL1RC(bool, _is_locale_using_support_data, const String &);

	virtual bool is_locale_right_to_left(const String &in_locale) const override;
	ORBLIT_VIRTUAL1RC(bool, _is_locale_right_to_left, const String &);

	virtual int64_t name_to_tag(const String &in_name_arg) const override;
	virtual String tag_to_name(int64_t in_tag) const override;
	ORBLIT_VIRTUAL1RC(int64_t, _name_to_tag, const String &);
	ORBLIT_VIRTUAL1RC(String, _tag_to_name, int64_t);

	/* Font interface */

	virtual RID create_font() override;
	ORBLIT_VIRTUAL0R_REQUIRED(RID, _create_font);

	virtual RID create_font_linked_variation(const RID &in_font_rid) override;
	ORBLIT_VIRTUAL1R(RID, _create_font_linked_variation, RID);

	virtual void font_set_data(const RID &in_font_rid, const PackedByteArray &in_data_arg) override;
	virtual void font_set_data_ptr(const RID &in_font_rid, const uint8_t *in_data_ptr, int64_t in_data_size) override;
	ORBLIT_VIRTUAL2(_font_set_data, RID, const PackedByteArray &);
	ORBLIT_VIRTUAL3(_font_set_data_ptr, RID, NativeExtensionPtr<const uint8_t>, int64_t);

	virtual void font_set_face_index(const RID &in_font_rid, int64_t in_index) override;
	virtual int64_t font_get_face_index(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_face_index, RID, int64_t);
	ORBLIT_VIRTUAL1RC(int64_t, _font_get_face_index, RID);

	virtual int64_t font_get_face_count(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL1RC(int64_t, _font_get_face_count, RID);

	virtual void font_set_style(const RID &in_font_rid, BitField<FontStyle> in_style) override;
	virtual BitField<FontStyle> font_get_style(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_style, RID, BitField<FontStyle>);
	ORBLIT_VIRTUAL1RC(BitField<FontStyle>, _font_get_style, RID);

	virtual void font_set_name(const RID &in_font_rid, const String &in_name_arg) override;
	virtual String font_get_name(const RID &in_font_rid) const override;
	virtual Dictionary font_get_ot_name_strings(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_name, RID, const String &);
	ORBLIT_VIRTUAL1RC(String, _font_get_name, RID);
	ORBLIT_VIRTUAL1RC(Dictionary, _font_get_ot_name_strings, RID);

	virtual void font_set_style_name(const RID &in_font_rid, const String &in_name_arg) override;
	virtual String font_get_style_name(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_style_name, RID, const String &);
	ORBLIT_VIRTUAL1RC(String, _font_get_style_name, RID);

	virtual void font_set_weight(const RID &in_font_rid, int64_t in_weight) override;
	virtual int64_t font_get_weight(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_weight, RID, int64_t);
	ORBLIT_VIRTUAL1RC(int64_t, _font_get_weight, RID);

	virtual void font_set_stretch(const RID &in_font_rid, int64_t in_stretch) override;
	virtual int64_t font_get_stretch(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_stretch, RID, int64_t);
	ORBLIT_VIRTUAL1RC(int64_t, _font_get_stretch, RID);

	virtual void font_set_antialiasing(const RID &in_font_rid, TextSystem::FontAntialiasing in_antialiasing) override;
	virtual TextSystem::FontAntialiasing font_get_antialiasing(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_antialiasing, RID, TextSystem::FontAntialiasing);
	ORBLIT_VIRTUAL1RC(TextSystem::FontAntialiasing, _font_get_antialiasing, RID);

	virtual void font_set_disable_embedded_bitmaps(const RID &in_font_rid, bool in_disable_embedded_bitmaps) override;
	virtual bool font_get_disable_embedded_bitmaps(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_disable_embedded_bitmaps, RID, bool);
	ORBLIT_VIRTUAL1RC(bool, _font_get_disable_embedded_bitmaps, RID);

	virtual void font_set_generate_mipmaps(const RID &in_font_rid, bool in_generate_mipmaps) override;
	virtual bool font_get_generate_mipmaps(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_generate_mipmaps, RID, bool);
	ORBLIT_VIRTUAL1RC(bool, _font_get_generate_mipmaps, RID);

	virtual void font_set_multichannel_signed_distance_field(const RID &in_font_rid, bool in_msdf) override;
	virtual bool font_is_multichannel_signed_distance_field(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_multichannel_signed_distance_field, RID, bool);
	ORBLIT_VIRTUAL1RC(bool, _font_is_multichannel_signed_distance_field, RID);

	virtual void font_set_msdf_pixel_range(const RID &in_font_rid, int64_t in_msdf_pixel_range) override;
	virtual int64_t font_get_msdf_pixel_range(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_msdf_pixel_range, RID, int64_t);
	ORBLIT_VIRTUAL1RC(int64_t, _font_get_msdf_pixel_range, RID);

	virtual void font_set_msdf_size(const RID &in_font_rid, int64_t in_msdf_size) override;
	virtual int64_t font_get_msdf_size(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_msdf_size, RID, int64_t);
	ORBLIT_VIRTUAL1RC(int64_t, _font_get_msdf_size, RID);

	virtual void font_set_fixed_size(const RID &in_font_rid, int64_t in_fixed_size) override;
	virtual int64_t font_get_fixed_size(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2_REQUIRED(_font_set_fixed_size, RID, int64_t);
	ORBLIT_VIRTUAL1RC_REQUIRED(int64_t, _font_get_fixed_size, RID);

	virtual void font_set_fixed_size_scale_mode(const RID &in_font_rid, FixedSizeScaleMode in_fixed_size_scale) override;
	virtual FixedSizeScaleMode font_get_fixed_size_scale_mode(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2_REQUIRED(_font_set_fixed_size_scale_mode, RID, FixedSizeScaleMode);
	ORBLIT_VIRTUAL1RC_REQUIRED(FixedSizeScaleMode, _font_get_fixed_size_scale_mode, RID);

	virtual void font_set_subpixel_positioning(const RID &in_font_rid, SubpixelPositioning in_subpixel) override;
	virtual SubpixelPositioning font_get_subpixel_positioning(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_subpixel_positioning, RID, SubpixelPositioning);
	ORBLIT_VIRTUAL1RC(SubpixelPositioning, _font_get_subpixel_positioning, RID);

	virtual void font_set_keep_rounding_remainders(const RID &in_font_rid, bool in_keep_rounding_remainders) override;
	virtual bool font_get_keep_rounding_remainders(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_keep_rounding_remainders, RID, bool);
	ORBLIT_VIRTUAL1RC(bool, _font_get_keep_rounding_remainders, RID);

	virtual void font_set_embolden(const RID &in_font_rid, double in_strength) override;
	virtual double font_get_embolden(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_embolden, RID, double);
	ORBLIT_VIRTUAL1RC(double, _font_get_embolden, RID);

	virtual void font_set_spacing(const RID &in_font_rid, SpacingType in_spacing, int64_t in_value) override;
	virtual int64_t font_get_spacing(const RID &in_font_rid, SpacingType in_spacing) const override;
	ORBLIT_VIRTUAL3(_font_set_spacing, const RID &, SpacingType, int64_t);
	ORBLIT_VIRTUAL2RC(int64_t, _font_get_spacing, const RID &, SpacingType);

	virtual void font_set_baseline_offset(const RID &in_font_rid, double in_baseline_offset) override;
	virtual double font_get_baseline_offset(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_baseline_offset, const RID &, double);
	ORBLIT_VIRTUAL1RC(double, _font_get_baseline_offset, const RID &);

	virtual void font_set_transform(const RID &in_font_rid, const Transform2D &in_transform) override;
	virtual Transform2D font_get_transform(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_transform, RID, Transform2D);
	ORBLIT_VIRTUAL1RC(Transform2D, _font_get_transform, RID);

	virtual void font_set_allow_system_fallback(const RID &in_font_rid, bool in_allow_system_fallback) override;
	virtual bool font_is_allow_system_fallback(const RID &in_font_rid) const override;
	virtual void font_clear_system_fallback_cache() override;
	ORBLIT_VIRTUAL2(_font_set_allow_system_fallback, RID, bool);
	ORBLIT_VIRTUAL1RC(bool, _font_is_allow_system_fallback, RID);
	ORBLIT_VIRTUAL0(_font_clear_system_fallback_cache);

	virtual void font_set_force_autohinter(const RID &in_font_rid, bool in_force_autohinter) override;
	virtual bool font_is_force_autohinter(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_force_autohinter, RID, bool);
	ORBLIT_VIRTUAL1RC(bool, _font_is_force_autohinter, RID);

	virtual void font_set_modulate_color_glyphs(const RID &in_font_rid, bool in_modulate) override;
	virtual bool font_is_modulate_color_glyphs(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_modulate_color_glyphs, RID, bool);
	ORBLIT_VIRTUAL1RC(bool, _font_is_modulate_color_glyphs, RID);

	virtual int64_t font_get_palette_count(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL1RC(int64_t, _font_get_palette_count, const RID &);
	virtual String font_get_palette_name(const RID &in_font_rid, int64_t in_index) const override;
	ORBLIT_VIRTUAL2RC(String, _font_get_palette_name, const RID &, int64_t);
	virtual Vector<Color> font_get_palette_colors(const RID &in_font_rid, int64_t in_index) const override;
	ORBLIT_VIRTUAL2RC(Vector<Color>, _font_get_palette_colors, const RID &, int64_t);
	virtual void font_set_palette_custom_colors(const RID &in_font_rid, const Vector<Color> &in_colors) override;
	ORBLIT_VIRTUAL2(_font_set_palette_custom_colors, const RID &, const Vector<Color> &);
	virtual Vector<Color> font_get_palette_custom_colors(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL1RC(Vector<Color>, _font_get_palette_custom_colors, const RID &);
	virtual int64_t font_get_used_palette(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL1RC(int64_t, _font_get_used_palette, const RID &);
	virtual void font_set_used_palette(const RID &in_font_rid, int64_t in_index) override;
	ORBLIT_VIRTUAL2(_font_set_used_palette, const RID &, int64_t);

	virtual void font_set_hinting(const RID &in_font_rid, Hinting in_hinting) override;
	virtual Hinting font_get_hinting(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_hinting, RID, Hinting);
	ORBLIT_VIRTUAL1RC(Hinting, _font_get_hinting, RID);

	virtual void font_set_variation_coordinates(const RID &in_font_rid, const Dictionary &in_variation_coordinates) override;
	virtual Dictionary font_get_variation_coordinates(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_variation_coordinates, RID, Dictionary);
	ORBLIT_VIRTUAL1RC(Dictionary, _font_get_variation_coordinates, RID);

	virtual void font_set_oversampling(const RID &in_font_rid, double in_oversampling) override;
	virtual double font_get_oversampling(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_oversampling, RID, double);
	ORBLIT_VIRTUAL1RC(double, _font_get_oversampling, RID);

	virtual TypedArray<Vector2i> font_get_size_cache_list(const RID &in_font_rid) const override;
	virtual void font_clear_size_cache(const RID &in_font_rid) override;
	virtual void font_remove_size_cache(const RID &in_font_rid, const Vector2i &in_size_arg) override;
	virtual TypedArray<Dictionary> font_get_size_cache_info(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL1RC_REQUIRED(TypedArray<Vector2i>, _font_get_size_cache_list, RID);
	ORBLIT_VIRTUAL1_REQUIRED(_font_clear_size_cache, RID);
	ORBLIT_VIRTUAL2_REQUIRED(_font_remove_size_cache, RID, const Vector2i &);
	ORBLIT_VIRTUAL1RC(TypedArray<Dictionary>, _font_get_size_cache_info, RID);

	virtual void font_set_ascent(const RID &in_font_rid, int64_t in_size_arg, double in_ascent) override;
	virtual double font_get_ascent(const RID &in_font_rid, int64_t in_size_arg) const override;
	ORBLIT_VIRTUAL3_REQUIRED(_font_set_ascent, RID, int64_t, double);
	ORBLIT_VIRTUAL2RC_REQUIRED(double, _font_get_ascent, RID, int64_t);

	virtual void font_set_descent(const RID &in_font_rid, int64_t in_size_arg, double in_descent) override;
	virtual double font_get_descent(const RID &in_font_rid, int64_t in_size_arg) const override;
	ORBLIT_VIRTUAL3_REQUIRED(_font_set_descent, RID, int64_t, double);
	ORBLIT_VIRTUAL2RC_REQUIRED(double, _font_get_descent, RID, int64_t);

	virtual void font_set_underline_position(const RID &in_font_rid, int64_t in_size_arg, double in_underline_position) override;
	virtual double font_get_underline_position(const RID &in_font_rid, int64_t in_size_arg) const override;
	ORBLIT_VIRTUAL3_REQUIRED(_font_set_underline_position, RID, int64_t, double);
	ORBLIT_VIRTUAL2RC_REQUIRED(double, _font_get_underline_position, RID, int64_t);

	virtual void font_set_underline_thickness(const RID &in_font_rid, int64_t in_size_arg, double in_underline_thickness) override;
	virtual double font_get_underline_thickness(const RID &in_font_rid, int64_t in_size_arg) const override;
	ORBLIT_VIRTUAL3_REQUIRED(_font_set_underline_thickness, RID, int64_t, double);
	ORBLIT_VIRTUAL2RC_REQUIRED(double, _font_get_underline_thickness, RID, int64_t);

	virtual void font_set_scale(const RID &in_font_rid, int64_t in_size_arg, double in_scale) override;
	virtual double font_get_scale(const RID &in_font_rid, int64_t in_size_arg) const override;
	ORBLIT_VIRTUAL3_REQUIRED(_font_set_scale, RID, int64_t, double);
	ORBLIT_VIRTUAL2RC_REQUIRED(double, _font_get_scale, RID, int64_t);

	virtual int64_t font_get_texture_count(const RID &in_font_rid, const Vector2i &in_size_arg) const override;
	virtual void font_clear_textures(const RID &in_font_rid, const Vector2i &in_size_arg) override;
	virtual void font_remove_texture(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) override;
	ORBLIT_VIRTUAL2RC_REQUIRED(int64_t, _font_get_texture_count, RID, const Vector2i &);
	ORBLIT_VIRTUAL2_REQUIRED(_font_clear_textures, RID, const Vector2i &);
	ORBLIT_VIRTUAL3_REQUIRED(_font_remove_texture, RID, const Vector2i &, int64_t);

	virtual void font_set_texture_image(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index, const Ref<Image> &in_image_arg) override;
	virtual Ref<Image> font_get_texture_image(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) const override;
	ORBLIT_VIRTUAL4_REQUIRED(_font_set_texture_image, RID, const Vector2i &, int64_t, const Ref<Image> &);
	ORBLIT_VIRTUAL3RC_REQUIRED(Ref<Image>, _font_get_texture_image, RID, const Vector2i &, int64_t);

	virtual void font_set_texture_offsets(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index, const PackedInt32Array &in_offset_arg) override;
	virtual PackedInt32Array font_get_texture_offsets(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) const override;
	ORBLIT_VIRTUAL4(_font_set_texture_offsets, RID, const Vector2i &, int64_t, const PackedInt32Array &);
	ORBLIT_VIRTUAL3RC(PackedInt32Array, _font_get_texture_offsets, RID, const Vector2i &, int64_t);

	virtual PackedInt32Array font_get_glyph_list(const RID &in_font_rid, const Vector2i &in_size_arg) const override;
	virtual void font_clear_glyphs(const RID &in_font_rid, const Vector2i &in_size_arg) override;
	virtual void font_remove_glyph(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) override;
	ORBLIT_VIRTUAL2RC_REQUIRED(PackedInt32Array, _font_get_glyph_list, RID, const Vector2i &);
	ORBLIT_VIRTUAL2_REQUIRED(_font_clear_glyphs, RID, const Vector2i &);
	ORBLIT_VIRTUAL3_REQUIRED(_font_remove_glyph, RID, const Vector2i &, int64_t);

	virtual Vector2 font_get_glyph_advance(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph) const override;
	virtual void font_set_glyph_advance(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph, const Vector2 &in_advance) override;
	ORBLIT_VIRTUAL3RC_REQUIRED(Vector2, _font_get_glyph_advance, RID, int64_t, int64_t);
	ORBLIT_VIRTUAL4_REQUIRED(_font_set_glyph_advance, RID, int64_t, int64_t, const Vector2 &);

	virtual Vector2 font_get_glyph_offset(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const override;
	virtual void font_set_glyph_offset(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Vector2 &in_offset_arg) override;
	ORBLIT_VIRTUAL3RC_REQUIRED(Vector2, _font_get_glyph_offset, RID, const Vector2i &, int64_t);
	ORBLIT_VIRTUAL4_REQUIRED(_font_set_glyph_offset, RID, const Vector2i &, int64_t, const Vector2 &);

	virtual Vector2 font_get_glyph_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const override;
	virtual void font_set_glyph_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Vector2 &in_gl_size) override;
	ORBLIT_VIRTUAL3RC_REQUIRED(Vector2, _font_get_glyph_size, RID, const Vector2i &, int64_t);
	ORBLIT_VIRTUAL4_REQUIRED(_font_set_glyph_size, RID, const Vector2i &, int64_t, const Vector2 &);

	virtual Rect2 font_get_glyph_uv_rect(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const override;
	virtual void font_set_glyph_uv_rect(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Rect2 &in_uv_rect) override;
	ORBLIT_VIRTUAL3RC_REQUIRED(Rect2, _font_get_glyph_uv_rect, RID, const Vector2i &, int64_t);
	ORBLIT_VIRTUAL4_REQUIRED(_font_set_glyph_uv_rect, RID, const Vector2i &, int64_t, const Rect2 &);

	virtual int64_t font_get_glyph_texture_idx(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const override;
	virtual void font_set_glyph_texture_idx(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, int64_t in_texture_idx) override;
	ORBLIT_VIRTUAL3RC_REQUIRED(int64_t, _font_get_glyph_texture_idx, RID, const Vector2i &, int64_t);
	ORBLIT_VIRTUAL4_REQUIRED(_font_set_glyph_texture_idx, RID, const Vector2i &, int64_t, int64_t);

	virtual RID font_get_glyph_texture_rid(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const override;
	ORBLIT_VIRTUAL3RC_REQUIRED(RID, _font_get_glyph_texture_rid, RID, const Vector2i &, int64_t);

	virtual Size2 font_get_glyph_texture_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const override;
	ORBLIT_VIRTUAL3RC_REQUIRED(Size2, _font_get_glyph_texture_size, RID, const Vector2i &, int64_t);

	virtual Dictionary font_get_glyph_contours(const RID &in_font, int64_t in_size_arg, int64_t in_index) const override;
	ORBLIT_VIRTUAL3RC(Dictionary, _font_get_glyph_contours, RID, int64_t, int64_t);

	virtual TypedArray<Vector2i> font_get_kerning_list(const RID &in_font_rid, int64_t in_size_arg) const override;
	virtual void font_clear_kerning_map(const RID &in_font_rid, int64_t in_size_arg) override;
	virtual void font_remove_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair) override;
	ORBLIT_VIRTUAL2RC(TypedArray<Vector2i>, _font_get_kerning_list, RID, int64_t);
	ORBLIT_VIRTUAL2(_font_clear_kerning_map, RID, int64_t);
	ORBLIT_VIRTUAL3(_font_remove_kerning, RID, int64_t, const Vector2i &);

	virtual void font_set_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair, const Vector2 &in_kerning) override;
	virtual Vector2 font_get_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair) const override;
	ORBLIT_VIRTUAL4(_font_set_kerning, RID, int64_t, const Vector2i &, const Vector2 &);
	ORBLIT_VIRTUAL3RC(Vector2, _font_get_kerning, RID, int64_t, const Vector2i &);

	virtual int64_t font_get_glyph_index(const RID &in_font_rid, int64_t in_size_arg, int64_t in_char, int64_t in_variation_selector = 0) const override;
	ORBLIT_VIRTUAL4RC_REQUIRED(int64_t, _font_get_glyph_index, RID, int64_t, int64_t, int64_t);

	virtual int64_t font_get_char_from_glyph_index(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph_index) const override;
	ORBLIT_VIRTUAL3RC_REQUIRED(int64_t, _font_get_char_from_glyph_index, RID, int64_t, int64_t);

	virtual bool font_has_char(const RID &in_font_rid, int64_t in_char) const override;
	virtual String font_get_supported_chars(const RID &in_font_rid) const override;
	virtual PackedInt32Array font_get_supported_glyphs(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2RC_REQUIRED(bool, _font_has_char, RID, int64_t);
	ORBLIT_VIRTUAL1RC_REQUIRED(String, _font_get_supported_chars, RID);
	ORBLIT_VIRTUAL1RC_REQUIRED(PackedInt32Array, _font_get_supported_glyphs, RID);

	virtual void font_render_range(const RID &in_font, const Vector2i &in_size_arg, int64_t in_start, int64_t in_end_arg) override;
	virtual void font_render_glyph(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_index) override;
	ORBLIT_VIRTUAL4(_font_render_range, RID, const Vector2i &, int64_t, int64_t);
	ORBLIT_VIRTUAL3(_font_render_glyph, RID, const Vector2i &, int64_t);

	virtual void font_draw_glyph(const RID &in_font, const RID &in_canvas, int64_t in_size_arg, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color = Color(1, 1, 1), float in_oversampling = 0.0) const override;
	virtual void font_draw_glyph_outline(const RID &in_font, const RID &in_canvas, int64_t in_size_arg, int64_t in_outline_size, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color = Color(1, 1, 1), float in_oversampling = 0.0) const override;
	ORBLIT_VIRTUAL7C_REQUIRED(_font_draw_glyph, RID, RID, int64_t, const Vector2 &, int64_t, const Color &, float);
	ORBLIT_VIRTUAL8C_REQUIRED(_font_draw_glyph_outline, RID, RID, int64_t, int64_t, const Vector2 &, int64_t, const Color &, float);

	virtual bool font_is_language_supported(const RID &in_font_rid, const String &in_language) const override;
	virtual void font_set_language_support_override(const RID &in_font_rid, const String &in_language, bool in_supported) override;
	virtual bool font_get_language_support_override(const RID &in_font_rid, const String &in_language) override;
	virtual void font_remove_language_support_override(const RID &in_font_rid, const String &in_language) override;
	virtual PackedStringArray font_get_language_support_overrides(const RID &in_font_rid) override;
	ORBLIT_VIRTUAL2RC(bool, _font_is_language_supported, RID, const String &);
	ORBLIT_VIRTUAL3(_font_set_language_support_override, RID, const String &, bool);
	ORBLIT_VIRTUAL2R(bool, _font_get_language_support_override, RID, const String &);
	ORBLIT_VIRTUAL2(_font_remove_language_support_override, RID, const String &);
	ORBLIT_VIRTUAL1R(PackedStringArray, _font_get_language_support_overrides, RID);

	virtual bool font_is_script_supported(const RID &in_font_rid, const String &in_script) const override;
	virtual void font_set_script_support_override(const RID &in_font_rid, const String &in_script, bool in_supported) override;
	virtual bool font_get_script_support_override(const RID &in_font_rid, const String &in_script) override;
	virtual void font_remove_script_support_override(const RID &in_font_rid, const String &in_script) override;
	virtual PackedStringArray font_get_script_support_overrides(const RID &in_font_rid) override;
	ORBLIT_VIRTUAL2RC(bool, _font_is_script_supported, RID, const String &);
	ORBLIT_VIRTUAL3(_font_set_script_support_override, RID, const String &, bool);
	ORBLIT_VIRTUAL2R(bool, _font_get_script_support_override, RID, const String &);
	ORBLIT_VIRTUAL2(_font_remove_script_support_override, RID, const String &);
	ORBLIT_VIRTUAL1R(PackedStringArray, _font_get_script_support_overrides, RID);

	virtual void font_set_opentype_feature_overrides(const RID &in_font_rid, const Dictionary &in_overrides) override;
	virtual Dictionary font_get_opentype_feature_overrides(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL2(_font_set_opentype_feature_overrides, RID, const Dictionary &);
	ORBLIT_VIRTUAL1RC(Dictionary, _font_get_opentype_feature_overrides, RID);

	virtual Dictionary font_supported_feature_list(const RID &in_font_rid) const override;
	virtual Dictionary font_supported_variation_list(const RID &in_font_rid) const override;
	ORBLIT_VIRTUAL1RC(Dictionary, _font_supported_feature_list, RID);
	ORBLIT_VIRTUAL1RC(Dictionary, _font_supported_variation_list, RID);

	virtual void reference_oversampling_level(double in_oversampling) override;
	virtual void unreference_oversampling_level(double in_oversampling) override;
	ORBLIT_VIRTUAL1(_reference_oversampling_level, double);
	ORBLIT_VIRTUAL1(_unreference_oversampling_level, double);

	virtual Vector2 get_hex_code_box_size(int64_t in_size_arg, int64_t in_index) const override;
	virtual void draw_hex_code_box(const RID &in_canvas, int64_t in_size_arg, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color) const override;
	ORBLIT_VIRTUAL2RC(Vector2, _get_hex_code_box_size, int64_t, int64_t);
	ORBLIT_VIRTUAL5C(_draw_hex_code_box, RID, int64_t, const Vector2 &, int64_t, const Color &);

	/* Shaped text buffer interface */

	virtual RID create_shaped_text(Direction in_direction = DIRECTION_AUTO, Orientation in_orientation = ORIENTATION_HORIZONTAL) override;
	ORBLIT_VIRTUAL2R_REQUIRED(RID, _create_shaped_text, Direction, Orientation);

	virtual void shaped_text_clear(const RID &in_shaped) override;
	ORBLIT_VIRTUAL1_REQUIRED(_shaped_text_clear, RID);

	virtual RID shaped_text_duplicate(const RID &in_shaped) override;
	ORBLIT_VIRTUAL1R_REQUIRED(RID, _shaped_text_duplicate, RID);

	virtual void shaped_text_set_direction(const RID &in_shaped, Direction in_direction = DIRECTION_AUTO) override;
	virtual Direction shaped_text_get_direction(const RID &in_shaped) const override;
	virtual Direction shaped_text_get_inferred_direction(const RID &in_shaped) const override;
	ORBLIT_VIRTUAL2(_shaped_text_set_direction, RID, Direction);
	ORBLIT_VIRTUAL1RC(Direction, _shaped_text_get_direction, RID);
	ORBLIT_VIRTUAL1RC(Direction, _shaped_text_get_inferred_direction, RID);

	virtual void shaped_text_set_bidi_override(const RID &in_shaped, const Array &in_override) override;
	ORBLIT_VIRTUAL2(_shaped_text_set_bidi_override, RID, const Array &);

	virtual void shaped_text_set_custom_punctuation(const RID &in_shaped, const String &in_punct) override;
	virtual String shaped_text_get_custom_punctuation(const RID &in_shaped) const override;
	ORBLIT_VIRTUAL2(_shaped_text_set_custom_punctuation, RID, String);
	ORBLIT_VIRTUAL1RC(String, _shaped_text_get_custom_punctuation, RID);

	virtual void shaped_text_set_custom_ellipsis(const RID &in_shaped, int64_t in_char) override;
	virtual int64_t shaped_text_get_custom_ellipsis(const RID &in_shaped) const override;
	ORBLIT_VIRTUAL2(_shaped_text_set_custom_ellipsis, RID, int64_t);
	ORBLIT_VIRTUAL1RC(int64_t, _shaped_text_get_custom_ellipsis, RID);

	virtual void shaped_text_set_orientation(const RID &in_shaped, Orientation in_orientation = ORIENTATION_HORIZONTAL) override;
	virtual Orientation shaped_text_get_orientation(const RID &in_shaped) const override;
	ORBLIT_VIRTUAL2(_shaped_text_set_orientation, RID, Orientation);
	ORBLIT_VIRTUAL1RC(Orientation, _shaped_text_get_orientation, RID);

	virtual void shaped_text_set_preserve_invalid(const RID &in_shaped, bool in_enabled) override;
	virtual bool shaped_text_get_preserve_invalid(const RID &in_shaped) const override;
	ORBLIT_VIRTUAL2(_shaped_text_set_preserve_invalid, RID, bool);
	ORBLIT_VIRTUAL1RC(bool, _shaped_text_get_preserve_invalid, RID);

	virtual void shaped_text_set_preserve_control(const RID &in_shaped, bool in_enabled) override;
	virtual bool shaped_text_get_preserve_control(const RID &in_shaped) const override;
	ORBLIT_VIRTUAL2(_shaped_text_set_preserve_control, RID, bool);
	ORBLIT_VIRTUAL1RC(bool, _shaped_text_get_preserve_control, RID);

	virtual void shaped_text_set_spacing(const RID &in_shaped, SpacingType in_spacing, int64_t in_value) override;
	virtual int64_t shaped_text_get_spacing(const RID &in_shaped, SpacingType in_spacing) const override;
	ORBLIT_VIRTUAL3(_shaped_text_set_spacing, RID, SpacingType, int64_t);
	ORBLIT_VIRTUAL2RC(int64_t, _shaped_text_get_spacing, RID, SpacingType);

	virtual bool shaped_text_add_string(const RID &in_shaped, const String &in_text, const TypedArray<RID> &in_fonts, int64_t in_size_arg, const Dictionary &in_opentype_features = Dictionary(), const String &in_language = "", const Variant &in_meta = Variant()) override;
	virtual bool shaped_text_add_object(const RID &in_shaped, const Variant &in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align = INLINE_ALIGNMENT_CENTER, int64_t in_length_arg = 1, double in_baseline = 0.0) override;
	virtual bool shaped_text_resize_object(const RID &in_shaped, const Variant &in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align = INLINE_ALIGNMENT_CENTER, double in_baseline = 0.0) override;
	virtual bool shaped_text_has_object(const RID &in_shaped, const Variant &in_key) const override;
	ORBLIT_VIRTUAL7R_REQUIRED(bool, _shaped_text_add_string, RID, const String &, const TypedArray<RID> &, int64_t, const Dictionary &, const String &, const Variant &);
	ORBLIT_VIRTUAL6R_REQUIRED(bool, _shaped_text_add_object, RID, const Variant &, const Size2 &, InlineAlignment, int64_t, double);
	ORBLIT_VIRTUAL5R_REQUIRED(bool, _shaped_text_resize_object, RID, const Variant &, const Size2 &, InlineAlignment, double);
	ORBLIT_VIRTUAL2RC_REQUIRED(bool, _shaped_text_has_object, RID, const Variant &);

	virtual String shaped_get_text(const RID &in_shaped) const override;
	ORBLIT_VIRTUAL1RC_REQUIRED(String, _shaped_get_text, RID);

	virtual int64_t shaped_get_span_count(const RID &in_shaped) const override;
	virtual Variant shaped_get_span_meta(const RID &in_shaped, int64_t in_index) const override;
	virtual Variant shaped_get_span_embedded_object(const RID &in_shaped, int64_t in_index) const override;
	virtual String shaped_get_span_text(const RID &in_shaped, int64_t in_index) const override;
	virtual Variant shaped_get_span_object(const RID &in_shaped, int64_t in_index) const override;
	virtual void shaped_set_span_update_font(const RID &in_shaped, int64_t in_index, const TypedArray<RID> &in_fonts, int64_t in_size_arg, const Dictionary &in_opentype_features = Dictionary()) override;
	ORBLIT_VIRTUAL1RC_REQUIRED(int64_t, _shaped_get_span_count, RID);
	ORBLIT_VIRTUAL2RC_REQUIRED(Variant, _shaped_get_span_meta, RID, int64_t);
	ORBLIT_VIRTUAL2RC_REQUIRED(Variant, _shaped_get_span_embedded_object, RID, int64_t);
	ORBLIT_VIRTUAL2RC_REQUIRED(String, _shaped_get_span_text, RID, int64_t);
	ORBLIT_VIRTUAL2RC_REQUIRED(Variant, _shaped_get_span_object, RID, int64_t);
	ORBLIT_VIRTUAL5_REQUIRED(_shaped_set_span_update_font, RID, int64_t, const TypedArray<RID> &, int64_t, const Dictionary &);

	virtual int64_t shaped_get_run_count(const RID &in_shaped) const override;
	virtual String shaped_get_run_text(const RID &in_shaped, int64_t in_index) const override;
	virtual Vector2i shaped_get_run_range(const RID &in_shaped, int64_t in_index) const override;
	virtual Vector2i shaped_get_run_glyph_range(const RID &in_shaped, int64_t in_index) const override;
	virtual RID shaped_get_run_font_rid(const RID &in_shaped, int64_t in_index) const override;
	virtual int shaped_get_run_font_size(const RID &in_shaped, int64_t in_index) const override;
	virtual String shaped_get_run_language(const RID &in_shaped, int64_t in_index) const override;
	virtual Direction shaped_get_run_direction(const RID &in_shaped, int64_t in_index) const override;
	virtual Variant shaped_get_run_object(const RID &in_shaped, int64_t in_index) const override;
	ORBLIT_VIRTUAL1RC(int64_t, _shaped_get_run_count, RID);
	ORBLIT_VIRTUAL2RC(String, _shaped_get_run_text, RID, int64_t);
	ORBLIT_VIRTUAL2RC(Vector2i, _shaped_get_run_range, RID, int64_t);
	ORBLIT_VIRTUAL2RC(Vector2i, _shaped_get_run_glyph_range, RID, int64_t);
	ORBLIT_VIRTUAL2RC(RID, _shaped_get_run_font_rid, RID, int64_t);
	ORBLIT_VIRTUAL2RC(int, _shaped_get_run_font_size, RID, int64_t);
	ORBLIT_VIRTUAL2RC(String, _shaped_get_run_language, RID, int64_t);
	ORBLIT_VIRTUAL2RC(Direction, _shaped_get_run_direction, RID, int64_t);
	ORBLIT_VIRTUAL2RC(Variant, _shaped_get_run_object, RID, int64_t);

	virtual RID shaped_text_substr(const RID &in_shaped, int64_t in_start, int64_t in_length_arg) const override;
	virtual RID shaped_text_get_parent(const RID &in_shaped) const override;
	ORBLIT_VIRTUAL3RC_REQUIRED(RID, _shaped_text_substr, RID, int64_t, int64_t);
	ORBLIT_VIRTUAL1RC_REQUIRED(RID, _shaped_text_get_parent, RID);

	virtual double shaped_text_fit_to_width(const RID &in_shaped, double in_width_arg, BitField<TextSystem::JustificationFlag> in_jst_flags = JUSTIFICATION_WORD_BOUND | JUSTIFICATION_KASHIDA) override;
	virtual double shaped_text_tab_align(const RID &in_shaped, const PackedFloat32Array &in_tab_stops) override;
	ORBLIT_VIRTUAL3R(double, _shaped_text_fit_to_width, RID, double, BitField<TextSystem::JustificationFlag>);
	ORBLIT_VIRTUAL2R(double, _shaped_text_tab_align, RID, const PackedFloat32Array &);

	virtual bool shaped_text_shape(const RID &in_shaped) override;
	virtual bool shaped_text_update_breaks(const RID &in_shaped) override;
	virtual bool shaped_text_update_justification_ops(const RID &in_shaped) override;
	ORBLIT_VIRTUAL1R_REQUIRED(bool, _shaped_text_shape, RID);
	ORBLIT_VIRTUAL1R(bool, _shaped_text_update_breaks, RID);
	ORBLIT_VIRTUAL1R(bool, _shaped_text_update_justification_ops, RID);

	virtual bool shaped_text_is_ready(const RID &in_shaped) const override;
	ORBLIT_VIRTUAL1RC_REQUIRED(bool, _shaped_text_is_ready, RID);

	virtual const Glyph *shaped_text_get_glyphs(const RID &in_shaped) const override;
	virtual const Glyph *shaped_text_sort_logical(const RID &in_shaped) override;
	virtual int64_t shaped_text_get_glyph_count(const RID &in_shaped) const override;
	ORBLIT_VIRTUAL1RC_REQUIRED(NativeExtensionPtr<const Glyph>, _shaped_text_get_glyphs, RID);
	ORBLIT_VIRTUAL1R_REQUIRED(NativeExtensionPtr<const Glyph>, _shaped_text_sort_logical, RID);
	ORBLIT_VIRTUAL1RC_REQUIRED(int64_t, _shaped_text_get_glyph_count, RID);

	virtual Vector2i shaped_text_get_range(const RID &in_shaped) const override;
	ORBLIT_VIRTUAL1RC_REQUIRED(Vector2i, _shaped_text_get_range, RID);

	virtual PackedInt32Array shaped_text_get_line_breaks_adv(const RID &in_shaped, const PackedFloat32Array &in_width_arg, int64_t in_start = 0, bool in_once = true, BitField<TextSystem::LineBreakFlag> in_break_flags = BREAK_MANDATORY | BREAK_WORD_BOUND) const override;
	virtual PackedInt32Array shaped_text_get_line_breaks(const RID &in_shaped, double in_width_arg, int64_t in_start = 0, BitField<TextSystem::LineBreakFlag> in_break_flags = BREAK_MANDATORY | BREAK_WORD_BOUND) const override;
	virtual PackedInt32Array shaped_text_get_word_breaks(const RID &in_shaped, BitField<TextSystem::GraphemeFlag> in_grapheme_flags = GRAPHEME_IS_SPACE | GRAPHEME_IS_PUNCTUATION, BitField<TextSystem::GraphemeFlag> in_skip_grapheme_flags = GRAPHEME_IS_VIRTUAL) const override;
	ORBLIT_VIRTUAL5RC(PackedInt32Array, _shaped_text_get_line_breaks_adv, RID, const PackedFloat32Array &, int64_t, bool, BitField<TextSystem::LineBreakFlag>);
	ORBLIT_VIRTUAL4RC(PackedInt32Array, _shaped_text_get_line_breaks, RID, double, int64_t, BitField<TextSystem::LineBreakFlag>);
	ORBLIT_VIRTUAL3RC(PackedInt32Array, _shaped_text_get_word_breaks, RID, BitField<TextSystem::GraphemeFlag>, BitField<TextSystem::GraphemeFlag>);

	virtual int64_t shaped_text_get_trim_pos(const RID &in_shaped) const override;
	virtual int64_t shaped_text_get_ellipsis_pos(const RID &in_shaped) const override;
	virtual const Glyph *shaped_text_get_ellipsis_glyphs(const RID &in_shaped) const override;
	virtual int64_t shaped_text_get_ellipsis_glyph_count(const RID &in_shaped) const override;
	ORBLIT_VIRTUAL1RC_REQUIRED(int64_t, _shaped_text_get_trim_pos, RID);
	ORBLIT_VIRTUAL1RC_REQUIRED(int64_t, _shaped_text_get_ellipsis_pos, RID);
	ORBLIT_VIRTUAL1RC_REQUIRED(NativeExtensionPtr<const Glyph>, _shaped_text_get_ellipsis_glyphs, RID);
	ORBLIT_VIRTUAL1RC_REQUIRED(int64_t, _shaped_text_get_ellipsis_glyph_count, RID);

	virtual void shaped_text_overrun_trim_to_width(const RID &in_shaped, double in_width_arg, BitField<TextSystem::TextOverrunFlag> in_trim_flags) override;
	ORBLIT_VIRTUAL3(_shaped_text_overrun_trim_to_width, RID, double, BitField<TextSystem::TextOverrunFlag>);

	virtual Array shaped_text_get_objects(const RID &in_shaped) const override;
	virtual Rect2 shaped_text_get_object_rect(const RID &in_shaped, const Variant &in_key) const override;
	virtual Vector2i shaped_text_get_object_range(const RID &in_shaped, const Variant &in_key) const override;
	virtual int64_t shaped_text_get_object_glyph(const RID &in_shaped, const Variant &in_key) const override;
	ORBLIT_VIRTUAL1RC_REQUIRED(Array, _shaped_text_get_objects, RID);
	ORBLIT_VIRTUAL2RC_REQUIRED(Rect2, _shaped_text_get_object_rect, RID, const Variant &);
	ORBLIT_VIRTUAL2RC_REQUIRED(Vector2i, _shaped_text_get_object_range, RID, const Variant &);
	ORBLIT_VIRTUAL2RC_REQUIRED(int64_t, _shaped_text_get_object_glyph, RID, const Variant &);

	virtual Size2 shaped_text_get_size(const RID &in_shaped) const override;
	virtual double shaped_text_get_ascent(const RID &in_shaped) const override;
	virtual double shaped_text_get_descent(const RID &in_shaped) const override;
	virtual double shaped_text_get_width(const RID &in_shaped) const override;
	virtual double shaped_text_get_underline_position(const RID &in_shaped) const override;
	virtual double shaped_text_get_underline_thickness(const RID &in_shaped) const override;
	ORBLIT_VIRTUAL1RC_REQUIRED(Size2, _shaped_text_get_size, RID);
	ORBLIT_VIRTUAL1RC_REQUIRED(double, _shaped_text_get_ascent, RID);
	ORBLIT_VIRTUAL1RC_REQUIRED(double, _shaped_text_get_descent, RID);
	ORBLIT_VIRTUAL1RC_REQUIRED(double, _shaped_text_get_width, RID);
	ORBLIT_VIRTUAL1RC_REQUIRED(double, _shaped_text_get_underline_position, RID);
	ORBLIT_VIRTUAL1RC_REQUIRED(double, _shaped_text_get_underline_thickness, RID);

	virtual Direction shaped_text_get_dominant_direction_in_range(const RID &in_shaped, int64_t in_start, int64_t in_end_arg) const override;
	ORBLIT_VIRTUAL3RC(int64_t, _shaped_text_get_dominant_direction_in_range, RID, int64_t, int64_t);

	virtual CaretInfo shaped_text_get_carets(const RID &in_shaped, int64_t in_position) const override;
	virtual Vector<Vector2> shaped_text_get_selection(const RID &in_shaped, int64_t in_start, int64_t in_end_arg) const override;
	ORBLIT_VIRTUAL3C(_shaped_text_get_carets, RID, int64_t, NativeExtensionPtr<CaretInfo>);
	ORBLIT_VIRTUAL3RC(Vector<Vector2>, _shaped_text_get_selection, RID, int64_t, int64_t);

	virtual int64_t shaped_text_hit_test_grapheme(const RID &in_shaped, double in_coords) const override;
	virtual int64_t shaped_text_hit_test_position(const RID &in_shaped, double in_coords) const override;
	ORBLIT_VIRTUAL2RC(int64_t, _shaped_text_hit_test_grapheme, RID, double);
	ORBLIT_VIRTUAL2RC(int64_t, _shaped_text_hit_test_position, RID, double);

	virtual void shaped_text_draw(const RID &in_shaped, const RID &in_canvas, const Vector2 &in_pos_arg, double in_clip_l = -1.0, double in_clip_r = -1.0, const Color &in_color = Color(1, 1, 1), float in_oversampling = 0.0) const override;
	virtual void shaped_text_draw_outline(const RID &in_shaped, const RID &in_canvas, const Vector2 &in_pos_arg, double in_clip_l = -1.0, double in_clip_r = -1.0, int64_t in_outline_size = 1, const Color &in_color = Color(1, 1, 1), float in_oversampling = 0.0) const override;
	ORBLIT_VIRTUAL7C(_shaped_text_draw, RID, RID, const Vector2 &, double, double, const Color &, float);
	ORBLIT_VIRTUAL8C(_shaped_text_draw_outline, RID, RID, const Vector2 &, double, double, int64_t, const Color &, float);

	virtual Vector2 shaped_text_get_grapheme_bounds(const RID &in_shaped, int64_t in_pos_arg) const override;
	virtual int64_t shaped_text_next_grapheme_pos(const RID &in_shaped, int64_t in_pos_arg) const override;
	virtual int64_t shaped_text_prev_grapheme_pos(const RID &in_shaped, int64_t in_pos_arg) const override;
	ORBLIT_VIRTUAL2RC(Vector2, _shaped_text_get_grapheme_bounds, RID, int64_t);
	ORBLIT_VIRTUAL2RC(int64_t, _shaped_text_next_grapheme_pos, RID, int64_t);
	ORBLIT_VIRTUAL2RC(int64_t, _shaped_text_prev_grapheme_pos, RID, int64_t);

	virtual PackedInt32Array shaped_text_get_character_breaks(const RID &in_shaped) const override;
	virtual int64_t shaped_text_next_character_pos(const RID &in_shaped, int64_t in_pos_arg) const override;
	virtual int64_t shaped_text_prev_character_pos(const RID &in_shaped, int64_t in_pos_arg) const override;
	virtual int64_t shaped_text_closest_character_pos(const RID &in_shaped, int64_t in_pos_arg) const override;
	ORBLIT_VIRTUAL1RC(PackedInt32Array, _shaped_text_get_character_breaks, RID);
	ORBLIT_VIRTUAL2RC(int64_t, _shaped_text_next_character_pos, RID, int64_t);
	ORBLIT_VIRTUAL2RC(int64_t, _shaped_text_prev_character_pos, RID, int64_t);
	ORBLIT_VIRTUAL2RC(int64_t, _shaped_text_closest_character_pos, RID, int64_t);

	virtual String strip_diacritics(const String &in_string_arg) const override;
	ORBLIT_VIRTUAL1RC(String, _strip_diacritics, const String &);

	virtual PackedInt32Array string_get_word_breaks(const String &in_string_arg, const String &in_language = "", int64_t in_chars_per_line = 0) const override;
	ORBLIT_VIRTUAL3RC(PackedInt32Array, _string_get_word_breaks, const String &, const String &, int64_t);

	virtual PackedInt32Array string_get_character_breaks(const String &in_string_arg, const String &in_language = "") const override;
	ORBLIT_VIRTUAL2RC(PackedInt32Array, _string_get_character_breaks, const String &, const String &);

	virtual bool is_valid_identifier(const String &in_string_arg) const override;
	ORBLIT_VIRTUAL1RC(bool, _is_valid_identifier, const String &);
	virtual bool is_valid_letter(uint64_t in_unicode) const override;
	ORBLIT_VIRTUAL1RC(bool, _is_valid_letter, uint64_t);

	virtual String string_to_upper(const String &in_string_arg, const String &in_language = "") const override;
	virtual String string_to_lower(const String &in_string_arg, const String &in_language = "") const override;
	virtual String string_to_title(const String &in_string_arg, const String &in_language = "") const override;
	ORBLIT_VIRTUAL2RC(String, _string_to_upper, const String &, const String &);
	ORBLIT_VIRTUAL2RC(String, _string_to_lower, const String &, const String &);
	ORBLIT_VIRTUAL2RC(String, _string_to_title, const String &, const String &);

	TypedArray<Vector3i> parse_structured_text(StructuredTextParser in_parser_type, const Array &in_args, const String &in_text) const;
	ORBLIT_VIRTUAL3RC(TypedArray<Vector3i>, _parse_structured_text, StructuredTextParser, const Array &, const String &);

	virtual int64_t is_confusable(const String &in_string_arg, const PackedStringArray &in_dict_arg) const override;
	virtual bool spoof_check(const String &in_string_arg) const override;
	ORBLIT_VIRTUAL2RC(int64_t, _is_confusable, const String &, const PackedStringArray &);
	ORBLIT_VIRTUAL1RC(bool, _spoof_check, const String &);

	virtual void cleanup() override;
	ORBLIT_VIRTUAL0(_cleanup);

	TextSystemExtension();
	~TextSystemExtension();
};
