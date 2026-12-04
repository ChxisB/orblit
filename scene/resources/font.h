/**************************************************************************/
/*  font.h                                                                */

#pragma once

#include "core/containers/lru.h"
#include "core/io/resource.h"
#include "core/variant/typed_array.h"
#include "systems/text/text_system.h"

class TextLine;
class TextParagraph;

/*************************************************************************/
/*  Font                                                                 */
/*************************************************************************/

class Font : public Resource {
	ORBLIT_CLASS(Font, Resource);

	struct ShapedTextKey {
		String text;
		int font_size = 14;
		float width = 0.f;
		BitField<TextSystem::JustificationFlag> jst_flags = TextSystem::JUSTIFICATION_NONE;
		BitField<TextSystem::LineBreakFlag> brk_flags = TextSystem::BREAK_MANDATORY;
		TextSystem::Direction direction = TextSystem::DIRECTION_AUTO;
		TextSystem::Orientation orientation = TextSystem::ORIENTATION_HORIZONTAL;

		bool operator==(const ShapedTextKey &in_b_arg) const {
			return (font_size == in_b_arg.font_size) && (width == in_b_arg.width) && (jst_flags == in_b_arg.jst_flags) && (brk_flags == in_b_arg.brk_flags) && (direction == in_b_arg.direction) && (orientation == in_b_arg.orientation) && (text == in_b_arg.text);
		}

		ShapedTextKey() {}
		ShapedTextKey(const String &in_text, int in_font_size, float in_width_arg, BitField<TextSystem::JustificationFlag> in_jst_flags, BitField<TextSystem::LineBreakFlag> in_brk_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation) {
			text = in_text;
			font_size = in_font_size;
			width = in_width_arg;
			jst_flags = in_jst_flags;
			brk_flags = in_brk_flags;
			direction = in_direction;
			orientation = in_orientation;
		}
	};

	struct ShapedTextKeyHasher {
		_FORCE_INLINE_ static uint32_t hash(const ShapedTextKey &in_a_arg) {
			uint32_t hash = in_a_arg.text.hash();
			hash = hash_murmur3_one_32(in_a_arg.font_size, hash);
			hash = hash_murmur3_one_float(in_a_arg.width, hash);
			hash = hash_murmur3_one_32(in_a_arg.brk_flags | (in_a_arg.jst_flags << 6) | (in_a_arg.direction << 12) | (in_a_arg.orientation << 15), hash);
			return hash_fmix32(hash);
		}
	};

	// Shaped string cache.
	mutable LRUCache<ShapedTextKey, Ref<TextLine>, ShapedTextKeyHasher> cache;
	mutable LRUCache<ShapedTextKey, Ref<TextParagraph>, ShapedTextKeyHasher> cache_wrap;

protected:
	// Output.
	mutable TypedArray<RID> rids;
	mutable bool dirty_rids = true;

	// Fallbacks.
	static constexpr int MAX_FALLBACK_DEPTH = 64;
	TypedArray<Font> fallbacks;

	static void register_members();

	virtual void _update_rids_fb(const Font *in_f, int in_depth) const;
	virtual void _update_rids() const;
	virtual void reset_state() override;

public:
	virtual bool _is_cyclic(const Ref<Font> &in_f, int in_depth) const;
	virtual bool _is_base_cyclic(const Ref<Font> &in_f, int in_depth) const;
	virtual void _invalidate_rids();

	static constexpr int DEFAULT_FONT_SIZE = 16;

	// Fallbacks.
	virtual void set_fallbacks(const TypedArray<Font> &in_fallbacks);
	virtual TypedArray<Font> get_fallbacks() const;

	// Output.
	virtual RID find_variation(const Dictionary &in_variation_coordinates, int in_face_index = 0, float in_strength = 0.0, Transform2D in_transform = Transform2D(), int in_spacing_top = 0, int in_spacing_bottom = 0, int in_spacing_space = 0, int in_spacing_glyph = 0, float in_baseline_offset = 0.0, int64_t in_palette_index = 0, const Vector<Color> &in_custom_colors = Vector<Color>()) const { return RID(); }
	virtual RID _get_rid() const { return RID(); }
	virtual TypedArray<RID> get_rids() const;

	// Font metrics.
	virtual real_t get_height(int in_font_size) const;
	virtual real_t get_ascent(int in_font_size) const;
	virtual real_t get_descent(int in_font_size) const;
	virtual real_t get_underline_position(int in_font_size) const;
	virtual real_t get_underline_thickness(int in_font_size) const;

	virtual String get_font_name() const;
	virtual String get_font_style_name() const;
	virtual Dictionary get_ot_name_strings() const;
	virtual BitField<TextSystem::FontStyle> get_font_style() const;
	virtual int get_font_weight() const;
	virtual int get_font_stretch() const;

	virtual int64_t get_palette_count() const;
	virtual String get_palette_name(int64_t in_index) const;
	virtual Vector<Color> get_palette_colors(int64_t in_index) const;

	virtual int get_spacing(TextSystem::SpacingType in_spacing) const { return 0; }
	virtual Dictionary get_opentype_features() const;

	// Drawing string.
	virtual void set_cache_capacity(int in_single_line, int in_multi_line);

	virtual Size2 get_string_size(const String &in_text, HorizontalAlignment in_alignment = HORIZONTAL_ALIGNMENT_LEFT, float in_width_arg = -1, int in_font_size = DEFAULT_FONT_SIZE, BitField<TextSystem::JustificationFlag> in_jst_flags = TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND, TextSystem::Direction in_direction = TextSystem::DIRECTION_AUTO, TextSystem::Orientation in_orientation = TextSystem::ORIENTATION_HORIZONTAL) const;
	virtual Size2 get_multiline_string_size(const String &in_text, HorizontalAlignment in_alignment = HORIZONTAL_ALIGNMENT_LEFT, float in_width_arg = -1, int in_font_size = DEFAULT_FONT_SIZE, int in_max_lines = -1, BitField<TextSystem::LineBreakFlag> in_brk_flags = TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND, BitField<TextSystem::JustificationFlag> in_jst_flags = TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND, TextSystem::Direction in_direction = TextSystem::DIRECTION_AUTO, TextSystem::Orientation in_orientation = TextSystem::ORIENTATION_HORIZONTAL) const;

	virtual void draw_string(RID in_canvas_item, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment = HORIZONTAL_ALIGNMENT_LEFT, float in_width_arg = -1, int in_font_size = DEFAULT_FONT_SIZE, const Color &in_modulate = Color(1.0, 1.0, 1.0), BitField<TextSystem::JustificationFlag> in_jst_flags = TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND, TextSystem::Direction in_direction = TextSystem::DIRECTION_AUTO, TextSystem::Orientation in_orientation = TextSystem::ORIENTATION_HORIZONTAL, float in_oversampling = 0.0) const;
	virtual void draw_multiline_string(RID in_canvas_item, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment = HORIZONTAL_ALIGNMENT_LEFT, float in_width_arg = -1, int in_font_size = DEFAULT_FONT_SIZE, int in_max_lines = -1, const Color &in_modulate = Color(1.0, 1.0, 1.0), BitField<TextSystem::LineBreakFlag> in_brk_flags = TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND, BitField<TextSystem::JustificationFlag> in_jst_flags = TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND, TextSystem::Direction in_direction = TextSystem::DIRECTION_AUTO, TextSystem::Orientation in_orientation = TextSystem::ORIENTATION_HORIZONTAL, float in_oversampling = 0.0) const;

	virtual void draw_string_outline(RID in_canvas_item, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment = HORIZONTAL_ALIGNMENT_LEFT, float in_width_arg = -1, int in_font_size = DEFAULT_FONT_SIZE, int in_size_arg = 1, const Color &in_modulate = Color(1.0, 1.0, 1.0), BitField<TextSystem::JustificationFlag> in_jst_flags = TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND, TextSystem::Direction in_direction = TextSystem::DIRECTION_AUTO, TextSystem::Orientation in_orientation = TextSystem::ORIENTATION_HORIZONTAL, float in_oversampling = 0.0) const;
	virtual void draw_multiline_string_outline(RID in_canvas_item, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment = HORIZONTAL_ALIGNMENT_LEFT, float in_width_arg = -1, int in_font_size = DEFAULT_FONT_SIZE, int in_max_lines = -1, int in_size_arg = 1, const Color &in_modulate = Color(1.0, 1.0, 1.0), BitField<TextSystem::LineBreakFlag> in_brk_flags = TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND, BitField<TextSystem::JustificationFlag> in_jst_flags = TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND, TextSystem::Direction in_direction = TextSystem::DIRECTION_AUTO, TextSystem::Orientation in_orientation = TextSystem::ORIENTATION_HORIZONTAL, float in_oversampling = 0.0) const;

	// Drawing char.
	virtual Size2 get_char_size(char32_t in_char, int in_font_size = DEFAULT_FONT_SIZE) const;
	virtual real_t draw_char(RID in_canvas_item, const Point2 &in_pos_arg, char32_t in_char, int in_font_size = DEFAULT_FONT_SIZE, const Color &in_modulate = Color(1.0, 1.0, 1.0), float in_oversampling = 0.0) const;
	virtual real_t draw_char_outline(RID in_canvas_item, const Point2 &in_pos_arg, char32_t in_char, int in_font_size = DEFAULT_FONT_SIZE, int in_size_arg = 1, const Color &in_modulate = Color(1.0, 1.0, 1.0), float in_oversampling = 0.0) const;

	// Helper functions.
	virtual bool has_char(char32_t in_char) const;
	virtual String get_supported_chars() const;

	virtual bool is_language_supported(const String &in_language) const;
	virtual bool is_script_supported(const String &in_script) const;

	virtual Dictionary get_supported_feature_list() const;
	virtual Dictionary get_supported_variation_list() const;
	virtual int64_t get_face_count() const;

	Font();
	~Font();
};

/*************************************************************************/
/*  FontFile                                                             */
/*************************************************************************/

class FontFile : public Font {
	ORBLIT_CLASS(FontFile, Font);
	RES_BASE_EXTENSION("fontdata");

	// Font source data.
	const uint8_t *data_ptr = nullptr;
	size_t data_size = 0;
	mutable PackedByteArray data;

	TextSystem::FontAntialiasing antialiasing = TextSystem::FONT_ANTIALIASING_GRAY;
	bool mipmaps = false;
	bool disable_embedded_bitmaps = true;
	bool msdf = false;
	int msdf_pixel_range = 16;
	int msdf_size = 48;
	int fixed_size = 0;
	TextSystem::FixedSizeScaleMode fixed_size_scale_mode = TextSystem::FIXED_SIZE_SCALE_DISABLE;
	bool force_autohinter = false;
	bool modulate_color_glyphs = false;
	bool allow_system_fallback = true;
	TextSystem::Hinting hinting = TextSystem::HINTING_LIGHT;
	TextSystem::SubpixelPositioning subpixel_positioning = TextSystem::SUBPIXEL_POSITIONING_AUTO;
	bool keep_rounding_remainders = true;
	double oversampling_override = 0.0;

	HashMap<String, bool> language_support_overrides;
	HashMap<String, bool> script_support_overrides;
	Dictionary feature_overrides;

	// Cache.
	mutable Vector<RID> cache;

	_FORCE_INLINE_ void _clear_cache();
	_FORCE_INLINE_ bool _ensure_rid(int in_cache_index, int in_make_linked_from = -1) const;

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	virtual void reset_state() override;

public:
	Error _load_bitmap_font(const String &in_path, List<String> *out_image_files);

	Error load_bitmap_font(const String &in_path);
	Error load_dynamic_font(const String &in_path);

	// Font source data.
	virtual void set_data_ptr(const uint8_t *in_data_arg, size_t in_size_arg);
	virtual void set_data(const PackedByteArray &in_data_arg);
	virtual PackedByteArray get_data() const;

	// Common properties.
	virtual void set_font_name(const String &in_name_arg);
	virtual void set_font_style_name(const String &in_name_arg);
	virtual void set_font_style(BitField<TextSystem::FontStyle> in_style);
	virtual void set_font_weight(int in_weight);
	virtual void set_font_stretch(int in_stretch);

	virtual void set_antialiasing(TextSystem::FontAntialiasing in_antialiasing);
	virtual TextSystem::FontAntialiasing get_antialiasing() const;

	virtual void set_disable_embedded_bitmaps(bool in_disable_embedded_bitmaps);
	virtual bool get_disable_embedded_bitmaps() const;

	virtual void set_generate_mipmaps(bool in_generate_mipmaps);
	virtual bool get_generate_mipmaps() const;

	virtual void set_multichannel_signed_distance_field(bool in_msdf);
	virtual bool is_multichannel_signed_distance_field() const;

	virtual void set_msdf_pixel_range(int in_msdf_pixel_range);
	virtual int get_msdf_pixel_range() const;

	virtual void set_msdf_size(int in_msdf_size);
	virtual int get_msdf_size() const;

	virtual void set_fixed_size(int in_fixed_size);
	virtual int get_fixed_size() const;

	virtual void set_fixed_size_scale_mode(TextSystem::FixedSizeScaleMode in_fixed_size_scale_mode);
	virtual TextSystem::FixedSizeScaleMode get_fixed_size_scale_mode() const;

	virtual void set_allow_system_fallback(bool in_allow_system_fallback);
	virtual bool is_allow_system_fallback() const;

	virtual void set_force_autohinter(bool in_force_autohinter);
	virtual bool is_force_autohinter() const;

	virtual void set_modulate_color_glyphs(bool in_modulate);
	virtual bool is_modulate_color_glyphs() const;

	virtual void set_hinting(TextSystem::Hinting in_hinting);
	virtual TextSystem::Hinting get_hinting() const;

	virtual void set_subpixel_positioning(TextSystem::SubpixelPositioning in_subpixel);
	virtual TextSystem::SubpixelPositioning get_subpixel_positioning() const;

	virtual void set_keep_rounding_remainders(bool in_keep_rounding_remainders);
	virtual bool get_keep_rounding_remainders() const;

	virtual void set_oversampling(real_t in_oversampling);
	virtual real_t get_oversampling() const;

	// Cache.
	virtual RID find_variation(const Dictionary &in_variation_coordinates, int in_face_index = 0, float in_strength = 0.0, Transform2D in_transform = Transform2D(), int in_spacing_top = 0, int in_spacing_bottom = 0, int in_spacing_space = 0, int in_spacing_glyph = 0, float in_baseline_offset = 0.0, int64_t in_palette_index = 0, const Vector<Color> &in_custom_colors = Vector<Color>()) const override;
	virtual RID _get_rid() const override;

	virtual int get_cache_count() const;
	virtual void clear_cache();
	virtual void remove_cache(int in_cache_index);

	virtual TypedArray<Vector2i> get_size_cache_list(int in_cache_index) const;
	virtual void clear_size_cache(int in_cache_index);
	virtual void remove_size_cache(int in_cache_index, const Vector2i &in_size_arg);

	virtual void set_variation_coordinates(int in_cache_index, const Dictionary &in_variation_coordinates);
	virtual Dictionary get_variation_coordinates(int in_cache_index) const;

	virtual void set_embolden(int in_cache_index, float in_strength);
	virtual float get_embolden(int in_cache_index) const;

	virtual void set_transform(int in_cache_index, Transform2D in_transform);
	virtual Transform2D get_transform(int in_cache_index) const;

	virtual void set_extra_spacing(int in_cache_index, TextSystem::SpacingType in_spacing, int64_t in_value);
	virtual int64_t get_extra_spacing(int in_cache_index, TextSystem::SpacingType in_spacing) const;

	virtual float get_extra_baseline_offset(int in_cache_index) const;
	virtual void set_extra_baseline_offset(int in_cache_index, float in_baseline_offset);

	virtual void set_face_index(int in_cache_index, int64_t in_index);
	virtual int64_t get_face_index(int in_cache_index) const;

	virtual void set_cache_ascent(int in_cache_index, int in_size_arg, real_t in_ascent);
	virtual real_t get_cache_ascent(int in_cache_index, int in_size_arg) const;

	virtual void set_cache_descent(int in_cache_index, int in_size_arg, real_t in_descent);
	virtual real_t get_cache_descent(int in_cache_index, int in_size_arg) const;

	virtual void set_cache_underline_position(int in_cache_index, int in_size_arg, real_t in_underline_position);
	virtual real_t get_cache_underline_position(int in_cache_index, int in_size_arg) const;

	virtual void set_cache_underline_thickness(int in_cache_index, int in_size_arg, real_t in_underline_thickness);
	virtual real_t get_cache_underline_thickness(int in_cache_index, int in_size_arg) const;

	virtual void set_cache_scale(int in_cache_index, int in_size_arg, real_t in_scale); // Rendering scale for bitmap fonts (e.g. emoji fonts).
	virtual real_t get_cache_scale(int in_cache_index, int in_size_arg) const;

	virtual int get_texture_count(int in_cache_index, const Vector2i &in_size_arg) const;
	virtual void clear_textures(int in_cache_index, const Vector2i &in_size_arg);
	virtual void remove_texture(int in_cache_index, const Vector2i &in_size_arg, int in_texture_index);

	virtual void set_texture_image(int in_cache_index, const Vector2i &in_size_arg, int in_texture_index, const Ref<Image> &in_image_arg);
	virtual Ref<Image> get_texture_image(int in_cache_index, const Vector2i &in_size_arg, int in_texture_index) const;

	virtual void set_texture_offsets(int in_cache_index, const Vector2i &in_size_arg, int in_texture_index, const PackedInt32Array &in_offset_arg);
	virtual PackedInt32Array get_texture_offsets(int in_cache_index, const Vector2i &in_size_arg, int in_texture_index) const;

	virtual PackedInt32Array get_glyph_list(int in_cache_index, const Vector2i &in_size_arg) const;
	virtual void clear_glyphs(int in_cache_index, const Vector2i &in_size_arg);
	virtual void remove_glyph(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph);

	virtual void set_glyph_advance(int in_cache_index, int in_size_arg, int32_t in_glyph, const Vector2 &in_advance);
	virtual Vector2 get_glyph_advance(int in_cache_index, int in_size_arg, int32_t in_glyph) const;

	virtual void set_glyph_offset(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph, const Vector2 &in_offset_arg);
	virtual Vector2 get_glyph_offset(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph) const;

	virtual void set_glyph_size(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph, const Vector2 &in_gl_size);
	virtual Vector2 get_glyph_size(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph) const;

	virtual void set_glyph_uv_rect(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph, const Rect2 &in_uv_rect);
	virtual Rect2 get_glyph_uv_rect(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph) const;

	virtual void set_glyph_texture_idx(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph, int in_texture_idx);
	virtual int get_glyph_texture_idx(int in_cache_index, const Vector2i &in_size_arg, int32_t in_glyph) const;

	virtual TypedArray<Vector2i> get_kerning_list(int in_cache_index, int in_size_arg) const;
	virtual void clear_kerning_map(int in_cache_index, int in_size_arg);
	virtual void remove_kerning(int in_cache_index, int in_size_arg, const Vector2i &in_glyph_pair);

	virtual void set_kerning(int in_cache_index, int in_size_arg, const Vector2i &in_glyph_pair, const Vector2 &in_kerning);
	virtual Vector2 get_kerning(int in_cache_index, int in_size_arg, const Vector2i &in_glyph_pair) const;

	virtual void render_range(int in_cache_index, const Vector2i &in_size_arg, char32_t in_start, char32_t in_end_arg);
	virtual void render_glyph(int in_cache_index, const Vector2i &in_size_arg, int32_t in_index);

	// Language/script support override.
	virtual void set_language_support_override(const String &in_language, bool in_supported);
	virtual bool get_language_support_override(const String &in_language) const;
	virtual void remove_language_support_override(const String &in_language);
	virtual Vector<String> get_language_support_overrides() const;

	virtual void set_script_support_override(const String &in_script, bool in_supported);
	virtual bool get_script_support_override(const String &in_script) const;
	virtual void remove_script_support_override(const String &in_script);
	virtual Vector<String> get_script_support_overrides() const;

	virtual void set_opentype_feature_overrides(const Dictionary &in_overrides);
	virtual Dictionary get_opentype_feature_overrides() const;

	// Base font properties.
	virtual int32_t get_glyph_index(int in_size_arg, char32_t in_char, char32_t in_variation_selector = 0x0000) const;
	virtual char32_t get_char_from_glyph_index(int in_size_arg, int32_t in_glyph_index) const;

	FontFile();
	~FontFile();
};

/*************************************************************************/
/*  FontVariation                                                        */
/*************************************************************************/

class FontVariation : public Font {
	ORBLIT_CLASS(FontVariation, Font);

	struct Variation {
		Dictionary opentype;
		real_t embolden = 0.f;
		int face_index = 0;
		Transform2D transform;
	};

	mutable Ref<Font> theme_font;

	Ref<Font> base_font;

	Variation variation;
	Dictionary opentype_features;
	int extra_spacing[TextSystem::SPACING_MAX];
	float baseline_offset = 0.0;
	int64_t palette_index = 0;
	Vector<Color> custom_colors;

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

	void _validate_palette_index(PropertyInfo &io_property) const;

	virtual void _update_rids() const override;

	virtual void reset_state() override;

public:
	virtual void set_base_font(const Ref<Font> &in_font);
	virtual Ref<Font> get_base_font() const;
	virtual Ref<Font> _get_base_font_or_default() const;

	virtual void set_variation_opentype(const Dictionary &in_coords);
	virtual Dictionary get_variation_opentype() const;

	virtual void set_variation_embolden(float in_strength);
	virtual float get_variation_embolden() const;

	virtual void set_variation_transform(Transform2D in_transform);
	virtual Transform2D get_variation_transform() const;

	virtual void set_variation_face_index(int in_face_index);
	virtual int get_variation_face_index() const;

	virtual void set_opentype_features(const Dictionary &in_features);
	virtual Dictionary get_opentype_features() const override;

	virtual void set_spacing(TextSystem::SpacingType in_spacing, int in_value);
	virtual int get_spacing(TextSystem::SpacingType in_spacing) const override;

	virtual float get_baseline_offset() const;
	virtual void set_baseline_offset(float in_baseline_offset);

	virtual int64_t get_palette_index() const;
	virtual void set_palette_index(int64_t in_palette_index);

	virtual Vector<Color> get_palette_custom_colors() const;
	virtual void set_palette_custom_colors(const Vector<Color> &in_colors);

	// Output.
	virtual RID find_variation(const Dictionary &in_variation_coordinates, int in_face_index = 0, float in_strength = 0.0, Transform2D in_transform = Transform2D(), int in_spacing_top = 0, int in_spacing_bottom = 0, int in_spacing_space = 0, int in_spacing_glyph = 0, float in_baseline_offset = 0.0, int64_t in_palette_index = 0, const Vector<Color> &in_custom_colors = Vector<Color>()) const override;
	virtual RID _get_rid() const override;

	FontVariation();
	~FontVariation();
};

/*************************************************************************/
/*  SystemFont                                                           */
/*************************************************************************/

class SystemFont : public Font {
	ORBLIT_CLASS(SystemFont, Font);

	PackedStringArray names;
	bool italic = false;
	int weight = 400;
	int stretch = 100;

	mutable Ref<Font> theme_font;

	Ref<FontFile> base_font;
	Vector<int> face_indices;
	int ftr_weight = 0;
	int ftr_stretch = 0;
	int ftr_italic = 0;

	TextSystem::FontAntialiasing antialiasing = TextSystem::FONT_ANTIALIASING_GRAY;
	bool mipmaps = false;
	bool disable_embedded_bitmaps = true;
	bool force_autohinter = false;
	bool modulate_color_glyphs = false;
	bool allow_system_fallback = true;
	TextSystem::Hinting hinting = TextSystem::HINTING_LIGHT;
	TextSystem::SubpixelPositioning subpixel_positioning = TextSystem::SUBPIXEL_POSITIONING_AUTO;
	bool keep_rounding_remainders = true;
	double oversampling_override = 0.0;
	bool msdf = false;
	int msdf_pixel_range = 16;
	int msdf_size = 48;

protected:
	static void register_members();

	int _score_face(const FontFile &in_file, const String &in_name) const;
	int _pick_faces(FontFile &io_file, const String &in_name);
	void _set_style_coordinates(const FontFile &in_file);
	void _apply_rendering_settings(FontFile &io_file) const;
	bool _try_load_system_font(const String &in_name);

	virtual void _update_base_font();
	virtual void _update_rids() const override;

	virtual void reset_state() override;

public:
	virtual Ref<Font> get_base_font() const { return base_font; }
	virtual Ref<Font> _get_base_font_or_default() const;

	virtual void set_antialiasing(TextSystem::FontAntialiasing in_antialiasing);
	virtual TextSystem::FontAntialiasing get_antialiasing() const;

	virtual void set_disable_embedded_bitmaps(bool in_disable_embedded_bitmaps);
	virtual bool get_disable_embedded_bitmaps() const;

	virtual void set_generate_mipmaps(bool in_generate_mipmaps);
	virtual bool get_generate_mipmaps() const;

	virtual void set_allow_system_fallback(bool in_allow_system_fallback);
	virtual bool is_allow_system_fallback() const;

	virtual void set_force_autohinter(bool in_force_autohinter);
	virtual bool is_force_autohinter() const;

	virtual void set_modulate_color_glyphs(bool in_modulate);
	virtual bool is_modulate_color_glyphs() const;

	virtual void set_hinting(TextSystem::Hinting in_hinting);
	virtual TextSystem::Hinting get_hinting() const;

	virtual void set_subpixel_positioning(TextSystem::SubpixelPositioning in_subpixel);
	virtual TextSystem::SubpixelPositioning get_subpixel_positioning() const;

	virtual void set_keep_rounding_remainders(bool in_keep_rounding_remainders);
	virtual bool get_keep_rounding_remainders() const;

	virtual void set_oversampling(real_t in_oversampling);
	virtual real_t get_oversampling() const;

	virtual void set_multichannel_signed_distance_field(bool in_msdf);
	virtual bool is_multichannel_signed_distance_field() const;

	virtual void set_msdf_pixel_range(int in_msdf_pixel_range);
	virtual int get_msdf_pixel_range() const;

	virtual void set_msdf_size(int in_msdf_size);
	virtual int get_msdf_size() const;

	virtual void set_font_names(const PackedStringArray &in_names);
	virtual PackedStringArray get_font_names() const;

	virtual void set_font_italic(bool in_italic);
	virtual bool get_font_italic() const;

	virtual void set_font_weight(int in_weight);
	virtual int get_font_weight() const override;

	virtual void set_font_stretch(int in_stretch);
	virtual int get_font_stretch() const override;

	virtual int get_spacing(TextSystem::SpacingType in_spacing) const override;

	virtual RID find_variation(const Dictionary &in_variation_coordinates, int in_face_index = 0, float in_strength = 0.0, Transform2D in_transform = Transform2D(), int in_spacing_top = 0, int in_spacing_bottom = 0, int in_spacing_space = 0, int in_spacing_glyph = 0, float in_baseline_offset = 0.0, int64_t in_palette_index = 0, const Vector<Color> &in_custom_colors = Vector<Color>()) const override;
	virtual RID _get_rid() const override;

	int64_t get_face_count() const override;

	SystemFont();
	~SystemFont();
};
