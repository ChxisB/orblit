/**************************************************************************/
/*  text_system.h                                                         */

#pragma once

#include "core/containers/rid.h"
#include "core/io/image.h"
#include "core/object/ref_counted.h"
#include "core/variant/native_ptr.h"
#include "core/variant/variant.h"

template <typename T>
class TypedArray;

struct Glyph;
struct CaretInfo;

#define OT_TAG(m_c1, m_c2, m_c3, m_c4) ((int32_t)((((uint32_t)(m_c1) & 0xff) << 24) | (((uint32_t)(m_c2) & 0xff) << 16) | (((uint32_t)(m_c3) & 0xff) << 8) | ((uint32_t)(m_c4) & 0xff)))

class TextSystem : public RefCounted {
	ORBLIT_CLASS(TextSystem, RefCounted);

public:
	enum FontAntialiasing {
		FONT_ANTIALIASING_NONE,
		FONT_ANTIALIASING_GRAY,
		FONT_ANTIALIASING_LCD,
	};

	enum FontLCDSubpixelLayout {
		FONT_LCD_SUBPIXEL_LAYOUT_NONE,
		FONT_LCD_SUBPIXEL_LAYOUT_HRGB,
		FONT_LCD_SUBPIXEL_LAYOUT_HBGR,
		FONT_LCD_SUBPIXEL_LAYOUT_VRGB,
		FONT_LCD_SUBPIXEL_LAYOUT_VBGR,
		FONT_LCD_SUBPIXEL_LAYOUT_MAX,
	};

	enum Direction {
		DIRECTION_AUTO,
		DIRECTION_LTR,
		DIRECTION_RTL,
		DIRECTION_INHERITED,
	};

	enum Orientation {
		ORIENTATION_HORIZONTAL,
		ORIENTATION_VERTICAL
	};

	enum JustificationFlag {
		JUSTIFICATION_NONE = 0,
		JUSTIFICATION_KASHIDA = 1 << 0,
		JUSTIFICATION_WORD_BOUND = 1 << 1,
		JUSTIFICATION_TRIM_EDGE_SPACES = 1 << 2,
		JUSTIFICATION_AFTER_LAST_TAB = 1 << 3,
		JUSTIFICATION_CONSTRAIN_ELLIPSIS = 1 << 4,
		JUSTIFICATION_SKIP_LAST_LINE = 1 << 5,
		JUSTIFICATION_SKIP_LAST_LINE_WITH_VISIBLE_CHARS = 1 << 6,
		JUSTIFICATION_DO_NOT_SKIP_SINGLE_LINE = 1 << 7,
	};

	enum VisibleCharactersBehavior {
		VC_CHARS_BEFORE_SHAPING,
		VC_CHARS_AFTER_SHAPING,
		VC_GLYPHS_AUTO,
		VC_GLYPHS_LTR,
		VC_GLYPHS_RTL,
	};

	enum AutowrapMode {
		AUTOWRAP_OFF,
		AUTOWRAP_ARBITRARY,
		AUTOWRAP_WORD,
		AUTOWRAP_WORD_SMART
	};

	enum LineBreakFlag {
		BREAK_NONE = 0,
		BREAK_MANDATORY = 1 << 0,
		BREAK_WORD_BOUND = 1 << 1,
		BREAK_GRAPHEME_BOUND = 1 << 2,
		BREAK_ADAPTIVE = 1 << 3,
		// RESERVED = 1 << 4,
		BREAK_TRIM_INDENT = 1 << 5,
		BREAK_TRIM_START_EDGE_SPACES = 1 << 6,
		BREAK_TRIM_END_EDGE_SPACES = 1 << 7,

		BREAK_TRIM_MASK = BREAK_TRIM_INDENT | BREAK_TRIM_START_EDGE_SPACES | BREAK_TRIM_END_EDGE_SPACES,
	};

	enum OverrunBehavior {
		OVERRUN_NO_TRIMMING,
		OVERRUN_TRIM_CHAR,
		OVERRUN_TRIM_WORD,
		OVERRUN_TRIM_ELLIPSIS,
		OVERRUN_TRIM_WORD_ELLIPSIS,
		OVERRUN_TRIM_ELLIPSIS_FORCE,
		OVERRUN_TRIM_WORD_ELLIPSIS_FORCE,
	};

	enum TextOverrunFlag {
		OVERRUN_NO_TRIM = 0,
		OVERRUN_TRIM = 1 << 0,
		OVERRUN_TRIM_WORD_ONLY = 1 << 1,
		OVERRUN_ADD_ELLIPSIS = 1 << 2,
		OVERRUN_ENFORCE_ELLIPSIS = 1 << 3,
		OVERRUN_JUSTIFICATION_AWARE = 1 << 4,
		OVERRUN_SHORT_STRING_ELLIPSIS = 1 << 5,
	};

	enum GraphemeFlag {
		GRAPHEME_IS_VALID = 1 << 0, // Grapheme is valid.
		GRAPHEME_IS_RTL = 1 << 1, // Grapheme is right-to-left.
		GRAPHEME_IS_VIRTUAL = 1 << 2, // Grapheme is not part of source string (added by fit_to_width function, do not affect caret movement).
		GRAPHEME_IS_SPACE = 1 << 3, // Is whitespace (for justification and word breaks).
		GRAPHEME_IS_BREAK_HARD = 1 << 4, // Is line break (mandatory break, e.g. "\n").
		GRAPHEME_IS_BREAK_SOFT = 1 << 5, // Is line break (optional break, e.g. space).
		GRAPHEME_IS_TAB = 1 << 6, // Is tab or vertical tab.
		GRAPHEME_IS_ELONGATION = 1 << 7, // Elongation (e.g. kashida), grapheme can be duplicated or truncated to fit line to width.
		GRAPHEME_IS_PUNCTUATION = 1 << 8, // Punctuation, except underscore (can be used as word break, but not line break or justifiction).
		GRAPHEME_IS_UNDERSCORE = 1 << 9, // Underscore (can be used as word break).
		GRAPHEME_IS_CONNECTED = 1 << 10, // Connected to previous grapheme.
		GRAPHEME_IS_SAFE_TO_INSERT_TATWEEL = 1 << 11, // It is safe to insert a U+0640 before this grapheme for elongation.
		GRAPHEME_IS_EMBEDDED_OBJECT = 1 << 12, // Grapheme is an object replacement character for the embedded object.
		GRAPHEME_IS_SOFT_HYPHEN = 1 << 13, // Grapheme is a soft hyphen.
	};

	enum Hinting {
		HINTING_NONE,
		HINTING_LIGHT,
		HINTING_NORMAL
	};

	enum SubpixelPositioning {
		SUBPIXEL_POSITIONING_DISABLED = 0,
		SUBPIXEL_POSITIONING_AUTO = 1,
		SUBPIXEL_POSITIONING_ONE_HALF = 2,
		SUBPIXEL_POSITIONING_ONE_QUARTER = 3,

		SUBPIXEL_POSITIONING_ONE_HALF_MAX_SIZE = 20,
		SUBPIXEL_POSITIONING_ONE_QUARTER_MAX_SIZE = 16,
	};

	enum Feature {
		FEATURE_SIMPLE_LAYOUT = 1 << 0,
		FEATURE_BIDI_LAYOUT = 1 << 1,
		FEATURE_VERTICAL_LAYOUT = 1 << 2,
		FEATURE_SHAPING = 1 << 3,
		FEATURE_KASHIDA_JUSTIFICATION = 1 << 4,
		FEATURE_BREAK_ITERATORS = 1 << 5,
		FEATURE_FONT_BITMAP = 1 << 6,
		FEATURE_FONT_DYNAMIC = 1 << 7,
		FEATURE_FONT_MSDF = 1 << 8,
		FEATURE_FONT_SYSTEM = 1 << 9,
		FEATURE_FONT_VARIABLE = 1 << 10,
		FEATURE_CONTEXT_SENSITIVE_CASE_CONVERSION = 1 << 11,
		FEATURE_USE_SUPPORT_DATA = 1 << 12,
		FEATURE_UNICODE_IDENTIFIERS = 1 << 13,
		FEATURE_UNICODE_SECURITY = 1 << 14,
	};

	enum ContourPointTag {
		CONTOUR_CURVE_TAG_ON = 0x01,
		CONTOUR_CURVE_TAG_OFF_CONIC = 0x00,
		CONTOUR_CURVE_TAG_OFF_CUBIC = 0x02
	};

	enum SpacingType {
		SPACING_GLYPH,
		SPACING_SPACE,
		SPACING_TOP,
		SPACING_BOTTOM,
		SPACING_MAX,
	};

	enum FontStyle {
		FONT_BOLD = 1 << 0,
		FONT_ITALIC = 1 << 1,
		FONT_FIXED_WIDTH = 1 << 2,
	};

	enum StructuredTextParser {
		STRUCTURED_TEXT_DEFAULT,
		STRUCTURED_TEXT_URI,
		STRUCTURED_TEXT_FILE,
		STRUCTURED_TEXT_EMAIL,
		STRUCTURED_TEXT_LIST,
		STRUCTURED_TEXT_SOURCE_CODE,
		STRUCTURED_TEXT_CUSTOM
	};

	enum FixedSizeScaleMode {
		FIXED_SIZE_SCALE_DISABLE,
		FIXED_SIZE_SCALE_INTEGER_ONLY,
		FIXED_SIZE_SCALE_ENABLED,
	};

	void _draw_hex_code_box_number(const RID &in_canvas, int64_t in_size_arg, const Vector2 &in_pos_arg, uint8_t in_index, const Color &in_color) const;

protected:
	static double vp_oversampling;
	HashMap<char32_t, char32_t> diacritics_map;
	void _diacritics_map_add(const String &in_from, char32_t in_to);
	void _init_diacritics_map();

	static void register_members();

public:
	static BitField<TextOverrunFlag> get_overrun_flags_from_behavior(OverrunBehavior in_behavior);

	virtual bool has_feature(Feature in_feature) const = 0;
	virtual String get_name() const = 0;
	virtual String get_short_name() const = 0;
	virtual int64_t get_features() const = 0;

	virtual void free_rid(const RID &in_rid) = 0;
	virtual bool has(const RID &in_rid) = 0;
	virtual bool load_support_data(const String &in_filename) = 0;

	virtual String get_support_data_filename() const = 0;
	virtual String get_support_data_info() const = 0;
	virtual bool save_support_data(const String &in_filename) const = 0;
	virtual PackedByteArray get_support_data() const = 0;
	virtual bool is_locale_using_support_data(const String &in_locale) const { return false; }

	virtual bool is_locale_right_to_left(const String &in_locale) const = 0;

	virtual int64_t name_to_tag(const String &in_name_arg) const;
	virtual String tag_to_name(int64_t in_tag) const;

	/* Font interface */

	virtual RID create_font() = 0;
	virtual RID create_font_linked_variation(const RID &in_font_rid) = 0;

	virtual void font_set_data(const RID &in_font_rid, const PackedByteArray &in_data_arg) = 0;
	virtual void font_set_data_ptr(const RID &in_font_rid, const uint8_t *in_data_ptr, int64_t in_data_size) = 0;

	virtual void font_set_face_index(const RID &in_font_rid, int64_t in_index) = 0;
	virtual int64_t font_get_face_index(const RID &in_font_rid) const = 0;

	virtual int64_t font_get_face_count(const RID &in_font_rid) const = 0;

	virtual void font_set_style(const RID &in_font_rid, BitField<FontStyle> in_style) = 0;
	virtual BitField<FontStyle> font_get_style(const RID &in_font_rid) const = 0;

	virtual void font_set_name(const RID &in_font_rid, const String &in_name_arg) = 0;
	virtual String font_get_name(const RID &in_font_rid) const = 0;
	virtual Dictionary font_get_ot_name_strings(const RID &in_font_rid) const { return Dictionary(); }

	virtual void font_set_style_name(const RID &in_font_rid, const String &in_name_arg) = 0;
	virtual String font_get_style_name(const RID &in_font_rid) const = 0;

	virtual void font_set_weight(const RID &in_font_rid, int64_t in_weight) = 0;
	virtual int64_t font_get_weight(const RID &in_font_rid) const = 0;

	virtual void font_set_stretch(const RID &in_font_rid, int64_t in_stretch) = 0;
	virtual int64_t font_get_stretch(const RID &in_font_rid) const = 0;

	virtual void font_set_antialiasing(const RID &in_font_rid, FontAntialiasing in_antialiasing) = 0;
	virtual FontAntialiasing font_get_antialiasing(const RID &in_font_rid) const = 0;

	virtual void font_set_disable_embedded_bitmaps(const RID &in_font_rid, bool in_disable_embedded_bitmaps) = 0;
	virtual bool font_get_disable_embedded_bitmaps(const RID &in_font_rid) const = 0;

	virtual void font_set_generate_mipmaps(const RID &in_font_rid, bool in_generate_mipmaps) = 0;
	virtual bool font_get_generate_mipmaps(const RID &in_font_rid) const = 0;

	virtual void font_set_multichannel_signed_distance_field(const RID &in_font_rid, bool in_msdf) = 0;
	virtual bool font_is_multichannel_signed_distance_field(const RID &in_font_rid) const = 0;

	virtual void font_set_msdf_pixel_range(const RID &in_font_rid, int64_t in_msdf_pixel_range) = 0;
	virtual int64_t font_get_msdf_pixel_range(const RID &in_font_rid) const = 0;

	virtual void font_set_msdf_size(const RID &in_font_rid, int64_t in_msdf_size) = 0;
	virtual int64_t font_get_msdf_size(const RID &in_font_rid) const = 0;

	virtual void font_set_fixed_size(const RID &in_font_rid, int64_t in_fixed_size) = 0;
	virtual int64_t font_get_fixed_size(const RID &in_font_rid) const = 0;

	virtual void font_set_fixed_size_scale_mode(const RID &in_font_rid, FixedSizeScaleMode in_fixed_size_scale) = 0;
	virtual FixedSizeScaleMode font_get_fixed_size_scale_mode(const RID &in_font_rid) const = 0;

	virtual void font_set_allow_system_fallback(const RID &in_font_rid, bool in_allow_system_fallback) = 0;
	virtual bool font_is_allow_system_fallback(const RID &in_font_rid) const = 0;

	virtual void font_clear_system_fallback_cache() {}

	virtual void font_set_force_autohinter(const RID &in_font_rid, bool in_force_autohinter) = 0;
	virtual bool font_is_force_autohinter(const RID &in_font_rid) const = 0;

	virtual void font_set_modulate_color_glyphs(const RID &in_font_rid, bool in_modulate) = 0;
	virtual bool font_is_modulate_color_glyphs(const RID &in_font_rid) const = 0;

	virtual int64_t font_get_palette_count(const RID &in_font_rid) const = 0;
	virtual String font_get_palette_name(const RID &in_font_rid, int64_t in_index) const = 0;
	virtual Vector<Color> font_get_palette_colors(const RID &in_font_rid, int64_t in_index) const = 0;
	virtual void font_set_palette_custom_colors(const RID &in_font_rid, const Vector<Color> &in_colors) = 0;
	virtual Vector<Color> font_get_palette_custom_colors(const RID &in_font_rid) const = 0;
	virtual int64_t font_get_used_palette(const RID &in_font_rid) const = 0;
	virtual void font_set_used_palette(const RID &in_font_rid, int64_t in_index) = 0;

	virtual void font_set_hinting(const RID &in_font_rid, Hinting in_hinting) = 0;
	virtual Hinting font_get_hinting(const RID &in_font_rid) const = 0;

	virtual void font_set_subpixel_positioning(const RID &in_font_rid, SubpixelPositioning in_subpixel) = 0;
	virtual SubpixelPositioning font_get_subpixel_positioning(const RID &in_font_rid) const = 0;

	virtual void font_set_keep_rounding_remainders(const RID &in_font_rid, bool in_keep_rounding_remainders) = 0;
	virtual bool font_get_keep_rounding_remainders(const RID &in_font_rid) const = 0;

	virtual void font_set_embolden(const RID &in_font_rid, double in_strength) = 0;
	virtual double font_get_embolden(const RID &in_font_rid) const = 0;

	virtual void font_set_spacing(const RID &in_font_rid, SpacingType in_spacing, int64_t in_value) = 0;
	virtual int64_t font_get_spacing(const RID &in_font_rid, SpacingType in_spacing) const = 0;

	virtual void font_set_baseline_offset(const RID &in_font_rid, double in_baseline_offset) = 0;
	virtual double font_get_baseline_offset(const RID &in_font_rid) const = 0;

	virtual void font_set_transform(const RID &in_font_rid, const Transform2D &in_transform) = 0;
	virtual Transform2D font_get_transform(const RID &in_font_rid) const = 0;

	virtual void font_set_variation_coordinates(const RID &in_font_rid, const Dictionary &in_variation_coordinates) = 0;
	virtual Dictionary font_get_variation_coordinates(const RID &in_font_rid) const = 0;

	virtual void font_set_oversampling(const RID &in_font_rid, double in_oversampling) = 0;
	virtual double font_get_oversampling(const RID &in_font_rid) const = 0;

	virtual TypedArray<Vector2i> font_get_size_cache_list(const RID &in_font_rid) const = 0;
	virtual void font_clear_size_cache(const RID &in_font_rid) = 0;
	virtual void font_remove_size_cache(const RID &in_font_rid, const Vector2i &in_size_arg) = 0;
	virtual TypedArray<Dictionary> font_get_size_cache_info(const RID &in_font_rid) const = 0;

	virtual void font_set_ascent(const RID &in_font_rid, int64_t in_size_arg, double in_ascent) = 0;
	virtual double font_get_ascent(const RID &in_font_rid, int64_t in_size_arg) const = 0;

	virtual void font_set_descent(const RID &in_font_rid, int64_t in_size_arg, double in_descent) = 0;
	virtual double font_get_descent(const RID &in_font_rid, int64_t in_size_arg) const = 0;

	virtual void font_set_underline_position(const RID &in_font_rid, int64_t in_size_arg, double in_underline_position) = 0;
	virtual double font_get_underline_position(const RID &in_font_rid, int64_t in_size_arg) const = 0;

	virtual void font_set_underline_thickness(const RID &in_font_rid, int64_t in_size_arg, double in_underline_thickness) = 0;
	virtual double font_get_underline_thickness(const RID &in_font_rid, int64_t in_size_arg) const = 0;

	virtual void font_set_scale(const RID &in_font_rid, int64_t in_size_arg, double in_scale) = 0;
	virtual double font_get_scale(const RID &in_font_rid, int64_t in_size_arg) const = 0;

	virtual int64_t font_get_texture_count(const RID &in_font_rid, const Vector2i &in_size_arg) const = 0;
	virtual void font_clear_textures(const RID &in_font_rid, const Vector2i &in_size_arg) = 0;
	virtual void font_remove_texture(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) = 0;

	virtual void font_set_texture_image(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index, const Ref<Image> &in_image_arg) = 0;
	virtual Ref<Image> font_get_texture_image(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) const = 0;

	virtual void font_set_texture_offsets(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index, const PackedInt32Array &in_offset_arg) = 0;
	virtual PackedInt32Array font_get_texture_offsets(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) const = 0;

	virtual PackedInt32Array font_get_glyph_list(const RID &in_font_rid, const Vector2i &in_size_arg) const = 0;
	virtual void font_clear_glyphs(const RID &in_font_rid, const Vector2i &in_size_arg) = 0;
	virtual void font_remove_glyph(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) = 0;

	virtual Vector2 font_get_glyph_advance(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph) const = 0;
	virtual void font_set_glyph_advance(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph, const Vector2 &in_advance) = 0;

	virtual Vector2 font_get_glyph_offset(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const = 0;
	virtual void font_set_glyph_offset(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Vector2 &in_offset_arg) = 0;

	virtual Vector2 font_get_glyph_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const = 0;
	virtual void font_set_glyph_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Vector2 &in_gl_size) = 0;

	virtual Rect2 font_get_glyph_uv_rect(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const = 0;
	virtual void font_set_glyph_uv_rect(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Rect2 &in_uv_rect) = 0;

	virtual int64_t font_get_glyph_texture_idx(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const = 0;
	virtual void font_set_glyph_texture_idx(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, int64_t in_texture_idx) = 0;
	virtual RID font_get_glyph_texture_rid(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const = 0;
	virtual Size2 font_get_glyph_texture_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const = 0;

	virtual Dictionary font_get_glyph_contours(const RID &in_font, int64_t in_size_arg, int64_t in_index) const = 0;

	virtual TypedArray<Vector2i> font_get_kerning_list(const RID &in_font_rid, int64_t in_size_arg) const = 0;
	virtual void font_clear_kerning_map(const RID &in_font_rid, int64_t in_size_arg) = 0;
	virtual void font_remove_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair) = 0;

	virtual void font_set_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair, const Vector2 &in_kerning) = 0;
	virtual Vector2 font_get_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair) const = 0;

	virtual int64_t font_get_glyph_index(const RID &in_font_rid, int64_t in_size_arg, int64_t in_char, int64_t in_variation_selector) const = 0;
	virtual int64_t font_get_char_from_glyph_index(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph_index) const = 0;

	virtual bool font_has_char(const RID &in_font_rid, int64_t in_char) const = 0;
	virtual String font_get_supported_chars(const RID &in_font_rid) const = 0;
	virtual PackedInt32Array font_get_supported_glyphs(const RID &in_font_rid) const = 0;

	virtual void font_render_range(const RID &in_font, const Vector2i &in_size_arg, int64_t in_start, int64_t in_end_arg) = 0;
	virtual void font_render_glyph(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_index) = 0;

	virtual void font_draw_glyph(const RID &in_font, const RID &in_canvas, int64_t in_size_arg, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color = Color(1, 1, 1), float in_oversampling = 0.0) const = 0;
	virtual void font_draw_glyph_outline(const RID &in_font, const RID &in_canvas, int64_t in_size_arg, int64_t in_outline_size, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color = Color(1, 1, 1), float in_oversampling = 0.0) const = 0;

	virtual bool font_is_language_supported(const RID &in_font_rid, const String &in_language) const = 0;
	virtual void font_set_language_support_override(const RID &in_font_rid, const String &in_language, bool in_supported) = 0;
	virtual bool font_get_language_support_override(const RID &in_font_rid, const String &in_language) = 0;
	virtual void font_remove_language_support_override(const RID &in_font_rid, const String &in_language) = 0;
	virtual PackedStringArray font_get_language_support_overrides(const RID &in_font_rid) = 0;

	virtual bool font_is_script_supported(const RID &in_font_rid, const String &in_script) const = 0;
	virtual void font_set_script_support_override(const RID &in_font_rid, const String &in_script, bool in_supported) = 0;
	virtual bool font_get_script_support_override(const RID &in_font_rid, const String &in_script) = 0;
	virtual void font_remove_script_support_override(const RID &in_font_rid, const String &in_script) = 0;
	virtual PackedStringArray font_get_script_support_overrides(const RID &in_font_rid) = 0;

	virtual void font_set_opentype_feature_overrides(const RID &in_font_rid, const Dictionary &in_overrides) = 0;
	virtual Dictionary font_get_opentype_feature_overrides(const RID &in_font_rid) const = 0;

	virtual Dictionary font_supported_feature_list(const RID &in_font_rid) const = 0;
	virtual Dictionary font_supported_variation_list(const RID &in_font_rid) const = 0;

	virtual void reference_oversampling_level(double in_oversampling) {}
	virtual void unreference_oversampling_level(double in_oversampling) {}

	virtual Vector2 get_hex_code_box_size(int64_t in_size_arg, int64_t in_index) const;
	virtual void draw_hex_code_box(const RID &in_canvas, int64_t in_size_arg, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color) const;

	/* Shaped text buffer interface */

	virtual RID create_shaped_text(Direction in_direction = DIRECTION_AUTO, Orientation in_orientation = ORIENTATION_HORIZONTAL) = 0;

	virtual void shaped_text_clear(const RID &in_shaped) = 0;
	virtual RID shaped_text_duplicate(const RID &in_shaped) = 0;

	virtual void shaped_text_set_direction(const RID &in_shaped, Direction in_direction = DIRECTION_AUTO) = 0;
	virtual Direction shaped_text_get_direction(const RID &in_shaped) const = 0;
	virtual Direction shaped_text_get_inferred_direction(const RID &in_shaped) const = 0;

	virtual void shaped_text_set_bidi_override(const RID &in_shaped, const Array &in_override) = 0;

	virtual void shaped_text_set_custom_punctuation(const RID &in_shaped, const String &in_punct) = 0;
	virtual String shaped_text_get_custom_punctuation(const RID &in_shaped) const = 0;

	virtual void shaped_text_set_custom_ellipsis(const RID &in_shaped, int64_t in_char) = 0;
	virtual int64_t shaped_text_get_custom_ellipsis(const RID &in_shaped) const = 0;

	virtual void shaped_text_set_orientation(const RID &in_shaped, Orientation in_orientation = ORIENTATION_HORIZONTAL) = 0;
	virtual Orientation shaped_text_get_orientation(const RID &in_shaped) const = 0;

	virtual void shaped_text_set_preserve_invalid(const RID &in_shaped, bool in_enabled) = 0;
	virtual bool shaped_text_get_preserve_invalid(const RID &in_shaped) const = 0;

	virtual void shaped_text_set_preserve_control(const RID &in_shaped, bool in_enabled) = 0;
	virtual bool shaped_text_get_preserve_control(const RID &in_shaped) const = 0;

	virtual void shaped_text_set_spacing(const RID &in_shaped, SpacingType in_spacing, int64_t in_value) = 0;
	virtual int64_t shaped_text_get_spacing(const RID &in_shaped, SpacingType in_spacing) const = 0;

	virtual bool shaped_text_add_string(const RID &in_shaped, const String &in_text, const TypedArray<RID> &in_fonts, int64_t in_size_arg, const Dictionary &in_opentype_features = Dictionary(), const String &in_language = "", const Variant &in_meta = Variant()) = 0;
	virtual bool shaped_text_add_object(const RID &in_shaped, const Variant &in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align = INLINE_ALIGNMENT_CENTER, int64_t in_length_arg = 1, double in_baseline = 0.0) = 0;
	virtual bool shaped_text_resize_object(const RID &in_shaped, const Variant &in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align = INLINE_ALIGNMENT_CENTER, double in_baseline = 0.0) = 0;
	virtual bool shaped_text_has_object(const RID &in_shaped, const Variant &in_key) const = 0;
	virtual String shaped_get_text(const RID &in_shaped) const = 0;

	virtual int64_t shaped_get_span_count(const RID &in_shaped) const = 0;
	virtual Variant shaped_get_span_meta(const RID &in_shaped, int64_t in_index) const = 0;
	virtual Variant shaped_get_span_embedded_object(const RID &in_shaped, int64_t in_index) const = 0;
	virtual String shaped_get_span_text(const RID &in_shaped, int64_t in_index) const = 0;
	virtual Variant shaped_get_span_object(const RID &in_shaped, int64_t in_index) const = 0;
	virtual void shaped_set_span_update_font(const RID &in_shaped, int64_t in_index, const TypedArray<RID> &in_fonts, int64_t in_size_arg, const Dictionary &in_opentype_features = Dictionary()) = 0;

	virtual int64_t shaped_get_run_count(const RID &in_shaped) const = 0;
	virtual String shaped_get_run_text(const RID &in_shaped, int64_t in_index) const = 0;
	virtual Vector2i shaped_get_run_range(const RID &in_shaped, int64_t in_index) const = 0;
	virtual Vector2i shaped_get_run_glyph_range(const RID &in_shaped, int64_t in_index) const = 0;
	virtual RID shaped_get_run_font_rid(const RID &in_shaped, int64_t in_index) const = 0;
	virtual int shaped_get_run_font_size(const RID &in_shaped, int64_t in_index) const = 0;
	virtual String shaped_get_run_language(const RID &in_shaped, int64_t in_index) const = 0;
	virtual Direction shaped_get_run_direction(const RID &in_shaped, int64_t in_index) const = 0;
	virtual Variant shaped_get_run_object(const RID &in_shaped, int64_t in_index) const = 0;

	virtual RID shaped_text_substr(const RID &in_shaped, int64_t in_start, int64_t in_length_arg) const = 0; // Copy shaped substring (e.g. line break) without reshaping, but correctly reordered, preservers range.
	virtual RID shaped_text_get_parent(const RID &in_shaped) const = 0;

	virtual double shaped_text_fit_to_width(const RID &in_shaped, double in_width_arg, BitField<TextSystem::JustificationFlag> in_jst_flags = JUSTIFICATION_WORD_BOUND | JUSTIFICATION_KASHIDA) = 0;
	virtual double shaped_text_tab_align(const RID &in_shaped, const PackedFloat32Array &in_tab_stops) = 0;

	virtual bool shaped_text_shape(const RID &in_shaped) = 0;
	virtual bool shaped_text_update_breaks(const RID &in_shaped) = 0;
	virtual bool shaped_text_update_justification_ops(const RID &in_shaped) = 0;

	virtual bool shaped_text_is_ready(const RID &in_shaped) const = 0;
	bool shaped_text_has_visible_chars(const RID &in_shaped) const;

	virtual const Glyph *shaped_text_get_glyphs(const RID &in_shaped) const = 0;
	TypedArray<Dictionary> _shaped_text_get_glyphs_wrapper(const RID &in_shaped) const;
	virtual const Glyph *shaped_text_sort_logical(const RID &in_shaped) = 0;
	TypedArray<Dictionary> _shaped_text_sort_logical_wrapper(const RID &in_shaped);
	virtual int64_t shaped_text_get_glyph_count(const RID &in_shaped) const = 0;

	virtual Vector2i shaped_text_get_range(const RID &in_shaped) const = 0;

	virtual PackedInt32Array shaped_text_get_line_breaks_adv(const RID &in_shaped, const PackedFloat32Array &in_width_arg, int64_t in_start = 0, bool in_once = true, BitField<TextSystem::LineBreakFlag> in_break_flags = BREAK_MANDATORY | BREAK_WORD_BOUND) const;
	virtual PackedInt32Array shaped_text_get_line_breaks(const RID &in_shaped, double in_width_arg, int64_t in_start = 0, BitField<TextSystem::LineBreakFlag> in_break_flags = BREAK_MANDATORY | BREAK_WORD_BOUND) const;
	virtual PackedInt32Array shaped_text_get_word_breaks(const RID &in_shaped, BitField<TextSystem::GraphemeFlag> in_grapheme_flags = GRAPHEME_IS_SPACE | GRAPHEME_IS_PUNCTUATION, BitField<TextSystem::GraphemeFlag> in_skip_grapheme_flags = GRAPHEME_IS_VIRTUAL) const;

	virtual int64_t shaped_text_get_trim_pos(const RID &in_shaped) const = 0;
	virtual int64_t shaped_text_get_ellipsis_pos(const RID &in_shaped) const = 0;
	virtual const Glyph *shaped_text_get_ellipsis_glyphs(const RID &in_shaped) const = 0;
	TypedArray<Dictionary> _shaped_text_get_ellipsis_glyphs_wrapper(const RID &in_shaped) const;
	virtual int64_t shaped_text_get_ellipsis_glyph_count(const RID &in_shaped) const = 0;

	virtual void shaped_text_overrun_trim_to_width(const RID &in_shaped, double in_width_arg, BitField<TextSystem::TextOverrunFlag> in_trim_flags) = 0;

	virtual Array shaped_text_get_objects(const RID &in_shaped) const = 0;
	virtual Rect2 shaped_text_get_object_rect(const RID &in_shaped, const Variant &in_key) const = 0;
	virtual Vector2i shaped_text_get_object_range(const RID &in_shaped, const Variant &in_key) const = 0;
	virtual int64_t shaped_text_get_object_glyph(const RID &in_shaped, const Variant &in_key) const = 0;

	virtual Size2 shaped_text_get_size(const RID &in_shaped) const = 0;
	virtual double shaped_text_get_ascent(const RID &in_shaped) const = 0;
	virtual double shaped_text_get_descent(const RID &in_shaped) const = 0;
	virtual double shaped_text_get_width(const RID &in_shaped) const = 0;
	virtual double shaped_text_get_underline_position(const RID &in_shaped) const = 0;
	virtual double shaped_text_get_underline_thickness(const RID &in_shaped) const = 0;

	virtual Direction shaped_text_get_dominant_direction_in_range(const RID &in_shaped, int64_t in_start, int64_t in_end_arg) const;

	virtual CaretInfo shaped_text_get_carets(const RID &in_shaped, int64_t in_position) const;
	Dictionary _shaped_text_get_carets_wrapper(const RID &in_shaped, int64_t in_position) const;

	virtual Vector<Vector2> shaped_text_get_selection(const RID &in_shaped, int64_t in_start, int64_t in_end_arg) const;

	virtual int64_t shaped_text_hit_test_grapheme(const RID &in_shaped, double in_coords) const; // Return grapheme index.
	virtual int64_t shaped_text_hit_test_position(const RID &in_shaped, double in_coords) const; // Return caret/selection position.

	virtual Vector2 shaped_text_get_grapheme_bounds(const RID &in_shaped, int64_t in_pos_arg) const;
	virtual int64_t shaped_text_next_grapheme_pos(const RID &in_shaped, int64_t in_pos_arg) const;
	virtual int64_t shaped_text_prev_grapheme_pos(const RID &in_shaped, int64_t in_pos_arg) const;

	virtual PackedInt32Array shaped_text_get_character_breaks(const RID &in_shaped) const = 0;
	virtual int64_t shaped_text_next_character_pos(const RID &in_shaped, int64_t in_pos_arg) const;
	virtual int64_t shaped_text_prev_character_pos(const RID &in_shaped, int64_t in_pos_arg) const;
	virtual int64_t shaped_text_closest_character_pos(const RID &in_shaped, int64_t in_pos_arg) const;

	// The pen position is always placed on the baseline and moving left to right.
	virtual void shaped_text_draw(const RID &in_shaped, const RID &in_canvas, const Vector2 &in_pos_arg, double in_clip_l = -1.0, double in_clip_r = -1.0, const Color &in_color = Color(1, 1, 1), float in_oversampling = 0.0) const;
	virtual void shaped_text_draw_outline(const RID &in_shaped, const RID &in_canvas, const Vector2 &in_pos_arg, double in_clip_l = -1.0, double in_clip_r = -1.0, int64_t in_outline_size = 1, const Color &in_color = Color(1, 1, 1), float in_oversampling = 0.0) const;

#ifdef DEBUG_ENABLED
	void debug_print_glyph(int in_idx_arg, const Glyph &in_glyph) const;
	void shaped_text_debug_print(const RID &in_shaped) const;
#endif

	// String functions.
	virtual PackedInt32Array string_get_word_breaks(const String &in_string_arg, const String &in_language = "", int64_t in_chars_per_line = 0) const = 0;
	virtual PackedInt32Array string_get_character_breaks(const String &in_string_arg, const String &in_language = "") const;

	virtual int64_t is_confusable(const String &in_string_arg, const PackedStringArray &in_dict_arg) const { return -1; }
	virtual bool spoof_check(const String &in_string_arg) const { return false; }

	virtual String strip_diacritics(const String &in_string_arg) const;
	virtual bool is_valid_identifier(const String &in_string_arg) const;
	virtual bool is_valid_letter(uint64_t in_unicode) const;

	// Other string operations.
	virtual String string_to_upper(const String &in_string_arg, const String &in_language = "") const = 0;
	virtual String string_to_lower(const String &in_string_arg, const String &in_language = "") const = 0;
	virtual String string_to_title(const String &in_string_arg, const String &in_language = "") const = 0;

	TypedArray<Vector3i> parse_structured_text(StructuredTextParser in_parser_type, const Array &in_args, const String &in_text) const;

	static void set_current_drawn_item_oversampling(double in_vp_oversampling) { vp_oversampling = in_vp_oversampling; }
	static double get_current_drawn_item_oversampling() { return vp_oversampling; }

	virtual void cleanup() {}

	TextSystem();
	~TextSystem();
};

/*************************************************************************/

struct Glyph {
	int start = -1; // Start offset in the source string.
	int end = -1; // End offset in the source string.

	uint8_t count = 0; // Number of glyphs in the grapheme, set in the first glyph only.
	uint8_t repeat = 1; // Draw multiple times in the row.
	uint16_t flags = 0; // Grapheme flags (valid, rtl, virtual), set in the first glyph only.

	float x_off = 0.f; // Offset from the origin of the glyph on baseline.
	float y_off = 0.f;
	float advance = 0.f; // Advance to the next glyph along baseline(x for horizontal layout, y for vertical).

	RID font_rid; // Font resource.
	int font_size = 0; // Font size.
	int32_t index = 0; // Glyph index (font specific) or UTF-32 codepoint (for the invalid glyphs).

	int span_index = -1;

	bool operator==(const Glyph &in_a_arg) const;
	bool operator!=(const Glyph &in_a_arg) const;

	bool operator<(const Glyph &in_a_arg) const;
	bool operator>(const Glyph &in_a_arg) const;
};

struct CaretInfo {
	Rect2 l_caret;
	Rect2 t_caret;
	TextSystem::Direction l_dir;
	TextSystem::Direction t_dir;
};

/*************************************************************************/

class TextSystemManager : public Object {
	ORBLIT_CLASS(TextSystemManager, Object);

protected:
	static void register_members();

private:
	static TextSystemManager *singleton;

	Ref<TextSystem> primary_interface;
	Vector<Ref<TextSystem>> interfaces;

public:
	_FORCE_INLINE_ static TextSystemManager *get_singleton() {
		return singleton;
	}

	void add_interface(const Ref<TextSystem> &in_interface);
	void remove_interface(const Ref<TextSystem> &in_interface);
	int get_interface_count() const;
	Ref<TextSystem> get_interface(int in_index) const;
	Ref<TextSystem> find_interface(const String &in_name_arg) const;
	TypedArray<Dictionary> get_interfaces() const;

	_FORCE_INLINE_ Ref<TextSystem> get_primary_interface() const {
		return primary_interface;
	}
	void set_primary_interface(const Ref<TextSystem> &in_primary_interface);

	TextSystemManager();
	~TextSystemManager();
};

/*************************************************************************/

#define TS TextSystemManager::get_singleton()->get_primary_interface()

DECLARE_VARIANT_ENUM(TextSystem::VisibleCharactersBehavior);
DECLARE_VARIANT_ENUM(TextSystem::AutowrapMode);
DECLARE_VARIANT_ENUM(TextSystem::OverrunBehavior);
DECLARE_VARIANT_ENUM(TextSystem::Direction);
DECLARE_VARIANT_ENUM(TextSystem::Orientation);
DECLARE_VARIANT_BITFIELD(TextSystem::JustificationFlag);
DECLARE_VARIANT_BITFIELD(TextSystem::LineBreakFlag);
DECLARE_VARIANT_BITFIELD(TextSystem::TextOverrunFlag);
DECLARE_VARIANT_BITFIELD(TextSystem::GraphemeFlag);
DECLARE_VARIANT_ENUM(TextSystem::Hinting);
DECLARE_VARIANT_ENUM(TextSystem::SubpixelPositioning);
DECLARE_VARIANT_ENUM(TextSystem::Feature);
DECLARE_VARIANT_ENUM(TextSystem::ContourPointTag);
DECLARE_VARIANT_ENUM(TextSystem::SpacingType);
DECLARE_VARIANT_BITFIELD(TextSystem::FontStyle);
DECLARE_VARIANT_ENUM(TextSystem::StructuredTextParser);
DECLARE_VARIANT_ENUM(TextSystem::FontAntialiasing);
DECLARE_VARIANT_ENUM(TextSystem::FontLCDSubpixelLayout);
DECLARE_VARIANT_ENUM(TextSystem::FixedSizeScaleMode);

ORBLIT_VIRTUAL_NATIVE_PTR(Glyph);
ORBLIT_VIRTUAL_NATIVE_PTR(CaretInfo);
