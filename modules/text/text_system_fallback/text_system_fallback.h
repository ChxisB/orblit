/**************************************************************************/
/*  text_system_fallback.h                                                */

#pragma once

/*************************************************************************/
/* Fallback Text Server provides simplified TS functionality, without    */
/* BiDi, shaping and advanced font features support.                     */
/*************************************************************************/

#include "core/containers/hash_map.h"
#include "core/containers/rid_owner.h"
#include "core/containers/safe_refcount.h"
#include "core/native_extension/ext_wrappers.gen.h"
#include "scene/resources/image_texture.h"
#include "systems/text/glyph_atlas.h"
#include "systems/text/text_system_extension.h"

#include "modules/modules_enabled.gen.h" // For freetype, msdfgen, svg.

// Thirdparty headers.

#ifdef MODULE_FREETYPE_ENABLED
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_TABLES_H
#include FT_STROKER_H
#include FT_ADVANCES_H
#include FT_MULTIPLE_MASTERS_H
#include FT_BBOX_H
#include FT_SIZES_H
#include FT_MODULE_H
#include FT_CONFIG_OPTIONS_H
#if !defined(FT_CONFIG_OPTION_USE_BROTLI) && !defined(_MSC_VER)
#warning FreeType is configured without Brotli support, built-in fonts will not be available.
#endif
#endif

/*************************************************************************/

class TextSystemFallback : public TextSystemExtension {
	ORBLIT_CLASS(TextSystemFallback, TextSystemExtension);
	_THREAD_SAFE_CLASS_

	HashMap<StringName, int32_t> feature_sets;
	HashMap<int32_t, StringName> feature_sets_inv;

	SafeNumeric<TextSystem::FontLCDSubpixelLayout> lcd_subpixel_layout{ TextSystem::FontLCDSubpixelLayout::FONT_LCD_SUBPIXEL_LAYOUT_NONE };
	void _update_settings();

	void _insert_feature_sets();
	_FORCE_INLINE_ void _insert_feature(const StringName &in_name_arg, int32_t in_tag);

	// Font cache data.

#ifdef MODULE_FREETYPE_ENABLED
	mutable FT_Library ft_library = nullptr;
#endif

	const int rect_range = 1;

	struct FontGlyph {
		bool found = false;
		int texture_idx = -1;
		Rect2 rect;
		Rect2 uv_rect;
		Vector2 advance;
		bool from_svg = false;
	};

	struct FontFallback;
	struct FontForSizeFallback {
		double ascent = 0.0;
		double descent = 0.0;
		double underline_position = 0.0;
		double underline_thickness = 0.0;
		double scale = 1.0;

		FontFallback *owner = nullptr;
		uint32_t viewport_oversampling = 0;

		Vector2i size;

		Vector<GlyphAtlasPage> textures;
		HashMap<int32_t, FontGlyph> glyph_map;
		HashMap<Vector2i, Vector2> kerning_map;

#ifdef MODULE_FREETYPE_ENABLED
		FT_Size fsize = nullptr;
#endif

		~FontForSizeFallback() {
#ifdef MODULE_FREETYPE_ENABLED
			if (fsize != nullptr) {
				FT_Done_Size(fsize);
			}
#endif
		}
	};

	struct OversamplingLevel {
		HashSet<FontForSizeFallback *> fonts;
		int32_t refcount = 1;
	};

	mutable HashMap<uint32_t, OversamplingLevel> oversampling_levels;

	struct FontFallbackLinkedVariation {
		RID base_font;
		int extra_spacing[4] = { 0, 0, 0, 0 };
		double baseline_offset = 0.0;
	};

	struct FontFallback {
		Mutex mutex;

		TextSystem::FontAntialiasing antialiasing = TextSystem::FONT_ANTIALIASING_GRAY;
		bool disable_embedded_bitmaps = true;
		bool mipmaps = false;
		bool msdf = false;
		FixedSizeScaleMode fixed_size_scale_mode = FIXED_SIZE_SCALE_DISABLE;
		int msdf_range = 14;
		int msdf_source_size = 48;
		int fixed_size = 0;
		bool force_autohinter = false;
		bool allow_system_fallback = true;
		bool modulate_color_glyphs = false;
		TextSystem::Hinting hinting = TextSystem::HINTING_LIGHT;
		TextSystem::SubpixelPositioning subpixel_positioning = TextSystem::SUBPIXEL_POSITIONING_AUTO;
		bool keep_rounding_remainders = true;
		Dictionary variation_coordinates;
		double oversampling_override = 0.0;
		double embolden = 0.0;
		Transform2D transform;

		BitField<TextSystem::FontStyle> style_flags = 0;
		String font_name;
		String style_name;
		int weight = 400;
		int stretch = 100;
		int extra_spacing[4] = { 0, 0, 0, 0 };
		double baseline_offset = 0.0;

		HashMap<Vector2i, FontForSizeFallback *> cache;

		bool face_init = false;
		Dictionary supported_varaitions;
		Dictionary feature_overrides;

		// Language/script support override.
		HashMap<String, bool> language_support_overrides;
		HashMap<String, bool> script_support_overrides;

		PackedByteArray data;
		const uint8_t *data_ptr = nullptr;
		size_t data_size;
		int face_index = 0;

#ifdef MODULE_FREETYPE_ENABLED
		FT_Face face = nullptr;
		FT_StreamRec stream;
#endif

		~FontFallback() {
			for (const KeyValue<Vector2i, FontForSizeFallback *> &E : cache) {
				heap_delete(E.value);
			}
			cache.clear();
#ifdef MODULE_FREETYPE_ENABLED
			if (face != nullptr) {
				FT_Done_Face(face);
			}
#endif
		}
	};

#ifdef MODULE_MSDFGEN_ENABLED
	_FORCE_INLINE_ FontGlyph rasterize_msdf(FontFallback *in_font_data, FontForSizeFallback *in_data_arg, int in_pixel_range, int in_rect_margin, FT_Outline *in_outline, const Vector2 &in_advance) const;
#endif
#ifdef MODULE_FREETYPE_ENABLED
	_FORCE_INLINE_ FontGlyph rasterize_bitmap(FontForSizeFallback *in_data_arg, int in_rect_margin, FT_Bitmap in_bitmap, int in_yofs, int in_xofs, const Vector2 &in_advance, bool in_bgra) const;
#endif
	bool _ensure_glyph(FontFallback *in_font_data, const Vector2i &in_size_arg, int32_t in_glyph, FontGlyph &out_glyph, uint32_t in_oversampling = 0) const;
	bool _ensure_cache_for_size(FontFallback *in_font_data, const Vector2i &in_size_arg, FontForSizeFallback *&out_cache_for_size, bool in_silent = false, uint32_t in_oversampling = 0) const;
	_FORCE_INLINE_ bool _font_validate(const RID &in_font_rid) const;
	_FORCE_INLINE_ void _font_clear_cache(FontFallback *in_font_data);
	static void _generateMTSDF_threaded(void *in_td, uint32_t in_y_arg);

	_FORCE_INLINE_ Vector2i _get_size(const FontFallback *in_font_data, int in_size_arg) const {
		if (in_font_data->msdf) {
			return Vector2i(in_font_data->msdf_source_size * 64, 0);
		} else if (in_font_data->fixed_size > 0) {
			return Vector2i(in_font_data->fixed_size * 64, 0);
		} else {
			return Vector2i(in_size_arg * 64, 0);
		}
	}

	_FORCE_INLINE_ Vector2i _get_size_outline(const FontFallback *in_font_data, const Vector2i &in_size_arg) const {
		if (in_font_data->msdf) {
			return Vector2i(in_font_data->msdf_source_size * 64, 0);
		} else if (in_font_data->fixed_size > 0) {
			return Vector2i(in_font_data->fixed_size * 64, MIN(in_size_arg.y, 1));
		} else {
			return Vector2i(in_size_arg.x * 64, in_size_arg.y);
		}
	}

	_FORCE_INLINE_ int _font_get_weight_by_name(const String &in_sty_name) const {
		String sty_name = in_sty_name.remove_chars(" -");
		if (sty_name.contains("thin") || sty_name.contains("hairline")) {
			return 100;
		} else if (sty_name.contains("extralight") || sty_name.contains("ultralight")) {
			return 200;
		} else if (sty_name.contains("light")) {
			return 300;
		} else if (sty_name.contains("semilight")) {
			return 350;
		} else if (sty_name.contains("regular")) {
			return 400;
		} else if (sty_name.contains("medium")) {
			return 500;
		} else if (sty_name.contains("semibold") || sty_name.contains("demibold")) {
			return 600;
		} else if (sty_name.contains("bold")) {
			return 700;
		} else if (sty_name.contains("extrabold") || sty_name.contains("ultrabold")) {
			return 800;
		} else if (sty_name.contains("black") || sty_name.contains("heavy")) {
			return 900;
		} else if (sty_name.contains("extrablack") || sty_name.contains("ultrablack")) {
			return 950;
		}
		return 400;
	}
	_FORCE_INLINE_ int _font_get_stretch_by_name(const String &in_sty_name) const {
		String sty_name = in_sty_name.remove_chars(" -");
		if (sty_name.contains("ultracondensed")) {
			return 50;
		} else if (sty_name.contains("extracondensed")) {
			return 63;
		} else if (sty_name.contains("condensed")) {
			return 75;
		} else if (sty_name.contains("semicondensed")) {
			return 87;
		} else if (sty_name.contains("semiexpanded")) {
			return 113;
		} else if (sty_name.contains("expanded")) {
			return 125;
		} else if (sty_name.contains("extraexpanded")) {
			return 150;
		} else if (sty_name.contains("ultraexpanded")) {
			return 200;
		}
		return 100;
	}
	_FORCE_INLINE_ bool _is_ital_style(const String &in_sty_name) const {
		return in_sty_name.contains("italic") || in_sty_name.contains("oblique");
	}

	// Shaped text cache data.
	struct TrimData {
		int trim_pos = -1;
		int ellipsis_pos = -1;
		Vector<Glyph> ellipsis_glyph_buf;
	};

	struct TextRun {
		Vector2i range;
		Vector2i gl_range;
		RID font_rid;
		int font_size = 0;
		int64_t span_index = -1;
	};

	struct ShapedTextDataFallback {
		Mutex mutex;

		/* Source data */
		RID parent; // Substring parent ShapedTextData.

		int start = 0; // Substring start offset in the parent string.
		int end = 0; // Substring end offset in the parent string.

		String text;
		String custom_punct;
		TextSystem::Direction direction = DIRECTION_LTR; // Desired text direction.
		TextSystem::Orientation orientation = ORIENTATION_HORIZONTAL;

		struct Span {
			int start = -1;
			int end = -1;

			Array fonts;
			int font_size = 0;

			Variant embedded_key;

			String language;
			Dictionary features;
			Variant meta;
		};
		Vector<Span> spans;
		int first_span = 0; // First span in the parent ShapedTextData.
		int last_span = 0;

		Vector<TextRun> runs;
		bool runs_dirty = true;

		struct EmbeddedObject {
			int start = -1;
			int end = -1;
			InlineAlignment inline_align = INLINE_ALIGNMENT_CENTER;
			Rect2 rect;
			double baseline = 0;
		};
		HashMap<Variant, EmbeddedObject> objects;

		/* Shaped data */
		TextSystem::Direction para_direction = DIRECTION_LTR; // Detected text direction.
		SafeFlag valid{ false }; // String is shaped.
		bool line_breaks_valid = false; // Line and word break flags are populated (and virtual zero width spaces inserted).
		bool justification_ops_valid = false; // Virtual elongation glyphs are added to the string.
		bool sort_valid = false;
		bool text_trimmed = false;

		bool preserve_invalid = true; // Draw hex code box instead of missing characters.
		bool preserve_control = false; // Draw control characters.

		double ascent = 0.0; // Ascent for horizontal layout, 1/2 of width for vertical.
		double descent = 0.0; // Descent for horizontal layout, 1/2 of width for vertical.
		double width = 0.0; // Width for horizontal layout, height for vertical.
		double width_trimmed = 0.0;
		int extra_spacing[4] = { 0, 0, 0, 0 };

		double upos = 0.0;
		double uthk = 0.0;

		char32_t el_char = 0x2026;
		TrimData overrun_trim_data;
		bool fit_width_minimum_reached = false;

		Vector<Glyph> glyphs;
		Vector<Glyph> glyphs_logical;
	};

	// Common data.

	mutable RID_PtrOwner<FontFallbackLinkedVariation> font_var_owner;
	mutable RID_PtrOwner<FontFallback> font_owner;
	mutable RID_PtrOwner<ShapedTextDataFallback> shaped_owner{ 65536, 1048576 };

	_FORCE_INLINE_ FontFallback *_get_font_data(const RID &in_font_rid) const {
		RID rid = in_font_rid;
		FontFallbackLinkedVariation *fdv = font_var_owner.get_or_null(rid);
		if (unlikely(fdv)) {
			rid = fdv->base_font;
		}
		return font_owner.get_or_null(rid);
	}

	struct SystemFontKey {
		String font_name;
		TextSystem::FontAntialiasing antialiasing = TextSystem::FONT_ANTIALIASING_GRAY;
		bool disable_embedded_bitmaps = true;
		bool italic = false;
		bool mipmaps = false;
		bool msdf = false;
		bool force_autohinter = false;
		int weight = 400;
		int stretch = 100;
		int msdf_range = 14;
		int msdf_source_size = 48;
		int fixed_size = 0;
		TextSystem::Hinting hinting = TextSystem::HINTING_LIGHT;
		TextSystem::SubpixelPositioning subpixel_positioning = TextSystem::SUBPIXEL_POSITIONING_AUTO;
		bool keep_rounding_remainders = true;
		Dictionary variation_coordinates;
		double embolden = 0.0;
		Transform2D transform;
		int extra_spacing[4] = { 0, 0, 0, 0 };
		double baseline_offset = 0.0;

		bool operator==(const SystemFontKey &in_b_arg) const {
			return (font_name == in_b_arg.font_name) && (antialiasing == in_b_arg.antialiasing) && (italic == in_b_arg.italic) && (disable_embedded_bitmaps == in_b_arg.disable_embedded_bitmaps) && (mipmaps == in_b_arg.mipmaps) && (msdf == in_b_arg.msdf) && (force_autohinter == in_b_arg.force_autohinter) && (weight == in_b_arg.weight) && (stretch == in_b_arg.stretch) && (msdf_range == in_b_arg.msdf_range) && (msdf_source_size == in_b_arg.msdf_source_size) && (fixed_size == in_b_arg.fixed_size) && (hinting == in_b_arg.hinting) && (subpixel_positioning == in_b_arg.subpixel_positioning) && (keep_rounding_remainders == in_b_arg.keep_rounding_remainders) && (variation_coordinates == in_b_arg.variation_coordinates) && (embolden == in_b_arg.embolden) && (transform == in_b_arg.transform) && (extra_spacing[SPACING_TOP] == in_b_arg.extra_spacing[SPACING_TOP]) && (extra_spacing[SPACING_BOTTOM] == in_b_arg.extra_spacing[SPACING_BOTTOM]) && (extra_spacing[SPACING_SPACE] == in_b_arg.extra_spacing[SPACING_SPACE]) && (extra_spacing[SPACING_GLYPH] == in_b_arg.extra_spacing[SPACING_GLYPH]) && (baseline_offset == in_b_arg.baseline_offset);
		}

		SystemFontKey(const String &in_font_name, bool in_italic, int in_weight, int in_stretch, RID in_font, const TextSystemFallback *in_fb) {
			font_name = in_font_name;
			italic = in_italic;
			weight = in_weight;
			stretch = in_stretch;
			antialiasing = in_fb->_font_get_antialiasing(in_font);
			disable_embedded_bitmaps = in_fb->_font_get_disable_embedded_bitmaps(in_font);
			mipmaps = in_fb->_font_get_generate_mipmaps(in_font);
			msdf = in_fb->_font_is_multichannel_signed_distance_field(in_font);
			msdf_range = in_fb->_font_get_msdf_pixel_range(in_font);
			msdf_source_size = in_fb->_font_get_msdf_size(in_font);
			fixed_size = in_fb->_font_get_fixed_size(in_font);
			force_autohinter = in_fb->_font_is_force_autohinter(in_font);
			hinting = in_fb->_font_get_hinting(in_font);
			subpixel_positioning = in_fb->_font_get_subpixel_positioning(in_font);
			keep_rounding_remainders = in_fb->_font_get_keep_rounding_remainders(in_font);
			variation_coordinates = in_fb->_font_get_variation_coordinates(in_font);
			embolden = in_fb->_font_get_embolden(in_font);
			transform = in_fb->_font_get_transform(in_font);
			extra_spacing[SPACING_TOP] = in_fb->_font_get_spacing(in_font, SPACING_TOP);
			extra_spacing[SPACING_BOTTOM] = in_fb->_font_get_spacing(in_font, SPACING_BOTTOM);
			extra_spacing[SPACING_SPACE] = in_fb->_font_get_spacing(in_font, SPACING_SPACE);
			extra_spacing[SPACING_GLYPH] = in_fb->_font_get_spacing(in_font, SPACING_GLYPH);
			baseline_offset = in_fb->_font_get_baseline_offset(in_font);
		}
	};

	struct SystemFontCacheRec {
		RID rid;
		int index = 0;
	};

	struct SystemFontCache {
		Vector<SystemFontCacheRec> var;
		int max_var = 0;
	};

	struct SystemFontKeyHasher {
		_FORCE_INLINE_ static uint32_t hash(const SystemFontKey &in_a_arg) {
			uint32_t hash = in_a_arg.font_name.hash();
			hash = hash_murmur3_one_32(in_a_arg.variation_coordinates.hash(), hash);
			hash = hash_murmur3_one_32(in_a_arg.weight, hash);
			hash = hash_murmur3_one_32(in_a_arg.stretch, hash);
			hash = hash_murmur3_one_32(in_a_arg.msdf_range, hash);
			hash = hash_murmur3_one_32(in_a_arg.msdf_source_size, hash);
			hash = hash_murmur3_one_32(in_a_arg.fixed_size, hash);
			hash = hash_murmur3_one_double(in_a_arg.embolden, hash);
			hash = hash_murmur3_one_real(in_a_arg.transform[0].x, hash);
			hash = hash_murmur3_one_real(in_a_arg.transform[0].y, hash);
			hash = hash_murmur3_one_real(in_a_arg.transform[1].x, hash);
			hash = hash_murmur3_one_real(in_a_arg.transform[1].y, hash);
			hash = hash_murmur3_one_32(in_a_arg.extra_spacing[SPACING_TOP], hash);
			hash = hash_murmur3_one_32(in_a_arg.extra_spacing[SPACING_BOTTOM], hash);
			hash = hash_murmur3_one_32(in_a_arg.extra_spacing[SPACING_SPACE], hash);
			hash = hash_murmur3_one_32(in_a_arg.extra_spacing[SPACING_GLYPH], hash);
			hash = hash_murmur3_one_double(in_a_arg.baseline_offset, hash);
			return hash_fmix32(hash_murmur3_one_32(((int)in_a_arg.mipmaps) | ((int)in_a_arg.msdf << 1) | ((int)in_a_arg.italic << 2) | ((int)in_a_arg.force_autohinter << 3) | ((int)in_a_arg.hinting << 4) | ((int)in_a_arg.subpixel_positioning << 8) | ((int)in_a_arg.antialiasing << 12) | ((int)in_a_arg.disable_embedded_bitmaps << 14) | ((int)in_a_arg.keep_rounding_remainders << 15), hash));
		}
	};
	mutable HashMap<SystemFontKey, SystemFontCache, SystemFontKeyHasher> system_fonts;
	mutable HashMap<String, PackedByteArray> system_font_data;

	// The style a system font is matched against.
	struct SystemFontRequest {
		String name;
		int weight = 400;
		int stretch = 100;
		bool italic = false;
		Dictionary variation;
		int64_t weight_tag = 0;
		int64_t width_tag = 0;
		int64_t italic_tag = 0;
	};

	// The closest face offered so far.
	struct BestFace {
		static constexpr int EXACT = 70;
		int index = -1;
		int score = 0;

		bool offer(int in_index, int in_score);
	};

	struct DrawScale {
		float factor = 1.0;
		bool from_viewport = false;
		bool fixed = false; // The font renders at one size only.
	};

	// What a glyph draw works out before it has something to draw.
	struct GlyphDraw {
		DrawScale scale;
		Vector2i size;
		FontForSizeFallback *cache = nullptr;
		FontGlyph glyph;
	};

	struct GlyphTarget {
		RID font;
		RID canvas;
		Point2 pos;
		int64_t font_size = 0;
		int64_t outline_size = 0;
		Color modulate;
	};

	struct TrimRequest {
		double max_width = 0;
		bool add_ellipsis = false;
		bool per_word = false;
		bool enforce_ellipsis = false;
		bool short_string_ellipsis = false;

		bool forces_ellipsis() const { return enforce_ellipsis || short_string_ellipsis; }
	};

	struct EllipsisGlyphs {
		RID dot_font;
		int32_t dot_index = -1;
		Vector2 dot_advance;
		int dot_repeat = 3;
		RID space_font;
		int32_t space_index = -1;
		Vector2 space_advance;
		int font_size = 0;
	};

	// What shaping carries from one character of a span to the next.
	struct SpanRun {
		int span = 0;
		int spacing_end = 0; // Characters from here on get no extra spacing.
		bool zero_width = false;
		RID previous_font;
	};

#ifdef MODULE_FREETYPE_ENABLED
	struct GlyphRenderMode {
		FT_Render_Mode mode = FT_RENDER_MODE_NORMAL;
		bool bgr = false;
	};

	static GlyphRenderMode _glyph_render_mode(FontAntialiasing in_antialiasing, int32_t in_glyph);
	bool _init_freetype(bool in_silent) const;
	bool _load_face(FontFallback *in_font_data, bool in_silent) const;
	bool _load_dynamic_size(FontForSizeFallback *in_cache, bool in_silent) const;
	void _select_size(FontForSizeFallback *in_cache) const;
	void _read_face_info(FontFallback *in_font_data) const;
	void _read_variation_axes(FontFallback *in_font_data) const;
	void _apply_variation_coordinates(FontFallback *in_font_data) const;
	FT_Fixed _axis_coordinate(const Dictionary &in_requested, const FT_Var_Axis &in_axis) const;
	bool _render_glyph(FontForSizeFallback *in_cache, int32_t in_glyph, FontGlyph &out_glyph) const;
	FontGlyph _render_fill(FontForSizeFallback *in_cache, const Vector2 &in_advance, const GlyphRenderMode &in_mode) const;
	bool _try_render_stroke(FontForSizeFallback *in_cache, const GlyphRenderMode &in_mode, FontGlyph &out_glyph) const;
	FT_Int32 _glyph_load_flags(const FontFallback *in_font_data, bool in_outlined) const;
	void _apply_synthetic_style(const FontFallback *in_font_data, int in_size, FT_Outline *io_outline) const;
	double _contour_scale(const FontForSizeFallback *in_cache, int64_t in_size) const;
	void _render_variants(FontFallback *in_font_data, const Vector2i &in_size, int32_t in_index);
#endif

	int _subpixel_steps(const FontFallback *in_font_data, int in_size, int in_unit) const;
	bool _try_cached_glyph(const FontForSizeFallback *in_cache, int32_t in_glyph, FontGlyph &out_glyph) const;
	bool _try_any_size_cache(FontFallback *in_font_data, FontForSizeFallback *&out_cache) const;

	DrawScale _draw_scale(const FontFallback *in_font_data, float in_requested) const;
	bool _is_drawn_lcd(const FontFallback *in_font_data) const;
	int32_t _drawn_glyph_index(const FontFallback *in_font_data, int in_size, real_t in_pos_x, int64_t in_index) const;
	bool _try_load_drawn_glyph(FontFallback *in_font_data, real_t in_pos_x, int64_t in_index, GlyphDraw &io_draw) const;
	bool _is_color_glyph(const FontFallback *in_font_data, const GlyphDraw &in_draw) const;
	Rect2 _bitmap_glyph_rect(const FontFallback *in_font_data, const GlyphDraw &in_draw, const GlyphTarget &in_target) const;
	void _emit_glyph(const FontFallback *in_font_data, const GlyphDraw &in_draw, const GlyphTarget &in_target) const;

	SystemFontRequest _system_font_request(const RID &in_fdef) const;
	int _style_score(const RID &in_face, const SystemFontRequest &in_request) const;
	RID _find_cached_face(const SystemFontKey &in_key, const SystemFontRequest &in_request, char32_t in_char) const;
	BestFace _best_collection_face(const RID &in_font, const SystemFontRequest &in_request, char32_t in_char);
	void _match_variation_axes(const RID &in_font, const SystemFontRequest &in_request, Dictionary &io_variation);
	bool _suits_msdf(const RID &in_font) const;
	void _configure_system_font(const RID &in_font, const SystemFontKey &in_key, const Dictionary &in_variation);
	RID _load_system_face(const SystemFontKey &in_key, const SystemFontRequest &in_request, char32_t in_char);

	RID _find_fallback_font(const ShapedTextDataFallback::Span &in_span, char32_t in_char);
	void _choose_dot_font(const ShapedTextDataFallback::Span &in_span, char32_t in_ellipsis, EllipsisGlyphs &io_glyphs);
	EllipsisGlyphs _choose_ellipsis(const ShapedTextDataFallback *in_sd, const TrimRequest &in_request);
	int _measure_ellipsis(const ShapedTextDataFallback *in_sd, const EllipsisGlyphs &in_glyphs, const TrimRequest &in_request) const;
	void _append_ellipsis_space(ShapedTextDataFallback *in_sd, const EllipsisGlyphs &in_glyphs) const;
	void _append_ellipsis_dots(ShapedTextDataFallback *in_sd, const EllipsisGlyphs &in_glyphs) const;
	void _trim_line(ShapedTextDataFallback *in_sd, const TrimRequest &in_request);

	int _spacing_end(const ShapedTextDataFallback *in_sd, int in_span) const;
	RID _pick_font(const ShapedTextDataFallback *in_sd, const Glyph &in_glyph, const RID &in_previous);
	void _grow_for_font_glyph(ShapedTextDataFallback *in_sd, const Glyph &in_glyph) const;
	void _grow_for_hex_box(ShapedTextDataFallback *in_sd, const Glyph &in_glyph) const;
	void _grow_line_height(ShapedTextDataFallback *in_sd, const Glyph &in_glyph) const;
	void _set_glyph_metrics(ShapedTextDataFallback *in_sd, Glyph &io_glyph) const;
	void _kern_previous(ShapedTextDataFallback *in_sd, const Glyph &in_glyph) const;
	void _place_font_glyph(ShapedTextDataFallback *in_sd, Glyph &io_glyph, const SpanRun &in_run) const;
	void _shape_character(ShapedTextDataFallback *in_sd, int in_position, SpanRun &io_run);
	double _place_object(ShapedTextDataFallback *in_sd, ShapedTextDataFallback::EmbeddedObject &io_object) const;
	void _append_object_glyph(ShapedTextDataFallback *in_sd, int in_span) const;

	void _copy_settings(const ShapedTextDataFallback *in_source, ShapedTextDataFallback *out_copy) const;
	void _find_span_range(const ShapedTextDataFallback *in_source, ShapedTextDataFallback *io_copy) const;
	void _show_soft_hyphen(const ShapedTextDataFallback *in_copy, Glyph &io_glyph) const;
	void _append_substr_glyph(const ShapedTextDataFallback *in_source, ShapedTextDataFallback *io_copy, Glyph in_glyph) const;
	void _remeasure(ShapedTextDataFallback *in_sd) const;
	int _find_span_around(const Vector<ShapedTextDataFallback::Span> &in_spans, const Glyph &in_glyph) const;

	void _generate_runs(ShapedTextDataFallback *in_sd) const;
	void _realign(ShapedTextDataFallback *in_sd) const;
	void _update_object_offsets(ShapedTextDataFallback *in_sd) const;
	_FORCE_INLINE_ RID _find_sys_font_for_text(const RID &in_fdef, const String &in_script_code, const String &in_language, const String &in_text);

	Mutex ft_mutex;

protected:
	static void register_members() {}

	void full_copy(ShapedTextDataFallback *in_shaped);
	void invalidate(ShapedTextDataFallback *in_shaped);

public:
	MODBIND1RC(bool, has_feature, Feature);
	MODBIND0RC(String, get_name);
	MODBIND0RC(String, get_short_name);
	MODBIND0RC(int64_t, get_features);

	MODBIND1(free_rid, const RID &);
	MODBIND1R(bool, has, const RID &);
	MODBIND1R(bool, load_support_data, const String &);

	MODBIND0RC(String, get_support_data_filename);
	MODBIND0RC(String, get_support_data_info);
	MODBIND1RC(bool, save_support_data, const String &);
	MODBIND0RC(PackedByteArray, get_support_data);
	MODBIND1RC(bool, is_locale_using_support_data, const String &);

	MODBIND1RC(bool, is_locale_right_to_left, const String &);

	MODBIND1RC(int64_t, name_to_tag, const String &);
	MODBIND1RC(String, tag_to_name, int64_t);

	/* Font interface */

	MODBIND0R(RID, create_font);
	MODBIND1R(RID, create_font_linked_variation, const RID &);

	MODBIND2(font_set_data, const RID &, const PackedByteArray &);
	MODBIND3(font_set_data_ptr, const RID &, const uint8_t *, int64_t);

	MODBIND2(font_set_face_index, const RID &, int64_t);
	MODBIND1RC(int64_t, font_get_face_index, const RID &);

	MODBIND1RC(int64_t, font_get_face_count, const RID &);

	MODBIND2(font_set_style, const RID &, BitField<FontStyle>);
	MODBIND1RC(BitField<FontStyle>, font_get_style, const RID &);

	MODBIND2(font_set_style_name, const RID &, const String &);
	MODBIND1RC(String, font_get_style_name, const RID &);

	MODBIND2(font_set_weight, const RID &, int64_t);
	MODBIND1RC(int64_t, font_get_weight, const RID &);

	MODBIND2(font_set_stretch, const RID &, int64_t);
	MODBIND1RC(int64_t, font_get_stretch, const RID &);

	MODBIND2(font_set_name, const RID &, const String &);
	MODBIND1RC(String, font_get_name, const RID &);

	MODBIND2(font_set_antialiasing, const RID &, TextSystem::FontAntialiasing);
	MODBIND1RC(TextSystem::FontAntialiasing, font_get_antialiasing, const RID &);

	MODBIND2(font_set_disable_embedded_bitmaps, const RID &, bool);
	MODBIND1RC(bool, font_get_disable_embedded_bitmaps, const RID &);

	MODBIND2(font_set_generate_mipmaps, const RID &, bool);
	MODBIND1RC(bool, font_get_generate_mipmaps, const RID &);

	MODBIND2(font_set_multichannel_signed_distance_field, const RID &, bool);
	MODBIND1RC(bool, font_is_multichannel_signed_distance_field, const RID &);

	MODBIND2(font_set_msdf_pixel_range, const RID &, int64_t);
	MODBIND1RC(int64_t, font_get_msdf_pixel_range, const RID &);

	MODBIND2(font_set_msdf_size, const RID &, int64_t);
	MODBIND1RC(int64_t, font_get_msdf_size, const RID &);

	MODBIND2(font_set_fixed_size, const RID &, int64_t);
	MODBIND1RC(int64_t, font_get_fixed_size, const RID &);

	MODBIND2(font_set_fixed_size_scale_mode, const RID &, FixedSizeScaleMode);
	MODBIND1RC(FixedSizeScaleMode, font_get_fixed_size_scale_mode, const RID &);

	MODBIND2(font_set_allow_system_fallback, const RID &, bool);
	MODBIND1RC(bool, font_is_allow_system_fallback, const RID &);
	MODBIND0(font_clear_system_fallback_cache);

	MODBIND2(font_set_force_autohinter, const RID &, bool);
	MODBIND1RC(bool, font_is_force_autohinter, const RID &);

	MODBIND2(font_set_modulate_color_glyphs, const RID &, bool);
	MODBIND1RC(bool, font_is_modulate_color_glyphs, const RID &);

	MODBIND1RC(int64_t, font_get_palette_count, const RID &);
	MODBIND2RC(String, font_get_palette_name, const RID &, int64_t);
	MODBIND2RC(Vector<Color>, font_get_palette_colors, const RID &, int64_t);
	MODBIND2(font_set_palette_custom_colors, const RID &, const Vector<Color> &);
	MODBIND1RC(Vector<Color>, font_get_palette_custom_colors, const RID &);
	MODBIND1RC(int64_t, font_get_used_palette, const RID &);
	MODBIND2(font_set_used_palette, const RID &, int64_t);

	MODBIND2(font_set_subpixel_positioning, const RID &, SubpixelPositioning);
	MODBIND1RC(SubpixelPositioning, font_get_subpixel_positioning, const RID &);

	MODBIND2(font_set_keep_rounding_remainders, const RID &, bool);
	MODBIND1RC(bool, font_get_keep_rounding_remainders, const RID &);

	MODBIND2(font_set_embolden, const RID &, double);
	MODBIND1RC(double, font_get_embolden, const RID &);

	MODBIND3(font_set_spacing, const RID &, SpacingType, int64_t);
	MODBIND2RC(int64_t, font_get_spacing, const RID &, SpacingType);

	MODBIND2(font_set_baseline_offset, const RID &, double);
	MODBIND1RC(double, font_get_baseline_offset, const RID &);

	MODBIND2(font_set_transform, const RID &, const Transform2D &);
	MODBIND1RC(Transform2D, font_get_transform, const RID &);

	MODBIND2(font_set_variation_coordinates, const RID &, const Dictionary &);
	MODBIND1RC(Dictionary, font_get_variation_coordinates, const RID &);

	MODBIND2(font_set_oversampling, const RID &, double);
	MODBIND1RC(double, font_get_oversampling, const RID &);

	MODBIND2(font_set_hinting, const RID &, TextSystem::Hinting);
	MODBIND1RC(TextSystem::Hinting, font_get_hinting, const RID &);

	MODBIND1RC(TypedArray<Vector2i>, font_get_size_cache_list, const RID &);
	MODBIND1(font_clear_size_cache, const RID &);
	MODBIND2(font_remove_size_cache, const RID &, const Vector2i &);
	MODBIND1RC(TypedArray<Dictionary>, font_get_size_cache_info, const RID &);

	MODBIND3(font_set_ascent, const RID &, int64_t, double);
	MODBIND2RC(double, font_get_ascent, const RID &, int64_t);

	MODBIND3(font_set_descent, const RID &, int64_t, double);
	MODBIND2RC(double, font_get_descent, const RID &, int64_t);

	MODBIND3(font_set_underline_position, const RID &, int64_t, double);
	MODBIND2RC(double, font_get_underline_position, const RID &, int64_t);

	MODBIND3(font_set_underline_thickness, const RID &, int64_t, double);
	MODBIND2RC(double, font_get_underline_thickness, const RID &, int64_t);

	MODBIND3(font_set_scale, const RID &, int64_t, double);
	MODBIND2RC(double, font_get_scale, const RID &, int64_t);

	MODBIND2RC(int64_t, font_get_texture_count, const RID &, const Vector2i &);
	MODBIND2(font_clear_textures, const RID &, const Vector2i &);
	MODBIND3(font_remove_texture, const RID &, const Vector2i &, int64_t);

	MODBIND4(font_set_texture_image, const RID &, const Vector2i &, int64_t, const Ref<Image> &);
	MODBIND3RC(Ref<Image>, font_get_texture_image, const RID &, const Vector2i &, int64_t);

	MODBIND4(font_set_texture_offsets, const RID &, const Vector2i &, int64_t, const PackedInt32Array &);
	MODBIND3RC(PackedInt32Array, font_get_texture_offsets, const RID &, const Vector2i &, int64_t);

	MODBIND2RC(PackedInt32Array, font_get_glyph_list, const RID &, const Vector2i &);
	MODBIND2(font_clear_glyphs, const RID &, const Vector2i &);
	MODBIND3(font_remove_glyph, const RID &, const Vector2i &, int64_t);

	MODBIND3RC(Vector2, font_get_glyph_advance, const RID &, int64_t, int64_t);
	MODBIND4(font_set_glyph_advance, const RID &, int64_t, int64_t, const Vector2 &);

	MODBIND3RC(Vector2, font_get_glyph_offset, const RID &, const Vector2i &, int64_t);
	MODBIND4(font_set_glyph_offset, const RID &, const Vector2i &, int64_t, const Vector2 &);

	MODBIND3RC(Vector2, font_get_glyph_size, const RID &, const Vector2i &, int64_t);
	MODBIND4(font_set_glyph_size, const RID &, const Vector2i &, int64_t, const Vector2 &);

	MODBIND3RC(Rect2, font_get_glyph_uv_rect, const RID &, const Vector2i &, int64_t);
	MODBIND4(font_set_glyph_uv_rect, const RID &, const Vector2i &, int64_t, const Rect2 &);

	MODBIND3RC(int64_t, font_get_glyph_texture_idx, const RID &, const Vector2i &, int64_t);
	MODBIND4(font_set_glyph_texture_idx, const RID &, const Vector2i &, int64_t, int64_t);

	MODBIND3RC(RID, font_get_glyph_texture_rid, const RID &, const Vector2i &, int64_t);
	MODBIND3RC(Size2, font_get_glyph_texture_size, const RID &, const Vector2i &, int64_t);

	MODBIND3RC(Dictionary, font_get_glyph_contours, const RID &, int64_t, int64_t);

	MODBIND2RC(TypedArray<Vector2i>, font_get_kerning_list, const RID &, int64_t);
	MODBIND2(font_clear_kerning_map, const RID &, int64_t);
	MODBIND3(font_remove_kerning, const RID &, int64_t, const Vector2i &);

	MODBIND4(font_set_kerning, const RID &, int64_t, const Vector2i &, const Vector2 &);
	MODBIND3RC(Vector2, font_get_kerning, const RID &, int64_t, const Vector2i &);

	MODBIND4RC(int64_t, font_get_glyph_index, const RID &, int64_t, int64_t, int64_t);
	MODBIND3RC(int64_t, font_get_char_from_glyph_index, const RID &, int64_t, int64_t);

	MODBIND2RC(bool, font_has_char, const RID &, int64_t);
	MODBIND1RC(String, font_get_supported_chars, const RID &);
	MODBIND1RC(PackedInt32Array, font_get_supported_glyphs, const RID &);

	MODBIND4(font_render_range, const RID &, const Vector2i &, int64_t, int64_t);
	MODBIND3(font_render_glyph, const RID &, const Vector2i &, int64_t);

	MODBIND7C(font_draw_glyph, const RID &, const RID &, int64_t, const Vector2 &, int64_t, const Color &, float);
	MODBIND8C(font_draw_glyph_outline, const RID &, const RID &, int64_t, int64_t, const Vector2 &, int64_t, const Color &, float);

	MODBIND2RC(bool, font_is_language_supported, const RID &, const String &);
	MODBIND3(font_set_language_support_override, const RID &, const String &, bool);
	MODBIND2R(bool, font_get_language_support_override, const RID &, const String &);
	MODBIND2(font_remove_language_support_override, const RID &, const String &);
	MODBIND1R(PackedStringArray, font_get_language_support_overrides, const RID &);

	MODBIND2RC(bool, font_is_script_supported, const RID &, const String &);
	MODBIND3(font_set_script_support_override, const RID &, const String &, bool);
	MODBIND2R(bool, font_get_script_support_override, const RID &, const String &);
	MODBIND2(font_remove_script_support_override, const RID &, const String &);
	MODBIND1R(PackedStringArray, font_get_script_support_overrides, const RID &);

	MODBIND2(font_set_opentype_feature_overrides, const RID &, const Dictionary &);
	MODBIND1RC(Dictionary, font_get_opentype_feature_overrides, const RID &);

	MODBIND1RC(Dictionary, font_supported_feature_list, const RID &);
	MODBIND1RC(Dictionary, font_supported_variation_list, const RID &);

	MODBIND1(reference_oversampling_level, double);
	MODBIND1(unreference_oversampling_level, double);

	/* Shaped text buffer interface */

	MODBIND2R(RID, create_shaped_text, Direction, Orientation);

	MODBIND1(shaped_text_clear, const RID &);
	MODBIND1R(RID, shaped_text_duplicate, const RID &);

	MODBIND2(shaped_text_set_direction, const RID &, Direction);
	MODBIND1RC(Direction, shaped_text_get_direction, const RID &);
	MODBIND1RC(Direction, shaped_text_get_inferred_direction, const RID &);

	MODBIND2(shaped_text_set_bidi_override, const RID &, const Array &);

	MODBIND2(shaped_text_set_custom_punctuation, const RID &, const String &);
	MODBIND1RC(String, shaped_text_get_custom_punctuation, const RID &);

	MODBIND2(shaped_text_set_custom_ellipsis, const RID &, int64_t);
	MODBIND1RC(int64_t, shaped_text_get_custom_ellipsis, const RID &);

	MODBIND2(shaped_text_set_orientation, const RID &, Orientation);
	MODBIND1RC(Orientation, shaped_text_get_orientation, const RID &);

	MODBIND2(shaped_text_set_preserve_invalid, const RID &, bool);
	MODBIND1RC(bool, shaped_text_get_preserve_invalid, const RID &);

	MODBIND2(shaped_text_set_preserve_control, const RID &, bool);
	MODBIND1RC(bool, shaped_text_get_preserve_control, const RID &);

	MODBIND3(shaped_text_set_spacing, const RID &, SpacingType, int64_t);
	MODBIND2RC(int64_t, shaped_text_get_spacing, const RID &, SpacingType);

	MODBIND7R(bool, shaped_text_add_string, const RID &, const String &, const TypedArray<RID> &, int64_t, const Dictionary &, const String &, const Variant &);
	MODBIND6R(bool, shaped_text_add_object, const RID &, const Variant &, const Size2 &, InlineAlignment, int64_t, double);
	MODBIND5R(bool, shaped_text_resize_object, const RID &, const Variant &, const Size2 &, InlineAlignment, double);
	MODBIND2RC(bool, shaped_text_has_object, const RID &, const Variant &);
	MODBIND1RC(String, shaped_get_text, const RID &);

	MODBIND1RC(int64_t, shaped_get_span_count, const RID &);
	MODBIND2RC(Variant, shaped_get_span_meta, const RID &, int64_t);
	MODBIND2RC(Variant, shaped_get_span_embedded_object, const RID &, int64_t);
	MODBIND2RC(String, shaped_get_span_text, const RID &, int64_t);
	MODBIND2RC(Variant, shaped_get_span_object, const RID &, int64_t);
	MODBIND5(shaped_set_span_update_font, const RID &, int64_t, const TypedArray<RID> &, int64_t, const Dictionary &);

	MODBIND1RC(int64_t, shaped_get_run_count, const RID &);
	MODBIND2RC(String, shaped_get_run_text, const RID &, int64_t);
	MODBIND2RC(Vector2i, shaped_get_run_range, const RID &, int64_t);
	MODBIND2RC(Vector2i, shaped_get_run_glyph_range, const RID &, int64_t);
	MODBIND2RC(RID, shaped_get_run_font_rid, const RID &, int64_t);
	MODBIND2RC(int, shaped_get_run_font_size, const RID &, int64_t);
	MODBIND2RC(String, shaped_get_run_language, const RID &, int64_t);
	MODBIND2RC(Direction, shaped_get_run_direction, const RID &, int64_t);
	MODBIND2RC(Variant, shaped_get_run_object, const RID &, int64_t);

	MODBIND3RC(RID, shaped_text_substr, const RID &, int64_t, int64_t);
	MODBIND1RC(RID, shaped_text_get_parent, const RID &);

	MODBIND3R(double, shaped_text_fit_to_width, const RID &, double, BitField<TextSystem::JustificationFlag>);
	MODBIND2R(double, shaped_text_tab_align, const RID &, const PackedFloat32Array &);

	MODBIND1R(bool, shaped_text_shape, const RID &);
	MODBIND1R(bool, shaped_text_update_breaks, const RID &);
	MODBIND1R(bool, shaped_text_update_justification_ops, const RID &);

	MODBIND1RC(int64_t, shaped_text_get_trim_pos, const RID &);
	MODBIND1RC(int64_t, shaped_text_get_ellipsis_pos, const RID &);
	MODBIND1RC(const Glyph *, shaped_text_get_ellipsis_glyphs, const RID &);
	MODBIND1RC(int64_t, shaped_text_get_ellipsis_glyph_count, const RID &);

	MODBIND3(shaped_text_overrun_trim_to_width, const RID &, double, BitField<TextSystem::TextOverrunFlag>);

	MODBIND1RC(bool, shaped_text_is_ready, const RID &);

	MODBIND1RC(const Glyph *, shaped_text_get_glyphs, const RID &);
	MODBIND1R(const Glyph *, shaped_text_sort_logical, const RID &);
	MODBIND1RC(int64_t, shaped_text_get_glyph_count, const RID &);

	MODBIND1RC(Vector2i, shaped_text_get_range, const RID &);

	MODBIND1RC(Array, shaped_text_get_objects, const RID &);
	MODBIND2RC(Rect2, shaped_text_get_object_rect, const RID &, const Variant &);
	MODBIND2RC(Vector2i, shaped_text_get_object_range, const RID &, const Variant &);
	MODBIND2RC(int64_t, shaped_text_get_object_glyph, const RID &, const Variant &);

	MODBIND1RC(Size2, shaped_text_get_size, const RID &);
	MODBIND1RC(double, shaped_text_get_ascent, const RID &);
	MODBIND1RC(double, shaped_text_get_descent, const RID &);
	MODBIND1RC(double, shaped_text_get_width, const RID &);
	MODBIND1RC(double, shaped_text_get_underline_position, const RID &);
	MODBIND1RC(double, shaped_text_get_underline_thickness, const RID &);

	MODBIND1RC(PackedInt32Array, shaped_text_get_character_breaks, const RID &);

	MODBIND3RC(PackedInt32Array, string_get_word_breaks, const String &, const String &, int64_t);

	MODBIND2RC(String, string_to_upper, const String &, const String &);
	MODBIND2RC(String, string_to_lower, const String &, const String &);
	MODBIND2RC(String, string_to_title, const String &, const String &);

	MODBIND0(cleanup);

	TextSystemFallback();
	~TextSystemFallback();
};
