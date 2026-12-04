/**************************************************************************/
/*  text_system_advanced.h                                                */

#pragma once

/*************************************************************************/
/* ICU/HarfBuzz/Graphite backed Text Server implementation with BiDi,    */
/* shaping and advanced font features support.                           */
/*************************************************************************/

#include "script_iterator.h"

#include "core/containers/hash_map.h"
#include "core/containers/rid_owner.h"
#include "core/containers/safe_refcount.h"
#include "core/native_extension/ext_wrappers.gen.h"
#include "scene/resources/image_texture.h"
#include "systems/text/glyph_atlas.h"
#include "systems/text/text_system_extension.h"

#include "modules/modules_enabled.gen.h" // For freetype, msdfgen, svg.

// Thirdparty headers.

ORBLIT_GCC_WARNING_PUSH_AND_IGNORE("-Wshadow")
#if defined(__EMSCRIPTEN__) || (defined(__MINGW32__) && __clang_major__ >= 21)
ORBLIT_CLANG_WARNING_PUSH_AND_IGNORE("-Wunnecessary-virtual-specifier")
#endif

#include <unicode/ubidi.h>
#include <unicode/ubrk.h>
#include <unicode/uchar.h>
#include <unicode/uclean.h>
#include <unicode/udata.h>
#include <unicode/uiter.h>
#include <unicode/uloc.h>
#include <unicode/unorm2.h>
#include <unicode/uscript.h>
#include <unicode/uspoof.h>
#include <unicode/ustring.h>
#include <unicode/utypes.h>

ORBLIT_GCC_WARNING_POP
#if defined(__EMSCRIPTEN__) || (defined(__MINGW32__) && __clang_major__ >= 21)
ORBLIT_CLANG_WARNING_POP
#endif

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
#include <hb-ft.h>
#include <hb-ot.h>
#endif

#include <hb-icu.h>
#include <hb.h>
#if HB_VERSION_ATLEAST(13, 0, 0)
#include <hb-raster.h>
#endif

/*************************************************************************/

class TextSystemAdvanced : public TextSystemExtension {
	ORBLIT_CLASS(TextSystemAdvanced, TextSystemExtension);
	_THREAD_SAFE_CLASS_

	struct FeatureInfo {
		StringName name;
		Variant::Type vtype = Variant::INT;
		bool hidden = false;
	};

	HashMap<StringName, int32_t> feature_sets;
	HashMap<int32_t, FeatureInfo> feature_sets_inv;

	enum LineBreakStrictness {
		LB_AUTO,
		LB_LOOSE,
		LB_NORMAL,
		LB_STRICT,
	};

	SafeNumeric<TextSystem::FontLCDSubpixelLayout> lcd_subpixel_layout{ TextSystem::FontLCDSubpixelLayout::FONT_LCD_SUBPIXEL_LAYOUT_NONE };
	LineBreakStrictness lb_strictness = LB_AUTO;
	void _update_settings();

	void _insert_feature_sets();
	_FORCE_INLINE_ void _insert_feature(const StringName &in_name_arg, int32_t in_tag, Variant::Type in_vtype = Variant::INT, bool in_hidden = false);

	// ICU support data.

	static bool icu_data_loaded;
	static PackedByteArray icu_data;
	mutable USet *allowed = nullptr;
	mutable USpoofChecker *sc_spoof = nullptr;
	mutable USpoofChecker *sc_conf = nullptr;

	mutable HashMap<String, UBreakIterator *> line_break_iterators_per_language;

	UBreakIterator *_create_line_break_iterator_for_locale(const String &in_language, UErrorCode *out_err) const;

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
		bool fix_edge = false;
	};

	struct FontAdvanced;
	struct FontForSizeAdvanced {
		double ascent = 0.0;
		double descent = 0.0;
		double underline_position = 0.0;
		double underline_thickness = 0.0;
		double scale = 1.0;

		FontAdvanced *owner = nullptr;
		uint32_t viewport_oversampling = 0;

		Vector2i size;

		Vector<GlyphAtlasPage> textures;
		HashMap<int64_t, int64_t> inv_glyph_map;
		HashMap<int32_t, FontGlyph> glyph_map;
		HashMap<Vector2i, Vector2> kerning_map;
		hb_font_t *hb_handle = nullptr;
#if HB_VERSION_ATLEAST(13, 0, 0)
		hb_face_t *hb_face = nullptr;
		bool color_paint = false;
#endif

#ifdef MODULE_FREETYPE_ENABLED
		FT_Size fsize = nullptr;
#endif

		~FontForSizeAdvanced() {
			if (hb_handle != nullptr) {
				hb_font_destroy(hb_handle);
			}
#ifdef MODULE_FREETYPE_ENABLED
			if (fsize != nullptr) {
				FT_Done_Size(fsize);
			}
#endif
		}
	};

	struct OversamplingLevel {
		HashSet<FontForSizeAdvanced *> fonts;
		int32_t refcount = 1;
	};

	mutable HashMap<uint32_t, OversamplingLevel> oversampling_levels;

	struct FontAdvancedLinkedVariation {
		RID base_font;
		int extra_spacing[4] = { 0, 0, 0, 0 };
		double baseline_offset = 0.0;
	};

	struct FontAdvanced {
		Mutex mutex;

		TextSystem::FontAntialiasing antialiasing = TextSystem::FONT_ANTIALIASING_GRAY;
		bool disable_embedded_bitmaps = true;
		bool mipmaps = false;
		bool msdf = false;
		int msdf_range = 14;
		FixedSizeScaleMode fixed_size_scale_mode = FIXED_SIZE_SCALE_DISABLE;
		int msdf_source_size = 48;
		int fixed_size = 0;
		bool allow_system_fallback = true;
		bool force_autohinter = false;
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

		HashMap<Vector2i, FontForSizeAdvanced *> cache;

#if HB_VERSION_ATLEAST(13, 0, 0)
		Vector<String> palette_names;
		Vector<PackedColorArray> palette_colors;
		PackedColorArray palette_custom_colors;
		Vector<hb_color_t> palette_custom_colors_hb;
		unsigned int palette_index = 0;

		hb_raster_paint_t *hb_rdr = nullptr;
		hb_raster_draw_t *hb_mono = nullptr;
#endif

		bool face_init = false;
		HashSet<uint32_t> supported_scripts;
		Dictionary supported_features;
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

		~FontAdvanced() {
			for (const KeyValue<Vector2i, FontForSizeAdvanced *> &E : cache) {
				heap_delete(E.value);
			}
			cache.clear();
#if HB_VERSION_ATLEAST(13, 0, 0)
			if (hb_rdr != nullptr) {
				hb_raster_paint_destroy(hb_rdr);
			}
			if (hb_mono != nullptr) {
				hb_raster_draw_destroy(hb_mono);
			}
#endif
#ifdef MODULE_FREETYPE_ENABLED
			if (face != nullptr) {
				FT_Done_Face(face);
			}
#endif
		}
	};

#ifdef MODULE_MSDFGEN_ENABLED
	_FORCE_INLINE_ FontGlyph rasterize_msdf(FontAdvanced *in_font_data, FontForSizeAdvanced *in_data_arg, int in_pixel_range, int in_rect_margin, FT_Outline *in_outline, const Vector2 &in_advance) const;
#endif
#ifdef MODULE_FREETYPE_ENABLED
	_FORCE_INLINE_ FontGlyph rasterize_bitmap(FontForSizeAdvanced *in_data_arg, int in_rect_margin, FT_Bitmap in_bitmap, int in_yofs, int in_xofs, const Vector2 &in_advance, bool in_bgra) const;
#if HB_VERSION_ATLEAST(13, 0, 0)
	_FORCE_INLINE_ FontGlyph rasterize_hb_bitmap(FontForSizeAdvanced *in_data_arg, int in_rect_margin, hb_raster_image_t *in_image_arg, const hb_raster_extents_t &in_ext, const Vector2 &in_advance, bool in_bgra) const;
#endif
#endif
	bool _ensure_glyph(FontAdvanced *in_font_data, const Vector2i &in_size_arg, int32_t in_glyph, FontGlyph &out_glyph, uint32_t in_oversampling = 0) const;
	bool _ensure_cache_for_size(FontAdvanced *in_font_data, const Vector2i &in_size_arg, FontForSizeAdvanced *&out_cache_for_size, bool in_silent = false, uint32_t in_oversampling = 0) const;
	void _use_cached_size(FontForSizeAdvanced *in_cache, uint32_t in_oversampling) const;
#ifdef MODULE_FREETYPE_ENABLED
	bool _try_load_dynamic_size(FontAdvanced *in_font_data, FontForSizeAdvanced *in_cache, bool in_silent) const;
	bool _try_open_face(FontAdvanced *in_font_data, FontForSizeAdvanced *in_cache, bool in_silent) const;
	void _set_face_size(const FontAdvanced *in_font_data, FontForSizeAdvanced *in_cache) const;
	void _create_shaping_font(const FontAdvanced *in_font_data, FontForSizeAdvanced *in_cache) const;
#if HB_VERSION_ATLEAST(13, 0, 0)
	void _read_palettes(FontAdvanced *in_font_data, hb_face_t *in_face) const;
#endif
	void _read_family_and_style(FontAdvanced *in_font_data, hb_face_t *in_face) const;
	void _read_features(FontAdvanced *in_font_data, hb_face_t *in_face, hb_tag_t in_table) const;
	void _read_face_info(FontAdvanced *in_font_data, const FontForSizeAdvanced *in_cache) const;
	void _fix_emoji_baseline(FontAdvanced *in_font_data) const;
	void _apply_variations(const FontAdvanced *in_font_data, FontForSizeAdvanced *in_cache) const;
#endif
	_FORCE_INLINE_ bool _font_validate(const RID &in_font_rid) const;
	_FORCE_INLINE_ void _font_clear_cache(FontAdvanced *in_font_data);
	static void _generateMTSDF_threaded(void *in_td, uint32_t in_y_arg);

	_FORCE_INLINE_ Vector2i _get_size(const FontAdvanced *in_font_data, int in_size_arg) const {
		if (in_font_data->msdf) {
			return Vector2i(in_font_data->msdf_source_size * 64, 0);
		} else if (in_font_data->fixed_size > 0) {
			return Vector2i(in_font_data->fixed_size * 64, 0);
		} else {
			return Vector2i(in_size_arg * 64, 0);
		}
	}

	_FORCE_INLINE_ Vector2i _get_size_outline(const FontAdvanced *in_font_data, const Vector2i &in_size_arg) const {
		if (in_font_data->msdf) {
			return Vector2i(in_font_data->msdf_source_size * 64, 0);
		} else if (in_font_data->fixed_size > 0) {
			return Vector2i(in_font_data->fixed_size * 64, MIN(in_size_arg.y, 1));
		} else {
			return Vector2i(in_size_arg.x * 64, in_size_arg.y);
		}
	}

	_FORCE_INLINE_ double _get_extra_advance(RID in_font_rid, int in_font_size) const;
	_FORCE_INLINE_ Variant::Type _get_tag_type(int64_t in_tag) const;
	_FORCE_INLINE_ bool _get_tag_hidden(int64_t in_tag) const;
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
		bool rtl = false;
		int64_t span_index = -1;
	};

	struct ShapedTextDataAdvanced {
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

			// Neighbors styled alike are shaped as one run.
			bool has_same_style(const Span &in_other) const {
				return fonts == in_other.fonts && font_size == in_other.font_size && language == in_other.language && features == in_other.features;
			}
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
		int base_para_direction = UBIDI_DEFAULT_LTR;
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

		LocalVector<Glyph> glyphs;
		LocalVector<Glyph> glyphs_logical;

		/* Intermediate data */
		Char16String utf16;
		Vector<UBiDi *> bidi_iter;
		Vector<Vector3i> bidi_override;
		ScriptIterator *script_iter = nullptr;
		hb_buffer_t *hb_buffer = nullptr;

		HashMap<int, bool> jstops;
		HashMap<int, bool> breaks;
		PackedInt32Array chars;
		int break_inserts = 0;
		bool break_ops_valid = false;
		bool js_ops_valid = false;
		bool chars_valid = false;

		// True for characters that are drawn as nothing at all.
		bool is_zero_width(char32_t in_char) const;
		// True when a character the font has no glyph for may stay as it is.
		bool allows_missing_glyph(char32_t in_char, float in_advance) const;

		~ShapedTextDataAdvanced() {
			for (int i = 0; i < bidi_iter.size(); i++) {
				if (bidi_iter[i]) {
					ubidi_close(bidi_iter[i]);
				}
			}
			heap_delete(script_iter);
			if (hb_buffer) {
				hb_buffer_destroy(hb_buffer);
			}
		}
	};

	// Common data.

	mutable RID_PtrOwner<FontAdvancedLinkedVariation> font_var_owner;
	mutable RID_PtrOwner<FontAdvanced> font_owner;
	mutable RID_PtrOwner<ShapedTextDataAdvanced> shaped_owner{ 65536, 1048576 };

	_FORCE_INLINE_ FontAdvanced *_get_font_data(const RID &in_font_rid) const {
		RID rid = in_font_rid;
		FontAdvancedLinkedVariation *fdv = font_var_owner.get_or_null(rid);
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

		SystemFontKey(const String &in_font_name, bool in_italic, int in_weight, int in_stretch, RID in_font, const TextSystemAdvanced *in_fb) {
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

	void _update_chars(ShapedTextDataAdvanced *in_sd) const;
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
		FontForSizeAdvanced *cache = nullptr;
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

#ifdef MODULE_FREETYPE_ENABLED
	struct GlyphRenderMode {
		FT_Render_Mode mode = FT_RENDER_MODE_NORMAL;
		bool bgr = false;
	};

	// A glyph loaded into its face, on the way to the atlas.
	struct LoadedGlyph {
		int32_t index = 0; // In the face.
		int32_t key = 0; // The index with its sub-pixel shift and LCD layout bits.
		float shift = 0.0; // Sub-pixel shift and bold width, for HarfBuzz.
		Vector2 advance;
	};

	static GlyphRenderMode _glyph_render_mode(FontAntialiasing in_antialiasing, int32_t in_glyph);
	bool _init_freetype(bool in_silent) const;
	bool _render_glyph(FontForSizeAdvanced *in_cache, int32_t in_glyph, FontGlyph &out_glyph) const;
	FontGlyph _render_fill(FontForSizeAdvanced *in_cache, const LoadedGlyph &in_glyph, bool &io_fix_edge) const;
#if HB_VERSION_ATLEAST(13, 0, 0)
	FontGlyph _render_gray(FontForSizeAdvanced *in_cache, const LoadedGlyph &in_glyph, bool &io_fix_edge) const;
	bool _try_paint_color_glyph(FontForSizeAdvanced *in_cache, const LoadedGlyph &in_glyph, FontGlyph &out_glyph) const;
	bool _try_draw_outline(FontForSizeAdvanced *in_cache, const LoadedGlyph &in_glyph, FontGlyph &out_glyph) const;
#endif
	bool _try_render_stroke(FontForSizeAdvanced *in_cache, const GlyphRenderMode &in_mode, FontGlyph &out_glyph) const;
	FT_Int32 _glyph_load_flags(const FontAdvanced *in_font_data, bool in_outlined) const;
	void _apply_synthetic_style(const FontAdvanced *in_font_data, int in_size, FT_Outline *io_outline) const;
	double _contour_scale(const FontForSizeAdvanced *in_cache, int64_t in_size) const;
	void _render_variants(FontAdvanced *in_font_data, const Vector2i &in_size, int32_t in_index);
#endif

	int _subpixel_steps(const FontAdvanced *in_font_data, int in_size) const;
	bool _try_cached_glyph(const FontForSizeAdvanced *in_cache, int32_t in_glyph, FontGlyph &out_glyph) const;
	bool _try_any_size_cache(FontAdvanced *in_font_data, FontForSizeAdvanced *&out_cache) const;

	DrawScale _draw_scale(const FontAdvanced *in_font_data, float in_requested) const;
	bool _is_drawn_lcd(const FontAdvanced *in_font_data) const;
	int32_t _drawn_glyph_index(const FontAdvanced *in_font_data, int in_size, real_t in_pos_x, int64_t in_index) const;
	bool _try_load_drawn_glyph(FontAdvanced *in_font_data, real_t in_pos_x, int64_t in_index, GlyphDraw &io_draw) const;
	bool _is_color_glyph(const FontAdvanced *in_font_data, const GlyphDraw &in_draw) const;
	Rect2 _bitmap_glyph_rect(const FontAdvanced *in_font_data, const GlyphDraw &in_draw, const GlyphTarget &in_target) const;
	void _emit_glyph(const FontAdvanced *in_font_data, const GlyphDraw &in_draw, const GlyphTarget &in_target) const;

	SystemFontRequest _system_font_request(const RID &in_fdef) const;
	int _style_score(const RID &in_face, const SystemFontRequest &in_request) const;
	RID _find_cached_face(const SystemFontKey &in_key, const SystemFontRequest &in_request, char32_t in_char) const;
	BestFace _best_collection_face(const RID &in_font, const SystemFontRequest &in_request, char32_t in_char);
	void _match_variation_axes(const RID &in_font, const SystemFontRequest &in_request, Dictionary &io_variation);
	bool _suits_msdf(const RID &in_font) const;
	void _configure_system_font(const RID &in_font, const SystemFontKey &in_key, const Dictionary &in_variation);
	RID _load_system_face(const SystemFontKey &in_key, const SystemFontRequest &in_request, char32_t in_char);

	double _place_object(ShapedTextDataAdvanced *in_sd, ShapedTextDataAdvanced::EmbeddedObject &io_object) const;
	void _copy_settings(const ShapedTextDataAdvanced *in_source, ShapedTextDataAdvanced *out_copy) const;
	void _remeasure(ShapedTextDataAdvanced *in_sd) const;
	int _find_span_around(const Vector<ShapedTextDataAdvanced::Span> &in_spans, const Glyph &in_glyph) const;

	void _generate_runs(ShapedTextDataAdvanced *in_sd) const;
	void _realign(ShapedTextDataAdvanced *in_sd) const;
	void _update_object_offsets(ShapedTextDataAdvanced *in_sd) const;
	int64_t _convert_pos(const String &in_utf32, const Char16String &in_utf16, int64_t in_pos_arg) const;
	int64_t _convert_pos(const ShapedTextDataAdvanced *in_sd, int64_t in_pos_arg) const;
	int64_t _convert_pos_inv(const ShapedTextDataAdvanced *in_sd, int64_t in_pos_arg) const;
	bool _shape_substr(ShapedTextDataAdvanced *in_new_sd, const ShapedTextDataAdvanced *in_sd, int64_t in_start, int64_t in_length_arg) const;

	struct FontPriorityList {
		friend class TextSystemAdvanced;

		const int PRIORITY_SKIP = 100; // Font already used.
		const int PRIORITY_MAX = 2;
		int current_priority = 0;
		uint32_t current_index = 0;
		uint32_t font_count = 0;
		String language;
		String script_code;
		bool color = false;
		LocalVector<Pair<RID, int>> unprocessed_fonts;
		LocalVector<RID> fonts;
		const TextSystemAdvanced *text_system;

		FontPriorityList(const TextSystemAdvanced *in_text_system, const Array &in_fonts, const String &in_language, const String &in_script_code, bool in_color) {
			text_system = in_text_system;
			language = in_language;
			script_code = in_script_code;
			font_count = in_fonts.size();
			color = in_color;

			unprocessed_fonts.reserve(font_count);
			for (uint32_t i = 0; i < font_count; i++) {
				unprocessed_fonts.push_back(Pair<RID, int>(in_fonts[i], -1));
			}

			fonts.reserve(font_count);
			if (font_count > 0) {
				fonts.push_back(in_fonts[0]);
				unprocessed_fonts[0].second = PRIORITY_SKIP;
				current_index++;
			}
		}

		_FORCE_INLINE_ uint32_t size() const {
			return font_count;
		}

		_FORCE_INLINE_ int _get_priority(const RID &in_font) {
			if (color && text_system->_font_is_color(in_font)) {
				return 0;
			}
			return text_system->_font_is_script_supported(in_font, script_code) ? (text_system->_font_is_language_supported(in_font, language) ? 0 : 1) : 2;
		}

		RID operator[](uint32_t in_index) {
			if (in_index < fonts.size()) {
				return fonts[in_index];
			}
			while (current_priority < PRIORITY_MAX || current_index < font_count) {
				if (current_index >= font_count) {
					current_priority++;
					current_index = 0;
				}
				const RID &font = unprocessed_fonts[current_index].first;
				int &priority = unprocessed_fonts[current_index].second;
				if (priority < 0) {
					priority = _get_priority(font);
				}
				if (priority == current_priority) {
					unprocessed_fonts[current_index].second = PRIORITY_SKIP;
					fonts.push_back(font);
					if (in_index < fonts.size()) {
						return fonts[in_index];
					}
				}
				current_index++;
			}
			return RID();
		}
	};
	struct SubstrCopy;
	struct FontMetrics;
	struct BidiLine;
	struct TrimRequest;
	struct EllipsisGlyphs;
	struct RunContext;
	struct RunAttempt;
	struct RunFont;
	struct ScriptRun;

	HashSet<int> _find_word_boundaries(const String &in_text, const String &in_language) const;
	void _stretch_tabs(ShapedTextDataAdvanced *in_sd, const PackedFloat32Array &in_tab_stops) const;

	// Cutting a substring out of shaped text.
	UBiDi *_open_line_bidi(const ShapedTextDataAdvanced *in_sd, const BidiLine &in_line) const;
	void _copy_substr_settings(ShapedTextDataAdvanced *in_new_sd, const ShapedTextDataAdvanced *in_sd) const;
	void _set_substr_text(const SubstrCopy &in_copy) const;
	bool _try_append_bidi_range(const SubstrCopy &in_copy, int in_paragraph, const Vector3i &in_range) const;
	void _append_visual_run(const SubstrCopy &in_copy, int32_t in_run_start, int32_t in_run_end) const;
	void _append_substr_glyph(const SubstrCopy &in_copy, const Glyph &in_glyph, FontMetrics &io_metrics) const;
	uint32_t _try_hyphen_font(Glyph &io_glyph, const RID &in_font) const;
	void _show_soft_hyphen(const SubstrCopy &in_copy, Glyph &io_glyph) const;
	void _place_substr_object(const SubstrCopy &in_copy, const Variant &in_key) const;
	void _grow_substr_metrics(const SubstrCopy &in_copy, const Glyph &in_glyph, FontMetrics &io_metrics) const;
	void _grow_by_font(ShapedTextDataAdvanced *in_sd, const Glyph &in_glyph, FontMetrics &io_metrics) const;
	void _grow_by_hex_box(ShapedTextDataAdvanced *in_sd, const Glyph &in_glyph) const;

	// Trimming a line that overruns.
	RID _find_fallback_font(const ShapedTextDataAdvanced::Span &in_span, char32_t in_char);
	void _choose_dot_font(const ShapedTextDataAdvanced::Span &in_span, char32_t in_ellipsis, EllipsisGlyphs &io_glyphs);
	EllipsisGlyphs _choose_ellipsis(const ShapedTextDataAdvanced *in_sd, const TrimRequest &in_request);
	int _measure_ellipsis(const ShapedTextDataAdvanced *in_sd, const EllipsisGlyphs &in_glyphs, const TrimRequest &in_request) const;
	void _append_ellipsis_space(ShapedTextDataAdvanced *in_sd, const EllipsisGlyphs &in_glyphs) const;
	void _append_ellipsis_dots(ShapedTextDataAdvanced *in_sd, const EllipsisGlyphs &in_glyphs) const;
	void _trim_line(ShapedTextDataAdvanced *in_sd, const TrimRequest &in_request);

	// Character, line break and justification marks.
	void _append_characters(ShapedTextDataAdvanced *in_sd, const String &in_language, const Vector2i &in_range, int &io_previous) const;
	int _find_break_run_end(const ShapedTextDataAdvanced *in_sd, int in_first, String &out_language) const;
	void _add_iterator_breaks(ShapedTextDataAdvanced *in_sd, UBreakIterator *in_iterator, int in_first) const;
	void _add_whitespace_breaks(ShapedTextDataAdvanced *in_sd, const Vector2i &in_range) const;
	void _add_span_breaks(ShapedTextDataAdvanced *in_sd, const String &in_language, const Vector2i &in_range) const;
	void _find_break_opportunities(ShapedTextDataAdvanced *in_sd) const;
	bool _mark_cluster(const ShapedTextDataAdvanced *in_sd, int in_index, Glyph &io_first) const;
	bool _apply_break_flags(ShapedTextDataAdvanced *in_sd) const;
	void _add_kashida_stop(ShapedTextDataAdvanced *in_sd, int in_from, int in_to) const;
	void _find_justification_stops(ShapedTextDataAdvanced *in_sd) const;
	int _insert_tatweel(ShapedTextDataAdvanced *in_sd, int in_index);
	int _insert_justification_space(ShapedTextDataAdvanced *in_sd, int in_index) const;
	int _apply_justification_stop(ShapedTextDataAdvanced *in_sd, int in_index);

	// Shaping one run with one font after another.
	int _find_span(const ShapedTextDataAdvanced *in_sd, int64_t in_index, int64_t in_span_start, int64_t in_span_end) const;
	bool _uses_subpixel(const RID &in_font, int64_t in_size, double in_scale) const;
	RID _find_run_font(const RunContext &in_run, const RunAttempt &in_attempt);
	RID _find_raw_font(const RunContext &in_run, char32_t in_char, const RID &in_previous) const;
	void _place_raw_glyph(ShapedTextDataAdvanced *in_sd, char32_t in_char, Glyph &io_glyph) const;
	void _place_hex_box(ShapedTextDataAdvanced *in_sd, char32_t in_char, Glyph &io_glyph) const;
	void _add_missing_glyph(const RunContext &in_run, const RunAttempt &in_attempt, int in_index);
	void _add_missing_glyphs(const RunContext &in_run, const RunAttempt &in_attempt);
	RunFont _read_run_font(const ShapedTextDataAdvanced *in_sd, FontAdvanced *in_data, const RID &in_font, int in_size) const;
	void _feed_harfbuzz(const RunContext &in_run, const RunAttempt &in_attempt, const RID &in_font, hb_font_t *in_hb_font);
	void _position_glyph(const RunFont &in_font, const hb_glyph_position_t &in_position, double &io_remainder, Glyph &io_glyph);
	void _read_shaped_glyphs(const RunContext &in_run, const RunAttempt &in_attempt, const RunFont &in_font, LocalVector<Glyph> &out_glyphs);
	void _init_shaped_glyph(const RunContext &in_run, const RunFont &in_font, const hb_glyph_info_t &in_info, Glyph &out_glyph) const;
	void _append_cluster(ShapedTextDataAdvanced *in_sd, const RunFont &in_font, Glyph *io_cluster) const;
	void _append_shaped_glyphs(const RunContext &in_run, const RunAttempt &in_attempt, const RunFont &in_font, LocalVector<Glyph> &io_glyphs);
	void _grow_to_font(ShapedTextDataAdvanced *in_sd, const RID &in_font, int in_size) const;
	void _add_placeholder(const RunContext &in_run, const RunAttempt &in_attempt, const RID &in_font, int in_size) const;
	void _shape_run(const RunContext &in_run, const RunAttempt &in_attempt);

	// Shaping a paragraph.
	bool _shape_from_parent(ShapedTextDataAdvanced *in_sd);
	void _set_paragraph_direction(ShapedTextDataAdvanced *in_sd) const;
	UBiDi *_open_paragraph_bidi(const ShapedTextDataAdvanced *in_sd, const Vector2i &in_range, Direction in_direction) const;
	void _append_object_glyph(ShapedTextDataAdvanced *in_sd, int in_span) const;
	String _pick_run_language(const String &in_language, const String &in_script_code) const;
	int _shape_text_spans(ShapedTextDataAdvanced *in_sd, const ScriptRun &in_run, int in_first);
	void _shape_script_run(ShapedTextDataAdvanced *in_sd, const ScriptRun &in_run);
	void _shape_bidi_run(ShapedTextDataAdvanced *in_sd, const Vector2i &in_range, bool in_left_to_right);
	void _shape_bidi_range(ShapedTextDataAdvanced *in_sd, const Vector3i &in_range);
	Glyph _shape_single_glyph(ShapedTextDataAdvanced *in_sd, char32_t in_char, hb_script_t in_script, hb_direction_t in_direction, const RID &in_font, int64_t in_font_size);
	_FORCE_INLINE_ RID _find_sys_font_for_text(const RID &in_fdef, const String &in_script_code, const String &in_language, const String &in_text);

	_FORCE_INLINE_ void _add_features(const Dictionary &in_source, Vector<hb_feature_t> &out_ftrs);

	String os_locale;

	Mutex ft_mutex;

	// HarfBuzz bitmap font interface.

	static hb_font_funcs_t *funcs;

	struct bmp_font_t {
		TextSystemAdvanced::FontForSizeAdvanced *face = nullptr;
		bool unref = false; /* Whether to destroy bm_face when done. */
	};

	static bmp_font_t *_bmp_font_create(TextSystemAdvanced::FontForSizeAdvanced *in_face, bool in_unref);
	static void _bmp_font_destroy(void *in_data_arg);
	static hb_bool_t _bmp_get_nominal_glyph(hb_font_t *in_font, void *in_font_data, hb_codepoint_t in_unicode, hb_codepoint_t *out_glyph, void *in_user_data);
	static hb_position_t _bmp_get_glyph_h_advance(hb_font_t *in_font, void *in_font_data, hb_codepoint_t in_glyph, void *in_user_data);
	static hb_position_t _bmp_get_glyph_v_advance(hb_font_t *in_font, void *in_font_data, hb_codepoint_t in_glyph, void *in_user_data);
	static hb_position_t _bmp_get_glyph_h_kerning(hb_font_t *in_font, void *in_font_data, hb_codepoint_t in_left_glyph, hb_codepoint_t in_right_glyph, void *in_user_data);
	static hb_bool_t _bmp_get_glyph_v_origin(hb_font_t *in_font, void *in_font_data, hb_codepoint_t in_glyph, hb_position_t *out_x_arg, hb_position_t *out_y_arg, void *in_user_data);
	static hb_bool_t _bmp_get_glyph_extents(hb_font_t *in_font, void *in_font_data, hb_codepoint_t in_glyph, hb_glyph_extents_t *out_extents, void *in_user_data);
	static hb_bool_t _bmp_get_font_h_extents(hb_font_t *in_font, void *in_font_data, hb_font_extents_t *out_metrics, void *in_user_data);
	static void _bmp_create_font_funcs();
	static void _bmp_free_font_funcs();
	static void _bmp_font_set_funcs(hb_font_t *in_font, TextSystemAdvanced::FontForSizeAdvanced *in_face, bool in_unref);
	static hb_font_t *_bmp_font_create(TextSystemAdvanced::FontForSizeAdvanced *in_face, hb_destroy_func_t in_destroy);

	hb_font_t *_font_get_hb_handle(const RID &in_font, int64_t in_font_size, bool &out_is_color) const;
	bool _font_is_color(const RID &in_font) const;

	struct GlyphCompare { // For line breaking reordering.
		_FORCE_INLINE_ bool operator()(const Glyph &l, const Glyph &r) const {
			if (l.start == r.start) {
				if (l.count == r.count) {
					return (l.flags & TextSystem::GRAPHEME_IS_VIRTUAL) < (r.flags & TextSystem::GRAPHEME_IS_VIRTUAL);
				}
				return l.count > r.count; // Sort first glyph with count & flags, order of the rest are irrelevant.
			} else {
				return l.start < r.start;
			}
		}
	};

protected:
	static void register_members() {}

	void full_copy(ShapedTextDataAdvanced *in_shaped);
	void invalidate(ShapedTextDataAdvanced *in_shaped, bool in_text = false);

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
	MODBIND1RC(Dictionary, font_get_ot_name_strings, const RID &);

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
	MODBIND2RC(PackedInt32Array, string_get_character_breaks, const String &, const String &);

	MODBIND2RC(int64_t, is_confusable, const String &, const PackedStringArray &);
	MODBIND1RC(bool, spoof_check, const String &);

	MODBIND1RC(String, strip_diacritics, const String &);
	MODBIND1RC(bool, is_valid_identifier, const String &);
	MODBIND1RC(bool, is_valid_letter, uint64_t);

	MODBIND2RC(String, string_to_upper, const String &, const String &);
	MODBIND2RC(String, string_to_lower, const String &, const String &);
	MODBIND2RC(String, string_to_title, const String &, const String &);

	MODBIND0(cleanup);

	TextSystemAdvanced();
	~TextSystemAdvanced();
};
