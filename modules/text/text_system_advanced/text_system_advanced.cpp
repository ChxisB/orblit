/**************************************************************************/
/*  text_system_advanced.cpp                                              */

#include "text_system_advanced.h"

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "core/io/file_access.h"
#include "core/math/math_funcs_binary.h"
#include "core/object/callable_mp.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"
#include "core/string/translation_system.h"
#include "scene/resources/image_texture.h"

#include "modules/modules_enabled.gen.h" // For freetype, msdfgen, svg.

// Built-in ICU data.

#ifdef ICU_STATIC_DATA
#include <icudata.gen.h>
#endif

// Thirdparty headers.

#ifdef MODULE_MSDFGEN_ENABLED
ORBLIT_GCC_WARNING_PUSH_AND_IGNORE("-Wshadow")
ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4458) // "Declaration of 'identifier' hides class member".

#include <core/EdgeHolder.h>
#include <core/ShapeDistanceFinder.h>
#include <core/contour-combiners.h>
#include <core/edge-selectors.h>
#include <msdfgen.h>

ORBLIT_GCC_WARNING_POP
ORBLIT_MSVC_WARNING_POP
#endif

#ifdef MODULE_SVG_ENABLED
#ifdef MODULE_FREETYPE_ENABLED
#include "thorvg_svg_in_ot.h"
#endif
#endif

/*  bmp_font_t HarfBuzz Bitmap font interface. */

hb_font_funcs_t *TextSystemAdvanced::funcs = nullptr;

TextSystemAdvanced::bmp_font_t *TextSystemAdvanced::_bmp_font_create(TextSystemAdvanced::FontForSizeAdvanced *in_face, bool in_unref) {
	bmp_font_t *bm_font = heap_new(bmp_font_t);

	if (!bm_font) {
		return nullptr;
	}

	bm_font->face = in_face;
	bm_font->unref = in_unref;

	return bm_font;
}

void TextSystemAdvanced::_bmp_font_destroy(void *in_data_arg) {
	bmp_font_t *bm_font = static_cast<bmp_font_t *>(in_data_arg);
	heap_delete(bm_font);
}

hb_bool_t TextSystemAdvanced::_bmp_get_nominal_glyph(hb_font_t *in_font, void *in_font_data, hb_codepoint_t in_unicode, hb_codepoint_t *out_glyph, void *in_user_data) {
	const bmp_font_t *bm_font = static_cast<const bmp_font_t *>(in_font_data);

	if (!bm_font->face) {
		return false;
	}

	if (!bm_font->face->glyph_map.has(in_unicode)) {
		if (bm_font->face->glyph_map.has(0xf000u + in_unicode)) {
			*out_glyph = 0xf000u + in_unicode;
			return true;
		} else {
			return false;
		}
	}

	*out_glyph = in_unicode;
	return true;
}

hb_position_t TextSystemAdvanced::_bmp_get_glyph_h_advance(hb_font_t *in_font, void *in_font_data, hb_codepoint_t in_glyph, void *in_user_data) {
	const bmp_font_t *bm_font = static_cast<const bmp_font_t *>(in_font_data);

	if (!bm_font->face) {
		return 0;
	}

	HashMap<int32_t, FontGlyph>::Iterator E = bm_font->face->glyph_map.find(in_glyph);
	if (!E) {
		return 0;
	}

	return E->value.advance.x * 64;
}

hb_position_t TextSystemAdvanced::_bmp_get_glyph_v_advance(hb_font_t *in_font, void *in_font_data, hb_codepoint_t in_glyph, void *in_user_data) {
	const bmp_font_t *bm_font = static_cast<const bmp_font_t *>(in_font_data);

	if (!bm_font->face) {
		return 0;
	}

	HashMap<int32_t, FontGlyph>::Iterator E = bm_font->face->glyph_map.find(in_glyph);
	if (!E) {
		return 0;
	}

	return -E->value.advance.y * 64;
}

hb_position_t TextSystemAdvanced::_bmp_get_glyph_h_kerning(hb_font_t *in_font, void *in_font_data, hb_codepoint_t in_left_glyph, hb_codepoint_t in_right_glyph, void *in_user_data) {
	const bmp_font_t *bm_font = static_cast<const bmp_font_t *>(in_font_data);

	if (!bm_font->face) {
		return 0;
	}

	if (!bm_font->face->kerning_map.has(Vector2i(in_left_glyph, in_right_glyph))) {
		return 0;
	}

	return bm_font->face->kerning_map[Vector2i(in_left_glyph, in_right_glyph)].x * 64;
}

hb_bool_t TextSystemAdvanced::_bmp_get_glyph_v_origin(hb_font_t *in_font, void *in_font_data, hb_codepoint_t in_glyph, hb_position_t *out_x_arg, hb_position_t *out_y_arg, void *in_user_data) {
	const bmp_font_t *bm_font = static_cast<const bmp_font_t *>(in_font_data);

	if (!bm_font->face) {
		return false;
	}

	HashMap<int32_t, FontGlyph>::Iterator E = bm_font->face->glyph_map.find(in_glyph);
	if (!E) {
		return false;
	}

	*out_x_arg = E->value.advance.x * 32;
	*out_y_arg = -bm_font->face->ascent * 64;

	return true;
}

hb_bool_t TextSystemAdvanced::_bmp_get_glyph_extents(hb_font_t *in_font, void *in_font_data, hb_codepoint_t in_glyph, hb_glyph_extents_t *out_extents, void *in_user_data) {
	const bmp_font_t *bm_font = static_cast<const bmp_font_t *>(in_font_data);

	if (!bm_font->face) {
		return false;
	}

	HashMap<int32_t, FontGlyph>::Iterator E = bm_font->face->glyph_map.find(in_glyph);
	if (!E) {
		return false;
	}

	out_extents->x_bearing = 0;
	out_extents->y_bearing = 0;
	out_extents->width = E->value.rect.size.x * 64;
	out_extents->height = E->value.rect.size.y * 64;

	return true;
}

hb_bool_t TextSystemAdvanced::_bmp_get_font_h_extents(hb_font_t *in_font, void *in_font_data, hb_font_extents_t *out_metrics, void *in_user_data) {
	const bmp_font_t *bm_font = static_cast<const bmp_font_t *>(in_font_data);

	if (!bm_font->face) {
		return false;
	}

	out_metrics->ascender = bm_font->face->ascent;
	out_metrics->descender = bm_font->face->descent;
	out_metrics->line_gap = 0;

	return true;
}

void TextSystemAdvanced::_bmp_create_font_funcs() {
	if (funcs == nullptr) {
		funcs = hb_font_funcs_create();

		hb_font_funcs_set_font_h_extents_func(funcs, _bmp_get_font_h_extents, nullptr, nullptr);
		hb_font_funcs_set_nominal_glyph_func(funcs, _bmp_get_nominal_glyph, nullptr, nullptr);
		hb_font_funcs_set_glyph_h_advance_func(funcs, _bmp_get_glyph_h_advance, nullptr, nullptr);
		hb_font_funcs_set_glyph_v_advance_func(funcs, _bmp_get_glyph_v_advance, nullptr, nullptr);
		hb_font_funcs_set_glyph_v_origin_func(funcs, _bmp_get_glyph_v_origin, nullptr, nullptr);
		hb_font_funcs_set_glyph_h_kerning_func(funcs, _bmp_get_glyph_h_kerning, nullptr, nullptr);
		hb_font_funcs_set_glyph_extents_func(funcs, _bmp_get_glyph_extents, nullptr, nullptr);

		hb_font_funcs_make_immutable(funcs);
	}
}

void TextSystemAdvanced::_bmp_free_font_funcs() {
	if (funcs != nullptr) {
		hb_font_funcs_destroy(funcs);
		funcs = nullptr;
	}
}

void TextSystemAdvanced::_bmp_font_set_funcs(hb_font_t *in_font, TextSystemAdvanced::FontForSizeAdvanced *in_face, bool in_unref) {
	hb_font_set_funcs(in_font, funcs, _bmp_font_create(in_face, in_unref), _bmp_font_destroy);
}

hb_font_t *TextSystemAdvanced::_bmp_font_create(TextSystemAdvanced::FontForSizeAdvanced *in_face, hb_destroy_func_t in_destroy) {
	hb_font_t *font;
	hb_face_t *face = hb_face_create(nullptr, 0);

	font = hb_font_create(face);
	hb_face_destroy(face);
	_bmp_font_set_funcs(font, in_face, false);
	return font;
}

/*  Character properties.. */

_FORCE_INLINE_ bool is_ain(char32_t in_chr) {
	return u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_AIN;
}

_FORCE_INLINE_ bool is_alef(char32_t in_chr) {
	return u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_ALEF;
}

_FORCE_INLINE_ bool is_beh(char32_t in_chr) {
	int32_t prop = u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP);
	return (prop == U_JG_BEH) || (prop == U_JG_NOON) || (prop == U_JG_AFRICAN_NOON) || (prop == U_JG_NYA) || (prop == U_JG_YEH) || (prop == U_JG_FARSI_YEH);
}

_FORCE_INLINE_ bool is_dal(char32_t in_chr) {
	return u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_DAL;
}

_FORCE_INLINE_ bool is_feh(char32_t in_chr) {
	return (u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_FEH) || (u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_AFRICAN_FEH);
}

_FORCE_INLINE_ bool is_gaf(char32_t in_chr) {
	return u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_GAF;
}

_FORCE_INLINE_ bool is_heh(char32_t in_chr) {
	return u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_HEH;
}

_FORCE_INLINE_ bool is_kaf(char32_t in_chr) {
	return u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_KAF;
}

_FORCE_INLINE_ bool is_lam(char32_t in_chr) {
	return u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_LAM;
}

_FORCE_INLINE_ bool is_qaf(char32_t in_chr) {
	return (u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_QAF) || (u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_AFRICAN_QAF);
}

_FORCE_INLINE_ bool is_reh(char32_t in_chr) {
	return u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_REH;
}

_FORCE_INLINE_ bool is_seen_sad(char32_t in_chr) {
	return (u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_SAD) || (u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_SEEN);
}

_FORCE_INLINE_ bool is_tah(char32_t in_chr) {
	return u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_TAH;
}

_FORCE_INLINE_ bool is_teh_marbuta(char32_t in_chr) {
	return u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_TEH_MARBUTA;
}

_FORCE_INLINE_ bool is_yeh(char32_t in_chr) {
	int32_t prop = u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP);
	return (prop == U_JG_YEH) || (prop == U_JG_FARSI_YEH) || (prop == U_JG_YEH_BARREE) || (prop == U_JG_BURUSHASKI_YEH_BARREE) || (prop == U_JG_YEH_WITH_TAIL);
}

_FORCE_INLINE_ bool is_waw(char32_t in_chr) {
	return u_getIntPropertyValue(in_chr, UCHAR_JOINING_GROUP) == U_JG_WAW;
}

_FORCE_INLINE_ bool is_transparent(char32_t in_chr) {
	return u_getIntPropertyValue(in_chr, UCHAR_JOINING_TYPE) == U_JT_TRANSPARENT;
}

_FORCE_INLINE_ bool is_ligature(char32_t in_chr, char32_t in_nchr) {
	return (is_lam(in_chr) && is_alef(in_nchr));
}

_FORCE_INLINE_ bool is_connected_to_prev(char32_t in_chr, char32_t in_pchr) {
	int32_t prop = u_getIntPropertyValue(in_pchr, UCHAR_JOINING_TYPE);
	return (prop != U_JT_RIGHT_JOINING) && (prop != U_JT_NON_JOINING) ? !is_ligature(in_pchr, in_chr) : false;
}

/*************************************************************************/

bool TextSystemAdvanced::icu_data_loaded = false;
PackedByteArray TextSystemAdvanced::icu_data;

bool TextSystemAdvanced::_has_feature(Feature in_feature) const {
	switch (in_feature) {
		case FEATURE_SIMPLE_LAYOUT:
		case FEATURE_BIDI_LAYOUT:
		case FEATURE_VERTICAL_LAYOUT:
		case FEATURE_SHAPING:
		case FEATURE_KASHIDA_JUSTIFICATION:
		case FEATURE_BREAK_ITERATORS:
		case FEATURE_FONT_BITMAP:
#ifdef MODULE_FREETYPE_ENABLED
		case FEATURE_FONT_DYNAMIC:
#endif
#ifdef MODULE_MSDFGEN_ENABLED
		case FEATURE_FONT_MSDF:
#endif
		case FEATURE_FONT_VARIABLE:
		case FEATURE_CONTEXT_SENSITIVE_CASE_CONVERSION:
		case FEATURE_USE_SUPPORT_DATA:
		case FEATURE_UNICODE_IDENTIFIERS:
		case FEATURE_UNICODE_SECURITY:
			return true;
		default: {
		}
	}
	return false;
}

String TextSystemAdvanced::_get_name() const {
	return "ICU / HarfBuzz / Graphite (Built-in)";
}

String TextSystemAdvanced::_get_short_name() const {
	return "advanced";
}

int64_t TextSystemAdvanced::_get_features() const {
	int64_t interface_features = FEATURE_SIMPLE_LAYOUT | FEATURE_BIDI_LAYOUT | FEATURE_VERTICAL_LAYOUT | FEATURE_SHAPING | FEATURE_KASHIDA_JUSTIFICATION | FEATURE_BREAK_ITERATORS | FEATURE_FONT_BITMAP | FEATURE_FONT_VARIABLE | FEATURE_CONTEXT_SENSITIVE_CASE_CONVERSION | FEATURE_USE_SUPPORT_DATA;
#ifdef MODULE_FREETYPE_ENABLED
	interface_features |= FEATURE_FONT_DYNAMIC;
#endif
#ifdef MODULE_MSDFGEN_ENABLED
	interface_features |= FEATURE_FONT_MSDF;
#endif

	return interface_features;
}

void TextSystemAdvanced::_free_rid(const RID &in_rid) {
	_THREAD_SAFE_METHOD_
	if (font_owner.owns(in_rid)) {
		MutexLock ftlock(ft_mutex);

		FontAdvanced *fd = font_owner.get_or_null(in_rid);
		for (const KeyValue<Vector2i, FontForSizeAdvanced *> &ffsd : fd->cache) {
			OversamplingLevel *ol = oversampling_levels.getptr(ffsd.value->viewport_oversampling);
			if (ol != nullptr) {
				ol->fonts.erase(ffsd.value);
			}
		}
		{
			MutexLock lock(fd->mutex);
			font_owner.free(in_rid);
		}
		heap_delete(fd);
	} else if (font_var_owner.owns(in_rid)) {
		MutexLock ftlock(ft_mutex);

		FontAdvancedLinkedVariation *fdv = font_var_owner.get_or_null(in_rid);
		{
			font_var_owner.free(in_rid);
		}
		heap_delete(fdv);
	} else if (shaped_owner.owns(in_rid)) {
		ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_rid);
		{
			MutexLock lock(sd->mutex);
			shaped_owner.free(in_rid);
		}
		heap_delete(sd);
	}
}

bool TextSystemAdvanced::_has(const RID &in_rid) {
	_THREAD_SAFE_METHOD_
	return font_owner.owns(in_rid) || font_var_owner.owns(in_rid) || shaped_owner.owns(in_rid);
}

bool TextSystemAdvanced::_load_support_data(const String &in_filename) {
	_THREAD_SAFE_METHOD_

#if defined(ICU_STATIC_DATA) || !defined(HAVE_ICU_BUILTIN)
	if (!icu_data_loaded) {
		UErrorCode err = U_ZERO_ERROR;
		u_init(&err); // Do not check for errors, since we only load part of the data.
		icu_data_loaded = true;
	}
#else
	if (!icu_data_loaded) {
		UErrorCode err = U_ZERO_ERROR;
		String filename = (in_filename.is_empty()) ? String("res://icudt_orblit.dat") : in_filename;
		if (FileAccess::exists(filename)) {
			Ref<FileAccess> f = FileAccess::open(filename, FileAccess::READ);
			if (f.is_null()) {
				return false;
			}
			uint64_t len = f->get_length();
			icu_data = f->get_buffer(len);

			udata_setCommonData(icu_data.ptr(), &err);
			if (U_FAILURE(err)) {
				RETURN_VALUE_AFTER_ERROR_MSG(false, u_errorName(err));
			}

			err = U_ZERO_ERROR;
			icu_data_loaded = true;
		}

		u_init(&err);
		if (U_FAILURE(err)) {
			RETURN_VALUE_AFTER_ERROR_MSG(false, u_errorName(err));
		}
	}
#endif
	return true;
}

String TextSystemAdvanced::_get_support_data_filename() const {
	return String("icudt_orblit.dat");
}

String TextSystemAdvanced::_get_support_data_info() const {
	return String("ICU break iteration data (\"icudt_orblit.dat\").");
}

bool TextSystemAdvanced::_save_support_data(const String &in_filename) const {
	_THREAD_SAFE_METHOD_
#ifdef ICU_STATIC_DATA

	// Store data to the res file if it's available.

	Ref<FileAccess> f = FileAccess::open(in_filename, FileAccess::WRITE);
	if (f.is_null()) {
		return false;
	}

	PackedByteArray icu_data_static;
	icu_data_static.resize(U_ICUDATA_SIZE);
	memcpy(icu_data_static.ptrw(), U_ICUDATA_ENTRY_POINT, U_ICUDATA_SIZE);
	f->store_buffer(icu_data_static);

	return true;
#else
	return false;
#endif
}

PackedByteArray TextSystemAdvanced::_get_support_data() const {
	_THREAD_SAFE_METHOD_
#ifdef ICU_STATIC_DATA

	PackedByteArray icu_data_static;
	icu_data_static.resize(U_ICUDATA_SIZE);
	memcpy(icu_data_static.ptrw(), U_ICUDATA_ENTRY_POINT, U_ICUDATA_SIZE);

	return icu_data_static;
#else
	return icu_data;
#endif
}

bool TextSystemAdvanced::_is_locale_using_support_data(const String &in_locale) const {
	String l = in_locale.get_slicec('_', 0);
	if ((l == "my") || (l == "zh") || (l == "ja") || (l == "ko") || (l == "km") || (l == "lo") || (l == "th")) {
		return true;
	} else {
		return false;
	}
}

bool TextSystemAdvanced::_is_locale_right_to_left(const String &in_locale) const {
	String l = in_locale.get_slicec('_', 0);
	if ((l == "ar") || (l == "dv") || (l == "he") || (l == "fa") || (l == "ff") || (l == "ku") || (l == "ur")) {
		return true;
	} else {
		return false;
	}
}

_FORCE_INLINE_ void TextSystemAdvanced::_insert_feature(const StringName &in_name_arg, int32_t in_tag, Variant::Type in_vtype, bool in_hidden) {
	FeatureInfo fi;
	fi.name = in_name_arg;
	fi.vtype = in_vtype;
	fi.hidden = in_hidden;

	feature_sets.insert(in_name_arg, in_tag);
	feature_sets_inv.insert(in_tag, fi);
}

void TextSystemAdvanced::_insert_feature_sets() {
	// Registered OpenType feature tags.
	// Name, Tag, Data Type, Hidden
	_insert_feature("access_all_alternates", HB_TAG('a', 'a', 'l', 't'), Variant::Type::INT, false);
	_insert_feature("above_base_forms", HB_TAG('a', 'b', 'v', 'f'), Variant::Type::INT, true);
	_insert_feature("above_base_mark_positioning", HB_TAG('a', 'b', 'v', 'm'), Variant::Type::INT, true);
	_insert_feature("above_base_substitutions", HB_TAG('a', 'b', 'v', 's'), Variant::Type::INT, true);
	_insert_feature("alternative_fractions", HB_TAG('a', 'f', 'r', 'c'), Variant::Type::INT, false);
	_insert_feature("akhands", HB_TAG('a', 'k', 'h', 'n'), Variant::Type::INT, true);
	_insert_feature("below_base_forms", HB_TAG('b', 'l', 'w', 'f'), Variant::Type::INT, true);
	_insert_feature("below_base_mark_positioning", HB_TAG('b', 'l', 'w', 'm'), Variant::Type::INT, true);
	_insert_feature("below_base_substitutions", HB_TAG('b', 'l', 'w', 's'), Variant::Type::INT, true);
	_insert_feature("contextual_alternates", HB_TAG('c', 'a', 'l', 't'), Variant::Type::BOOL, false);
	_insert_feature("case_sensitive_forms", HB_TAG('c', 'a', 's', 'e'), Variant::Type::BOOL, false);
	_insert_feature("glyph_composition", HB_TAG('c', 'c', 'm', 'p'), Variant::Type::INT, true);
	_insert_feature("conjunct_form_after_ro", HB_TAG('c', 'f', 'a', 'r'), Variant::Type::INT, true);
	_insert_feature("contextual_half_width_spacing", HB_TAG('c', 'h', 'w', 's'), Variant::Type::INT, true);
	_insert_feature("conjunct_forms", HB_TAG('c', 'j', 'c', 't'), Variant::Type::INT, true);
	_insert_feature("contextual_ligatures", HB_TAG('c', 'l', 'i', 'g'), Variant::Type::BOOL, false);
	_insert_feature("centered_cjk_punctuation", HB_TAG('c', 'p', 'c', 't'), Variant::Type::BOOL, false);
	_insert_feature("capital_spacing", HB_TAG('c', 'p', 's', 'p'), Variant::Type::BOOL, false);
	_insert_feature("contextual_swash", HB_TAG('c', 's', 'w', 'h'), Variant::Type::INT, false);
	_insert_feature("cursive_positioning", HB_TAG('c', 'u', 'r', 's'), Variant::Type::INT, true);
	_insert_feature("character_variant_01", HB_TAG('c', 'v', '0', '1'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_02", HB_TAG('c', 'v', '0', '2'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_03", HB_TAG('c', 'v', '0', '3'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_04", HB_TAG('c', 'v', '0', '4'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_05", HB_TAG('c', 'v', '0', '5'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_06", HB_TAG('c', 'v', '0', '6'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_07", HB_TAG('c', 'v', '0', '7'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_08", HB_TAG('c', 'v', '0', '8'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_09", HB_TAG('c', 'v', '0', '9'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_10", HB_TAG('c', 'v', '1', '0'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_11", HB_TAG('c', 'v', '1', '1'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_12", HB_TAG('c', 'v', '1', '2'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_13", HB_TAG('c', 'v', '1', '3'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_14", HB_TAG('c', 'v', '1', '4'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_15", HB_TAG('c', 'v', '1', '5'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_16", HB_TAG('c', 'v', '1', '6'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_17", HB_TAG('c', 'v', '1', '7'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_18", HB_TAG('c', 'v', '1', '8'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_19", HB_TAG('c', 'v', '1', '9'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_20", HB_TAG('c', 'v', '2', '0'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_21", HB_TAG('c', 'v', '2', '1'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_22", HB_TAG('c', 'v', '2', '2'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_23", HB_TAG('c', 'v', '2', '3'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_24", HB_TAG('c', 'v', '2', '4'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_25", HB_TAG('c', 'v', '2', '5'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_26", HB_TAG('c', 'v', '2', '6'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_27", HB_TAG('c', 'v', '2', '7'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_28", HB_TAG('c', 'v', '2', '8'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_29", HB_TAG('c', 'v', '2', '9'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_30", HB_TAG('c', 'v', '3', '0'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_31", HB_TAG('c', 'v', '3', '1'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_32", HB_TAG('c', 'v', '3', '2'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_33", HB_TAG('c', 'v', '3', '3'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_34", HB_TAG('c', 'v', '3', '4'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_35", HB_TAG('c', 'v', '3', '5'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_36", HB_TAG('c', 'v', '3', '6'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_37", HB_TAG('c', 'v', '3', '7'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_38", HB_TAG('c', 'v', '3', '8'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_39", HB_TAG('c', 'v', '3', '9'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_40", HB_TAG('c', 'v', '4', '0'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_41", HB_TAG('c', 'v', '4', '1'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_42", HB_TAG('c', 'v', '4', '2'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_43", HB_TAG('c', 'v', '4', '3'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_44", HB_TAG('c', 'v', '4', '4'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_45", HB_TAG('c', 'v', '4', '5'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_46", HB_TAG('c', 'v', '4', '6'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_47", HB_TAG('c', 'v', '4', '7'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_48", HB_TAG('c', 'v', '4', '8'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_49", HB_TAG('c', 'v', '4', '9'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_50", HB_TAG('c', 'v', '5', '0'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_51", HB_TAG('c', 'v', '5', '1'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_52", HB_TAG('c', 'v', '5', '2'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_53", HB_TAG('c', 'v', '5', '3'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_54", HB_TAG('c', 'v', '5', '4'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_55", HB_TAG('c', 'v', '5', '5'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_56", HB_TAG('c', 'v', '5', '6'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_57", HB_TAG('c', 'v', '5', '7'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_58", HB_TAG('c', 'v', '5', '8'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_59", HB_TAG('c', 'v', '5', '9'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_60", HB_TAG('c', 'v', '6', '0'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_61", HB_TAG('c', 'v', '6', '1'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_62", HB_TAG('c', 'v', '6', '2'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_63", HB_TAG('c', 'v', '6', '3'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_64", HB_TAG('c', 'v', '6', '4'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_65", HB_TAG('c', 'v', '6', '5'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_66", HB_TAG('c', 'v', '6', '6'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_67", HB_TAG('c', 'v', '6', '7'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_68", HB_TAG('c', 'v', '6', '8'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_69", HB_TAG('c', 'v', '6', '9'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_70", HB_TAG('c', 'v', '7', '0'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_71", HB_TAG('c', 'v', '7', '1'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_72", HB_TAG('c', 'v', '7', '2'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_73", HB_TAG('c', 'v', '7', '3'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_74", HB_TAG('c', 'v', '7', '4'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_75", HB_TAG('c', 'v', '7', '5'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_76", HB_TAG('c', 'v', '7', '6'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_77", HB_TAG('c', 'v', '7', '7'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_78", HB_TAG('c', 'v', '7', '8'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_79", HB_TAG('c', 'v', '7', '9'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_80", HB_TAG('c', 'v', '8', '0'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_81", HB_TAG('c', 'v', '8', '1'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_82", HB_TAG('c', 'v', '8', '2'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_83", HB_TAG('c', 'v', '8', '3'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_84", HB_TAG('c', 'v', '8', '4'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_85", HB_TAG('c', 'v', '8', '5'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_86", HB_TAG('c', 'v', '8', '6'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_87", HB_TAG('c', 'v', '8', '7'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_88", HB_TAG('c', 'v', '8', '8'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_89", HB_TAG('c', 'v', '8', '9'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_90", HB_TAG('c', 'v', '9', '0'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_91", HB_TAG('c', 'v', '9', '1'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_92", HB_TAG('c', 'v', '9', '2'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_93", HB_TAG('c', 'v', '9', '3'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_94", HB_TAG('c', 'v', '9', '4'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_95", HB_TAG('c', 'v', '9', '5'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_96", HB_TAG('c', 'v', '9', '6'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_97", HB_TAG('c', 'v', '9', '7'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_98", HB_TAG('c', 'v', '9', '8'), Variant::Type::BOOL, false);
	_insert_feature("character_variant_99", HB_TAG('c', 'v', '9', '9'), Variant::Type::BOOL, false);
	_insert_feature("petite_capitals_from_capitals", HB_TAG('c', '2', 'p', 'c'), Variant::Type::BOOL, false);
	_insert_feature("small_capitals_from_capitals", HB_TAG('c', '2', 's', 'c'), Variant::Type::BOOL, false);
	_insert_feature("distances", HB_TAG('d', 'i', 's', 't'), Variant::Type::INT, true);
	_insert_feature("discretionary_ligatures", HB_TAG('d', 'l', 'i', 'g'), Variant::Type::BOOL, false);
	_insert_feature("denominators", HB_TAG('d', 'n', 'o', 'm'), Variant::Type::BOOL, false);
	_insert_feature("dotless_forms", HB_TAG('d', 't', 'l', 's'), Variant::Type::INT, true);
	_insert_feature("expert_forms", HB_TAG('e', 'x', 'p', 't'), Variant::Type::BOOL, true);
	_insert_feature("final_glyph_on_line_alternates", HB_TAG('f', 'a', 'l', 't'), Variant::Type::INT, false);
	_insert_feature("terminal_forms_2", HB_TAG('f', 'i', 'n', '2'), Variant::Type::INT, true);
	_insert_feature("terminal_forms_3", HB_TAG('f', 'i', 'n', '3'), Variant::Type::INT, true);
	_insert_feature("terminal_forms", HB_TAG('f', 'i', 'n', 'a'), Variant::Type::INT, true);
	_insert_feature("flattened_accent_forms", HB_TAG('f', 'l', 'a', 'c'), Variant::Type::INT, true);
	_insert_feature("fractions", HB_TAG('f', 'r', 'a', 'c'), Variant::Type::BOOL, false);
	_insert_feature("full_widths", HB_TAG('f', 'w', 'i', 'd'), Variant::Type::BOOL, false);
	_insert_feature("half_forms", HB_TAG('h', 'a', 'l', 'f'), Variant::Type::INT, true);
	_insert_feature("halant_forms", HB_TAG('h', 'a', 'l', 'n'), Variant::Type::INT, true);
	_insert_feature("alternate_half_widths", HB_TAG('h', 'a', 'l', 't'), Variant::Type::BOOL, false);
	_insert_feature("historical_forms", HB_TAG('h', 'i', 's', 't'), Variant::Type::INT, false);
	_insert_feature("horizontal_kana_alternates", HB_TAG('h', 'k', 'n', 'a'), Variant::Type::BOOL, false);
	_insert_feature("historical_ligatures", HB_TAG('h', 'l', 'i', 'g'), Variant::Type::BOOL, false);
	_insert_feature("hangul", HB_TAG('h', 'n', 'g', 'l'), Variant::Type::INT, false);
	_insert_feature("hojo_kanji_forms", HB_TAG('h', 'o', 'j', 'o'), Variant::Type::INT, false);
	_insert_feature("half_widths", HB_TAG('h', 'w', 'i', 'd'), Variant::Type::BOOL, false);
	_insert_feature("initial_forms", HB_TAG('i', 'n', 'i', 't'), Variant::Type::INT, true);
	_insert_feature("isolated_forms", HB_TAG('i', 's', 'o', 'l'), Variant::Type::INT, true);
	_insert_feature("italics", HB_TAG('i', 't', 'a', 'l'), Variant::Type::INT, false);
	_insert_feature("justification_alternates", HB_TAG('j', 'a', 'l', 't'), Variant::Type::INT, false);
	_insert_feature("jis78_forms", HB_TAG('j', 'p', '7', '8'), Variant::Type::INT, false);
	_insert_feature("jis83_forms", HB_TAG('j', 'p', '8', '3'), Variant::Type::INT, false);
	_insert_feature("jis90_forms", HB_TAG('j', 'p', '9', '0'), Variant::Type::INT, false);
	_insert_feature("jis2004_forms", HB_TAG('j', 'p', '0', '4'), Variant::Type::INT, false);
	_insert_feature("kerning", HB_TAG('k', 'e', 'r', 'n'), Variant::Type::BOOL, false);
	_insert_feature("left_bounds", HB_TAG('l', 'f', 'b', 'd'), Variant::Type::INT, false);
	_insert_feature("standard_ligatures", HB_TAG('l', 'i', 'g', 'a'), Variant::Type::BOOL, false);
	_insert_feature("leading_jamo_forms", HB_TAG('l', 'j', 'm', 'o'), Variant::Type::INT, true);
	_insert_feature("lining_figures", HB_TAG('l', 'n', 'u', 'm'), Variant::Type::INT, false);
	_insert_feature("localized_forms", HB_TAG('l', 'o', 'c', 'l'), Variant::Type::INT, true);
	_insert_feature("left_to_right_alternates", HB_TAG('l', 't', 'r', 'a'), Variant::Type::INT, true);
	_insert_feature("left_to_right_mirrored_forms", HB_TAG('l', 't', 'r', 'm'), Variant::Type::INT, true);
	_insert_feature("mark_positioning", HB_TAG('m', 'a', 'r', 'k'), Variant::Type::INT, true);
	_insert_feature("medial_forms_2", HB_TAG('m', 'e', 'd', '2'), Variant::Type::INT, true);
	_insert_feature("medial_forms", HB_TAG('m', 'e', 'd', 'i'), Variant::Type::INT, true);
	_insert_feature("mathematical_greek", HB_TAG('m', 'g', 'r', 'k'), Variant::Type::BOOL, false);
	_insert_feature("mark_to_mark_positioning", HB_TAG('m', 'k', 'm', 'k'), Variant::Type::INT, true);
	_insert_feature("mark_positioning_via_substitution", HB_TAG('m', 's', 'e', 't'), Variant::Type::INT, true);
	_insert_feature("alternate_annotation_forms", HB_TAG('n', 'a', 'l', 't'), Variant::Type::INT, false);
	_insert_feature("nlc_kanji_forms", HB_TAG('n', 'l', 'c', 'k'), Variant::Type::INT, false);
	_insert_feature("nukta_forms", HB_TAG('n', 'u', 'k', 't'), Variant::Type::INT, true);
	_insert_feature("numerators", HB_TAG('n', 'u', 'm', 'r'), Variant::Type::BOOL, false);
	_insert_feature("oldstyle_figures", HB_TAG('o', 'n', 'u', 'm'), Variant::Type::INT, false);
	_insert_feature("optical_bounds", HB_TAG('o', 'p', 'b', 'd'), Variant::Type::INT, true);
	_insert_feature("ordinals", HB_TAG('o', 'r', 'd', 'n'), Variant::Type::BOOL, false);
	_insert_feature("ornaments", HB_TAG('o', 'r', 'n', 'm'), Variant::Type::INT, false);
	_insert_feature("proportional_alternate_widths", HB_TAG('p', 'a', 'l', 't'), Variant::Type::BOOL, false);
	_insert_feature("petite_capitals", HB_TAG('p', 'c', 'a', 'p'), Variant::Type::BOOL, false);
	_insert_feature("proportional_kana", HB_TAG('p', 'k', 'n', 'a'), Variant::Type::BOOL, false);
	_insert_feature("proportional_figures", HB_TAG('p', 'n', 'u', 'm'), Variant::Type::BOOL, false);
	_insert_feature("pre_base_forms", HB_TAG('p', 'r', 'e', 'f'), Variant::Type::INT, true);
	_insert_feature("pre_base_substitutions", HB_TAG('p', 'r', 'e', 's'), Variant::Type::INT, true);
	_insert_feature("post_base_forms", HB_TAG('p', 's', 't', 'f'), Variant::Type::INT, true);
	_insert_feature("post_base_substitutions", HB_TAG('p', 's', 't', 's'), Variant::Type::INT, true);
	_insert_feature("proportional_widths", HB_TAG('p', 'w', 'i', 'd'), Variant::Type::BOOL, false);
	_insert_feature("quarter_widths", HB_TAG('q', 'w', 'i', 'd'), Variant::Type::BOOL, false);
	_insert_feature("randomize", HB_TAG('r', 'a', 'n', 'd'), Variant::Type::INT, false);
	_insert_feature("required_contextual_alternates", HB_TAG('r', 'c', 'l', 't'), Variant::Type::BOOL, true);
	_insert_feature("rakar_forms", HB_TAG('r', 'k', 'r', 'f'), Variant::Type::INT, true);
	_insert_feature("required_ligatures", HB_TAG('r', 'l', 'i', 'g'), Variant::Type::BOOL, true);
	_insert_feature("reph_forms", HB_TAG('r', 'p', 'h', 'f'), Variant::Type::INT, true);
	_insert_feature("right_bounds", HB_TAG('r', 't', 'b', 'd'), Variant::Type::INT, false);
	_insert_feature("right_to_left_alternates", HB_TAG('r', 't', 'l', 'a'), Variant::Type::INT, true);
	_insert_feature("right_to_left_mirrored_forms", HB_TAG('r', 't', 'l', 'm'), Variant::Type::INT, true);
	_insert_feature("ruby_notation_forms", HB_TAG('r', 'u', 'b', 'y'), Variant::Type::INT, false);
	_insert_feature("required_variation_alternates", HB_TAG('r', 'v', 'r', 'n'), Variant::Type::INT, true);
	_insert_feature("stylistic_alternates", HB_TAG('s', 'a', 'l', 't'), Variant::Type::INT, false);
	_insert_feature("scientific_inferiors", HB_TAG('s', 'i', 'n', 'f'), Variant::Type::BOOL, false);
	_insert_feature("optical_size", HB_TAG('s', 'i', 'z', 'e'), Variant::Type::INT, false);
	_insert_feature("small_capitals", HB_TAG('s', 'm', 'c', 'p'), Variant::Type::BOOL, false);
	_insert_feature("simplified_forms", HB_TAG('s', 'm', 'p', 'l'), Variant::Type::INT, false);
	_insert_feature("stylistic_set_01", HB_TAG('s', 's', '0', '1'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_02", HB_TAG('s', 's', '0', '2'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_03", HB_TAG('s', 's', '0', '3'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_04", HB_TAG('s', 's', '0', '4'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_05", HB_TAG('s', 's', '0', '5'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_06", HB_TAG('s', 's', '0', '6'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_07", HB_TAG('s', 's', '0', '7'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_08", HB_TAG('s', 's', '0', '8'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_09", HB_TAG('s', 's', '0', '9'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_10", HB_TAG('s', 's', '1', '0'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_11", HB_TAG('s', 's', '1', '1'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_12", HB_TAG('s', 's', '1', '2'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_13", HB_TAG('s', 's', '1', '3'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_14", HB_TAG('s', 's', '1', '4'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_15", HB_TAG('s', 's', '1', '5'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_16", HB_TAG('s', 's', '1', '6'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_17", HB_TAG('s', 's', '1', '7'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_18", HB_TAG('s', 's', '1', '8'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_19", HB_TAG('s', 's', '1', '9'), Variant::Type::BOOL, false);
	_insert_feature("stylistic_set_20", HB_TAG('s', 's', '2', '0'), Variant::Type::BOOL, false);
	_insert_feature("math_script_style_alternates", HB_TAG('s', 's', 't', 'y'), Variant::Type::INT, true);
	_insert_feature("stretching_glyph_decomposition", HB_TAG('s', 't', 'c', 'h'), Variant::Type::INT, true);
	_insert_feature("subscript", HB_TAG('s', 'u', 'b', 's'), Variant::Type::BOOL, false);
	_insert_feature("superscript", HB_TAG('s', 'u', 'p', 's'), Variant::Type::BOOL, false);
	_insert_feature("swash", HB_TAG('s', 'w', 's', 'h'), Variant::Type::INT, false);
	_insert_feature("titling", HB_TAG('t', 'i', 't', 'l'), Variant::Type::BOOL, false);
	_insert_feature("trailing_jamo_forms", HB_TAG('t', 'j', 'm', 'o'), Variant::Type::INT, true);
	_insert_feature("traditional_name_forms", HB_TAG('t', 'n', 'a', 'm'), Variant::Type::INT, false);
	_insert_feature("tabular_figures", HB_TAG('t', 'n', 'u', 'm'), Variant::Type::BOOL, false);
	_insert_feature("traditional_forms", HB_TAG('t', 'r', 'a', 'd'), Variant::Type::INT, false);
	_insert_feature("third_widths", HB_TAG('t', 'w', 'i', 'd'), Variant::Type::BOOL, false);
	_insert_feature("unicase", HB_TAG('u', 'n', 'i', 'c'), Variant::Type::BOOL, false);
	_insert_feature("alternate_vertical_metrics", HB_TAG('v', 'a', 'l', 't'), Variant::Type::INT, false);
	_insert_feature("vattu_variants", HB_TAG('v', 'a', 't', 'u'), Variant::Type::INT, true);
	_insert_feature("vertical_contextual_half_width_spacing", HB_TAG('v', 'c', 'h', 'w'), Variant::Type::BOOL, false);
	_insert_feature("vertical_alternates", HB_TAG('v', 'e', 'r', 't'), Variant::Type::INT, false);
	_insert_feature("alternate_vertical_half_metrics", HB_TAG('v', 'h', 'a', 'l'), Variant::Type::BOOL, false);
	_insert_feature("vowel_jamo_forms", HB_TAG('v', 'j', 'm', 'o'), Variant::Type::INT, true);
	_insert_feature("vertical_kana_alternates", HB_TAG('v', 'k', 'n', 'a'), Variant::Type::INT, false);
	_insert_feature("vertical_kerning", HB_TAG('v', 'k', 'r', 'n'), Variant::Type::BOOL, false);
	_insert_feature("proportional_alternate_vertical_metrics", HB_TAG('v', 'p', 'a', 'l'), Variant::Type::BOOL, false);
	_insert_feature("vertical_alternates_and_rotation", HB_TAG('v', 'r', 't', '2'), Variant::Type::INT, false);
	_insert_feature("vertical_alternates_for_rotation", HB_TAG('v', 'r', 't', 'r'), Variant::Type::INT, false);
	_insert_feature("slashed_zero", HB_TAG('z', 'e', 'r', 'o'), Variant::Type::BOOL, false);

	// Registered OpenType variation tag.
	_insert_feature("italic", HB_TAG('i', 't', 'a', 'l'), Variant::Type::INT, false);
	_insert_feature("optical_size", HB_TAG('o', 'p', 's', 'z'), Variant::Type::INT, false);
	_insert_feature("slant", HB_TAG('s', 'l', 'n', 't'), Variant::Type::INT, false);
	_insert_feature("width", HB_TAG('w', 'd', 't', 'h'), Variant::Type::INT, false);
	_insert_feature("weight", HB_TAG('w', 'g', 'h', 't'), Variant::Type::INT, false);
}

int64_t TextSystemAdvanced::_name_to_tag(const String &in_name_arg) const {
	if (feature_sets.has(in_name_arg)) {
		return feature_sets[in_name_arg];
	}

	// No readable name, use tag string.
	return hb_tag_from_string(in_name_arg.replace("custom_", "").ascii().get_data(), -1);
}

Variant::Type TextSystemAdvanced::_get_tag_type(int64_t in_tag) const {
	if (feature_sets_inv.has(in_tag)) {
		return feature_sets_inv[in_tag].vtype;
	}
	return Variant::Type::INT;
}

bool TextSystemAdvanced::_get_tag_hidden(int64_t in_tag) const {
	if (feature_sets_inv.has(in_tag)) {
		return feature_sets_inv[in_tag].hidden;
	}
	return false;
}

String TextSystemAdvanced::_tag_to_name(int64_t in_tag) const {
	if (feature_sets_inv.has(in_tag)) {
		return feature_sets_inv[in_tag].name;
	}

	// No readable name, use tag string.
	char name[5];
	memset(name, 0, 5);
	hb_tag_to_string(in_tag, name);
	return String("custom_") + String(name);
}

/* Font Glyph Rendering. */

#ifdef MODULE_MSDFGEN_ENABLED

// FreeType outline coordinates are 26.6 fixed point, so one pixel is 64 units.
// The `gui/fonts/compatibility/msdf_legacy_scaling` project setting restores a divisor of 60.
static double ft_units_per_pixel = 64.0;

struct MSContext {
	msdfgen::Point2 position;
	msdfgen::Shape *shape = nullptr;
	msdfgen::Contour *contour = nullptr;
};

class DistancePixelConversion {
	double invRange;

public:
	_FORCE_INLINE_ explicit DistancePixelConversion(double range) :
			invRange(1 / range) {}
	_FORCE_INLINE_ void operator()(float *pixels, const msdfgen::MultiAndTrueDistance &distance) const {
		pixels[0] = float(invRange * distance.r + .5);
		pixels[1] = float(invRange * distance.g + .5);
		pixels[2] = float(invRange * distance.b + .5);
		pixels[3] = float(invRange * distance.a + .5);
	}
};

struct MSDFThreadData {
	msdfgen::Bitmap<float, 4> *output;
	msdfgen::Shape *shape;
	msdfgen::Projection *projection;
	DistancePixelConversion *distancePixelConversion;
};

static msdfgen::Point2 ft_point2(const FT_Vector &vector) {
	return msdfgen::Point2(vector.x / ft_units_per_pixel, vector.y / ft_units_per_pixel);
}

static int ft_move_to(const FT_Vector *to, void *user) {
	MSContext *context = static_cast<MSContext *>(user);
	if (!(context->contour && context->contour->edges.empty())) {
		context->contour = &context->shape->addContour();
	}
	context->position = ft_point2(*to);
	return 0;
}

static int ft_line_to(const FT_Vector *to, void *user) {
	MSContext *context = static_cast<MSContext *>(user);
	msdfgen::Point2 endpoint = ft_point2(*to);
	if (endpoint != context->position) {
		context->contour->addEdge(new msdfgen::LinearSegment(context->position, endpoint));
		context->position = endpoint;
	}
	return 0;
}

static int ft_conic_to(const FT_Vector *control, const FT_Vector *to, void *user) {
	MSContext *context = static_cast<MSContext *>(user);
	context->contour->addEdge(new msdfgen::QuadraticSegment(context->position, ft_point2(*control), ft_point2(*to)));
	context->position = ft_point2(*to);
	return 0;
}

static int ft_cubic_to(const FT_Vector *control1, const FT_Vector *control2, const FT_Vector *to, void *user) {
	MSContext *context = static_cast<MSContext *>(user);
	context->contour->addEdge(new msdfgen::CubicSegment(context->position, ft_point2(*control1), ft_point2(*control2), ft_point2(*to)));
	context->position = ft_point2(*to);
	return 0;
}

void TextSystemAdvanced::_generateMTSDF_threaded(void *in_td, uint32_t in_y_arg) {
	MSDFThreadData *td = static_cast<MSDFThreadData *>(in_td);

	msdfgen::ShapeDistanceFinder<msdfgen::OverlappingContourCombiner<msdfgen::MultiAndTrueDistanceSelector>> distanceFinder(*td->shape);
	int row = td->shape->inverseYAxis ? td->output->height() - in_y_arg - 1 : in_y_arg;
	for (int col = 0; col < td->output->width(); ++col) {
		int x = (in_y_arg % 2) ? td->output->width() - col - 1 : col;
		msdfgen::Point2 p = td->projection->unproject(msdfgen::Point2(x + .5, in_y_arg + .5));
		msdfgen::MultiAndTrueDistance distance = distanceFinder.distance(p);
		td->distancePixelConversion->operator()(td->output->operator()(x, row), distance);
	}
}

// Turns a FreeType outline into a shape wound the way msdfgen expects.
static bool build_msdf_shape(FT_Outline *in_outline, msdfgen::Shape &out_shape) {
	out_shape.contours.clear();
	out_shape.inverseYAxis = false;

	MSContext context = {};
	context.shape = &out_shape;
	FT_Outline_Funcs callbacks;
	callbacks.move_to = &ft_move_to;
	callbacks.line_to = &ft_line_to;
	callbacks.conic_to = &ft_conic_to;
	callbacks.cubic_to = &ft_cubic_to;
	callbacks.shift = 0;
	callbacks.delta = 0;

	const int error = FT_Outline_Decompose(in_outline, &callbacks, &context);
	RETURN_VALUE_IF_MSG(error, false, "FreeType: Outline decomposition error: '" + String(FT_Error_String(error)) + "'.");
	if (!out_shape.contours.empty() && out_shape.contours.back().edges.empty()) {
		out_shape.contours.pop_back();
	}
	if (FT_Outline_Get_Orientation(in_outline) == 1) {
		for (msdfgen::Contour &contour : out_shape.contours) {
			contour.reverse();
		}
	}
	out_shape.inverseYAxis = true;
	out_shape.normalize();
	return true;
}

// Copies the four channel distance field into its place in the page.
static bool write_distance_field(const msdfgen::Bitmap<float, 4> &in_field, GlyphAtlasPage &io_page, const Vector2i &in_at) {
	uint8_t *pixels = io_page.image->ptrw();
	for (int y = 0; y < in_field.height(); y++) {
		for (int x = 0; x < in_field.width(); x++) {
			const int offset = ((in_at.y + y) * io_page.width + in_at.x + x) * 4;
			RETURN_VALUE_IF(offset >= io_page.image->get_data_size(), false);
			for (int channel = 0; channel < 4; channel++) {
				pixels[offset + channel] = (uint8_t)(CLAMP(in_field(x, y)[channel] * 256.f, 0.f, 255.f));
			}
		}
	}
	return true;
}

_FORCE_INLINE_ TextSystemAdvanced::FontGlyph TextSystemAdvanced::rasterize_msdf(FontAdvanced *in_font_data, FontForSizeAdvanced *in_data_arg, int in_pixel_range, int in_rect_margin, FT_Outline *in_outline, const Vector2 &in_advance) const {
	msdfgen::Shape shape;
	if (!build_msdf_shape(in_outline, shape)) {
		return FontGlyph();
	}
	const msdfgen::Shape::Bounds bounds = shape.getBounds(in_pixel_range);

	FontGlyph glyph;
	glyph.found = true;
	glyph.advance = in_advance;
	if (!shape.validate() || shape.contours.empty()) {
		return glyph;
	}

	// Rounded up so the bitmap covers the whole shape.
	const int width = Math::ceil(bounds.r - bounds.l);
	const int height = Math::ceil(bounds.t - bounds.b);
	if (width == 0 || height == 0) {
		glyph.texture_idx = -1;
		return glyph;
	}
	const int slot_width = width + in_rect_margin * 4;
	const int slot_height = height + in_rect_margin * 4;
	RETURN_VALUE_IF(slot_width > 4096, FontGlyph());
	RETURN_VALUE_IF(slot_height > 4096, FontGlyph());

	const GlyphSlot slot = reserve_glyph_slot(in_data_arg->textures, { in_data_arg->size.x, slot_width, slot_height, Image::FORMAT_RGBA8, true });
	RETURN_VALUE_IF(!slot.is_found(), FontGlyph());
	GlyphAtlasPage &page = in_data_arg->textures.write[slot.page];

	edgeColoringSimple(shape, 3.0); // Max. angle.
	msdfgen::Bitmap<float, 4> field(width, height);
	DistancePixelConversion conversion(in_pixel_range);
	msdfgen::Projection projection(msdfgen::Vector2(1.0, 1.0), msdfgen::Vector2(-bounds.l, -bounds.b));
	const msdfgen::MSDFGeneratorConfig config(true, msdfgen::ErrorCorrectionConfig());

	MSDFThreadData thread_data;
	thread_data.output = &field;
	thread_data.shape = &shape;
	thread_data.projection = &projection;
	thread_data.distancePixelConversion = &conversion;
	const WorkerThreadPool::GroupID rows = WorkerThreadPool::get_singleton()->add_native_group_task(&TextSystemAdvanced::_generateMTSDF_threaded, &thread_data, height, -1, true, String("FontSystemRasterizeMSDF"));
	WorkerThreadPool::get_singleton()->wait_for_group_task_completion(rows);
	msdfgen::msdfErrorCorrection(field, shape, projection, in_pixel_range, config);

	if (!write_distance_field(field, page, Vector2i(slot.x + in_rect_margin * 2, slot.y + in_rect_margin * 2))) {
		return FontGlyph();
	}
	page.dirty = true;

	glyph.texture_idx = slot.page;
	glyph.uv_rect = Rect2(slot.x + in_rect_margin, slot.y + in_rect_margin, width + in_rect_margin * 2, height + in_rect_margin * 2);
	// Placed from the bottom left corner, the anchor the field was drawn from.
	glyph.rect.position = Vector2(bounds.l - in_rect_margin, -(bounds.b + height) - in_rect_margin);
	glyph.rect.size = glyph.uv_rect.size;
	return glyph;
}
#endif

#ifdef MODULE_FREETYPE_ENABLED
#if HB_VERSION_ATLEAST(13, 0, 0)
_FORCE_INLINE_ TextSystemAdvanced::FontGlyph TextSystemAdvanced::rasterize_hb_bitmap(FontForSizeAdvanced *in_data_arg, int in_rect_margin, hb_raster_image_t *in_image_arg, const hb_raster_extents_t &in_ext, const Vector2 &in_advance, bool in_bgra) const {
	FontGlyph chr;
	chr.advance = in_advance * in_data_arg->scale;
	chr.found = true;

	int w = in_ext.width;
	int h = in_ext.height;

	if (w == 0 || h == 0 || in_image_arg == nullptr) {
		chr.texture_idx = -1;
		chr.uv_rect = Rect2();
		chr.rect = Rect2();
		return chr;
	}

	int color_size = in_bgra ? 4 : 2;

	int mw = w + in_rect_margin * 4;
	int mh = h + in_rect_margin * 4;

	RETURN_VALUE_IF(mw > 4096, FontGlyph());
	RETURN_VALUE_IF(mh > 4096, FontGlyph());

	Image::Format require_format = color_size == 4 ? Image::FORMAT_RGBA8 : Image::FORMAT_LA8;

	GlyphSlot tex_pos = reserve_glyph_slot(in_data_arg->textures, { in_data_arg->size.x, mw, mh, require_format, false });
	RETURN_VALUE_IF(!tex_pos.is_found(), FontGlyph());

	const uint8_t *img_src = hb_raster_image_get_buffer(in_image_arg);

	// Fit character in char texture.
	GlyphAtlasPage &tex = in_data_arg->textures.write[tex_pos.page];

	{
		uint8_t *wr = tex.image->ptrw();

		for (int i = 0; i < h; i++) {
			for (int j = 0; j < w; j++) {
				int ofs = ((i + tex_pos.y + in_rect_margin * 2) * tex.width + j + tex_pos.x + in_rect_margin * 2) * color_size;
				RETURN_VALUE_IF(ofs >= tex.image->get_data_size(), FontGlyph());
				if (in_bgra) {
					int ofs_color = i * in_ext.stride + (j << 2);
					wr[ofs + 2] = img_src[ofs_color + 0];
					wr[ofs + 1] = img_src[ofs_color + 1];
					wr[ofs + 0] = img_src[ofs_color + 2];
					wr[ofs + 3] = img_src[ofs_color + 3];
				} else {
					wr[ofs + 0] = 255; // grayscale as 1
					wr[ofs + 1] = img_src[i * in_ext.stride + j];
				}
			}
		}
	}

	tex.dirty = true;

	chr.texture_idx = tex_pos.page;

	chr.uv_rect = Rect2(tex_pos.x + in_rect_margin, tex_pos.y + in_rect_margin, w + in_rect_margin * 2, h + in_rect_margin * 2);
	chr.rect.position = Vector2(in_ext.x_origin - in_rect_margin, in_ext.y_origin - in_rect_margin) * in_data_arg->scale;
	chr.rect.size = chr.uv_rect.size * in_data_arg->scale;
	return chr;
}
#endif

// Writes three coverage samples, in_step bytes apart, as one opaque pixel.
static void write_subpixels(const uint8_t *in_samples, int in_step, bool in_bgr, uint8_t *out_pixel) {
	out_pixel[0] = in_samples[in_bgr ? in_step * 2 : 0];
	out_pixel[1] = in_samples[in_step];
	out_pixel[2] = in_samples[in_bgr ? 0 : in_step * 2];
	out_pixel[3] = 255;
}

// Converts one FreeType pixel to gray with alpha or to RGBA. False for other pixel modes.
static bool write_glyph_pixel(const FT_Bitmap &in_bitmap, const Vector2i &in_at, bool in_bgr, uint8_t *out_pixel) {
	const uint8_t *row = in_bitmap.buffer + in_at.y * in_bitmap.pitch;
	switch (in_bitmap.pixel_mode) {
		case FT_PIXEL_MODE_MONO: {
			out_pixel[0] = 255;
			out_pixel[1] = (row[in_at.x >> 3] & (0x80 >> (in_at.x % 8))) ? 255 : 0;
		} break;
		case FT_PIXEL_MODE_GRAY: {
			out_pixel[0] = 255;
			out_pixel[1] = row[in_at.x];
		} break;
		case FT_PIXEL_MODE_BGRA: {
			const uint8_t *source = row + (in_at.x << 2);
			out_pixel[0] = source[2];
			out_pixel[1] = source[1];
			out_pixel[2] = source[0];
			out_pixel[3] = source[3];
		} break;
		case FT_PIXEL_MODE_LCD: {
			write_subpixels(row + in_at.x * 3, 1, in_bgr, out_pixel);
		} break;
		case FT_PIXEL_MODE_LCD_V: {
			// The three samples of a pixel are on three rows.
			write_subpixels(in_bitmap.buffer + in_at.y * in_bitmap.pitch * 3 + in_at.x, in_bitmap.pitch, in_bgr, out_pixel);
		} break;
		default:
			return false;
	}
	return true;
}

_FORCE_INLINE_ TextSystemAdvanced::FontGlyph TextSystemAdvanced::rasterize_bitmap(FontForSizeAdvanced *in_data_arg, int in_rect_margin, FT_Bitmap in_bitmap, int in_yofs, int in_xofs, const Vector2 &in_advance, bool in_bgra) const {
	FontGlyph glyph;
	glyph.advance = in_advance * in_data_arg->scale;
	glyph.found = true;

	int width = in_bitmap.width;
	int height = in_bitmap.rows;
	if (width == 0 || height == 0 || in_bitmap.buffer == nullptr) {
		glyph.texture_idx = -1;
		return glyph;
	}

	const bool is_lcd = in_bitmap.pixel_mode == FT_PIXEL_MODE_LCD || in_bitmap.pixel_mode == FT_PIXEL_MODE_LCD_V;
	const int channels = is_lcd || in_bitmap.pixel_mode == FT_PIXEL_MODE_BGRA ? 4 : 2;
	if (in_bitmap.pixel_mode == FT_PIXEL_MODE_LCD) {
		width /= 3;
	} else if (in_bitmap.pixel_mode == FT_PIXEL_MODE_LCD_V) {
		height /= 3;
	}

	const int slot_width = width + in_rect_margin * 4;
	const int slot_height = height + in_rect_margin * 4;
	RETURN_VALUE_IF(slot_width > 4096, FontGlyph());
	RETURN_VALUE_IF(slot_height > 4096, FontGlyph());

	const Image::Format format = channels == 4 ? Image::FORMAT_RGBA8 : Image::FORMAT_LA8;
	const GlyphSlot slot = reserve_glyph_slot(in_data_arg->textures, { in_data_arg->size.x, slot_width, slot_height, format, false });
	RETURN_VALUE_IF(!slot.is_found(), FontGlyph());
	GlyphAtlasPage &page = in_data_arg->textures.write[slot.page];

	uint8_t *pixels = page.image->ptrw();
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			const int offset = ((y + slot.y + in_rect_margin * 2) * page.width + x + slot.x + in_rect_margin * 2) * channels;
			RETURN_VALUE_IF(offset >= page.image->get_data_size(), FontGlyph());
			const bool written = write_glyph_pixel(in_bitmap, Vector2i(x, y), in_bgra, pixels + offset);
			RETURN_VALUE_IF_MSG(!written, FontGlyph(), "Font uses unsupported pixel format: " + String::num_int64(in_bitmap.pixel_mode) + ".");
		}
	}
	page.dirty = true;

	glyph.texture_idx = slot.page;
	glyph.uv_rect = Rect2(slot.x + in_rect_margin, slot.y + in_rect_margin, width + in_rect_margin * 2, height + in_rect_margin * 2);
	glyph.rect.position = Vector2(in_xofs - in_rect_margin, -in_yofs - in_rect_margin) * in_data_arg->scale;
	glyph.rect.size = glyph.uv_rect.size * in_data_arg->scale;
	return glyph;
}
#endif

/* Font Cache. */

// Sub-pixel positions a glyph of this size is rendered at. The size is in 26.6 units.
int TextSystemAdvanced::_subpixel_steps(const FontAdvanced *in_font_data, int in_size) const {
	const SubpixelPositioning mode = in_font_data->subpixel_positioning;
	if (mode == SUBPIXEL_POSITIONING_ONE_QUARTER || (mode == SUBPIXEL_POSITIONING_AUTO && in_size <= SUBPIXEL_POSITIONING_ONE_QUARTER_MAX_SIZE * 64)) {
		return 4;
	}
	if (mode == SUBPIXEL_POSITIONING_ONE_HALF || (mode == SUBPIXEL_POSITIONING_AUTO && in_size <= SUBPIXEL_POSITIONING_ONE_HALF_MAX_SIZE * 64)) {
		return 2;
	}
	return 1;
}

// A cached glyph, unless the texture it points at is gone.
bool TextSystemAdvanced::_try_cached_glyph(const FontForSizeAdvanced *in_cache, int32_t in_glyph, FontGlyph &out_glyph) const {
	const HashMap<int32_t, FontGlyph>::ConstIterator found = in_cache->glyph_map.find(in_glyph);
	if (!found) {
		return false;
	}
	const int page = found->value.texture_idx;
	if (page >= 0 && (page >= in_cache->textures.size() || in_cache->textures[page].image.is_null())) {
#ifdef DEBUG_ENABLED
		PRINT_WARNING(vformat("Invalid texture cache for glyph %x in font %s, glyph will be re-rendered. Re-import this font to regenerate textures.", in_glyph & 0xffffff, in_cache->owner->font_name));
#endif
		return false;
	}
	out_glyph = found->value;
	return true;
}

#ifdef MODULE_FREETYPE_ENABLED
static FT_Int32 glyph_load_flags(TextSystem::Hinting in_hinting, bool in_autohint) {
	FT_Int32 flags = FT_LOAD_TARGET_NORMAL;
	if (in_hinting == TextSystem::HINTING_NONE) {
		flags = FT_LOAD_NO_HINTING;
	} else if (in_hinting == TextSystem::HINTING_LIGHT) {
		flags = FT_LOAD_TARGET_LIGHT;
	}
	return in_autohint ? flags | FT_LOAD_FORCE_AUTOHINT : flags;
}

// The shift of a glyph key in 26.6 units. Bits 27 and 28 count steps of 64 / in_steps.
static int subpixel_shift(int32_t in_key, int in_steps) {
	return (int)((in_key >> 27) & 3) << (in_steps == 4 ? 4 : 5);
}

// Color and embedded bitmaps cannot be stroked, so an outline never loads them.
FT_Int32 TextSystemAdvanced::_glyph_load_flags(const FontAdvanced *in_font_data, bool in_outlined) const {
	const FT_Int32 flags = glyph_load_flags(in_font_data->hinting, in_font_data->force_autohinter);
	if (in_outlined || (in_font_data->disable_embedded_bitmaps && !FT_HAS_COLOR(in_font_data->face))) {
		return flags | FT_LOAD_NO_BITMAP;
	}
	return FT_HAS_COLOR(in_font_data->face) ? flags | FT_LOAD_COLOR : flags;
}

// The synthetic bold and slant of the font.
void TextSystemAdvanced::_apply_synthetic_style(const FontAdvanced *in_font_data, int in_size, FT_Outline *io_outline) const {
	if (in_font_data->embolden != 0.f) {
		const FT_Pos strength = in_font_data->embolden * in_size / 16; // 26.6 fractional units (1 / 64).
		FT_Outline_Embolden(io_outline, strength);
	}
	if (in_font_data->transform != Transform2D()) {
		const Transform2D &transform = in_font_data->transform;
		const FT_Matrix matrix = { FT_Fixed(transform[0][0] * 65536), FT_Fixed(transform[0][1] * 65536), FT_Fixed(transform[1][0] * 65536), FT_Fixed(transform[1][1] * 65536) }; // 16.16 fractional units (1 / 65536).
		FT_Outline_Transform(io_outline, &matrix);
	}
}

// The LCD layout travels in bits 24 to 26 of the glyph key.
TextSystemAdvanced::GlyphRenderMode TextSystemAdvanced::_glyph_render_mode(FontAntialiasing in_antialiasing, int32_t in_glyph) {
	if (in_antialiasing == TextSystem::FONT_ANTIALIASING_NONE) {
		return { FT_RENDER_MODE_MONO, false };
	}
	if (in_antialiasing != TextSystem::FONT_ANTIALIASING_LCD) {
		return {};
	}
	switch ((in_glyph >> 24) & 7) {
		case TextSystem::FONT_LCD_SUBPIXEL_LAYOUT_HRGB:
			return { FT_RENDER_MODE_LCD, false };
		case TextSystem::FONT_LCD_SUBPIXEL_LAYOUT_HBGR:
			return { FT_RENDER_MODE_LCD, true };
		case TextSystem::FONT_LCD_SUBPIXEL_LAYOUT_VRGB:
			return { FT_RENDER_MODE_LCD_V, false };
		case TextSystem::FONT_LCD_SUBPIXEL_LAYOUT_VBGR:
			return { FT_RENDER_MODE_LCD_V, true };
		default:
			return {};
	}
}

// Strokes the loaded glyph. False when FreeType has no stroker to give.
bool TextSystemAdvanced::_try_render_stroke(FontForSizeAdvanced *in_cache, const GlyphRenderMode &in_mode, FontGlyph &out_glyph) const {
	FT_Stroker stroker;
	RETURN_VALUE_IF_MSG(FT_Stroker_New(ft_library, &stroker) != 0, false, "FreeType: Failed to load glyph stroker.");
	// The bitmap is drawn scaled, so the radius is divided by the scale to reach the requested size.
	FT_Stroker_Set(stroker, (int)(in_cache->size.y * 16.0 / in_cache->scale), FT_STROKER_LINECAP_BUTT, FT_STROKER_LINEJOIN_ROUND, 0);

	FT_Glyph stroked;
	if (FT_Get_Glyph(in_cache->owner->face->glyph, &stroked) == 0) {
		if (FT_Glyph_Stroke(&stroked, stroker, 1) == 0 && FT_Glyph_To_Bitmap(&stroked, in_mode.mode, nullptr, 1) == 0) {
			const FT_BitmapGlyph bitmap = (FT_BitmapGlyph)stroked;
			out_glyph = rasterize_bitmap(in_cache, rect_range, bitmap->bitmap, bitmap->top, bitmap->left, Vector2(), in_mode.bgr);
		}
		FT_Done_Glyph(stroked);
	}
	FT_Stroker_Done(stroker);
	return true;
}

#if HB_VERSION_ATLEAST(13, 0, 0)
// The font transform for HarfBuzz, which draws with the y axis up. A font
// whose only change is a y shear counts as untransformed.
static Transform2D raster_transform(const Transform2D &in_transform) {
	if (Math::is_equal_approx(in_transform[0][0], (real_t)1.f) && Math::is_equal_approx(in_transform[1][0], (real_t)0.f) && Math::is_equal_approx(in_transform[1][1], (real_t)1.f)) {
		return Transform2D::FLIP_Y;
	}
	return in_transform * Transform2D::FLIP_Y;
}

// Paints a color glyph. False when HarfBuzz cannot paint it.
bool TextSystemAdvanced::_try_paint_color_glyph(FontForSizeAdvanced *in_cache, const LoadedGlyph &in_glyph, FontGlyph &out_glyph) const {
	const FontAdvanced *font_data = in_cache->owner;
	hb_raster_paint_t *painter = font_data->hb_rdr;
	const Transform2D transform = raster_transform(font_data->transform);
	hb_raster_paint_reset(painter);
	hb_raster_paint_set_scale_factor(painter, 64.0, 64.0);
	hb_raster_paint_set_transform(painter, transform[0][0], transform[1][0], transform[0][1], transform[1][1], in_glyph.shift, 0.f);
	hb_raster_paint_clear_custom_palette_colors(painter);
	for (int i = 0; i < font_data->palette_custom_colors_hb.size(); i++) {
		if (font_data->palette_custom_colors_hb[i] != 0) {
			hb_raster_paint_set_custom_palette_color(painter, i, font_data->palette_custom_colors_hb[i]);
		}
	}
#if HB_VERSION_ATLEAST(14, 2, 0)
	hb_raster_paint_set_palette(painter, font_data->palette_index);
	const bool painted = hb_raster_paint_glyph_or_fail(painter, in_cache->hb_handle, (hb_codepoint_t)in_glyph.index);
#else
	const bool painted = hb_raster_paint_glyph(painter, in_cache->hb_handle, (hb_codepoint_t)in_glyph.index, 0, 0, font_data->palette_index, (hb_color_t)0xFFFFFFFF);
#endif
	if (!painted) {
		return false;
	}
	hb_raster_image_t *image = hb_raster_paint_render(painter);
	hb_raster_extents_t extents = { 0, 0, 0, 0, 0 };
	if (image) {
		hb_raster_image_get_extents(image, &extents);
	}
	out_glyph = rasterize_hb_bitmap(in_cache, rect_range, image, extents, in_glyph.advance, true);
	if (image) {
		hb_raster_paint_recycle_image(painter, image);
	}
	return true;
}

// Draws an unhinted outline. Without an image the result is false and out_glyph
// holds an empty glyph, which stands if FreeType cannot render one either.
bool TextSystemAdvanced::_try_draw_outline(FontForSizeAdvanced *in_cache, const LoadedGlyph &in_glyph, FontGlyph &out_glyph) const {
	const FontAdvanced *font_data = in_cache->owner;
	hb_raster_draw_t *drawer = font_data->hb_mono;
	const Transform2D transform = raster_transform(font_data->transform);
	hb_raster_draw_reset(drawer);
	hb_raster_draw_set_scale_factor(drawer, 64.0, 64.0);
	hb_raster_draw_set_transform(drawer, transform[0][0], transform[1][0], transform[0][1], transform[1][1], in_glyph.shift, 0.f);
#if HB_VERSION_ATLEAST(14, 2, 0)
	hb_raster_draw_glyph(drawer, in_cache->hb_handle, (hb_codepoint_t)in_glyph.index);
#else
	hb_raster_draw_glyph(drawer, in_cache->hb_handle, (hb_codepoint_t)in_glyph.index, 0, 0);
#endif
	hb_raster_image_t *image = hb_raster_draw_render(drawer);
	const bool drawn = image != nullptr;
	hb_raster_extents_t extents = { 0, 0, 0, 0, 0 };
	if (drawn) {
		hb_raster_image_get_extents(image, &extents);
	}
	out_glyph = rasterize_hb_bitmap(in_cache, rect_range, image, extents, in_glyph.advance, false);
	if (drawn) {
		hb_raster_draw_recycle_image(drawer, image);
	}
	return drawn;
}

// Renders a gray glyph with HarfBuzz where it can, else with FreeType.
TextSystemAdvanced::FontGlyph TextSystemAdvanced::_render_gray(FontForSizeAdvanced *in_cache, const LoadedGlyph &in_glyph, bool &io_fix_edge) const {
	const FontAdvanced *font_data = in_cache->owner;
	FontGlyph glyph;
	if (in_cache->color_paint && _try_paint_color_glyph(in_cache, in_glyph, glyph)) {
		io_fix_edge = false;
		return glyph;
	}
	if (!io_fix_edge && font_data->hinting == TextSystem::HINTING_NONE && _try_draw_outline(in_cache, in_glyph, glyph)) {
		return glyph;
	}
	FT_GlyphSlot slot = font_data->face->glyph;
	if (FT_Render_Glyph(slot, FT_RENDER_MODE_NORMAL) == 0) {
		glyph = rasterize_bitmap(in_cache, rect_range, slot->bitmap, slot->bitmap_top, slot->bitmap_left, in_glyph.advance, false);
	}
	return glyph;
}
#endif

// Rasterizes the loaded glyph without an outline.
TextSystemAdvanced::FontGlyph TextSystemAdvanced::_render_fill(FontForSizeAdvanced *in_cache, const LoadedGlyph &in_glyph, bool &io_fix_edge) const {
	FontAdvanced *font_data = in_cache->owner;
	FT_GlyphSlot slot = font_data->face->glyph;
	if (font_data->msdf) {
#ifdef MODULE_MSDFGEN_ENABLED
		return rasterize_msdf(font_data, in_cache, font_data->msdf_range, rect_range, &slot->outline, in_glyph.advance);
#else
		RETURN_VALUE_AFTER_ERROR_MSG(FontGlyph(), "Compiled without MSDFGEN support!");
#endif
	}
#if HB_VERSION_ATLEAST(13, 0, 0)
	if (font_data->hb_rdr && font_data->hb_mono && font_data->antialiasing == FONT_ANTIALIASING_GRAY && slot->format != FT_GLYPH_FORMAT_BITMAP) {
		return _render_gray(in_cache, in_glyph, io_fix_edge);
	}
#endif
	const GlyphRenderMode mode = _glyph_render_mode(font_data->antialiasing, in_glyph.key);
	if (FT_Render_Glyph(slot, mode.mode) != 0) {
		return FontGlyph();
	}
	return rasterize_bitmap(in_cache, rect_range, slot->bitmap, slot->bitmap_top, slot->bitmap_left, in_glyph.advance, mode.bgr);
}

// Loads a glyph from the face, rasterizes it and caches it.
bool TextSystemAdvanced::_render_glyph(FontForSizeAdvanced *in_cache, int32_t in_glyph, FontGlyph &out_glyph) const {
	const FontAdvanced *font_data = in_cache->owner;
	const Vector2i size = in_cache->size;
	const bool outlined = size.y > 0;
	const FT_Int32 flags = _glyph_load_flags(font_data, outlined);
	LoadedGlyph loaded;
	loaded.key = in_glyph;
	loaded.index = in_glyph & 0xffffff;

	FT_Fixed vertical, horizontal;
	FT_Get_Advance(font_data->face, loaded.index, flags, &horizontal);
	FT_Get_Advance(font_data->face, loaded.index, flags | FT_LOAD_VERTICAL_LAYOUT, &vertical);
	if (FT_Load_Glyph(font_data->face, loaded.index, flags) != 0) {
		out_glyph = in_cache->glyph_map.insert(in_glyph, FontGlyph())->value;
		return false;
	}
	loaded.advance = Vector2((horizontal + (1 << 9)) >> 10, (vertical + (1 << 9)) >> 10) / 64.0;

	FT_GlyphSlot slot = font_data->face->glyph;
	const int steps = _subpixel_steps(font_data, size.x);
	const int shift = steps > 1 ? subpixel_shift(in_glyph, steps) : 0;
	if (!font_data->msdf && steps > 1) {
		FT_Outline_Translate(&slot->outline, shift, 0);
	}
	// HarfBuzz draws from its own outline, so it takes the shift and the bold width.
	loaded.shift = shift;
	loaded.shift += font_data->embolden * double(size.x) / 64.0;
	_apply_synthetic_style(font_data, size.x, &slot->outline);

	bool fix_edge = slot->format == FT_GLYPH_FORMAT_SVG; // Rendering turns the format into a bitmap.
	FontGlyph glyph;
	if (!outlined) {
		glyph = _render_fill(in_cache, loaded, fix_edge);
	} else if (!_try_render_stroke(in_cache, _glyph_render_mode(font_data->antialiasing, in_glyph), glyph)) {
		in_cache->glyph_map[in_glyph] = FontGlyph();
		return false;
	}
	glyph.fix_edge = fix_edge;
	out_glyph = in_cache->glyph_map.insert(in_glyph, glyph)->value;
	return glyph.found;
}
#endif

bool TextSystemAdvanced::_ensure_glyph(FontAdvanced *in_font_data, const Vector2i &in_size_arg, int32_t in_glyph, FontGlyph &out_glyph, uint32_t in_oversampling) const {
	FontForSizeAdvanced *cache = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(in_font_data, in_size_arg, cache, false, in_oversampling), false);

	if (_try_cached_glyph(cache, in_glyph, out_glyph)) {
		return out_glyph.found;
	}
	// Glyph zero draws nothing, which is not a failure.
	if ((in_glyph & 0xffffff) == 0) {
		out_glyph = cache->glyph_map.insert(in_glyph, FontGlyph())->value;
		return true;
	}
#ifdef MODULE_FREETYPE_ENABLED
	if (in_font_data->face) {
		return _render_glyph(cache, in_glyph, out_glyph);
	}
#endif
	out_glyph = cache->glyph_map.insert(in_glyph, FontGlyph())->value;
	return false;
}

#ifdef MODULE_FREETYPE_ENABLED
namespace {

// A run of OS/2 Unicode range bits, numbered as the OpenType specification does,
// and the script a font claims by setting any of them.
struct Os2Coverage {
	uint8_t first;
	uint8_t last;
	hb_script_t script;
};

const Os2Coverage OS2_COVERAGE[] = {
	{ 4, 6, HB_SCRIPT_COMMON },
	{ 31, 47, HB_SCRIPT_COMMON },
	{ 62, 62, HB_SCRIPT_COMMON },
	{ 64, 66, HB_SCRIPT_COMMON },
	{ 68, 69, HB_SCRIPT_COMMON },
	{ 82, 82, HB_SCRIPT_COMMON },
	{ 88, 92, HB_SCRIPT_COMMON },
	{ 99, 99, HB_SCRIPT_COMMON },
	{ 102, 102, HB_SCRIPT_COMMON },
	{ 111, 111, HB_SCRIPT_COMMON },
	{ 119, 120, HB_SCRIPT_COMMON },
	{ 122, 122, HB_SCRIPT_COMMON },
	{ 0, 3, HB_SCRIPT_LATIN },
	{ 29, 29, HB_SCRIPT_LATIN },
	{ 7, 7, HB_SCRIPT_GREEK },
	{ 30, 30, HB_SCRIPT_GREEK },
	{ 8, 8, HB_SCRIPT_COPTIC },
	{ 9, 9, HB_SCRIPT_CYRILLIC },
	{ 10, 10, HB_SCRIPT_ARMENIAN },
	{ 11, 11, HB_SCRIPT_HEBREW },
	{ 12, 12, HB_SCRIPT_VAI },
	{ 13, 13, HB_SCRIPT_ARABIC },
	{ 63, 63, HB_SCRIPT_ARABIC },
	{ 67, 67, HB_SCRIPT_ARABIC },
	{ 14, 14, HB_SCRIPT_NKO },
	{ 15, 15, HB_SCRIPT_DEVANAGARI },
	{ 16, 16, HB_SCRIPT_BENGALI },
	{ 17, 17, HB_SCRIPT_GURMUKHI },
	{ 18, 18, HB_SCRIPT_GUJARATI },
	{ 19, 19, HB_SCRIPT_ORIYA },
	{ 20, 20, HB_SCRIPT_TAMIL },
	{ 21, 21, HB_SCRIPT_TELUGU },
	{ 22, 22, HB_SCRIPT_KANNADA },
	{ 23, 23, HB_SCRIPT_MALAYALAM },
	{ 24, 24, HB_SCRIPT_THAI },
	{ 25, 25, HB_SCRIPT_LAO },
	{ 26, 26, HB_SCRIPT_GEORGIAN },
	{ 27, 27, HB_SCRIPT_BALINESE },
	{ 28, 28, HB_SCRIPT_HANGUL },
	{ 52, 52, HB_SCRIPT_HANGUL },
	{ 56, 56, HB_SCRIPT_HANGUL },
	{ 53, 55, HB_SCRIPT_HAN },
	{ 58, 59, HB_SCRIPT_HAN },
	{ 61, 61, HB_SCRIPT_HAN },
	{ 49, 49, HB_SCRIPT_HIRAGANA },
	{ 50, 50, HB_SCRIPT_KATAKANA },
	{ 51, 51, HB_SCRIPT_BOPOMOFO },
	{ 70, 70, HB_SCRIPT_TIBETAN },
	{ 71, 71, HB_SCRIPT_SYRIAC },
	{ 72, 72, HB_SCRIPT_THAANA },
	{ 73, 73, HB_SCRIPT_SINHALA },
	{ 74, 74, HB_SCRIPT_MYANMAR },
	{ 75, 75, HB_SCRIPT_ETHIOPIC },
	{ 76, 76, HB_SCRIPT_CHEROKEE },
	{ 77, 77, HB_SCRIPT_CANADIAN_SYLLABICS },
	{ 78, 78, HB_SCRIPT_OGHAM },
	{ 79, 79, HB_SCRIPT_RUNIC },
	{ 80, 80, HB_SCRIPT_KHMER },
	{ 81, 81, HB_SCRIPT_MONGOLIAN },
	{ 83, 83, HB_SCRIPT_YI },
	{ 84, 84, HB_SCRIPT_HANUNOO },
	{ 84, 84, HB_SCRIPT_TAGBANWA },
	{ 84, 84, HB_SCRIPT_BUHID },
	{ 84, 84, HB_SCRIPT_TAGALOG },
	{ 85, 85, HB_SCRIPT_OLD_ITALIC },
	{ 86, 86, HB_SCRIPT_GOTHIC },
	{ 87, 87, HB_SCRIPT_DESERET },
	{ 93, 93, HB_SCRIPT_LIMBU },
	{ 94, 94, HB_SCRIPT_TAI_LE },
	{ 95, 95, HB_SCRIPT_NEW_TAI_LUE },
	{ 96, 96, HB_SCRIPT_BUGINESE },
	{ 97, 97, HB_SCRIPT_GLAGOLITIC },
	{ 98, 98, HB_SCRIPT_TIFINAGH },
	{ 100, 100, HB_SCRIPT_SYLOTI_NAGRI },
	{ 101, 101, HB_SCRIPT_LINEAR_B },
	{ 103, 103, HB_SCRIPT_UGARITIC },
	{ 104, 104, HB_SCRIPT_OLD_PERSIAN },
	{ 105, 105, HB_SCRIPT_SHAVIAN },
	{ 106, 106, HB_SCRIPT_OSMANYA },
	{ 107, 107, HB_SCRIPT_CYPRIOT },
	{ 108, 108, HB_SCRIPT_KHAROSHTHI },
	{ 109, 109, HB_SCRIPT_TAI_VIET },
	{ 110, 110, HB_SCRIPT_CUNEIFORM },
	{ 112, 112, HB_SCRIPT_SUNDANESE },
	{ 113, 113, HB_SCRIPT_LEPCHA },
	{ 114, 114, HB_SCRIPT_OL_CHIKI },
	{ 115, 115, HB_SCRIPT_SAURASHTRA },
	{ 116, 116, HB_SCRIPT_KAYAH_LI },
	{ 117, 117, HB_SCRIPT_REJANG },
	{ 118, 118, HB_SCRIPT_CHAM },
	{ 121, 121, HB_SCRIPT_ANATOLIAN_HIEROGLYPHS },
};

void add_os2_scripts(FT_Face in_face, HashSet<uint32_t> &io_scripts) {
	const TT_OS2 *os2 = (TT_OS2 *)FT_Get_Sfnt_Table(in_face, FT_SFNT_OS2);
	if (!os2) {
		return;
	}
	const FT_ULong ranges[] = { os2->ulUnicodeRange1, os2->ulUnicodeRange2, os2->ulUnicodeRange3, os2->ulUnicodeRange4 };
	for (const Os2Coverage &coverage : OS2_COVERAGE) {
		for (int bit = coverage.first; bit <= coverage.last; bit++) {
			if (ranges[bit / 32] & (FT_ULong(1) << (bit % 32))) {
				io_scripts.insert(coverage.script);
			}
		}
	}
}

// The scripts a GSUB or GPOS table has rules for.
void add_layout_scripts(hb_face_t *in_face, hb_tag_t in_table, HashSet<uint32_t> &io_scripts) {
	unsigned int count = hb_ot_layout_table_get_script_tags(in_face, in_table, 0, nullptr, nullptr);
	if (count == 0) {
		return;
	}
	LocalVector<hb_tag_t> tags;
	tags.resize(count);
	hb_ot_layout_table_get_script_tags(in_face, in_table, 0, &count, tags.ptr());
	for (unsigned int i = 0; i < count; i++) {
		io_scripts.insert(tags[i]);
	}
}

// False when the font lacks a glyph ICU's sample of the script needs.
bool writes_script_sample(FT_Face in_face, hb_script_t in_script) {
	UChar sample[255];
	UErrorCode err = U_ZERO_ERROR;
	const int32_t length = uscript_getSampleString(hb_icu_script_from_script(in_script), sample, 255, &err);
	if (U_FAILURE(err) || length <= 0) {
		return true;
	}
	const String characters = String::utf16(sample, length);
	for (int i = 0; i < characters.length(); i++) {
		if (FT_Get_Char_Index(in_face, characters[i]) == 0) {
			return false;
		}
	}
	return true;
}

void drop_unwritable_scripts(FT_Face in_face, HashSet<uint32_t> &io_scripts) {
	LocalVector<uint32_t> unwritable;
	for (const uint32_t &script : io_scripts) {
		if ((hb_script_t)script != HB_SCRIPT_COMMON && !writes_script_sample(in_face, (hb_script_t)script)) {
			unwritable.push_back(script);
		}
	}
	for (const uint32_t &script : unwritable) {
		io_scripts.erase(script);
	}
}

String read_ot_name(hb_face_t *in_face, hb_ot_name_id_t in_id, hb_language_t in_language) {
	String name;
	unsigned int size = hb_ot_name_get_utf32(in_face, in_id, in_language, nullptr, nullptr) + 1;
	name.resize_uninitialized(size);
	hb_ot_name_get_utf32(in_face, in_id, in_language, &size, (uint32_t *)name.ptrw());
	return name;
}

// The name the font gives a feature, in the editor's language. False when it has none.
bool try_read_feature_label(hb_face_t *in_face, hb_tag_t in_table, unsigned int in_index, String &out_label) {
#if HB_VERSION_ATLEAST(2, 1, 0)
	hb_ot_name_id_t label_id;
	if (!hb_ot_layout_feature_get_name_ids(in_face, in_table, in_index, &label_id, nullptr, nullptr, nullptr, nullptr)) {
		return false;
	}
	const hb_language_t language = hb_language_from_string(TranslationSystem::get_singleton()->get_tool_locale().ascii().get_data(), -1);
	PackedInt32Array label;
	unsigned int size = hb_ot_name_get_utf32(in_face, label_id, language, nullptr, nullptr) + 1;
	label.resize(size);
	memset((uint32_t *)label.ptrw(), 0, sizeof(uint32_t) * size);
	hb_ot_name_get_utf32(in_face, label_id, language, &size, (uint32_t *)label.ptrw());
	out_label = String((const char32_t *)label.ptr());
	return true;
#else
#ifndef _MSC_VER
#warning Building with HarfBuzz < 2.1.0, readable OpenType feature names disabled.
#endif
	return false;
#endif
}

#if HB_VERSION_ATLEAST(13, 0, 0)
Vector<Color> read_palette_colors(hb_face_t *in_face, unsigned int in_palette) {
	unsigned int count = 0;
	count = hb_ot_color_palette_get_colors(in_face, in_palette, 0, &count, nullptr);
	Vector<hb_color_t> packed;
	packed.resize_uninitialized(count);
	hb_ot_color_palette_get_colors(in_face, in_palette, 0, &count, packed.ptrw());

	Vector<Color> colors;
	for (unsigned int i = 0; i < count; i++) {
		colors.push_back(Color::from_rgba8(hb_color_get_red(packed[i]), hb_color_get_green(packed[i]), hb_color_get_blue(packed[i]), hb_color_get_alpha(packed[i])));
	}
	return colors;
}
#endif

void read_variation_axes(FT_Library in_library, FT_Face in_face, Dictionary &out_axes) {
	out_axes.clear();
	if (!(in_face->face_flags & FT_FACE_FLAG_MULTIPLE_MASTERS)) {
		return;
	}
	FT_MM_Var *master;
	FT_Get_MM_Var(in_face, &master);
	for (FT_UInt i = 0; i < master->num_axis; i++) {
		const FT_Var_Axis &axis = master->axis[i];
		out_axes[(int32_t)axis.tag] = Vector3i(axis.minimum / 65536, axis.maximum / 65536, axis.def / 65536);
	}
	FT_Done_MM_Var(in_library, master);
}

// Picks the bitmap strike nearest the size. Returns the factor that reaches it.
double select_fixed_strike(FT_Face in_face, double in_size) {
	int best = 0;
	int smallest = Math::abs(in_size - ((int64_t)in_face->available_sizes[0].width));
	double scale = in_size / in_face->available_sizes[0].width;
	for (int i = 1; i < in_face->num_fixed_sizes; i++) {
		const int difference = Math::abs(in_size - ((int64_t)in_face->available_sizes[i].width));
		if (difference < smallest) {
			best = i;
			smallest = difference;
			scale = in_size / in_face->available_sizes[i].width;
		}
	}
	FT_Select_Size(in_face, best);
	return scale;
}

} // namespace

// Call with ft_mutex held.
bool TextSystemAdvanced::_init_freetype(bool in_silent) const {
	if (ft_library) {
		return true;
	}
	const int error = FT_Init_FreeType(&ft_library);
	if (error != 0) {
		if (!in_silent) {
			RETURN_VALUE_AFTER_ERROR_MSG(false, "FreeType: Error initializing library: '" + String(FT_Error_String(error)) + "'.");
		}
		return false;
	}
#ifdef MODULE_SVG_ENABLED
	FT_Property_Set(ft_library, "ot-svg", "svg-hooks", get_tvg_svg_in_ot_hooks());
#endif
	return true;
}

// Points FreeType at a font held in memory.
static void open_from_memory(const uint8_t *in_data, int64_t in_size, FT_StreamRec &out_stream, FT_Open_Args &out_source) {
	memset(&out_stream, 0, sizeof(FT_StreamRec));
	out_stream.base = (unsigned char *)in_data;
	out_stream.size = in_size;
	out_stream.pos = 0;
	memset(&out_source, 0, sizeof(FT_Open_Args));
	out_source.memory_base = (unsigned char *)in_data;
	out_source.memory_size = in_size;
	out_source.flags = FT_OPEN_MEMORY;
	out_source.stream = &out_stream;
}

// The number of faces in a font file, or zero when it does not open.
static int probe_face_count(FT_Library in_library, const FT_Open_Args &in_source) {
	FT_Face probe = nullptr;
	const int error = FT_Open_Face(in_library, &in_source, -1, &probe);
	const int count = error == 0 && probe ? probe->num_faces : 0;
	if (probe) {
		FT_Done_Face(probe);
	}
	return count;
}

bool TextSystemAdvanced::_try_open_face(FontAdvanced *in_font_data, FontForSizeAdvanced *in_cache, bool in_silent) const {
	MutexLock lock(ft_mutex);
	if (!_init_freetype(in_silent)) {
		return false;
	}

	if (in_font_data->face == nullptr) {
		FT_Open_Args source;
		open_from_memory(in_font_data->data_ptr, in_font_data->data_size, in_font_data->stream, source);
		const int error = FT_Open_Face(ft_library, &source, in_font_data->face_index, &in_font_data->face);
		if (error) {
			if (in_font_data->face) {
				FT_Done_Face(in_font_data->face);
				in_font_data->face = nullptr;
			}
			if (in_silent) {
				return false;
			}
			RETURN_VALUE_AFTER_ERROR_MSG(false, "FreeType: Error loading font: '" + String(FT_Error_String(error)) + "' (face_index=" + String::num_int64(in_font_data->face_index) + ").");
		}
	}

	FT_New_Size(in_font_data->face, &in_cache->fsize);
	FT_Activate_Size(in_cache->fsize);
	return true;
}

void TextSystemAdvanced::_set_face_size(const FontAdvanced *in_font_data, FontForSizeAdvanced *in_cache) const {
	FT_Face face = in_font_data->face;
	double size = double(in_cache->size.x) / 64.0;
	if (in_font_data->msdf) {
		size = in_font_data->msdf_source_size;
	}
	if (FT_HAS_COLOR(face) && face->num_fixed_sizes > 0) {
		in_cache->scale = select_fixed_strike(face, size);
		return;
	}

	FT_Size_RequestRec request;
	request.type = FT_SIZE_REQUEST_TYPE_NOMINAL;
	request.width = MIN(2048.0, size) * 64.0;
	request.height = MIN(2048.0, size) * 64.0;
	request.horiResolution = 0;
	request.vertResolution = 0;
	FT_Request_Size(face, &request);
	if (face->size->metrics.y_ppem != 0) {
		in_cache->scale = size / (double)face->size->metrics.y_ppem;
	}
}

void TextSystemAdvanced::_create_shaping_font(const FontAdvanced *in_font_data, FontForSizeAdvanced *in_cache) const {
	FT_Face face = in_font_data->face;
	in_cache->hb_handle = hb_ft_font_create(face, nullptr);
	if (in_font_data->embolden != 0.0) {
		hb_font_set_synthetic_bold(in_cache->hb_handle, in_font_data->embolden / 16.0, in_font_data->embolden / 16.0, true);
	}

	const FT_Size_Metrics &metrics = face->size->metrics;
	in_cache->ascent = (metrics.ascender / 64.0) * in_cache->scale;
	in_cache->descent = (-metrics.descender / 64.0) * in_cache->scale;
	in_cache->underline_position = (-FT_MulFix(face->underline_position, metrics.y_scale) / 64.0) * in_cache->scale;
	in_cache->underline_thickness = (FT_MulFix(face->underline_thickness, metrics.y_scale) / 64.0) * in_cache->scale;

#if HB_VERSION_ATLEAST(3, 3, 0)
	const Transform2D &transform = in_font_data->transform;
	if (Math::is_equal_approx(transform[0][0], (real_t)1.f) && Math::is_equal_approx(transform[1][0], (real_t)0.f) && Math::is_equal_approx(transform[1][1], (real_t)1.f)) {
		hb_font_set_synthetic_slant(in_cache->hb_handle, transform[0][1]);
	}
#else
#ifndef _MSC_VER
#warning Building with HarfBuzz < 3.3.0, synthetic slant offset correction disabled.
#endif
#endif
#if HB_VERSION_ATLEAST(13, 0, 0)
	in_cache->hb_face = hb_font_get_face(in_cache->hb_handle);
	in_cache->color_paint = (hb_ot_color_has_paint(in_cache->hb_face) || hb_ot_color_has_layers(in_cache->hb_face));
#endif
}

#if HB_VERSION_ATLEAST(13, 0, 0)
void TextSystemAdvanced::_read_palettes(FontAdvanced *in_font_data, hb_face_t *in_face) const {
	if (!in_font_data->hb_rdr) {
		in_font_data->hb_rdr = hb_raster_paint_create_or_fail();
	}
	if (!in_font_data->hb_mono) {
		in_font_data->hb_mono = hb_raster_draw_create_or_fail();
	}

	in_font_data->palette_names.clear();
	in_font_data->palette_colors.clear();
	const unsigned int count = hb_ot_color_palette_get_count(in_face);
	for (unsigned int i = 0; i < count; i++) {
		const hb_ot_name_id_t name_id = hb_ot_color_palette_get_name_id(in_face, i);
		const String name = name_id == HB_OT_NAME_ID_INVALID ? vformat("Palette %d", i + 1) : read_ot_name(in_face, name_id, hb_language_from_string("en", -1));
		in_font_data->palette_names.push_back(name);
		in_font_data->palette_colors.push_back(read_palette_colors(in_face, i));
	}
}
#endif

// Takes the family and style from the name table. FreeType's own names turn
// every character outside ASCII into "?".
void TextSystemAdvanced::_read_family_and_style(FontAdvanced *in_font_data, hb_face_t *in_face) const {
	const hb_language_t english = hb_language_from_string("en", -1);
	const FT_Face face = in_font_data->face;
	unsigned int count = 0;
	const hb_ot_name_entry_t *names = hb_ot_name_list_names(in_face, &count);
	in_font_data->font_name = String();
	for (unsigned int i = 0; i < count; i++) {
		// The English name wins over the first one found.
		if (names[i].name_id == HB_OT_NAME_ID_FONT_FAMILY && (in_font_data->font_name.is_empty() || names[i].language == english)) {
			in_font_data->font_name = read_ot_name(in_face, names[i].name_id, names[i].language);
		}
	}
	if (in_font_data->font_name.is_empty() && face->family_name != nullptr) {
		in_font_data->font_name = String::utf8((const char *)face->family_name);
	}
	if (face->style_name != nullptr) {
		in_font_data->style_name = String::utf8((const char *)face->style_name);
	}

	const String style = in_font_data->style_name.to_lower();
	in_font_data->weight = _font_get_weight_by_name(style);
	in_font_data->stretch = _font_get_stretch_by_name(style);
	in_font_data->style_flags = 0;
	if ((face->style_flags & FT_STYLE_FLAG_BOLD) || in_font_data->weight >= 700) {
		in_font_data->style_flags.set_flag(FONT_BOLD);
	}
	if ((face->style_flags & FT_STYLE_FLAG_ITALIC) || _is_ital_style(style)) {
		in_font_data->style_flags.set_flag(FONT_ITALIC);
	}
	if (face->face_flags & FT_FACE_FLAG_FIXED_WIDTH) {
		in_font_data->style_flags.set_flag(FONT_FIXED_WIDTH);
	}
}

// Adds the OpenType features of a GSUB or GPOS table.
void TextSystemAdvanced::_read_features(FontAdvanced *in_font_data, hb_face_t *in_face, hb_tag_t in_table) const {
	unsigned int count = hb_ot_layout_table_get_feature_tags(in_face, in_table, 0, nullptr, nullptr);
	if (count == 0) {
		return;
	}
	LocalVector<hb_tag_t> tags;
	tags.resize(count);
	hb_ot_layout_table_get_feature_tags(in_face, in_table, 0, &count, tags.ptr());
	for (unsigned int i = 0; i < count; i++) {
		Dictionary feature;
		String label;
		if (try_read_feature_label(in_face, in_table, i, label)) {
			feature["label"] = label;
		}
		feature["type"] = _get_tag_type(tags[i]);
		feature["hidden"] = _get_tag_hidden(tags[i]);
		in_font_data->supported_features[tags[i]] = feature;
	}
}

// Reads what is the same for every size of the face.
void TextSystemAdvanced::_read_face_info(FontAdvanced *in_font_data, const FontForSizeAdvanced *in_cache) const {
#if HB_VERSION_ATLEAST(13, 0, 0)
	hb_face_t *face = in_cache->hb_face;
	_read_palettes(in_font_data, face);
#else
	hb_face_t *face = hb_font_get_face(in_cache->hb_handle);
#endif
	_read_family_and_style(in_font_data, face);

	in_font_data->supported_scripts.clear();
	add_layout_scripts(face, HB_OT_TAG_GSUB, in_font_data->supported_scripts);
	add_layout_scripts(face, HB_OT_TAG_GPOS, in_font_data->supported_scripts);
	add_os2_scripts(in_font_data->face, in_font_data->supported_scripts);
	drop_unwritable_scripts(in_font_data->face, in_font_data->supported_scripts);

	in_font_data->supported_features.clear();
	_read_features(in_font_data, face, HB_OT_TAG_GSUB);
	_read_features(in_font_data, face, HB_OT_TAG_GPOS);

	read_variation_axes(ft_library, in_font_data->face, in_font_data->supported_varaitions);
	in_font_data->face_init = true;
}

void TextSystemAdvanced::_fix_emoji_baseline(FontAdvanced *in_font_data) const {
#if defined(MACOS_ENABLED) || defined(IOS_ENABLED)
	// Apple's color emoji font carries no baseline offset, unlike other emoji fonts.
	if (in_font_data->font_name != ".Apple Color Emoji UI" && in_font_data->font_name != "Apple Color Emoji") {
		return;
	}
	const FT_Face face = in_font_data->face;
	if (!FT_Load_Glyph(face, FT_Get_Char_Index(face, 0x1F92E), FT_LOAD_DEFAULT | FT_LOAD_COLOR) && face->glyph->metrics.horiBearingY == face->glyph->metrics.height) {
		in_font_data->baseline_offset = 0.15;
	}
#endif
}

// Sets each axis of a variable font to the requested value, or its default. A
// request names the axis by tag number or by tag name, and the name wins.
void TextSystemAdvanced::_apply_variations(const FontAdvanced *in_font_data, FontForSizeAdvanced *in_cache) const {
	const FT_Face face = in_font_data->face;
	if (!(face->face_flags & FT_FACE_FLAG_MULTIPLE_MASTERS)) {
		return;
	}
	FT_MM_Var *master;
	FT_Get_MM_Var(face, &master);

	Vector<hb_variation_t> variations;
	Vector<FT_Fixed> coordinates;
	coordinates.resize(master->num_axis);
	FT_Get_Var_Design_Coordinates(face, coordinates.size(), coordinates.ptrw());

	for (FT_UInt i = 0; i < master->num_axis; i++) {
		const FT_Var_Axis &axis = master->axis[i];
		hb_variation_t variation;
		variation.tag = axis.tag;
		variation.value = (double)axis.def / 65536.0;
		coordinates.write[i] = axis.def;
		for (const Variant &key : { Variant(variation.tag), Variant(_tag_to_name(variation.tag)) }) {
			if (in_font_data->variation_coordinates.has(key)) {
				variation.value = in_font_data->variation_coordinates[key];
				coordinates.write[i] = CLAMP(variation.value * 65536.0, axis.minimum, axis.maximum);
			}
		}
		variations.push_back(variation);
	}

	FT_Set_Var_Design_Coordinates(face, coordinates.size(), coordinates.ptrw());
	hb_font_set_variations(in_cache->hb_handle, variations.is_empty() ? nullptr : &variations[0], variations.size());
	FT_Done_MM_Var(ft_library, master);
}

bool TextSystemAdvanced::_try_load_dynamic_size(FontAdvanced *in_font_data, FontForSizeAdvanced *in_cache, bool in_silent) const {
	if (!_try_open_face(in_font_data, in_cache, in_silent)) {
		return false;
	}
	_set_face_size(in_font_data, in_cache);
	_create_shaping_font(in_font_data, in_cache);
	if (!in_font_data->face_init) {
		_read_face_info(in_font_data, in_cache);
	}
	_fix_emoji_baseline(in_font_data);
	_apply_variations(in_font_data, in_cache);
	return true;
}
#endif

// A size asked for directly leaves the list its viewport scale would free it from.
void TextSystemAdvanced::_use_cached_size(FontForSizeAdvanced *in_cache, uint32_t in_oversampling) const {
#ifdef MODULE_FREETYPE_ENABLED
	if (in_cache->fsize != nullptr) {
		FT_Activate_Size(in_cache->fsize);
	}
#endif
	if (in_oversampling == 0 && in_cache->viewport_oversampling != 0) {
		OversamplingLevel *level = oversampling_levels.getptr(in_cache->viewport_oversampling);
		if (level) {
			level->fonts.erase(in_cache);
		}
	}
}

bool TextSystemAdvanced::_ensure_cache_for_size(FontAdvanced *in_font_data, const Vector2i &in_size_arg, FontForSizeAdvanced *&out_cache_for_size, bool in_silent, uint32_t in_oversampling) const {
	RETURN_VALUE_IF(in_size_arg.x <= 0, false);

	const HashMap<Vector2i, FontForSizeAdvanced *>::Iterator found = in_font_data->cache.find(in_size_arg);
	if (found) {
		out_cache_for_size = found->value;
		_use_cached_size(found->value, in_oversampling);
		return true;
	}

	FontForSizeAdvanced *cache = heap_new(FontForSizeAdvanced);
	cache->size = in_size_arg;
	if (in_font_data->data_ptr && (in_font_data->data_size > 0)) {
#ifdef MODULE_FREETYPE_ENABLED
		if (!_try_load_dynamic_size(in_font_data, cache, in_silent)) {
			heap_delete(cache);
			return false;
		}
#else
		heap_delete(cache);
		if (in_silent) {
			return false;
		}
		RETURN_VALUE_AFTER_ERROR_MSG(false, "FreeType: Can't load dynamic font, engine is compiled without FreeType support!");
#endif
	} else {
		cache->hb_handle = _bmp_font_create(cache, nullptr);
	}

	cache->owner = in_font_data;
	in_font_data->cache.insert(in_size_arg, cache);
	out_cache_for_size = cache;
	if (in_oversampling != 0) {
		OversamplingLevel *level = oversampling_levels.getptr(in_oversampling);
		if (level) {
			cache->viewport_oversampling = in_oversampling;
			level->fonts.insert(cache);
		}
	}
	return true;
}

void TextSystemAdvanced::_reference_oversampling_level(double in_oversampling) {
	uint32_t oversampling = CLAMP(in_oversampling, 0.1, 100.0) * 64;
	if (oversampling == 64) {
		return;
	}
	OversamplingLevel *ol = oversampling_levels.getptr(oversampling);
	if (ol) {
		ol->refcount++;
	} else {
		OversamplingLevel new_ol;
		oversampling_levels.insert(oversampling, new_ol);
	}
}

void TextSystemAdvanced::_unreference_oversampling_level(double in_oversampling) {
	uint32_t oversampling = CLAMP(in_oversampling, 0.1, 100.0) * 64;
	if (oversampling == 64) {
		return;
	}
	OversamplingLevel *ol = oversampling_levels.getptr(oversampling);
	if (ol) {
		ol->refcount--;
		if (ol->refcount == 0) {
			for (FontForSizeAdvanced *fd : ol->fonts) {
				fd->owner->cache.erase(fd->size);
				heap_delete(fd);
			}
			ol->fonts.clear();
			oversampling_levels.erase(oversampling);
		}
	}
}

_FORCE_INLINE_ bool TextSystemAdvanced::_font_validate(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	return _ensure_cache_for_size(fd, size, ffsd, true);
}

_FORCE_INLINE_ void TextSystemAdvanced::_font_clear_cache(FontAdvanced *in_font_data) {
	MutexLock ftlock(ft_mutex);

	for (const KeyValue<Vector2i, FontForSizeAdvanced *> &E : in_font_data->cache) {
		if (E.value->viewport_oversampling != 0) {
			OversamplingLevel *ol = oversampling_levels.getptr(E.value->viewport_oversampling);
			if (ol) {
				ol->fonts.erase(E.value);
			}
		}
		heap_delete(E.value);
	}
	in_font_data->cache.clear();
	in_font_data->face_init = false;
	in_font_data->supported_features.clear();
	in_font_data->supported_varaitions.clear();
	in_font_data->supported_scripts.clear();
}

bool TextSystemAdvanced::_font_is_color(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), false);
#ifdef MODULE_FREETYPE_ENABLED
	return fd->face && FT_HAS_COLOR(fd->face);
#else
	return false;
#endif
}

hb_font_t *TextSystemAdvanced::_font_get_hb_handle(const RID &in_font_rid, int64_t in_size_arg, bool &out_is_color) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, nullptr);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), nullptr);
#ifdef MODULE_FREETYPE_ENABLED
	out_is_color = fd->face && FT_HAS_COLOR(fd->face);
#else
	out_is_color = false;
#endif

	return ffsd->hb_handle;
}

RID TextSystemAdvanced::_create_font() {
	_THREAD_SAFE_METHOD_

	FontAdvanced *fd = heap_new(FontAdvanced);

	return font_owner.make_rid(fd);
}

RID TextSystemAdvanced::_create_font_linked_variation(const RID &in_font_rid) {
	_THREAD_SAFE_METHOD_

	RID rid = in_font_rid;
	FontAdvancedLinkedVariation *fdv = font_var_owner.get_or_null(rid);
	if (unlikely(fdv)) {
		rid = fdv->base_font;
	}
	RETURN_VALUE_IF(!font_owner.owns(rid), RID());

	FontAdvancedLinkedVariation *new_fdv = heap_new(FontAdvancedLinkedVariation);
	new_fdv->base_font = rid;

	return font_var_owner.make_rid(new_fdv);
}

void TextSystemAdvanced::_font_set_data(const RID &in_font_rid, const PackedByteArray &in_data_arg) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	_font_clear_cache(fd);
	fd->data = in_data_arg;
	fd->data_ptr = fd->data.ptr();
	fd->data_size = fd->data.size();
}

void TextSystemAdvanced::_font_set_data_ptr(const RID &in_font_rid, const uint8_t *in_data_ptr, int64_t in_data_size) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	_font_clear_cache(fd);
	fd->data.resize(0);
	fd->data_ptr = in_data_ptr;
	fd->data_size = in_data_size;
}

void TextSystemAdvanced::_font_set_face_index(const RID &in_font_rid, int64_t in_face_index) {
	RETURN_IF(in_face_index < 0);
	RETURN_IF(in_face_index >= 0x7FFF);

	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->face_index != in_face_index) {
		fd->face_index = in_face_index;
		_font_clear_cache(fd);
#ifdef MODULE_FREETYPE_ENABLED
		if (fd->face) {
			FT_Done_Face(fd->face);
			fd->face = nullptr;
		}
#endif
	}
}

int64_t TextSystemAdvanced::_font_get_face_index(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	MutexLock lock(fd->mutex);
	return fd->face_index;
}

int64_t TextSystemAdvanced::_font_get_face_count(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	MutexLock lock(fd->mutex);
#ifdef MODULE_FREETYPE_ENABLED
	if (fd->data_ptr && (fd->data_size > 0)) {
		MutexLock ftlock(ft_mutex);
		if (!_init_freetype(false)) {
			return 0;
		}
		FT_StreamRec stream;
		FT_Open_Args source;
		open_from_memory(fd->data_ptr, fd->data_size, stream, source);
		return probe_face_count(ft_library, source);
	}
#endif
	return 0;
}

void TextSystemAdvanced::_font_set_style(const RID &in_font_rid, BitField<FontStyle> in_style) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	fd->style_flags = in_style;
}

BitField<TextSystem::FontStyle> TextSystemAdvanced::_font_get_style(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0);
	return fd->style_flags;
}

void TextSystemAdvanced::_font_set_style_name(const RID &in_font_rid, const String &in_name_arg) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	fd->style_name = in_name_arg;
}

String TextSystemAdvanced::_font_get_style_name(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, String());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), String());
	return fd->style_name;
}

void TextSystemAdvanced::_font_set_weight(const RID &in_font_rid, int64_t in_weight) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	fd->weight = CLAMP(in_weight, 100, 999);
}

int64_t TextSystemAdvanced::_font_get_weight(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 400);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 400);
	return fd->weight;
}

void TextSystemAdvanced::_font_set_stretch(const RID &in_font_rid, int64_t in_stretch) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	fd->stretch = CLAMP(in_stretch, 50, 200);
}

int64_t TextSystemAdvanced::_font_get_stretch(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 100);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 100);
	return fd->stretch;
}

void TextSystemAdvanced::_font_set_name(const RID &in_font_rid, const String &in_name_arg) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	fd->font_name = in_name_arg;
}

String TextSystemAdvanced::_font_get_name(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, String());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), String());
	return fd->font_name;
}

#ifdef MODULE_FREETYPE_ENABLED
namespace {

struct OtNameKey {
	hb_ot_name_id_t id;
	const char *key;
};

const OtNameKey OT_NAME_KEYS[] = {
	{ HB_OT_NAME_ID_COPYRIGHT, "copyright" },
	{ HB_OT_NAME_ID_FONT_FAMILY, "family_name" },
	{ HB_OT_NAME_ID_FONT_SUBFAMILY, "subfamily_name" },
	{ HB_OT_NAME_ID_UNIQUE_ID, "unique_identifier" },
	{ HB_OT_NAME_ID_FULL_NAME, "full_name" },
	{ HB_OT_NAME_ID_VERSION_STRING, "version" },
	{ HB_OT_NAME_ID_POSTSCRIPT_NAME, "postscript_name" },
	{ HB_OT_NAME_ID_TRADEMARK, "trademark" },
	{ HB_OT_NAME_ID_MANUFACTURER, "manufacturer" },
	{ HB_OT_NAME_ID_DESIGNER, "designer" },
	{ HB_OT_NAME_ID_DESCRIPTION, "description" },
	{ HB_OT_NAME_ID_VENDOR_URL, "vendor_url" },
	{ HB_OT_NAME_ID_DESIGNER_URL, "designer_url" },
	{ HB_OT_NAME_ID_LICENSE, "license" },
	{ HB_OT_NAME_ID_LICENSE_URL, "license_url" },
	{ HB_OT_NAME_ID_TYPOGRAPHIC_FAMILY, "typographic_family_name" },
	{ HB_OT_NAME_ID_TYPOGRAPHIC_SUBFAMILY, "typographic_subfamily_name" },
	{ HB_OT_NAME_ID_MAC_FULL_NAME, "full_name_macos" },
	{ HB_OT_NAME_ID_SAMPLE_TEXT, "sample_text" },
	{ HB_OT_NAME_ID_CID_FINDFONT_NAME, "cid_findfont_name" },
	{ HB_OT_NAME_ID_WWS_FAMILY, "weight_width_slope_family_name" },
	{ HB_OT_NAME_ID_WWS_SUBFAMILY, "weight_width_slope_subfamily_name" },
	{ HB_OT_NAME_ID_LIGHT_BACKGROUND, "light_background_palette" },
	{ HB_OT_NAME_ID_DARK_BACKGROUND, "dark_background_palette" },
	{ HB_OT_NAME_ID_VARIATIONS_PS_PREFIX, "postscript_name_prefix" },
};

String get_ot_name_key(hb_ot_name_id_t in_id) {
	for (const OtNameKey &entry : OT_NAME_KEYS) {
		if (entry.id == in_id) {
			return entry.key;
		}
	}
	return vformat("unknown_%d", in_id);
}

} // namespace
#endif

Dictionary TextSystemAdvanced::_font_get_ot_name_strings(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Dictionary());

	Dictionary out;
#ifdef MODULE_FREETYPE_ENABLED
	MutexLock lock(fd->mutex);
	FontForSizeAdvanced *cache = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, _get_size(fd, 16), cache), Dictionary());
	hb_face_t *face = hb_font_get_face(cache->hb_handle);

	unsigned int count = 0;
	const hb_ot_name_entry_t *names = hb_ot_name_list_names(face, &count);
	HashMap<String, Dictionary> names_by_language;
	for (unsigned int i = 0; i < count; i++) {
		const String text = read_ot_name(face, names[i].name_id, names[i].language);
		if (!text.is_empty()) {
			names_by_language[String(hb_language_to_string(names[i].language))][get_ot_name_key(names[i].name_id)] = text;
		}
	}
	for (const KeyValue<String, Dictionary> &entry : names_by_language) {
		out[entry.key] = entry.value;
	}
#endif
	return out;
}

void TextSystemAdvanced::_font_set_antialiasing(const RID &in_font_rid, TextSystem::FontAntialiasing in_antialiasing) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->antialiasing != in_antialiasing) {
		_font_clear_cache(fd);
		fd->antialiasing = in_antialiasing;
	}
}

TextSystem::FontAntialiasing TextSystemAdvanced::_font_get_antialiasing(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, TextSystem::FONT_ANTIALIASING_NONE);

	MutexLock lock(fd->mutex);
	return fd->antialiasing;
}

void TextSystemAdvanced::_font_set_disable_embedded_bitmaps(const RID &in_font_rid, bool in_disable_embedded_bitmaps) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->disable_embedded_bitmaps != in_disable_embedded_bitmaps) {
		_font_clear_cache(fd);
		fd->disable_embedded_bitmaps = in_disable_embedded_bitmaps;
	}
}

bool TextSystemAdvanced::_font_get_disable_embedded_bitmaps(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->disable_embedded_bitmaps;
}

void TextSystemAdvanced::_font_set_generate_mipmaps(const RID &in_font_rid, bool in_generate_mipmaps) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->mipmaps != in_generate_mipmaps) {
		for (KeyValue<Vector2i, FontForSizeAdvanced *> &E : fd->cache) {
			for (int i = 0; i < E.value->textures.size(); i++) {
				E.value->textures.write[i].dirty = true;
				E.value->textures.write[i].texture = Ref<ImageTexture>();
			}
		}
		fd->mipmaps = in_generate_mipmaps;
	}
}

bool TextSystemAdvanced::_font_get_generate_mipmaps(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->mipmaps;
}

void TextSystemAdvanced::_font_set_multichannel_signed_distance_field(const RID &in_font_rid, bool in_msdf) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->msdf != in_msdf) {
		_font_clear_cache(fd);
		fd->msdf = in_msdf;
	}
}

bool TextSystemAdvanced::_font_is_multichannel_signed_distance_field(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->msdf;
}

void TextSystemAdvanced::_font_set_msdf_pixel_range(const RID &in_font_rid, int64_t in_msdf_pixel_range) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->msdf_range != in_msdf_pixel_range) {
		_font_clear_cache(fd);
		fd->msdf_range = in_msdf_pixel_range;
	}
}

int64_t TextSystemAdvanced::_font_get_msdf_pixel_range(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->msdf_range;
}

void TextSystemAdvanced::_font_set_msdf_size(const RID &in_font_rid, int64_t in_msdf_size) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->msdf_source_size != in_msdf_size) {
		_font_clear_cache(fd);
		fd->msdf_source_size = in_msdf_size;
	}
}

int64_t TextSystemAdvanced::_font_get_msdf_size(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	MutexLock lock(fd->mutex);
	return fd->msdf_source_size;
}

void TextSystemAdvanced::_font_set_fixed_size(const RID &in_font_rid, int64_t in_fixed_size) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->fixed_size = in_fixed_size;
}

int64_t TextSystemAdvanced::_font_get_fixed_size(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	MutexLock lock(fd->mutex);
	return fd->fixed_size;
}

void TextSystemAdvanced::_font_set_fixed_size_scale_mode(const RID &in_font_rid, TextSystem::FixedSizeScaleMode in_fixed_size_scale_mode) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->fixed_size_scale_mode = in_fixed_size_scale_mode;
}

TextSystem::FixedSizeScaleMode TextSystemAdvanced::_font_get_fixed_size_scale_mode(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, FIXED_SIZE_SCALE_DISABLE);

	MutexLock lock(fd->mutex);
	return fd->fixed_size_scale_mode;
}

void TextSystemAdvanced::_font_set_allow_system_fallback(const RID &in_font_rid, bool in_allow_system_fallback) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->allow_system_fallback = in_allow_system_fallback;
}

bool TextSystemAdvanced::_font_is_allow_system_fallback(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->allow_system_fallback;
}

void TextSystemAdvanced::_font_set_force_autohinter(const RID &in_font_rid, bool in_force_autohinter) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->force_autohinter != in_force_autohinter) {
		_font_clear_cache(fd);
		fd->force_autohinter = in_force_autohinter;
	}
}

bool TextSystemAdvanced::_font_is_force_autohinter(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->force_autohinter;
}

void TextSystemAdvanced::_font_set_modulate_color_glyphs(const RID &in_font_rid, bool in_modulate) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->modulate_color_glyphs != in_modulate) {
		fd->modulate_color_glyphs = in_modulate;
	}
}

bool TextSystemAdvanced::_font_is_modulate_color_glyphs(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->modulate_color_glyphs;
}

int64_t TextSystemAdvanced::_font_get_palette_count(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

#if HB_VERSION_ATLEAST(13, 0, 0)
	return fd->palette_names.size();
#else
	return 0;
#endif
}

String TextSystemAdvanced::_font_get_palette_name(const RID &in_font_rid, int64_t in_index) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, String());

#if HB_VERSION_ATLEAST(13, 0, 0)
	RETURN_VALUE_IF_BAD_INDEX(in_index, fd->palette_names.size(), String());
	return fd->palette_names[in_index];
#else
	return String();
#endif
}

Vector<Color> TextSystemAdvanced::_font_get_palette_colors(const RID &in_font_rid, int64_t in_index) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Vector<Color>());

#if HB_VERSION_ATLEAST(13, 0, 0)
	RETURN_VALUE_IF_BAD_INDEX(in_index, fd->palette_names.size(), Vector<Color>());
	return fd->palette_colors[in_index];
#else
	return Vector<Color>();
#endif
}

void TextSystemAdvanced::_font_set_palette_custom_colors(const RID &in_font_rid, const Vector<Color> &in_colors) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

#if HB_VERSION_ATLEAST(13, 0, 0)
	if (fd->palette_custom_colors != in_colors) {
		fd->palette_custom_colors = in_colors;
		fd->palette_custom_colors_hb.resize_uninitialized(in_colors.size());
		for (int col = 0; col < fd->palette_custom_colors.size(); col++) {
			const Color &c = fd->palette_custom_colors[col];
			fd->palette_custom_colors_hb.write[col] = HB_COLOR(c.get_b8(), c.get_g8(), c.get_r8(), c.get_a8());
		}
		_font_clear_cache(fd);
	}
#endif
}

Vector<Color> TextSystemAdvanced::_font_get_palette_custom_colors(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Vector<Color>());

#if HB_VERSION_ATLEAST(13, 0, 0)
	return fd->palette_custom_colors;
#else
	return Vector<Color>();
#endif
}

int64_t TextSystemAdvanced::_font_get_used_palette(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);
#if HB_VERSION_ATLEAST(13, 0, 0)
	return fd->palette_index;
#else
	return 0;
#endif
}

void TextSystemAdvanced::_font_set_used_palette(const RID &in_font_rid, int64_t in_index) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);
#if HB_VERSION_ATLEAST(13, 0, 0)
	if (fd->palette_index != in_index) {
		fd->palette_index = in_index;
		_font_clear_cache(fd);
	}
#endif
}

void TextSystemAdvanced::_font_set_hinting(const RID &in_font_rid, TextSystem::Hinting in_hinting) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->hinting != in_hinting) {
		_font_clear_cache(fd);
		fd->hinting = in_hinting;
	}
}

TextSystem::Hinting TextSystemAdvanced::_font_get_hinting(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, HINTING_NONE);

	MutexLock lock(fd->mutex);
	return fd->hinting;
}

void TextSystemAdvanced::_font_set_subpixel_positioning(const RID &in_font_rid, TextSystem::SubpixelPositioning in_subpixel) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->subpixel_positioning = in_subpixel;
}

TextSystem::SubpixelPositioning TextSystemAdvanced::_font_get_subpixel_positioning(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, SUBPIXEL_POSITIONING_DISABLED);

	MutexLock lock(fd->mutex);
	return fd->subpixel_positioning;
}

void TextSystemAdvanced::_font_set_keep_rounding_remainders(const RID &in_font_rid, bool in_keep_rounding_remainders) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->keep_rounding_remainders = in_keep_rounding_remainders;
}

bool TextSystemAdvanced::_font_get_keep_rounding_remainders(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->keep_rounding_remainders;
}

void TextSystemAdvanced::_font_set_embolden(const RID &in_font_rid, double in_strength) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->embolden != in_strength) {
		_font_clear_cache(fd);
		fd->embolden = in_strength;
	}
}

double TextSystemAdvanced::_font_get_embolden(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0.0);

	MutexLock lock(fd->mutex);
	return fd->embolden;
}

void TextSystemAdvanced::_font_set_spacing(const RID &in_font_rid, SpacingType in_spacing, int64_t in_value) {
	RETURN_IF_BAD_INDEX((int)in_spacing, 4);
	FontAdvancedLinkedVariation *fdv = font_var_owner.get_or_null(in_font_rid);
	if (fdv) {
		if (fdv->extra_spacing[in_spacing] != in_value) {
			fdv->extra_spacing[in_spacing] = in_value;
		}
	} else {
		FontAdvanced *fd = font_owner.get_or_null(in_font_rid);
		RETURN_IF_NULL(fd);

		MutexLock lock(fd->mutex);
		if (fd->extra_spacing[in_spacing] != in_value) {
			fd->extra_spacing[in_spacing] = in_value;
		}
	}
}

int64_t TextSystemAdvanced::_font_get_spacing(const RID &in_font_rid, SpacingType in_spacing) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_spacing, 4, 0);
	FontAdvancedLinkedVariation *fdv = font_var_owner.get_or_null(in_font_rid);
	if (fdv) {
		return fdv->extra_spacing[in_spacing];
	} else {
		FontAdvanced *fd = font_owner.get_or_null(in_font_rid);
		RETURN_VALUE_IF_NULL(fd, 0);

		MutexLock lock(fd->mutex);
		return fd->extra_spacing[in_spacing];
	}
}

void TextSystemAdvanced::_font_set_baseline_offset(const RID &in_font_rid, double in_baseline_offset) {
	FontAdvancedLinkedVariation *fdv = font_var_owner.get_or_null(in_font_rid);
	if (fdv) {
		if (fdv->baseline_offset != in_baseline_offset) {
			fdv->baseline_offset = in_baseline_offset;
		}
	} else {
		FontAdvanced *fd = font_owner.get_or_null(in_font_rid);
		RETURN_IF_NULL(fd);

		MutexLock lock(fd->mutex);
		if (fd->baseline_offset != in_baseline_offset) {
			_font_clear_cache(fd);
			fd->baseline_offset = in_baseline_offset;
		}
	}
}

double TextSystemAdvanced::_font_get_baseline_offset(const RID &in_font_rid) const {
	FontAdvancedLinkedVariation *fdv = font_var_owner.get_or_null(in_font_rid);
	if (fdv) {
		return fdv->baseline_offset;
	} else {
		FontAdvanced *fd = font_owner.get_or_null(in_font_rid);
		RETURN_VALUE_IF_NULL(fd, 0.0);

		MutexLock lock(fd->mutex);
		return fd->baseline_offset;
	}
}

void TextSystemAdvanced::_font_set_transform(const RID &in_font_rid, const Transform2D &in_transform) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->transform != in_transform) {
		_font_clear_cache(fd);
		fd->transform = in_transform;
	}
}

Transform2D TextSystemAdvanced::_font_get_transform(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Transform2D());

	MutexLock lock(fd->mutex);
	return fd->transform;
}

void TextSystemAdvanced::_font_set_variation_coordinates(const RID &in_font_rid, const Dictionary &in_variation_coordinates) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (!fd->variation_coordinates.recursive_equal(in_variation_coordinates, 1)) {
		_font_clear_cache(fd);
		fd->variation_coordinates = in_variation_coordinates.duplicate();
	}
}

double TextSystemAdvanced::_font_get_oversampling(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, -1.0);

	MutexLock lock(fd->mutex);
	return fd->oversampling_override;
}

void TextSystemAdvanced::_font_set_oversampling(const RID &in_font_rid, double in_oversampling) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	if (fd->oversampling_override != in_oversampling) {
		_font_clear_cache(fd);
		fd->oversampling_override = in_oversampling;
	}
}

Dictionary TextSystemAdvanced::_font_get_variation_coordinates(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Dictionary());

	MutexLock lock(fd->mutex);
	return fd->variation_coordinates;
}

TypedArray<Vector2i> TextSystemAdvanced::_font_get_size_cache_list(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, TypedArray<Vector2i>());

	MutexLock lock(fd->mutex);
	TypedArray<Vector2i> ret;
	for (const KeyValue<Vector2i, FontForSizeAdvanced *> &E : fd->cache) {
		if ((E.key.x % 64 == 0) && (E.value->viewport_oversampling == 0)) {
			ret.push_back(Vector2i(E.key.x / 64, E.key.y));
		}
	}
	return ret;
}

TypedArray<Dictionary> TextSystemAdvanced::_font_get_size_cache_info(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, TypedArray<Dictionary>());

	MutexLock lock(fd->mutex);
	TypedArray<Dictionary> ret;
	for (const KeyValue<Vector2i, FontForSizeAdvanced *> &E : fd->cache) {
		Dictionary size_info;
		size_info["size_px"] = Vector2i(E.key.x / 64, E.key.y);
		if (E.value->viewport_oversampling) {
			size_info["viewport_oversampling"] = double(E.value->viewport_oversampling) / 64.0;
		}
		size_info["glyphs"] = E.value->glyph_map.size();
		size_info["textures"] = E.value->textures.size();
		uint64_t sz = 0;
		for (const GlyphAtlasPage &tx : E.value->textures) {
			sz += tx.image->get_data_size() * 2;
		}
		size_info["textures_size"] = sz;
		ret.push_back(size_info);
	}

	return ret;
}

void TextSystemAdvanced::_font_clear_size_cache(const RID &in_font_rid) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	MutexLock ftlock(ft_mutex);
	for (const KeyValue<Vector2i, FontForSizeAdvanced *> &E : fd->cache) {
		if (E.value->viewport_oversampling != 0) {
			OversamplingLevel *ol = oversampling_levels.getptr(E.value->viewport_oversampling);
			if (ol) {
				ol->fonts.erase(E.value);
			}
		}
		heap_delete(E.value);
	}
	fd->cache.clear();
}

void TextSystemAdvanced::_font_remove_size_cache(const RID &in_font_rid, const Vector2i &in_size_arg) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	MutexLock ftlock(ft_mutex);
	Vector2i size = Vector2i(in_size_arg.x * 64, in_size_arg.y);
	if (fd->cache.has(size)) {
		if (fd->cache[size]->viewport_oversampling != 0) {
			OversamplingLevel *ol = oversampling_levels.getptr(fd->cache[size]->viewport_oversampling);
			if (ol) {
				ol->fonts.erase(fd->cache[size]);
			}
		}
		heap_delete(fd->cache[size]);
		fd->cache.erase(size);
	}
}

void TextSystemAdvanced::_font_set_ascent(const RID &in_font_rid, int64_t in_size_arg, double in_ascent) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->ascent = in_ascent;
}

double TextSystemAdvanced::_font_get_ascent(const RID &in_font_rid, int64_t in_size_arg) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0.0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0.0);

	if (fd->msdf) {
		return ffsd->ascent * (double)in_size_arg / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return ffsd->ascent * (double)in_size_arg / (double)fd->fixed_size;
		} else {
			return ffsd->ascent * Math::round((double)in_size_arg / (double)fd->fixed_size);
		}
	} else {
		return ffsd->ascent;
	}
}

void TextSystemAdvanced::_font_set_descent(const RID &in_font_rid, int64_t in_size_arg, double in_descent) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->descent = in_descent;
}

double TextSystemAdvanced::_font_get_descent(const RID &in_font_rid, int64_t in_size_arg) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0.0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0.0);

	if (fd->msdf) {
		return ffsd->descent * (double)in_size_arg / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return ffsd->descent * (double)in_size_arg / (double)fd->fixed_size;
		} else {
			return ffsd->descent * Math::round((double)in_size_arg / (double)fd->fixed_size);
		}
	} else {
		return ffsd->descent;
	}
}

void TextSystemAdvanced::_font_set_underline_position(const RID &in_font_rid, int64_t in_size_arg, double in_underline_position) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->underline_position = in_underline_position;
}

double TextSystemAdvanced::_font_get_underline_position(const RID &in_font_rid, int64_t in_size_arg) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0.0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0.0);

	if (fd->msdf) {
		return ffsd->underline_position * (double)in_size_arg / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return ffsd->underline_position * (double)in_size_arg / (double)fd->fixed_size;
		} else {
			return ffsd->underline_position * Math::round((double)in_size_arg / (double)fd->fixed_size);
		}
	} else {
		return ffsd->underline_position;
	}
}

void TextSystemAdvanced::_font_set_underline_thickness(const RID &in_font_rid, int64_t in_size_arg, double in_underline_thickness) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->underline_thickness = in_underline_thickness;
}

double TextSystemAdvanced::_font_get_underline_thickness(const RID &in_font_rid, int64_t in_size_arg) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0.0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0.0);

	if (fd->msdf) {
		return ffsd->underline_thickness * (double)in_size_arg / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return ffsd->underline_thickness * (double)in_size_arg / (double)fd->fixed_size;
		} else {
			return ffsd->underline_thickness * Math::round((double)in_size_arg / (double)fd->fixed_size);
		}
	} else {
		return ffsd->underline_thickness;
	}
}

void TextSystemAdvanced::_font_set_scale(const RID &in_font_rid, int64_t in_size_arg, double in_scale) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

#ifdef MODULE_FREETYPE_ENABLED
	if (fd->face) {
		return; // Do not override scale for dynamic fonts, it's calculated automatically.
	}
#endif
	ffsd->scale = in_scale;
}

double TextSystemAdvanced::_font_get_scale(const RID &in_font_rid, int64_t in_size_arg) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0.0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0.0);

	if (fd->msdf) {
		return ffsd->scale * (double)in_size_arg / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return ffsd->scale * (double)in_size_arg / (double)fd->fixed_size;
		} else {
			return ffsd->scale * Math::round((double)in_size_arg / (double)fd->fixed_size);
		}
	} else {
		return ffsd->scale;
	}
}

int64_t TextSystemAdvanced::_font_get_texture_count(const RID &in_font_rid, const Vector2i &in_size_arg) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0);

	return ffsd->textures.size();
}

void TextSystemAdvanced::_font_clear_textures(const RID &in_font_rid, const Vector2i &in_size_arg) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);
	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->textures.clear();
}

void TextSystemAdvanced::_font_remove_texture(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	RETURN_IF_BAD_INDEX(in_texture_index, ffsd->textures.size());

	ffsd->textures.remove_at(in_texture_index);
}

void TextSystemAdvanced::_font_set_texture_image(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index, const Ref<Image> &in_image_arg) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);
	RETURN_IF(in_image_arg.is_null());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	RETURN_IF(in_texture_index < 0);
	if (in_texture_index >= ffsd->textures.size()) {
		ffsd->textures.resize(in_texture_index + 1);
	}

	ffsd->textures.write[in_texture_index].adopt_image(in_image_arg, fd->mipmaps);
}

Ref<Image> TextSystemAdvanced::_font_get_texture_image(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Ref<Image>());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Ref<Image>());
	RETURN_VALUE_IF_BAD_INDEX(in_texture_index, ffsd->textures.size(), Ref<Image>());

	const GlyphAtlasPage &tex = ffsd->textures[in_texture_index];
	return tex.image;
}

void TextSystemAdvanced::_font_set_texture_offsets(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index, const PackedInt32Array &in_offsets) {
	RETURN_IF(in_offsets.size() % 4 != 0);
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	RETURN_IF(in_texture_index < 0);
	if (in_texture_index >= ffsd->textures.size()) {
		ffsd->textures.resize(in_texture_index + 1);
	}

	ffsd->textures.write[in_texture_index].set_shelf_offsets(in_offsets);
}

PackedInt32Array TextSystemAdvanced::_font_get_texture_offsets(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_texture_index) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, PackedInt32Array());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), PackedInt32Array());
	RETURN_VALUE_IF_BAD_INDEX(in_texture_index, ffsd->textures.size(), PackedInt32Array());

	return ffsd->textures[in_texture_index].get_shelf_offsets();
}

PackedInt32Array TextSystemAdvanced::_font_get_glyph_list(const RID &in_font_rid, const Vector2i &in_size_arg) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, PackedInt32Array());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), PackedInt32Array());

	PackedInt32Array ret;
	const HashMap<int32_t, FontGlyph> &gl = ffsd->glyph_map;
	for (const KeyValue<int32_t, FontGlyph> &E : gl) {
		ret.push_back(E.key);
	}
	return ret;
}

void TextSystemAdvanced::_font_clear_glyphs(const RID &in_font_rid, const Vector2i &in_size_arg) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	ffsd->glyph_map.clear();
}

void TextSystemAdvanced::_font_remove_glyph(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	ffsd->glyph_map.erase(in_glyph);
}

double TextSystemAdvanced::_get_extra_advance(RID in_font_rid, int in_font_size) const {
	const FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0.0);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_font_size);

	if (fd->embolden != 0.0) {
		return fd->embolden * double(size.x) / 4096.0;
	} else {
		return 0.0;
	}
}

Vector2 TextSystemAdvanced::_font_get_glyph_advance(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Vector2());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Vector2());

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return Vector2(); // Invalid or non graphicl glyph, do not display errors.
	}

	Vector2 ea;
	if (fd->embolden != 0.0) {
		ea.x = fd->embolden * double(size.x) / 4096.0;
	}

	double scale = _font_get_scale(in_font_rid, in_size_arg);
	if (fd->msdf) {
		return (fgl.advance + ea) * (double)in_size_arg / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return (fgl.advance + ea) * (double)in_size_arg / (double)fd->fixed_size;
		} else {
			return (fgl.advance + ea) * Math::round((double)in_size_arg / (double)fd->fixed_size);
		}
	} else if ((scale == 1.0) && ((fd->subpixel_positioning == SUBPIXEL_POSITIONING_DISABLED) || (fd->subpixel_positioning == SUBPIXEL_POSITIONING_AUTO && size.x > SUBPIXEL_POSITIONING_ONE_HALF_MAX_SIZE * 64))) {
		return (fgl.advance + ea).round();
	} else {
		return fgl.advance + ea;
	}
}

void TextSystemAdvanced::_font_set_glyph_advance(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph, const Vector2 &in_advance) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	FontGlyph &fgl = ffsd->glyph_map[in_glyph];

	fgl.advance = in_advance;
	fgl.found = true;
}

Vector2 TextSystemAdvanced::_font_get_glyph_offset(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Vector2());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Vector2());

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return Vector2(); // Invalid or non graphicl glyph, do not display errors.
	}

	if (fd->msdf) {
		return fgl.rect.position * (double)in_size_arg.x / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg.x * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return fgl.rect.position * (double)in_size_arg.x / (double)fd->fixed_size;
		} else {
			return fgl.rect.position * Math::round((double)in_size_arg.x / (double)fd->fixed_size);
		}
	} else {
		return fgl.rect.position;
	}
}

void TextSystemAdvanced::_font_set_glyph_offset(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Vector2 &in_offset_arg) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	FontGlyph &fgl = ffsd->glyph_map[in_glyph];

	fgl.rect.position = in_offset_arg;
	fgl.found = true;
}

Vector2 TextSystemAdvanced::_font_get_glyph_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Vector2());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Vector2());

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return Vector2(); // Invalid or non graphicl glyph, do not display errors.
	}

	if (fd->msdf) {
		return fgl.rect.size * (double)in_size_arg.x / (double)fd->msdf_source_size;
	} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg.x * 64) {
		if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
			return fgl.rect.size * (double)in_size_arg.x / (double)fd->fixed_size;
		} else {
			return fgl.rect.size * Math::round((double)in_size_arg.x / (double)fd->fixed_size);
		}
	} else {
		return fgl.rect.size;
	}
}

void TextSystemAdvanced::_font_set_glyph_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Vector2 &in_gl_size) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	FontGlyph &fgl = ffsd->glyph_map[in_glyph];

	fgl.rect.size = in_gl_size;
	fgl.found = true;
}

Rect2 TextSystemAdvanced::_font_get_glyph_uv_rect(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Rect2());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Rect2());

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return Rect2(); // Invalid or non graphicl glyph, do not display errors.
	}

	return fgl.uv_rect;
}

void TextSystemAdvanced::_font_set_glyph_uv_rect(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, const Rect2 &in_uv_rect) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	FontGlyph &fgl = ffsd->glyph_map[in_glyph];

	fgl.uv_rect = in_uv_rect;
	fgl.found = true;
}

int64_t TextSystemAdvanced::_font_get_glyph_texture_idx(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, -1);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), -1);

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return -1; // Invalid or non graphicl glyph, do not display errors.
	}

	return fgl.texture_idx;
}

void TextSystemAdvanced::_font_set_glyph_texture_idx(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph, int64_t in_texture_idx) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));

	FontGlyph &fgl = ffsd->glyph_map[in_glyph];

	fgl.texture_idx = in_texture_idx;
	fgl.found = true;
}

RID TextSystemAdvanced::_font_get_glyph_texture_rid(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, RID());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), RID());

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return RID(); // Invalid or non graphicl glyph, do not display errors.
	}

	RETURN_VALUE_IF(fgl.texture_idx < -1 || fgl.texture_idx >= ffsd->textures.size(), RID());

	if (fgl.texture_idx != -1) {
		ffsd->textures.write[fgl.texture_idx].upload_if_dirty(fd->mipmaps, fgl.fix_edge);
		return ffsd->textures[fgl.texture_idx].texture->get_rid();
	}

	return RID();
}

Size2 TextSystemAdvanced::_font_get_glyph_texture_size(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_glyph) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Size2());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size_outline(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Size2());

	int mod = 0;
	if (fd->antialiasing == FONT_ANTIALIASING_LCD) {
		TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			mod = (layout << 24);
		}
	}

	FontGlyph fgl;
	if (!_ensure_glyph(fd, size, in_glyph | mod, fgl)) {
		return Size2(); // Invalid or non graphicl glyph, do not display errors.
	}

	RETURN_VALUE_IF(fgl.texture_idx < -1 || fgl.texture_idx >= ffsd->textures.size(), Size2());

	if (fgl.texture_idx != -1) {
		ffsd->textures.write[fgl.texture_idx].upload_if_dirty(fd->mipmaps, fgl.fix_edge);
		return ffsd->textures[fgl.texture_idx].texture->get_size();
	}

	return Size2();
}

#ifdef MODULE_FREETYPE_ENABLED
// Turns 26.6 face units into pixels at the requested size.
double TextSystemAdvanced::_contour_scale(const FontForSizeAdvanced *in_cache, int64_t in_size) const {
	const FontAdvanced *font_data = in_cache->owner;
	double scale = (1.0 / 64.0) * in_cache->scale;
	if (font_data->msdf) {
		return scale * (double)in_size / (double)font_data->msdf_source_size;
	}
	if (font_data->fixed_size <= 0 || font_data->fixed_size_scale_mode == FIXED_SIZE_SCALE_DISABLE || in_cache->size.x == in_size * 64) {
		return scale;
	}
	if (font_data->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
		return scale * (double)in_size / (double)font_data->fixed_size;
	}
	return scale * Math::round((double)in_size / (double)font_data->fixed_size);
}

static Dictionary outline_to_dictionary(FT_Outline &in_outline, double in_scale) {
	PackedVector3Array points;
	PackedInt32Array contours;
	for (short i = 0; i < in_outline.n_points; i++) {
		points.push_back(Vector3(in_outline.points[i].x * in_scale, -in_outline.points[i].y * in_scale, FT_CURVE_TAG(in_outline.tags[i])));
	}
	for (short i = 0; i < in_outline.n_contours; i++) {
		contours.push_back(in_outline.contours[i]);
	}
	Dictionary out;
	out["points"] = points;
	out["contours"] = contours;
	out["orientation"] = FT_Outline_Get_Orientation(&in_outline) == FT_ORIENTATION_FILL_RIGHT;
	return out;
}
#endif

Dictionary TextSystemAdvanced::_font_get_glyph_contours(const RID &in_font_rid, int64_t in_size_arg, int64_t in_index) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Dictionary());

	MutexLock lock(fd->mutex);
	const Vector2i size = _get_size(fd, in_size_arg);
	FontForSizeAdvanced *cache = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, cache), Dictionary());

#ifdef MODULE_FREETYPE_ENABLED
	const FT_Int32 flags = FT_LOAD_NO_BITMAP | (fd->force_autohinter ? FT_LOAD_FORCE_AUTOHINT : 0);
	const int error = FT_Load_Glyph(fd->face, in_index & 0xffffff, flags);
	RETURN_VALUE_IF(error, Dictionary());
	_apply_synthetic_style(fd, size.x, &fd->face->glyph->outline);
	return outline_to_dictionary(fd->face->glyph->outline, _contour_scale(cache, in_size_arg));
#else
	return Dictionary();
#endif
}

TypedArray<Vector2i> TextSystemAdvanced::_font_get_kerning_list(const RID &in_font_rid, int64_t in_size_arg) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, TypedArray<Vector2i>());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), TypedArray<Vector2i>());

	TypedArray<Vector2i> ret;
	for (const KeyValue<Vector2i, Vector2> &E : fd->cache[size]->kerning_map) {
		ret.push_back(E.key);
	}
	return ret;
}

void TextSystemAdvanced::_font_clear_kerning_map(const RID &in_font_rid, int64_t in_size_arg) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->kerning_map.clear();
}

void TextSystemAdvanced::_font_remove_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->kerning_map.erase(in_glyph_pair);
}

void TextSystemAdvanced::_font_set_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair, const Vector2 &in_kerning) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	ffsd->kerning_map[in_glyph_pair] = in_kerning;
}

Vector2 TextSystemAdvanced::_font_get_kerning(const RID &in_font_rid, int64_t in_size_arg, const Vector2i &in_glyph_pair) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Vector2());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);

	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Vector2());

	const HashMap<Vector2i, Vector2> &kern = ffsd->kerning_map;

	if (kern.has(in_glyph_pair)) {
		if (fd->msdf) {
			return kern[in_glyph_pair] * (double)in_size_arg / (double)fd->msdf_source_size;
		} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
			if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
				return kern[in_glyph_pair] * (double)in_size_arg / (double)fd->fixed_size;
			} else {
				return kern[in_glyph_pair] * Math::round((double)in_size_arg / (double)fd->fixed_size);
			}
		} else {
			return kern[in_glyph_pair];
		}
	} else {
#ifdef MODULE_FREETYPE_ENABLED
		if (fd->face) {
			FT_Vector delta;
			FT_Get_Kerning(fd->face, in_glyph_pair.x, in_glyph_pair.y, FT_KERNING_DEFAULT, &delta);
			if (fd->msdf) {
				return Vector2(delta.x, delta.y) * (double)in_size_arg / (double)fd->msdf_source_size;
			} else if (fd->fixed_size > 0 && fd->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE && size.x != in_size_arg * 64) {
				if (fd->fixed_size_scale_mode == FIXED_SIZE_SCALE_ENABLED) {
					return Vector2(delta.x, delta.y) * (double)in_size_arg / (double)fd->fixed_size;
				} else {
					return Vector2(delta.x, delta.y) * Math::round((double)in_size_arg / (double)fd->fixed_size);
				}
			} else {
				return Vector2(delta.x, delta.y);
			}
		}
#endif
	}
	return Vector2();
}

int64_t TextSystemAdvanced::_font_get_glyph_index(const RID &in_font_rid, int64_t in_size_arg, int64_t in_char, int64_t in_variation_selector) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);
	RETURN_VALUE_IF_MSG((in_char >= 0xd800 && in_char <= 0xdfff) || (in_char > 0x10ffff), 0, "Unicode parsing error: Invalid unicode codepoint " + String::num_int64(in_char, 16) + ".");
	RETURN_VALUE_IF_MSG((in_variation_selector >= 0xd800 && in_variation_selector <= 0xdfff) || (in_variation_selector > 0x10ffff), 0, "Unicode parsing error: Invalid unicode codepoint " + String::num_int64(in_variation_selector, 16) + ".");

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, in_size_arg);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), 0);

#ifdef MODULE_FREETYPE_ENABLED
	if (fd->face) {
		if (in_variation_selector) {
			return FT_Face_GetCharVariantIndex(fd->face, in_char, in_variation_selector);
		} else {
			return FT_Get_Char_Index(fd->face, in_char);
		}
	} else {
		return (int64_t)in_char;
	}
#else
	return (int64_t)in_char;
#endif
}

#ifdef MODULE_FREETYPE_ENABLED
// Visits each character the face maps, with its glyph.
template <typename T_visit>
static void visit_face_chars(FT_Face in_face, T_visit in_visit) {
	FT_UInt glyph = 0;
	for (FT_ULong code = FT_Get_First_Char(in_face, &glyph); glyph != 0; code = FT_Get_Next_Char(in_face, code, &glyph)) {
		in_visit(code, glyph);
	}
}
#endif

int64_t TextSystemAdvanced::_font_get_char_from_glyph_index(const RID &in_font_rid, int64_t in_size_arg, int64_t in_glyph_index) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, 0);

	MutexLock lock(fd->mutex);
	const Vector2i size = _get_size(fd, in_size_arg);
	FontForSizeAdvanced *cache = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, cache), 0);

#ifdef MODULE_FREETYPE_ENABLED
	if (cache->inv_glyph_map.is_empty()) {
		visit_face_chars(fd->face, [&](FT_ULong in_code, FT_UInt in_glyph) {
			if (in_code != 0) {
				cache->inv_glyph_map[in_glyph] = in_code;
			}
		});
	}
	return cache->inv_glyph_map.has(in_glyph_index) ? cache->inv_glyph_map[in_glyph_index] : 0;
#else
	return in_glyph_index;
#endif
}

bool TextSystemAdvanced::_font_has_char(const RID &in_font_rid, int64_t in_char) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_MSG((in_char >= 0xd800 && in_char <= 0xdfff) || (in_char > 0x10ffff), false, "Unicode parsing error: Invalid unicode codepoint " + String::num_int64(in_char, 16) + ".");
	if (!fd) {
		return false;
	}

	MutexLock lock(fd->mutex);
	FontForSizeAdvanced *ffsd = nullptr;
	if (fd->cache.is_empty()) {
		RETURN_VALUE_IF(!_ensure_cache_for_size(fd, fd->msdf ? Vector2i(fd->msdf_source_size * 64, 0) : Vector2i(16 * 64, 0), ffsd), false);
	} else {
		ffsd = fd->cache.begin()->value;
	}

#ifdef MODULE_FREETYPE_ENABLED
	if (fd->face) {
		return FT_Get_Char_Index(fd->face, in_char) != 0;
	}
#endif
	return ffsd->glyph_map.has((int32_t)in_char);
}

// Any rendered size will do to ask a font what it holds.
bool TextSystemAdvanced::_try_any_size_cache(FontAdvanced *in_font_data, FontForSizeAdvanced *&out_cache) const {
	if (!in_font_data->cache.is_empty()) {
		out_cache = in_font_data->cache.begin()->value;
		return true;
	}
	const int size = in_font_data->msdf ? in_font_data->msdf_source_size : 16;
	return _ensure_cache_for_size(in_font_data, Vector2i(size * 64, 0), out_cache);
}

String TextSystemAdvanced::_font_get_supported_chars(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, String());

	MutexLock lock(fd->mutex);
	FontForSizeAdvanced *cache = nullptr;
	RETURN_VALUE_IF(!_try_any_size_cache(fd, cache), String());

	String chars;
#ifdef MODULE_FREETYPE_ENABLED
	if (fd->face) {
		visit_face_chars(fd->face, [&](FT_ULong in_code, FT_UInt) {
			if (in_code != 0) {
				chars += String::chr(in_code);
			}
		});
		return chars;
	}
#endif
	for (const KeyValue<int32_t, FontGlyph> &E : cache->glyph_map) {
		chars += String::chr(E.key);
	}
	return chars;
}

PackedInt32Array TextSystemAdvanced::_font_get_supported_glyphs(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, PackedInt32Array());

	MutexLock lock(fd->mutex);
	FontForSizeAdvanced *cache = nullptr;
	RETURN_VALUE_IF(!_try_any_size_cache(fd, cache), PackedInt32Array());

	PackedInt32Array glyphs;
#ifdef MODULE_FREETYPE_ENABLED
	if (fd->face) {
		visit_face_chars(fd->face, [&](FT_ULong, FT_UInt in_glyph) {
			glyphs.push_back(in_glyph);
		});
		return glyphs;
	}
#endif
	for (const KeyValue<int32_t, FontGlyph> &E : cache->glyph_map) {
		glyphs.push_back(E.key);
	}
	return glyphs;
}

#ifdef MODULE_FREETYPE_ENABLED
// Renders each LCD layout and sub-pixel shift a draw could ask for.
void TextSystemAdvanced::_render_variants(FontAdvanced *in_font_data, const Vector2i &in_size, int32_t in_index) {
	FontGlyph glyph;
	if (in_font_data->msdf) {
		_ensure_glyph(in_font_data, in_size, in_index, glyph);
		return;
	}
	const int layouts = in_font_data->antialiasing == FONT_ANTIALIASING_LCD ? FONT_LCD_SUBPIXEL_LAYOUT_MAX : 1;
	for (int layout = 0; layout < layouts; layout++) {
		const int32_t index = in_index | (layout << 24);
		const int steps = _subpixel_steps(in_font_data, in_size.x);
		if (steps == 4) {
			for (int shift = 0; shift < 4; shift++) {
				_ensure_glyph(in_font_data, in_size, index | (shift << 27), glyph);
			}
			continue;
		}
		// Half steps render the shifted glyph first, which fixes its place in the atlas.
		if (steps == 2) {
			_ensure_glyph(in_font_data, in_size, index | (1 << 27), glyph);
		}
		_ensure_glyph(in_font_data, in_size, index, glyph);
	}
}
#endif

void TextSystemAdvanced::_font_render_range(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_start, int64_t in_end_arg) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);
	RETURN_IF_MSG((in_start >= 0xd800 && in_start <= 0xdfff) || (in_start > 0x10ffff), "Unicode parsing error: Invalid unicode codepoint " + String::num_int64(in_start, 16) + ".");
	RETURN_IF_MSG((in_end_arg >= 0xd800 && in_end_arg <= 0xdfff) || (in_end_arg > 0x10ffff), "Unicode parsing error: Invalid unicode codepoint " + String::num_int64(in_end_arg, 16) + ".");

	MutexLock lock(fd->mutex);
	const Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeAdvanced *cache = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, cache));
#ifdef MODULE_FREETYPE_ENABLED
	if (!fd->face) {
		return;
	}
	for (int64_t i = in_start; i <= in_end_arg; i++) {
		_render_variants(fd, size, FT_Get_Char_Index(fd->face, i));
	}
#endif
}

void TextSystemAdvanced::_font_render_glyph(const RID &in_font_rid, const Vector2i &in_size_arg, int64_t in_index) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	const Vector2i size = _get_size_outline(fd, in_size_arg);
	FontForSizeAdvanced *cache = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, cache));
#ifdef MODULE_FREETYPE_ENABLED
	if (fd->face) {
		_render_variants(fd, size, in_index & 0xffffff);
	}
#endif
}

// The factor glyphs are rendered at before being scaled back down.
TextSystemAdvanced::DrawScale TextSystemAdvanced::_draw_scale(const FontAdvanced *in_font_data, float in_requested) const {
	DrawScale scale;
	float factor = in_requested;
	if (in_requested <= 0.0) {
		if (in_font_data->oversampling_override > 0.0) {
			factor = in_font_data->oversampling_override;
		} else if (vp_oversampling > 0.0) {
			factor = vp_oversampling;
			scale.from_viewport = true;
		} else {
			factor = 1.0;
		}
	}
	// Distance fields and fixed size fonts are rendered at one size only.
	scale.fixed = in_font_data->msdf || in_font_data->fixed_size > 0;
	if (scale.fixed) {
		scale.factor = 1.0;
	} else {
		const uint64_t level = CLAMP(factor, 0.1, 100.0) * 64;
		scale.factor = double(level) / 64.0;
	}
	return scale;
}

bool TextSystemAdvanced::_is_drawn_lcd(const FontAdvanced *in_font_data) const {
#ifdef MODULE_FREETYPE_ENABLED
	return !in_font_data->msdf && in_font_data->face && in_font_data->antialiasing == FONT_ANTIALIASING_LCD && lcd_subpixel_layout.get() != FONT_LCD_SUBPIXEL_LAYOUT_NONE;
#else
	return false;
#endif
}

// Packs the LCD layout into bits 24 to 26 and the sub-pixel shift into bits 27 and 28.
int32_t TextSystemAdvanced::_drawn_glyph_index(const FontAdvanced *in_font_data, int in_size, real_t in_pos_x, int64_t in_index) const {
	int32_t index = in_index & 0xffffff;
#ifdef MODULE_FREETYPE_ENABLED
	if (!in_font_data->msdf && in_font_data->face) {
		if (_is_drawn_lcd(in_font_data)) {
			index = index | (lcd_subpixel_layout.get() << 24);
		}
		const int steps = _subpixel_steps(in_font_data, in_size);
		if (steps > 1) {
			const double bias = 0.5 / steps;
			const int shift = (int)(Math::floor(steps * (in_pos_x + bias)) - steps * Math::floor(in_pos_x + bias));
			index = index | (shift << 27);
		}
	}
#endif
	return index;
}

// Renders the glyph if needed. False when there is no texture to draw from.
bool TextSystemAdvanced::_try_load_drawn_glyph(FontAdvanced *in_font_data, real_t in_pos_x, int64_t in_index, GlyphDraw &io_draw) const {
	const uint32_t level = io_draw.scale.from_viewport ? 64 * io_draw.scale.factor : 0;
	RETURN_VALUE_IF(!_ensure_cache_for_size(in_font_data, io_draw.size, io_draw.cache, false, level), false);

	const int32_t index = _drawn_glyph_index(in_font_data, io_draw.size.x, in_pos_x, in_index);
	if (!_ensure_glyph(in_font_data, io_draw.size, index, io_draw.glyph, level) || !io_draw.glyph.found) {
		return false;
	}
	const int page = io_draw.glyph.texture_idx;
	RETURN_VALUE_IF(page < -1 || page >= io_draw.cache->textures.size(), false);
	return page != -1;
}

// A color glyph keeps its own colors and takes only the alpha of the draw color.
bool TextSystemAdvanced::_is_color_glyph(const FontAdvanced *in_font_data, const GlyphDraw &in_draw) const {
#ifdef MODULE_FREETYPE_ENABLED
	const Ref<Image> &image = in_draw.cache->textures[in_draw.glyph.texture_idx].image;
	return in_font_data->face && image.is_valid() && image->get_format() == Image::FORMAT_RGBA8 && !_is_drawn_lcd(in_font_data) && !in_font_data->msdf;
#else
	return false;
#endif
}

// Where a bitmap glyph lands, scaled from the size it was rendered at.
Rect2 TextSystemAdvanced::_bitmap_glyph_rect(const FontAdvanced *in_font_data, const GlyphDraw &in_draw, const GlyphTarget &in_target) const {
	Point2 corner = in_target.pos;
	const int steps = _subpixel_steps(in_font_data, in_draw.size.x);
	if (steps > 1) {
		corner.x = corner.x + 0.5 / steps;
	}
	if (_font_get_scale(in_target.font, in_target.font_size) / in_draw.scale.factor == 1.0) {
		corner = corner.floor();
	}
	Vector2 offset = in_draw.glyph.rect.position;
	Size2 extent = in_draw.glyph.rect.size;
	if (in_font_data->fixed_size > 0 && in_font_data->fixed_size_scale_mode != FIXED_SIZE_SCALE_DISABLE) {
		if (in_draw.size.x != in_target.font_size * 64) {
			double ratio = (double)in_target.font_size / (double)in_font_data->fixed_size;
			if (in_font_data->fixed_size_scale_mode != FIXED_SIZE_SCALE_ENABLED) {
				ratio = Math::round(ratio);
			}
			offset *= ratio;
			extent *= ratio;
		}
	} else {
		offset /= in_draw.scale.factor;
		extent /= in_draw.scale.factor;
	}
	return Rect2(corner + offset, extent);
}

void TextSystemAdvanced::_emit_glyph(const FontAdvanced *in_font_data, const GlyphDraw &in_draw, const GlyphTarget &in_target) const {
	const Ref<ImageTexture> &texture = in_draw.cache->textures[in_draw.glyph.texture_idx].texture;
	const Rect2 &uv = in_draw.glyph.uv_rect;
	if (in_font_data->msdf) {
		Point2 corner = in_target.pos;
		corner += in_draw.glyph.rect.position * (double)in_target.font_size / (double)in_font_data->msdf_source_size;
		const Size2 extent = in_draw.glyph.rect.size * (double)in_target.font_size / (double)in_font_data->msdf_source_size;
		texture->draw_msdf_rect_region(in_target.canvas, Rect2(corner, extent), uv, in_target.modulate, in_target.outline_size, in_font_data->msdf_range, (double)in_target.font_size / (double)in_font_data->msdf_source_size);
		return;
	}
	const Rect2 rect = _bitmap_glyph_rect(in_font_data, in_draw, in_target);
	if (_is_drawn_lcd(in_font_data)) {
		texture->draw_lcd_rect_region(in_target.canvas, rect, uv, in_target.modulate);
	} else {
		texture->draw_rect_region(in_target.canvas, rect, uv, in_target.modulate, false, false);
	}
}

void TextSystemAdvanced::_font_draw_glyph(const RID &in_font_rid, const RID &in_canvas, int64_t in_size_arg, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color, float in_oversampling) const {
	if (in_index == 0) {
		return; // Non visual character, skip.
	}
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);
	MutexLock lock(fd->mutex);

	GlyphDraw draw;
	draw.scale = _draw_scale(fd, in_oversampling);
	draw.size = draw.scale.fixed ? _get_size(fd, in_size_arg) : Vector2i(in_size_arg * 64 * draw.scale.factor, 0);
	if (!_try_load_drawn_glyph(fd, in_pos_arg.x, in_index, draw)) {
		return;
	}

	Color modulate = in_color;
	if (!fd->modulate_color_glyphs && _is_color_glyph(fd, draw)) {
		modulate.r = modulate.g = modulate.b = 1.0;
	}
	draw.cache->textures.write[draw.glyph.texture_idx].upload_if_dirty(fd->mipmaps, draw.glyph.fix_edge);
	_emit_glyph(fd, draw, { in_font_rid, in_canvas, in_pos_arg, in_size_arg, 0, modulate });
}

void TextSystemAdvanced::_font_draw_glyph_outline(const RID &in_font_rid, const RID &in_canvas, int64_t in_size_arg, int64_t in_outline_size, const Vector2 &in_pos_arg, int64_t in_index, const Color &in_color, float in_oversampling) const {
	if (in_index == 0) {
		return; // Non visual character, skip.
	}
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);
	MutexLock lock(fd->mutex);

	GlyphDraw draw;
	draw.scale = _draw_scale(fd, in_oversampling);
	draw.size = draw.scale.fixed ? _get_size_outline(fd, Vector2i(in_size_arg, in_outline_size)) : Vector2i(in_size_arg * 64 * draw.scale.factor, in_outline_size * draw.scale.factor);
	if (!_try_load_drawn_glyph(fd, in_pos_arg.x, in_index, draw)) {
		return;
	}

	Color modulate = in_color;
	if (_is_color_glyph(fd, draw)) {
		modulate.r = modulate.g = modulate.b = 1.0;
	}
	draw.cache->textures.write[draw.glyph.texture_idx].upload_if_dirty(fd->mipmaps, false);
	_emit_glyph(fd, draw, { in_font_rid, in_canvas, in_pos_arg, in_size_arg, in_outline_size, modulate });
}

bool TextSystemAdvanced::_font_is_language_supported(const RID &in_font_rid, const String &in_language) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	if (fd->language_support_overrides.has(in_language)) {
		return fd->language_support_overrides[in_language];
	} else {
		if (fd->language_support_overrides.has("*")) {
			return fd->language_support_overrides["*"];
		}
		return true;
	}
}

void TextSystemAdvanced::_font_set_language_support_override(const RID &in_font_rid, const String &in_language, bool in_supported) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->language_support_overrides[in_language] = in_supported;
}

bool TextSystemAdvanced::_font_get_language_support_override(const RID &in_font_rid, const String &in_language) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->language_support_overrides[in_language];
}

void TextSystemAdvanced::_font_remove_language_support_override(const RID &in_font_rid, const String &in_language) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->language_support_overrides.erase(in_language);
}

PackedStringArray TextSystemAdvanced::_font_get_language_support_overrides(const RID &in_font_rid) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, PackedStringArray());

	MutexLock lock(fd->mutex);
	PackedStringArray out;
	for (const KeyValue<String, bool> &E : fd->language_support_overrides) {
		out.push_back(E.key);
	}
	return out;
}

bool TextSystemAdvanced::_font_is_script_supported(const RID &in_font_rid, const String &in_script) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	if (fd->script_support_overrides.has(in_script)) {
		return fd->script_support_overrides[in_script];
	} else {
		if (fd->script_support_overrides.has("*")) {
			return fd->script_support_overrides["*"];
		}
		Vector2i size = _get_size(fd, 16);
		FontForSizeAdvanced *ffsd = nullptr;
		RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), false);
		char ascii_script[] = { ' ', ' ', ' ', ' ' };
		for (int i = 0; i < MIN(4, in_script.size()); i++) {
			if (in_script[i] <= 0x7f) {
				ascii_script[i] = in_script[i];
			}
		}
		return fd->supported_scripts.has(hb_tag_from_string(ascii_script, -1));
	}
}

void TextSystemAdvanced::_font_set_script_support_override(const RID &in_font_rid, const String &in_script, bool in_supported) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->script_support_overrides[in_script] = in_supported;
}

bool TextSystemAdvanced::_font_get_script_support_override(const RID &in_font_rid, const String &in_script) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, false);

	MutexLock lock(fd->mutex);
	return fd->script_support_overrides[in_script];
}

void TextSystemAdvanced::_font_remove_script_support_override(const RID &in_font_rid, const String &in_script) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	fd->script_support_overrides.erase(in_script);
}

PackedStringArray TextSystemAdvanced::_font_get_script_support_overrides(const RID &in_font_rid) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, PackedStringArray());

	MutexLock lock(fd->mutex);
	PackedStringArray out;
	for (const KeyValue<String, bool> &E : fd->script_support_overrides) {
		out.push_back(E.key);
	}
	return out;
}

void TextSystemAdvanced::_font_set_opentype_feature_overrides(const RID &in_font_rid, const Dictionary &in_overrides) {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_IF_NULL(fd);

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_IF(!_ensure_cache_for_size(fd, size, ffsd));
	fd->feature_overrides = in_overrides;
}

Dictionary TextSystemAdvanced::_font_get_opentype_feature_overrides(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Dictionary());

	MutexLock lock(fd->mutex);
	return fd->feature_overrides;
}

Dictionary TextSystemAdvanced::_font_supported_feature_list(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Dictionary());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Dictionary());
	return fd->supported_features;
}

Dictionary TextSystemAdvanced::_font_supported_variation_list(const RID &in_font_rid) const {
	FontAdvanced *fd = _get_font_data(in_font_rid);
	RETURN_VALUE_IF_NULL(fd, Dictionary());

	MutexLock lock(fd->mutex);
	Vector2i size = _get_size(fd, 16);
	FontForSizeAdvanced *ffsd = nullptr;
	RETURN_VALUE_IF(!_ensure_cache_for_size(fd, size, ffsd), Dictionary());
	return fd->supported_varaitions;
}

/* Shaped text buffer interface. */

int64_t TextSystemAdvanced::_convert_pos(const String &in_utf32, const Char16String &in_utf16, int64_t in_pos_arg) const {
	int64_t limit = in_pos_arg;
	if (in_utf32.length() != in_utf16.length()) {
		const UChar *data = in_utf16.get_data();
		for (int i = 0; i < in_pos_arg; i++) {
			if (U16_IS_LEAD(data[i])) {
				limit--;
			}
		}
	}
	return limit;
}

int64_t TextSystemAdvanced::_convert_pos(const ShapedTextDataAdvanced *in_sd, int64_t in_pos_arg) const {
	int64_t limit = in_pos_arg;
	if (in_sd->text.length() != in_sd->utf16.length()) {
		const UChar *data = in_sd->utf16.get_data();
		for (int i = 0; i < in_pos_arg; i++) {
			if (U16_IS_LEAD(data[i])) {
				limit--;
			}
		}
	}
	return limit;
}

int64_t TextSystemAdvanced::_convert_pos_inv(const ShapedTextDataAdvanced *in_sd, int64_t in_pos_arg) const {
	int64_t limit = in_pos_arg;
	if (in_sd->text.length() != in_sd->utf16.length()) {
		for (int i = 0; i < in_pos_arg; i++) {
			if (in_sd->text[i] > 0xffff) {
				limit++;
			}
		}
	}
	return limit;
}

void TextSystemAdvanced::invalidate(TextSystemAdvanced::ShapedTextDataAdvanced *in_shaped, bool in_text) {
	in_shaped->valid.clear();
	in_shaped->sort_valid = false;
	in_shaped->line_breaks_valid = false;
	in_shaped->justification_ops_valid = false;
	in_shaped->text_trimmed = false;
	in_shaped->ascent = 0.0;
	in_shaped->descent = 0.0;
	in_shaped->width = 0.0;
	in_shaped->upos = 0.0;
	in_shaped->uthk = 0.0;
	in_shaped->glyphs.clear();
	in_shaped->glyphs_logical.clear();
	in_shaped->runs.clear();
	in_shaped->runs_dirty = true;
	in_shaped->overrun_trim_data = TrimData();
	in_shaped->utf16 = Char16String();
	for (int i = 0; i < in_shaped->bidi_iter.size(); i++) {
		ubidi_close(in_shaped->bidi_iter[i]);
	}
	in_shaped->bidi_iter.clear();

	if (in_text) {
		if (in_shaped->script_iter != nullptr) {
			heap_delete(in_shaped->script_iter);
			in_shaped->script_iter = nullptr;
		}
		in_shaped->break_ops_valid = false;
		in_shaped->chars_valid = false;
		in_shaped->js_ops_valid = false;
	}
}

void TextSystemAdvanced::full_copy(ShapedTextDataAdvanced *in_shaped) {
	ShapedTextDataAdvanced *parent = shaped_owner.get_or_null(in_shaped->parent);

	for (const KeyValue<Variant, ShapedTextDataAdvanced::EmbeddedObject> &E : parent->objects) {
		if (E.value.start >= in_shaped->start && E.value.start < in_shaped->end) {
			in_shaped->objects[E.key] = E.value;
		}
	}

	in_shaped->spans.clear();
	for (int i = MAX(0, in_shaped->first_span); i <= MIN(in_shaped->last_span, parent->spans.size() - 1); i++) {
		ShapedTextDataAdvanced::Span span = parent->spans[i];
		span.start = MAX(in_shaped->start, span.start);
		span.end = MIN(in_shaped->end, span.end);
		in_shaped->spans.push_back(span);
	}
	in_shaped->first_span = 0;
	in_shaped->last_span = 0;

	in_shaped->parent = RID();
}

RID TextSystemAdvanced::_create_shaped_text(TextSystem::Direction in_direction, TextSystem::Orientation in_orientation) {
	_THREAD_SAFE_METHOD_
	RETURN_VALUE_IF_MSG(in_direction == DIRECTION_INHERITED, RID(), "Invalid text direction.");

	ShapedTextDataAdvanced *sd = heap_new(ShapedTextDataAdvanced);
	sd->hb_buffer = hb_buffer_create();
	sd->direction = in_direction;
	sd->orientation = in_orientation;
	return shaped_owner.make_rid(sd);
}

void TextSystemAdvanced::_shaped_text_clear(const RID &in_shaped) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);

	MutexLock lock(sd->mutex);
	sd->parent = RID();
	sd->start = 0;
	sd->end = 0;
	sd->text = String();
	sd->spans.clear();
	sd->first_span = 0;
	sd->last_span = 0;
	sd->objects.clear();
	sd->bidi_override.clear();
	invalidate(sd, true);
}

// What a copy of a line keeps from it.
void TextSystemAdvanced::_copy_settings(const ShapedTextDataAdvanced *in_source, ShapedTextDataAdvanced *out_copy) const {
	out_copy->orientation = in_source->orientation;
	out_copy->direction = in_source->direction;
	out_copy->custom_punct = in_source->custom_punct;
	out_copy->preserve_invalid = in_source->preserve_invalid;
	out_copy->preserve_control = in_source->preserve_control;
	out_copy->el_char = in_source->el_char;
	out_copy->para_direction = in_source->para_direction;
	out_copy->base_para_direction = in_source->base_para_direction;
	out_copy->line_breaks_valid = in_source->line_breaks_valid;
	out_copy->justification_ops_valid = in_source->justification_ops_valid;
	out_copy->sort_valid = false;
	out_copy->upos = in_source->upos;
	out_copy->uthk = in_source->uthk;
	for (int i = 0; i < TextSystem::SPACING_MAX; i++) {
		out_copy->extra_spacing[i] = in_source->extra_spacing[i];
	}
}

RID TextSystemAdvanced::_shaped_text_duplicate(const RID &in_shaped) {
	_THREAD_SAFE_METHOD_

	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, RID());

	MutexLock lock(sd->mutex);

	ShapedTextDataAdvanced *new_sd = heap_new(ShapedTextDataAdvanced);
	new_sd->start = sd->start;
	new_sd->end = sd->end;
	new_sd->first_span = sd->first_span;
	new_sd->last_span = sd->last_span;
	new_sd->text = sd->text;
	new_sd->hb_buffer = hb_buffer_create();
	new_sd->utf16 = new_sd->text.utf16();
	new_sd->script_iter = heap_new(ScriptIterator(new_sd->text, 0, new_sd->text.length()));
	_copy_settings(sd, new_sd);
	new_sd->runs_dirty = true;
	new_sd->objects = sd->objects;
	new_sd->spans = sd->spans;
	new_sd->valid.clear();

	return shaped_owner.make_rid(new_sd);
}

void TextSystemAdvanced::_shaped_text_set_direction(const RID &in_shaped, TextSystem::Direction in_direction) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_MSG(in_direction == DIRECTION_INHERITED, "Invalid text direction.");
	RETURN_IF_NULL(sd);

	MutexLock lock(sd->mutex);
	if (sd->direction != in_direction) {
		if (sd->parent != RID()) {
			full_copy(sd);
		}
		sd->direction = in_direction;
		invalidate(sd, false);
	}
}

TextSystem::Direction TextSystemAdvanced::_shaped_text_get_direction(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, TextSystem::DIRECTION_LTR);

	MutexLock lock(sd->mutex);
	return sd->direction;
}

TextSystem::Direction TextSystemAdvanced::_shaped_text_get_inferred_direction(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, TextSystem::DIRECTION_LTR);

	MutexLock lock(sd->mutex);
	return sd->para_direction;
}

void TextSystemAdvanced::_shaped_text_set_custom_punctuation(const RID &in_shaped, const String &in_punct) {
	_THREAD_SAFE_METHOD_
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);

	if (sd->custom_punct != in_punct) {
		if (sd->parent != RID()) {
			full_copy(sd);
		}
		sd->custom_punct = in_punct;
		invalidate(sd, false);
	}
}

String TextSystemAdvanced::_shaped_text_get_custom_punctuation(const RID &in_shaped) const {
	_THREAD_SAFE_METHOD_
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, String());
	return sd->custom_punct;
}

void TextSystemAdvanced::_shaped_text_set_custom_ellipsis(const RID &in_shaped, int64_t in_char) {
	_THREAD_SAFE_METHOD_
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);
	sd->el_char = in_char;
}

int64_t TextSystemAdvanced::_shaped_text_get_custom_ellipsis(const RID &in_shaped) const {
	_THREAD_SAFE_METHOD_
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0);
	return sd->el_char;
}

void TextSystemAdvanced::_shaped_text_set_bidi_override(const RID &in_shaped, const Array &in_override) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);

	MutexLock lock(sd->mutex);
	if (sd->parent != RID()) {
		full_copy(sd);
	}
	sd->bidi_override.clear();
	for (int i = 0; i < in_override.size(); i++) {
		if (in_override[i].get_type() == Variant::VECTOR3I) {
			const Vector3i &r = in_override[i];
			sd->bidi_override.push_back(r);
		} else if (in_override[i].get_type() == Variant::VECTOR2I) {
			const Vector2i &r = in_override[i];
			sd->bidi_override.push_back(Vector3i(r.x, r.y, DIRECTION_INHERITED));
		}
	}
	invalidate(sd, false);
}

void TextSystemAdvanced::_shaped_text_set_orientation(const RID &in_shaped, TextSystem::Orientation in_orientation) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);

	MutexLock lock(sd->mutex);
	if (sd->orientation != in_orientation) {
		if (sd->parent != RID()) {
			full_copy(sd);
		}
		sd->orientation = in_orientation;
		invalidate(sd, false);
	}
}

void TextSystemAdvanced::_shaped_text_set_preserve_invalid(const RID &in_shaped, bool in_enabled) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);

	MutexLock lock(sd->mutex);
	RETURN_IF(sd->parent != RID());
	if (sd->preserve_invalid != in_enabled) {
		sd->preserve_invalid = in_enabled;
		invalidate(sd, false);
	}
}

bool TextSystemAdvanced::_shaped_text_get_preserve_invalid(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	return sd->preserve_invalid;
}

void TextSystemAdvanced::_shaped_text_set_preserve_control(const RID &in_shaped, bool in_enabled) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);

	MutexLock lock(sd->mutex);
	if (sd->preserve_control != in_enabled) {
		if (sd->parent != RID()) {
			full_copy(sd);
		}
		sd->preserve_control = in_enabled;
		invalidate(sd, false);
	}
}

bool TextSystemAdvanced::_shaped_text_get_preserve_control(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	return sd->preserve_control;
}

void TextSystemAdvanced::_shaped_text_set_spacing(const RID &in_shaped, SpacingType in_spacing, int64_t in_value) {
	RETURN_IF_BAD_INDEX((int)in_spacing, 4);
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);

	MutexLock lock(sd->mutex);
	if (sd->extra_spacing[in_spacing] != in_value) {
		if (sd->parent != RID()) {
			full_copy(sd);
		}
		sd->extra_spacing[in_spacing] = in_value;
		invalidate(sd, false);
	}
}

int64_t TextSystemAdvanced::_shaped_text_get_spacing(const RID &in_shaped, SpacingType in_spacing) const {
	RETURN_VALUE_IF_BAD_INDEX((int)in_spacing, 4, 0);

	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0);

	MutexLock lock(sd->mutex);
	return sd->extra_spacing[in_spacing];
}

TextSystem::Orientation TextSystemAdvanced::_shaped_text_get_orientation(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, TextSystem::ORIENTATION_HORIZONTAL);

	MutexLock lock(sd->mutex);
	return sd->orientation;
}

int64_t TextSystemAdvanced::_shaped_get_span_count(const RID &in_shaped) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0);

	if (sd->parent != RID()) {
		return sd->last_span - sd->first_span + 1;
	} else {
		return sd->spans.size();
	}
}

Variant TextSystemAdvanced::_shaped_get_span_meta(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Variant());
	if (sd->parent != RID()) {
		ShapedTextDataAdvanced *parent_sd = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF(!parent_sd->valid.is_set(), Variant());
		RETURN_VALUE_IF_BAD_INDEX(in_index + sd->first_span, parent_sd->spans.size(), Variant());
		return parent_sd->spans[in_index + sd->first_span].meta;
	} else {
		RETURN_VALUE_IF_BAD_INDEX(in_index, sd->spans.size(), Variant());
		return sd->spans[in_index].meta;
	}
}

Variant TextSystemAdvanced::_shaped_get_span_embedded_object(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Variant());
	if (sd->parent != RID()) {
		ShapedTextDataAdvanced *parent_sd = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF(!parent_sd->valid.is_set(), Variant());
		RETURN_VALUE_IF_BAD_INDEX(in_index + sd->first_span, parent_sd->spans.size(), Variant());
		return parent_sd->spans[in_index + sd->first_span].embedded_key;
	} else {
		RETURN_VALUE_IF_BAD_INDEX(in_index, sd->spans.size(), Variant());
		return sd->spans[in_index].embedded_key;
	}
}

String TextSystemAdvanced::_shaped_get_span_text(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, String());
	ShapedTextDataAdvanced *span_sd = sd;
	if (sd->parent.is_valid()) {
		span_sd = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF_NULL(span_sd, String());
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, span_sd->spans.size(), String());
	return span_sd->text.substr(span_sd->spans[in_index].start, span_sd->spans[in_index].end - span_sd->spans[in_index].start);
}

Variant TextSystemAdvanced::_shaped_get_span_object(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Variant());
	ShapedTextDataAdvanced *span_sd = sd;
	if (sd->parent.is_valid()) {
		span_sd = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF_NULL(span_sd, Variant());
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, span_sd->spans.size(), Variant());
	return span_sd->spans[in_index].embedded_key;
}

// The span that holds the whole glyph, or -1.
int TextSystemAdvanced::_find_span_around(const Vector<ShapedTextDataAdvanced::Span> &in_spans, const Glyph &in_glyph) const {
	for (int i = 0; i < in_spans.size(); i++) {
		if (in_glyph.start >= in_spans[i].start && in_glyph.end <= in_spans[i].end) {
			return i;
		}
	}
	return -1;
}

// Groups neighboring glyphs that share a font, size and span.
void TextSystemAdvanced::_generate_runs(ShapedTextDataAdvanced *in_sd) const {
	RETURN_IF_NULL(in_sd);
	in_sd->runs.clear();

	const ShapedTextDataAdvanced *span_sd = in_sd;
	if (in_sd->parent.is_valid()) {
		span_sd = shaped_owner.get_or_null(in_sd->parent);
		RETURN_IF_NULL(span_sd);
	}

	const Glyph *glyphs = in_sd->glyphs.ptr();
	int span = -1;
	Vector2i covered(-1, -1); // Text range of that span.
	TextRun run;
	for (int i = 0; i < (int)in_sd->glyphs.size(); i += glyphs[i].count) {
		const Glyph &glyph = glyphs[i];
		if (glyph.start < 0 || glyph.end < 0) {
			continue;
		}
		if (glyph.start < covered.x || glyph.start >= covered.y) {
			span = _find_span_around(span_sd->spans, glyph);
			covered = span == -1 ? Vector2i(-1, -1) : Vector2i(span_sd->spans[span].start, span_sd->spans[span].end);
		}
		const bool rtl = glyph.flags & GRAPHEME_IS_RTL;
		if (run.font_rid != glyph.font_rid || run.font_size != glyph.font_size || run.span_index != span || run.rtl != rtl) {
			if (run.span_index >= 0) {
				in_sd->runs.push_back(run);
			}
			run.range = Vector2i(glyph.start, glyph.end);
			run.gl_range = Vector2i(i, i);
			run.font_rid = glyph.font_rid;
			run.font_size = glyph.font_size;
			run.rtl = rtl;
			run.span_index = span;
		}
		run.range.x = MIN(run.range.x, glyph.start);
		run.range.y = MAX(run.range.y, glyph.end);
		run.gl_range.x = MIN(run.gl_range.x, i);
		run.gl_range.y = MAX(run.gl_range.y, i);
	}
	if (run.span_index >= 0) {
		in_sd->runs.push_back(run);
	}
	in_sd->runs_dirty = false;
}

int64_t TextSystemAdvanced::_shaped_get_run_count(const RID &in_shaped) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0);
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	return sd->runs.size();
}

String TextSystemAdvanced::_shaped_get_run_text(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, String());
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), String());
	return sd->text.substr(sd->runs[in_index].range.x - sd->start, sd->runs[in_index].range.y - sd->runs[in_index].range.x);
}

Vector2i TextSystemAdvanced::_shaped_get_run_range(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Vector2i());
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), Vector2i());
	return sd->runs[in_index].range;
}

Vector2i TextSystemAdvanced::_shaped_get_run_glyph_range(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Vector2i());
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), Vector2i());
	return sd->runs[in_index].gl_range;
}

RID TextSystemAdvanced::_shaped_get_run_font_rid(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, RID());
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), RID());
	return sd->runs[in_index].font_rid;
}

int TextSystemAdvanced::_shaped_get_run_font_size(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0);
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), 0);
	return sd->runs[in_index].font_size;
}

String TextSystemAdvanced::_shaped_get_run_language(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, String());
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), String());

	int span_idx = sd->runs[in_index].span_index;
	ShapedTextDataAdvanced *span_sd = sd;
	if (sd->parent.is_valid()) {
		span_sd = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF_NULL(span_sd, String());
	}
	RETURN_VALUE_IF_BAD_INDEX(span_idx, span_sd->spans.size(), String());
	return span_sd->spans[span_idx].language;
}

TextSystem::Direction TextSystemAdvanced::_shaped_get_run_direction(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, TextSystem::DIRECTION_LTR);
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), TextSystem::DIRECTION_LTR);
	return sd->runs[in_index].rtl ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR;
}

Variant TextSystemAdvanced::_shaped_get_run_object(const RID &in_shaped, int64_t in_index) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Variant());
	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->runs_dirty) {
		_generate_runs(sd);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, sd->runs.size(), Variant());

	int span_idx = sd->runs[in_index].span_index;
	ShapedTextDataAdvanced *span_sd = sd;
	if (sd->parent.is_valid()) {
		span_sd = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF_NULL(span_sd, Variant());
	}
	RETURN_VALUE_IF_BAD_INDEX(span_idx, span_sd->spans.size(), Variant());
	return span_sd->spans[span_idx].embedded_key;
}

void TextSystemAdvanced::_shaped_set_span_update_font(const RID &in_shaped, int64_t in_index, const TypedArray<RID> &in_fonts, int64_t in_size_arg, const Dictionary &in_opentype_features) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_IF_NULL(sd);
	if (sd->parent != RID()) {
		full_copy(sd);
	}
	RETURN_IF_BAD_INDEX(in_index, sd->spans.size());

	ShapedTextDataAdvanced::Span &span = sd->spans.ptrw()[in_index];
	span.fonts = in_fonts;
	span.font_size = in_size_arg;
	span.features = in_opentype_features;

	invalidate(sd, false);
}

bool TextSystemAdvanced::_shaped_text_add_string(const RID &in_shaped, const String &in_text, const TypedArray<RID> &in_fonts, int64_t in_size_arg, const Dictionary &in_opentype_features, const String &in_language, const Variant &in_meta) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);
	RETURN_VALUE_IF(in_size_arg <= 0, false);

	MutexLock lock(sd->mutex);
	for (int i = 0; i < in_fonts.size(); i++) {
		RETURN_VALUE_IF_NULL(_get_font_data(in_fonts[i]), false);
	}

	if (in_text.is_empty()) {
		return true;
	}

	if (sd->parent != RID()) {
		full_copy(sd);
	}

	ShapedTextDataAdvanced::Span span;
	span.start = sd->text.length();
	span.end = span.start + in_text.length();
	span.fonts = in_fonts; // Do not pre-sort, spans will be divided to subruns later.
	span.font_size = in_size_arg;
	span.language = in_language;
	span.features = in_opentype_features;
	span.meta = in_meta;

	sd->spans.push_back(span);
	sd->text = sd->text + in_text;
	sd->end += in_text.length();
	invalidate(sd, true);

	return true;
}

bool TextSystemAdvanced::_shaped_text_add_object(const RID &in_shaped, const Variant &in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align, int64_t in_length_arg, double in_baseline) {
	_THREAD_SAFE_METHOD_
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);
	RETURN_VALUE_IF(in_key == Variant(), false);
	RETURN_VALUE_IF(sd->objects.has(in_key), false);

	if (sd->parent != RID()) {
		full_copy(sd);
	}

	ShapedTextDataAdvanced::Span span;
	span.start = sd->start + sd->text.length();
	span.end = span.start + in_length_arg;
	span.embedded_key = in_key;

	ShapedTextDataAdvanced::EmbeddedObject obj;
	obj.inline_align = in_inline_align;
	obj.rect.size = in_size_arg;
	obj.start = span.start;
	obj.end = span.end;
	obj.baseline = in_baseline;

	sd->spans.push_back(span);
	sd->text = sd->text + String::chr(0xfffc).repeat(in_length_arg);
	sd->end += in_length_arg;
	sd->objects[in_key] = obj;
	invalidate(sd, true);

	return true;
}

String TextSystemAdvanced::_shaped_get_text(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, String());

	return sd->text;
}

bool TextSystemAdvanced::_shaped_text_has_object(const RID &in_shaped, const Variant &in_key) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	return sd->objects.has(in_key);
}

// Metrics of the last font seen, so a run of one font asks for them once.
struct TextSystemAdvanced::FontMetrics {
	RID font;
	int size = -1;
	double ascent = 0;
	double descent = 0;
};

// Sums the line's size again from its glyphs, moving each object to its new place.
void TextSystemAdvanced::_remeasure(ShapedTextDataAdvanced *in_sd) const {
	in_sd->ascent = 0;
	in_sd->descent = 0;
	in_sd->width = 0;
	in_sd->upos = 0;
	in_sd->uthk = 0;
	const char32_t *text = in_sd->text.ptr();
	FontMetrics metrics;
	for (int i = 0; i < (int)in_sd->glyphs.size(); i++) {
		const Glyph glyph = in_sd->glyphs[i];
		const int span = glyph.span_index + in_sd->first_span;
		Variant key;
		if ((glyph.flags & GRAPHEME_IS_EMBEDDED_OBJECT) == GRAPHEME_IS_EMBEDDED_OBJECT && span >= 0 && span < (int)in_sd->spans.size()) {
			key = in_sd->spans[span].embedded_key;
		}
		if (key != Variant()) {
			const double advance = _place_object(in_sd, in_sd->objects[key]);
			in_sd->glyphs[i].advance = advance;
			continue;
		}
		if (glyph.font_rid.is_valid()) {
			_grow_by_font(in_sd, glyph, metrics);
			in_sd->upos = MAX(in_sd->upos, _font_get_underline_position(glyph.font_rid, glyph.font_size));
			in_sd->uthk = MAX(in_sd->uthk, _font_get_underline_thickness(glyph.font_rid, glyph.font_size));
		} else if (in_sd->preserve_invalid || (in_sd->preserve_control && is_control(text[glyph.start - in_sd->start]))) {
			_grow_by_hex_box(in_sd, glyph);
		}
		in_sd->width += glyph.advance * glyph.repeat;
	}
}

bool TextSystemAdvanced::_shaped_text_resize_object(const RID &in_shaped, const Variant &in_key, const Size2 &in_size_arg, InlineAlignment in_inline_align, double in_baseline) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	RETURN_VALUE_IF(!sd->objects.has(in_key), false);
	ShapedTextDataAdvanced::EmbeddedObject &object = sd->objects[in_key];
	object.rect.size = in_size_arg;
	object.inline_align = in_inline_align;
	object.baseline = in_baseline;
	if (!sd->valid.is_set()) {
		return true;
	}

	// A substring takes its parent's spans to find which glyphs are objects.
	if (sd->parent != RID()) {
		const ShapedTextDataAdvanced *parent = shaped_owner.get_or_null(sd->parent);
		RETURN_VALUE_IF(!parent || !parent->valid.is_set(), false);
		sd->spans = parent->spans;
	}
	_remeasure(sd);
	sd->sort_valid = false;
	sd->glyphs_logical.clear();
	_realign(sd);
	return true;
}

// The point of the text an object is aligned to, measured from the baseline.
static double text_anchor(int in_align, double in_ascent, double in_descent) {
	switch (in_align & INLINE_ALIGNMENT_TEXT_MASK) {
		case INLINE_ALIGNMENT_TO_TOP:
			return -in_ascent;
		case INLINE_ALIGNMENT_TO_CENTER:
			return (-in_ascent + in_descent) / 2;
		case INLINE_ALIGNMENT_TO_BOTTOM:
			return in_descent;
		default:
			return 0;
	}
}

// The point of the object that sits on that anchor, measured from its start.
static double object_anchor(int in_align, real_t in_extent, double in_baseline) {
	switch (in_align & INLINE_ALIGNMENT_IMAGE_MASK) {
		case INLINE_ALIGNMENT_BOTTOM_TO:
			return in_extent;
		case INLINE_ALIGNMENT_CENTER_TO:
			return in_extent / 2;
		case INLINE_ALIGNMENT_BASELINE_TO:
			return in_baseline;
		default:
			return 0;
	}
}

// Aligns inline objects to the text and grows the line to hold them.
void TextSystemAdvanced::_realign(ShapedTextDataAdvanced *in_sd) const {
	const int axis = in_sd->orientation == ORIENTATION_HORIZONTAL ? 1 : 0;
	double full_ascent = in_sd->ascent;
	double full_descent = in_sd->descent;
	for (KeyValue<Variant, ShapedTextDataAdvanced::EmbeddedObject> &E : in_sd->objects) {
		ShapedTextDataAdvanced::EmbeddedObject &object = E.value;
		if (object.start < in_sd->start || object.start >= in_sd->end) {
			continue;
		}
		real_t &offset = object.rect.position[axis];
		const real_t extent = object.rect.size[axis];
		offset = text_anchor(object.inline_align, in_sd->ascent, in_sd->descent);
		offset -= object_anchor(object.inline_align, extent, object.baseline);
		full_ascent = MAX(full_ascent, -offset);
		full_descent = MAX(full_descent, offset + extent);
	}
	in_sd->ascent = full_ascent;
	in_sd->descent = full_descent;
}

RID TextSystemAdvanced::_shaped_text_substr(const RID &in_shaped, int64_t in_start, int64_t in_length_arg) const {
	_THREAD_SAFE_METHOD_
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, RID());

	MutexLock lock(sd->mutex);
	if (sd->parent != RID()) {
		return _shaped_text_substr(sd->parent, in_start, in_length_arg);
	}
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	RETURN_VALUE_IF(in_start < 0 || in_length_arg < 0, RID());
	RETURN_VALUE_IF(sd->start > in_start || sd->end < in_start, RID());
	RETURN_VALUE_IF(sd->end < in_start + in_length_arg, RID());

	ShapedTextDataAdvanced *new_sd = heap_new(ShapedTextDataAdvanced);
	new_sd->parent = in_shaped;
	new_sd->start = in_start;
	new_sd->end = in_start + in_length_arg;
	new_sd->orientation = sd->orientation;
	new_sd->direction = sd->direction;
	new_sd->custom_punct = sd->custom_punct;
	new_sd->para_direction = sd->para_direction;
	new_sd->base_para_direction = sd->base_para_direction;
	for (int i = 0; i < TextSystem::SPACING_MAX; i++) {
		new_sd->extra_spacing[i] = sd->extra_spacing[i];
	}

	if (!_shape_substr(new_sd, sd, in_start, in_length_arg)) {
		heap_delete(new_sd);
		return RID();
	}
	return shaped_owner.make_rid(new_sd);
}

struct TextSystemAdvanced::SubstrCopy {
	ShapedTextDataAdvanced *line;
	const ShapedTextDataAdvanced *source;
	int64_t start;
	int64_t length;
};

// One BiDi range of the paragraph, cut to the line, in UTF-16 units.
struct TextSystemAdvanced::BidiLine {
	int paragraph;
	int start;
	int end;
	Direction direction;
	// Where the paragraph's range starts, which `start` and `end` count from.
	int range_start;
};

namespace {

UBiDiLevel get_bidi_level(const UChar *in_text, int in_length, TextSystem::Direction in_direction, UBiDiLevel in_base_level) {
	if (in_direction == TextSystem::DIRECTION_LTR) {
		return UBIDI_LTR;
	}
	if (in_direction == TextSystem::DIRECTION_RTL) {
		return UBIDI_RTL;
	}
	if (in_direction != TextSystem::DIRECTION_AUTO) {
		return in_base_level;
	}
	const UBiDiDirection detected = ubidi_getBaseDirection(in_text, in_length);
	return detected == UBIDI_NEUTRAL ? in_base_level : UBiDiLevel(detected);
}

} // namespace

// Cuts the paragraph's BiDi levels to one line. A line holding characters that
// ICU cannot cut is laid out again as a paragraph of its own.
UBiDi *TextSystemAdvanced::_open_line_bidi(const ShapedTextDataAdvanced *in_sd, const BidiLine &in_line) const {
	UErrorCode err = U_ZERO_ERROR;
	const int length = in_line.end - in_line.start;
	UBiDi *bidi = ubidi_openSized(length, 0, &err);
	if (U_FAILURE(err)) {
		PRINT_ERROR(vformat("BiDi iterator allocation for the line failed: %s", u_errorName(err)));
		return nullptr;
	}
	ubidi_setLine(in_sd->bidi_iter[in_line.paragraph], in_line.start, in_line.end, bidi, &err);
	if (U_SUCCESS(err)) {
		return bidi;
	}
	err = U_ZERO_ERROR;
	const UChar *text = (const UChar *)in_sd->utf16.get_data() + in_line.range_start + in_line.start;
	ubidi_setPara(bidi, text, length, get_bidi_level(text, length, in_line.direction, in_sd->base_para_direction), nullptr, &err);
	if (U_FAILURE(err)) {
		ubidi_close(bidi);
		PRINT_ERROR(vformat("BiDi reordering for the line failed: %s", u_errorName(err)));
		return nullptr;
	}
	return bidi;
}

void TextSystemAdvanced::_copy_substr_settings(ShapedTextDataAdvanced *in_new_sd, const ShapedTextDataAdvanced *in_sd) const {
	in_new_sd->hb_buffer = hb_buffer_create();

	in_new_sd->line_breaks_valid = in_sd->line_breaks_valid;
	in_new_sd->justification_ops_valid = in_sd->justification_ops_valid;
	in_new_sd->sort_valid = false;
	in_new_sd->upos = in_sd->upos;
	in_new_sd->uthk = in_sd->uthk;
	in_new_sd->runs.clear();
	in_new_sd->runs_dirty = true;
}

// Takes the substring's text and finds which of the parent's spans it covers.
void TextSystemAdvanced::_set_substr_text(const SubstrCopy &in_copy) const {
	ShapedTextDataAdvanced *line = in_copy.line;
	line->text = in_copy.source->text.substr(in_copy.start - in_copy.source->start, in_copy.length);
	line->utf16 = line->text.utf16();
	line->script_iter = heap_new(ScriptIterator(line->text, 0, line->text.length()));

	const int span_count = in_copy.source->spans.size();
	line->first_span = 0;
	line->last_span = span_count - 1;
	for (int i = 0; i < span_count; i++) {
		const ShapedTextDataAdvanced::Span &span = in_copy.source->spans[i];
		if (span.end <= in_copy.start) {
			line->first_span = i + 1;
		} else if (span.start >= in_copy.start + in_copy.length) {
			line->last_span = i - 1;
			break;
		}
	}
}

// Copies the glyphs of one BiDi range in the order they are drawn.
bool TextSystemAdvanced::_try_append_bidi_range(const SubstrCopy &in_copy, int in_paragraph, const Vector3i &in_range) const {
	const ShapedTextDataAdvanced *sd = in_copy.source;
	const int range_start = _convert_pos_inv(sd, in_range.x);
	const int start = MAX(0, _convert_pos_inv(sd, in_copy.start) - range_start);
	const int end = MIN(_convert_pos_inv(sd, in_copy.start + in_copy.length), _convert_pos_inv(sd, in_range.y)) - range_start;
	RETURN_VALUE_IF_MSG((start < 0 || end - start > in_copy.line->utf16.length()), false, "Invalid BiDi override range.");

	UBiDi *bidi = nullptr;
	if (sd->bidi_iter[in_paragraph]) {
		bidi = _open_line_bidi(sd, BidiLine{ in_paragraph, start, end, static_cast<Direction>(in_range.z), range_start });
	}
	in_copy.line->bidi_iter.push_back(bidi);

	UErrorCode err = U_ZERO_ERROR;
	int run_count = 1;
	if (bidi) {
		run_count = ubidi_countRuns(bidi, &err);
		if (U_FAILURE(err)) {
			PRINT_ERROR(u_errorName(err));
		}
	}
	for (int i = 0; i < run_count; i++) {
		int32_t run_start = 0;
		int32_t run_length = end - start;
		if (bidi) {
			ubidi_getVisualRun(bidi, i, &run_start, &run_length);
		}
		const int first = range_start + start + run_start;
		_append_visual_run(in_copy, _convert_pos(sd, first), _convert_pos(sd, first + run_length));
	}
	return true;
}

void TextSystemAdvanced::_append_visual_run(const SubstrCopy &in_copy, int32_t in_run_start, int32_t in_run_end) const {
	const int size = in_copy.source->glyphs.size();
	const Glyph *glyphs = in_copy.source->glyphs.ptr();
	FontMetrics metrics;
	in_copy.line->glyphs.reserve(in_copy.line->glyphs.size() + MIN(size, in_run_end - in_run_start));
	for (int i = 0; i < size; i++) {
		// An empty glyph at the end of the run belongs to the next one.
		const int empty = glyphs[i].start == glyphs[i].end ? 1 : 0;
		if (glyphs[i].start >= in_run_start && glyphs[i].end <= in_run_end - empty) {
			_append_substr_glyph(in_copy, glyphs[i], metrics);
		}
	}
}

void TextSystemAdvanced::_append_substr_glyph(const SubstrCopy &in_copy, const Glyph &in_glyph, FontMetrics &io_metrics) const {
	ShapedTextDataAdvanced *line = in_copy.line;
	Glyph glyph = in_glyph;
	if (glyph.span_index >= 0) {
		glyph.span_index -= line->first_span;
	}
	if (glyph.end == in_copy.start + in_copy.length && (glyph.flags & GRAPHEME_IS_SOFT_HYPHEN) == GRAPHEME_IS_SOFT_HYPHEN) {
		_show_soft_hyphen(in_copy, glyph);
	}

	const int span = glyph.span_index + line->first_span;
	if ((glyph.flags & GRAPHEME_IS_EMBEDDED_OBJECT) == GRAPHEME_IS_EMBEDDED_OBJECT && span >= 0 && span < in_copy.source->spans.size()) {
		const Variant key = in_copy.source->spans[span].embedded_key;
		if (key != Variant()) {
			_place_substr_object(in_copy, key);
		}
	} else {
		_grow_substr_metrics(in_copy, glyph, io_metrics);
		line->width += glyph.advance * glyph.repeat;
	}

	// The first glyph of a line may not reach left of it.
	if (line->glyphs.is_empty() && glyph.x_off < 0.0) {
		glyph.advance += -glyph.x_off;
		glyph.x_off = 0.0;
	}
	line->glyphs.push_back(glyph);
}

// Zero when the font has no hyphen, otherwise the glyph now drawn with it.
uint32_t TextSystemAdvanced::_try_hyphen_font(Glyph &io_glyph, const RID &in_font) const {
	const uint32_t index = font_get_glyph_index(in_font, io_glyph.font_size, 0x00ad, 0);
	if (index != 0) {
		io_glyph.font_rid = in_font;
	}
	return index;
}

// A soft hyphen ending a line is drawn, so it needs a font that has the glyph.
void TextSystemAdvanced::_show_soft_hyphen(const SubstrCopy &in_copy, Glyph &io_glyph) const {
	uint32_t index = font_get_glyph_index(io_glyph.font_rid, io_glyph.font_size, 0x00ad, 0);
	if (index == 0) {
		const ShapedTextDataAdvanced::Span &span = in_copy.source->spans[io_glyph.span_index + in_copy.line->first_span];
		for (int i = 0; i < span.fonts.size() && index == 0; i++) {
			if (span.fonts[i] != io_glyph.font_rid) {
				index = _try_hyphen_font(io_glyph, span.fonts[i]);
			}
		}
	}
	if (index == 0 && io_glyph.font_rid.is_valid() && OS::get_singleton()->has_feature("system_fonts") && _font_is_allow_system_fallback(io_glyph.font_rid)) {
		const char32_t hyphen[] = { 0x00ad, 0 };
		const RID system_font = const_cast<TextSystemAdvanced *>(this)->_find_sys_font_for_text(io_glyph.font_rid, String(), String(), hyphen);
		if (system_font.is_valid()) {
			index = _try_hyphen_font(io_glyph, system_font);
		}
	}
	const int axis = in_copy.line->orientation == ORIENTATION_HORIZONTAL ? 0 : 1;
	const float advance = font_get_glyph_advance(io_glyph.font_rid, io_glyph.font_size, index)[axis];
	io_glyph.index = index;
	io_glyph.advance = advance;
}

// Puts an inline object at the current end of the line and returns the room it takes.
double TextSystemAdvanced::_place_object(ShapedTextDataAdvanced *in_sd, ShapedTextDataAdvanced::EmbeddedObject &io_object) const {
	const int axis = in_sd->orientation == ORIENTATION_HORIZONTAL ? 0 : 1;
	io_object.rect.position[axis] = in_sd->width;
	in_sd->width += io_object.rect.size[axis];
	return io_object.rect.size[axis];
}

void TextSystemAdvanced::_place_substr_object(const SubstrCopy &in_copy, const Variant &in_key) const {
	ShapedTextDataAdvanced::EmbeddedObject object = in_copy.source->objects[in_key];
	_place_object(in_copy.line, object);
	in_copy.line->objects[in_key] = object;
}

void TextSystemAdvanced::_grow_substr_metrics(const SubstrCopy &in_copy, const Glyph &in_glyph, FontMetrics &io_metrics) const {
	ShapedTextDataAdvanced *line = in_copy.line;
	if (in_glyph.font_rid.is_valid()) {
		_grow_by_font(line, in_glyph, io_metrics);
	} else if (line->preserve_invalid || (line->preserve_control && is_control(in_copy.source->text[in_glyph.start - in_copy.source->start]))) {
		_grow_by_hex_box(line, in_glyph);
	}
}

void TextSystemAdvanced::_grow_by_font(ShapedTextDataAdvanced *in_sd, const Glyph &in_glyph, FontMetrics &io_metrics) const {
	if (in_sd->orientation != ORIENTATION_HORIZONTAL) {
		const double half_width = Math::round(_font_get_glyph_advance(in_glyph.font_rid, in_glyph.font_size, in_glyph.index).x * 0.5);
		in_sd->ascent = MAX(in_sd->ascent, half_width);
		in_sd->descent = MAX(in_sd->descent, half_width);
		return;
	}
	if (io_metrics.font != in_glyph.font_rid || io_metrics.size != in_glyph.font_size) {
		io_metrics.font = in_glyph.font_rid;
		io_metrics.size = in_glyph.font_size;
		io_metrics.ascent = _font_get_ascent(in_glyph.font_rid, in_glyph.font_size) + _font_get_spacing(in_glyph.font_rid, SPACING_TOP);
		io_metrics.descent = _font_get_descent(in_glyph.font_rid, in_glyph.font_size) + _font_get_spacing(in_glyph.font_rid, SPACING_BOTTOM);
	}
	in_sd->ascent = MAX(in_sd->ascent, MAX(io_metrics.ascent, -in_glyph.y_off));
	in_sd->descent = MAX(in_sd->descent, MAX(io_metrics.descent, in_glyph.y_off));
}

// Room for the box of hex digits drawn in place of a missing glyph.
void TextSystemAdvanced::_grow_by_hex_box(ShapedTextDataAdvanced *in_sd, const Glyph &in_glyph) const {
	const Vector2 box = get_hex_code_box_size(in_glyph.font_size, in_glyph.index);
	if (in_sd->orientation == ORIENTATION_HORIZONTAL) {
		const double height = box.y;
		in_sd->ascent = MAX(in_sd->ascent, height * 0.85);
		in_sd->descent = MAX(in_sd->descent, height * 0.15);
	} else {
		const double half_width = Math::round(box.x * 0.5);
		in_sd->ascent = MAX(in_sd->ascent, half_width);
		in_sd->descent = MAX(in_sd->descent, half_width);
	}
}

bool TextSystemAdvanced::_shape_substr(ShapedTextDataAdvanced *in_new_sd, const ShapedTextDataAdvanced *in_sd, int64_t in_start, int64_t in_length_arg) const {
	if (in_new_sd->valid.is_set()) {
		return true;
	}

	_copy_substr_settings(in_new_sd, in_sd);
	if (in_length_arg > 0) {
		const SubstrCopy copy = { in_new_sd, in_sd, in_start, in_length_arg };
		_set_substr_text(copy);

		Vector<Vector3i> ranges = in_sd->bidi_override;
		if (ranges.is_empty()) {
			ranges.push_back(Vector3i(in_sd->start, in_sd->end, DIRECTION_INHERITED));
		}
		for (int i = 0; i < ranges.size(); i++) {
			const bool overlaps = ranges[i].x < in_start + in_length_arg && ranges[i].y > in_start;
			if (overlaps && !_try_append_bidi_range(copy, i, ranges[i])) {
				return false;
			}
		}
		_realign(in_new_sd);
	}
	in_new_sd->valid.set();

	return true;
}

RID TextSystemAdvanced::_shaped_text_get_parent(const RID &in_shaped) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, RID());

	MutexLock lock(sd->mutex);
	return sd->parent;
}

namespace {

// First and last glyph that justification may change.
struct GlyphSpan {
	int first = 0;
	int last = -1;
};

bool has_flags(const Glyph &in_glyph, int in_flags) {
	return (in_glyph.flags & in_flags) == in_flags;
}

bool is_break_glyph(const Glyph &in_glyph) {
	return !has_flags(in_glyph, TextSystem::GRAPHEME_IS_SOFT_HYPHEN) && (has_flags(in_glyph, TextSystem::GRAPHEME_IS_BREAK_HARD) || has_flags(in_glyph, TextSystem::GRAPHEME_IS_BREAK_SOFT));
}

bool is_edge_space(const Glyph &in_glyph) {
	return is_break_glyph(in_glyph) || (!has_flags(in_glyph, TextSystem::GRAPHEME_IS_SOFT_HYPHEN) && has_flags(in_glyph, TextSystem::GRAPHEME_IS_SPACE));
}

bool is_stretchable_space(const Glyph &in_glyph) {
	return in_glyph.count > 0 && !has_flags(in_glyph, TextSystem::GRAPHEME_IS_SOFT_HYPHEN) && has_flags(in_glyph, TextSystem::GRAPHEME_IS_SPACE) && !has_flags(in_glyph, TextSystem::GRAPHEME_IS_PUNCTUATION);
}

// Only the first glyph of an elongation run is repeated.
bool starts_elongation(const Glyph *in_glyphs, int in_index) {
	const Glyph &glyph = in_glyphs[in_index];
	return in_index > 0 && glyph.count > 0 && has_flags(glyph, TextSystem::GRAPHEME_IS_ELONGATION) && !has_flags(in_glyphs[in_index - 1], TextSystem::GRAPHEME_IS_ELONGATION);
}

// Justification starts after the last tab in reading order.
void limit_to_last_tab(const LocalVector<Glyph> &in_glyphs, bool in_left_to_right, GlyphSpan &io_span) {
	const int size = in_glyphs.size();
	for (int step = 0; step < size; step++) {
		const int i = in_left_to_right ? size - 1 - step : step;
		if (has_flags(in_glyphs[i], TextSystem::GRAPHEME_IS_TAB)) {
			(in_left_to_right ? io_span.first : io_span.last) = i;
			return;
		}
	}
}

// Gives spaces and breaks at both ends no width.
void collapse_edge_spaces(Glyph *io_glyphs, GlyphSpan &io_span, double &io_width) {
	const auto collapse = [&](Glyph &io_glyph) {
		io_width -= io_glyph.advance * io_glyph.repeat;
		io_glyph.advance = 0;
		return io_glyph.count;
	};
	while (io_span.first < io_span.last && is_edge_space(io_glyphs[io_span.first])) {
		io_span.first += collapse(io_glyphs[io_span.first]);
	}
	while (io_span.first < io_span.last && is_edge_space(io_glyphs[io_span.last])) {
		io_span.last -= collapse(io_glyphs[io_span.last]);
	}
}

// Leaves breaks at both ends as they are and justifies between them.
void skip_edge_breaks(const Glyph *in_glyphs, GlyphSpan &io_span) {
	while (io_span.first < io_span.last && is_break_glyph(in_glyphs[io_span.first])) {
		io_span.first += in_glyphs[io_span.first].count;
	}
	while (io_span.first < io_span.last && is_break_glyph(in_glyphs[io_span.last])) {
		io_span.last -= in_glyphs[io_span.last].count;
	}
}

// Repeats kashida glyphs so each run takes an equal share of the missing width.
void stretch_elongations(Glyph *io_glyphs, const GlyphSpan &in_span, double in_target, double &io_width) {
	int runs = 0;
	for (int i = in_span.first; i <= in_span.last; i++) {
		runs += starts_elongation(io_glyphs, i) ? 1 : 0;
	}
	if (runs == 0) {
		return;
	}
	const double share = (in_target - io_width) / runs;
	for (int i = in_span.first; i <= in_span.last; i++) {
		Glyph &glyph = io_glyphs[i];
		if (!starts_elongation(io_glyphs, i) || glyph.advance <= 0) {
			continue;
		}
		const int count = share / glyph.advance;
		const int previous = glyph.repeat;
		glyph.repeat = has_flags(glyph, TextSystem::GRAPHEME_IS_VIRTUAL) ? CLAMP(count, 0, 255) : CLAMP(count + 1, 1, 255);
		io_width += (glyph.repeat - previous) * glyph.advance;
	}
}

// Widens or narrows each space by an equal share of the missing width.
void stretch_spaces(Glyph *io_glyphs, const GlyphSpan &in_span, double in_target, double &io_width) {
	int spaces = 0;
	for (int i = in_span.first; i <= in_span.last; i++) {
		spaces += is_stretchable_space(io_glyphs[i]) ? 1 : 0;
	}
	if (spaces == 0) {
		return;
	}
	const double share = (in_target - io_width) / spaces;
	double carried = 0; // Width lost to float rounding.
	for (int i = in_span.first; i <= in_span.last; i++) {
		Glyph &glyph = io_glyphs[i];
		if (!is_stretchable_space(glyph)) {
			continue;
		}
		const double previous = glyph.advance;
		// Virtual spaces may close up. Real ones keep a tenth of the font size.
		const double smallest = has_flags(glyph, TextSystem::GRAPHEME_IS_VIRTUAL) ? 0.0 : 0.1 * glyph.font_size;
		const double wanted = MAX(glyph.advance + share, smallest);
		glyph.advance = wanted;
		carried += (wanted - glyph.advance);
		if (carried >= 1.0) {
			glyph.advance++;
			carried -= 1.0;
		} else if (carried <= -1.0) {
			glyph.advance = MAX(glyph.advance - 1, 0);
			carried += 1.0;
		}
		io_width += (glyph.advance - previous);
	}
}

} // namespace

double TextSystemAdvanced::_shaped_text_fit_to_width(const RID &in_shaped, double in_width_arg, BitField<TextSystem::JustificationFlag> in_jst_flags) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		_shaped_text_shape(in_shaped);
	}
	if (!sd->justification_ops_valid) {
		_shaped_text_update_justification_ops(in_shaped);
	}
	sd->fit_width_minimum_reached = false;

	GlyphSpan span = { 0, int(sd->glyphs.size()) - 1 };
	if (in_jst_flags.has_flag(JUSTIFICATION_AFTER_LAST_TAB)) {
		limit_to_last_tab(sd->glyphs, sd->para_direction == DIRECTION_LTR, span);
	}

	// An ellipsis ends the justified part, and the trimmed width is the one to fill.
	const bool keeps_ellipsis = in_jst_flags.has_flag(JUSTIFICATION_CONSTRAIN_ELLIPSIS);
	double width = sd->width;
	if (keeps_ellipsis) {
		const int trim_pos = sd->overrun_trim_data.trim_pos;
		if (trim_pos < 0) {
			return Math::ceil(sd->width);
		}
		(sd->para_direction == DIRECTION_RTL ? span.first : span.last) = trim_pos;
		width = sd->width_trimmed;
	}

	Glyph *glyphs = sd->glyphs.ptr();
	if (in_jst_flags.has_flag(JUSTIFICATION_TRIM_EDGE_SPACES)) {
		collapse_edge_spaces(glyphs, span, width);
	} else {
		skip_edge_breaks(glyphs, span);
	}
	if (in_jst_flags.has_flag(JUSTIFICATION_KASHIDA)) {
		stretch_elongations(glyphs, span, in_width_arg, width);
	}
	if (in_jst_flags.has_flag(JUSTIFICATION_WORD_BOUND)) {
		stretch_spaces(glyphs, span, in_width_arg, width);
	}

	if (Math::floor(in_width_arg) < Math::floor(width)) {
		sd->fit_width_minimum_reached = true;
	}
	if (!keeps_ellipsis) {
		sd->width = width;
	}
	_update_object_offsets(sd);

	return Math::ceil(width);
}

// Justification changes the advances after the shaper placed the objects, so each offset is summed again.
void TextSystemAdvanced::_update_object_offsets(ShapedTextDataAdvanced *in_sd) const {
	if (in_sd->objects.is_empty()) {
		return;
	}
	const ShapedTextDataAdvanced *span_sd = in_sd->parent != RID() ? shaped_owner.get_or_null(in_sd->parent) : in_sd;
	RETURN_IF_NULL(span_sd);

	const int span_size = span_sd->spans.size();
	double offset = 0.0;
	for (const Glyph &gl : in_sd->glyphs) {
		const int span_index = gl.span_index + in_sd->first_span;
		if ((gl.flags & GRAPHEME_IS_EMBEDDED_OBJECT) == GRAPHEME_IS_EMBEDDED_OBJECT && span_index >= 0 && span_index < span_size) {
			ShapedTextDataAdvanced::EmbeddedObject *object = in_sd->objects.getptr(span_sd->spans[span_index].embedded_key);
			if (object) {
				(in_sd->orientation == ORIENTATION_HORIZONTAL ? object->rect.position.x : object->rect.position.y) = offset;
			}
			offset += gl.advance;
		} else {
			offset += gl.advance * gl.repeat;
		}
	}
}

// Widens each tab, in reading order, to reach the next stop.
void TextSystemAdvanced::_stretch_tabs(ShapedTextDataAdvanced *in_sd, const PackedFloat32Array &in_tab_stops) const {
	const int size = in_sd->glyphs.size();
	const bool left_to_right = in_sd->para_direction == DIRECTION_LTR;
	Glyph *glyphs = in_sd->glyphs.ptr();
	int next_stop = 0;
	double column = 0.0; // Width since the last tab.
	for (int step = 0; step < size; step++) {
		Glyph &glyph = glyphs[left_to_right ? step : size - 1 - step];
		if ((glyph.flags & GRAPHEME_IS_TAB) != GRAPHEME_IS_TAB) {
			column += glyph.advance * glyph.repeat;
			continue;
		}
		double reached = 0.0;
		while (reached <= column) {
			reached += in_tab_stops[next_stop];
			next_stop = (next_stop + 1) % in_tab_stops.size();
		}
		const double previous = glyph.advance;
		glyph.advance = reached - column;
		in_sd->width += glyph.advance - previous;
		column = 0;
	}
}

double TextSystemAdvanced::_shaped_text_tab_align(const RID &in_shaped, const PackedFloat32Array &in_tab_stops) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		_shaped_text_shape(in_shaped);
	}
	if (!sd->line_breaks_valid) {
		_shaped_text_update_breaks(in_shaped);
	}

	for (const float stop : in_tab_stops) {
		if (stop <= 0) {
			return 0.0;
		}
	}
	if (!in_tab_stops.is_empty()) {
		_stretch_tabs(sd, in_tab_stops);
	}
	_update_object_offsets(sd);

	return 0.0;
}

// The font each platform draws emoji with.
static String emoji_font_name() {
#if defined(MACOS_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
	return "Apple Color Emoji";
#elif defined(WINDOWS_ENABLED)
	return "Segoe UI Emoji";
#else
	return "Noto Color Emoji";
#endif
}

// The style a system font should match, taken from the font that falls back to it.
TextSystemAdvanced::SystemFontRequest TextSystemAdvanced::_system_font_request(const RID &in_fdef) const {
	SystemFontRequest request;
	request.name = _font_get_name(in_fdef);
	request.italic = BitField<FontStyle>(_font_get_style(in_fdef)).has_flag(TextSystem::FONT_ITALIC);
	request.weight = _font_get_weight(in_fdef);
	request.stretch = _font_get_stretch(in_fdef);
	request.variation = _font_get_variation_coordinates(in_fdef);
	request.weight_tag = _name_to_tag("weight");
	request.width_tag = _name_to_tag("width");
	request.italic_tag = _name_to_tag("italic");
	if (request.variation.has(request.weight_tag)) {
		request.weight = request.variation[request.weight_tag].operator int();
	}
	if (request.variation.has(request.width_tag)) {
		request.stretch = request.variation[request.width_tag].operator int();
	}
	if (request.variation.has(request.italic_tag) && request.variation[request.italic_tag].operator int() == 1) {
		request.italic = true;
	}
	return request;
}

// Takes a face that scores at least as well. True once a face matches exactly.
bool TextSystemAdvanced::BestFace::offer(int in_index, int in_score) {
	if (in_score >= score) {
		score = in_score;
		index = in_index;
	}
	return score == EXACT;
}

int TextSystemAdvanced::_style_score(const RID &in_face, const SystemFontRequest &in_request) const {
	int score = (20 - Math::abs(_font_get_weight(in_face) - in_request.weight) / 50);
	score += (20 - Math::abs(_font_get_stretch(in_face) - in_request.stretch) / 10);
	if (BitField<FontStyle>(_font_get_style(in_face)).has_flag(TextSystem::FONT_ITALIC) == in_request.italic) {
		score += 30;
	}
	return score;
}

RID TextSystemAdvanced::_find_cached_face(const SystemFontKey &in_key, const SystemFontRequest &in_request, char32_t in_char) const {
	if (!system_fonts.has(in_key)) {
		return RID();
	}
	const SystemFontCache &cache = system_fonts[in_key];
	BestFace best;
	for (int i = 0; i < cache.var.size(); i++) {
		const RID &face = cache.var[i].rid;
		if (_font_has_char(face, in_char) && best.offer(i, _style_score(face, in_request))) {
			break;
		}
	}
	return best.index == -1 ? RID() : cache.var[best.index].rid;
}

// Picks the closest face of a font collection.
TextSystemAdvanced::BestFace TextSystemAdvanced::_best_collection_face(const RID &in_font, const SystemFontRequest &in_request, char32_t in_char) {
	BestFace best;
	for (int i = 0; i < _font_get_face_count(in_font); i++) {
		_font_set_face_index(in_font, i);
		if (_font_has_char(in_font, in_char) && best.offer(i, _style_score(in_font, in_request))) {
			break;
		}
	}
	return best;
}

// Moves a variable font's axes towards the requested style.
void TextSystemAdvanced::_match_variation_axes(const RID &in_font, const SystemFontRequest &in_request, Dictionary &io_variation) {
	const Dictionary axes = _font_supported_variation_list(in_font);
	if (axes.has(in_request.width_tag)) {
		io_variation[in_request.width_tag] = in_request.stretch;
		_font_set_stretch(in_font, in_request.stretch);
	}
	if (axes.has(in_request.weight_tag)) {
		io_variation[in_request.weight_tag] = in_request.weight;
		_font_set_weight(in_font, in_request.weight);
	}
	if (in_request.italic && axes.has(in_request.italic_tag)) {
		io_variation[in_request.italic_tag] = 1;
		_font_set_style(in_font, _font_get_style(in_font) | TextSystem::FONT_ITALIC);
	}
}

// Color and bitmap fonts cannot be drawn from a distance field.
bool TextSystemAdvanced::_suits_msdf(const RID &in_font) const {
#ifdef MODULE_FREETYPE_ENABLED
	FontAdvanced *fd = _get_font_data(in_font);
	if (fd) {
		MutexLock lock(fd->mutex);
		FontForSizeAdvanced *cache = nullptr;
		if (_ensure_cache_for_size(fd, _get_size(fd, 16), cache) && cache && (FT_HAS_COLOR(fd->face) || !FT_IS_SCALABLE(fd->face))) {
			return false;
		}
	}
#endif
	return true;
}

// Gives a system font the settings of the font it stands in for.
void TextSystemAdvanced::_configure_system_font(const RID &in_font, const SystemFontKey &in_key, const Dictionary &in_variation) {
	const bool msdf = in_key.msdf && _suits_msdf(in_font);
	_font_set_antialiasing(in_font, in_key.antialiasing);
	_font_set_disable_embedded_bitmaps(in_font, in_key.disable_embedded_bitmaps);
	_font_set_generate_mipmaps(in_font, in_key.mipmaps);
	_font_set_multichannel_signed_distance_field(in_font, msdf);
	_font_set_msdf_pixel_range(in_font, in_key.msdf_range);
	_font_set_msdf_size(in_font, in_key.msdf_source_size);
	_font_set_fixed_size(in_font, in_key.fixed_size);
	_font_set_force_autohinter(in_font, in_key.force_autohinter);
	_font_set_hinting(in_font, in_key.hinting);
	_font_set_subpixel_positioning(in_font, in_key.subpixel_positioning);
	_font_set_keep_rounding_remainders(in_font, in_key.keep_rounding_remainders);
	_font_set_variation_coordinates(in_font, in_variation);
	_font_set_embolden(in_font, in_key.embolden);
	_font_set_transform(in_font, in_key.transform);
	for (const SpacingType spacing : { SPACING_TOP, SPACING_BOTTOM, SPACING_SPACE, SPACING_GLYPH }) {
		_font_set_spacing(in_font, spacing, in_key.extra_spacing[spacing]);
	}
}

// Loads a font file and picks its face. Invalid when no face has the character.
RID TextSystemAdvanced::_load_system_face(const SystemFontKey &in_key, const SystemFontRequest &in_request, char32_t in_char) {
	const String &path = in_key.font_name;
	if (!system_font_data.has(path)) {
		system_font_data[path] = FileAccess::get_file_as_bytes(path);
	}
	const PackedByteArray &data = system_font_data[path];

	SystemFontCacheRec record;
	record.rid = _create_font();
	_font_set_data_ptr(record.rid, data.ptr(), data.size());
	if (!_font_validate(record.rid)) {
		_free_rid(record.rid);
		return RID();
	}
	const BestFace best = _best_collection_face(record.rid, in_request, in_char);
	if (best.index == -1) {
		_free_rid(record.rid);
		return RID();
	}
	_font_set_face_index(record.rid, best.index);
	record.index = best.index;

	Dictionary variation = in_request.variation;
	if (best.score != BestFace::EXACT) {
		_match_variation_axes(record.rid, in_request, variation);
	}
	_configure_system_font(record.rid, in_key, variation);

	if (!system_fonts.has(in_key)) {
		system_fonts[in_key].max_var = _font_get_face_count(record.rid);
	}
	system_fonts[in_key].var.push_back(record);
	return record.rid;
}

RID TextSystemAdvanced::_find_sys_font_for_text(const RID &in_fdef, const String &in_script_code, const String &in_language, const String &in_text) {
	SystemFontRequest request = _system_font_request(in_fdef);
	if (in_script_code == "Zsye") {
		request.name = emoji_font_name();
	}
	const String locale = in_language.is_empty() ? TranslationSystem::get_singleton()->get_tool_locale() : in_language;
	const PackedStringArray paths = OS::get_singleton()->get_system_font_path_for_text(request.name, in_text, locale, in_script_code, request.weight, request.stretch, request.italic);
	for (const String &path : paths) {
		const SystemFontKey key(path, request.italic, request.weight, request.stretch, in_fdef, this);
		const RID cached = _find_cached_face(key, request, in_text[0]);
		if (cached.is_valid()) {
			return cached;
		}
		// Every face of this file has been loaded already.
		if (system_fonts.has(key) && system_fonts[key].max_var == system_fonts[key].var.size()) {
			continue;
		}
		const RID loaded = _load_system_face(key, request, in_text[0]);
		if (loaded.is_valid()) {
			return loaded;
		}
	}
	return RID();
}

struct TextSystemAdvanced::TrimRequest {
	double max_width;
	bool add_ellipsis;
	bool per_word;
	bool enforce_ellipsis;
	bool short_string_ellipsis;

	bool forces_ellipsis() const {
		return enforce_ellipsis || short_string_ellipsis;
	}
};

// The glyphs that draw the ellipsis and the space in front of it.
struct TextSystemAdvanced::EllipsisGlyphs {
	RID dot_font;
	int32_t dot_index = -1;
	Vector2 dot_advance;
	int dot_repeat = 3; // One when a font has the ellipsis character.
	RID space_font;
	int32_t space_index = -1;
	Vector2 space_advance;
	int font_size = 0;
};

namespace {

constexpr int MIN_CHARACTERS_BEFORE_ELLIPSIS = 6;

// Walks back from the far end of a line until what is left fits.
class TrimSearch {
	const double max_width;
	const bool add_ellipsis;
	const bool forces_ellipsis;
	const bool per_word;
	int last_cut = -1; // Last place the line could end with an ellipsis.
	int last_bare_cut = -1; // Last place it could end without one.
	double bare_width = 0;

	// True when this glyph settles where the line ends.
	bool _try_cut(const Glyph &in_glyph, int in_index, bool in_long_enough) {
		if (!in_long_enough && last_bare_cut != -1) {
			trim_pos = last_bare_cut;
			ellipsis_pos = -1;
			width = bare_width;
			return true;
		}
		const bool may_cut = !(per_word && in_long_enough) || has_flags(in_glyph, TextSystem::GRAPHEME_IS_BREAK_SOFT);
		if (!forces_ellipsis && width <= max_width && last_bare_cut == -1 && may_cut) {
			last_bare_cut = in_index;
			bare_width = width;
		}
		const bool shows_ellipsis = (in_long_enough && add_ellipsis) || forces_ellipsis;
		if (!(width + (shows_ellipsis ? ellipsis_width : 0) <= max_width)) {
			return false;
		}
		if (may_cut) {
			last_cut = in_index;
		}
		if (last_cut == -1) {
			return false;
		}
		trim_pos = last_cut;
		if (add_ellipsis && (in_long_enough || forces_ellipsis) && width - ellipsis_width <= max_width) {
			ellipsis_pos = trim_pos;
		}
		return true;
	}

public:
	int ellipsis_width = 0;
	double width = 0;
	int trim_pos = 0;
	int ellipsis_pos = -1;

	TrimSearch(double in_max_width, bool in_add_ellipsis, bool in_forces_ellipsis, bool in_per_word) :
			max_width(in_max_width), add_ellipsis(in_add_ellipsis), forces_ellipsis(in_forces_ellipsis), per_word(in_per_word) {}

	void run(const LocalVector<Glyph> &in_glyphs, bool in_rtl) {
		const int size = in_glyphs.size();
		bare_width = width;
		// A right to left line never cuts at its last glyph.
		const int steps = in_rtl ? size - 1 : size;
		for (int step = 0; step < steps; step++) {
			const int i = in_rtl ? step : size - 1 - step;
			const Glyph &glyph = in_glyphs[i];
			if (!in_rtl) {
				width -= glyph.advance * glyph.repeat;
			}
			const int characters_left = in_rtl ? size - 1 - i : i;
			if (glyph.count > 0 && _try_cut(glyph, i, characters_left >= MIN_CHARACTERS_BEFORE_ELLIPSIS)) {
				return;
			}
			if (in_rtl) {
				width -= glyph.advance * glyph.repeat;
			}
		}
	}
};

Glyph make_virtual_glyph(const RID &in_font, int in_font_size, int32_t in_index, float in_advance) {
	Glyph glyph;
	glyph.count = 1;
	glyph.advance = in_advance;
	glyph.index = in_index;
	glyph.font_rid = in_font;
	glyph.font_size = in_font_size;
	return glyph;
}

} // namespace

// The span's first font that can draw the character, or else a system font.
RID TextSystemAdvanced::_find_fallback_font(const ShapedTextDataAdvanced::Span &in_span, char32_t in_char) {
	const Array &fonts = in_span.fonts;
	for (int i = 0; i < fonts.size(); i++) {
		if (_font_has_char(fonts[i], in_char)) {
			return fonts[i];
		}
	}
	if (!OS::get_singleton()->has_feature("system_fonts") || fonts.is_empty() || !_font_is_allow_system_fallback(fonts[0])) {
		return RID();
	}
	const char32_t text[] = { in_char, 0 };
	return _find_sys_font_for_text(fonts[0], String(), in_span.language, text);
}

// Takes the ellipsis character where a font has it, and three dots where none does.
void TextSystemAdvanced::_choose_dot_font(const ShapedTextDataAdvanced::Span &in_span, char32_t in_ellipsis, EllipsisGlyphs &io_glyphs) {
	const RID last_font = io_glyphs.dot_font;
	if (_font_has_char(last_font, in_ellipsis)) {
		io_glyphs.dot_repeat = 1;
		return;
	}
	const RID ellipsis_font = _find_fallback_font(in_span, in_ellipsis);
	if (ellipsis_font.is_valid()) {
		io_glyphs.dot_font = ellipsis_font;
		io_glyphs.dot_repeat = 1;
		return;
	}
	if (_font_has_char(last_font, '.')) {
		return;
	}
	const RID dot_font = _find_fallback_font(in_span, '.');
	if (dot_font.is_valid()) {
		io_glyphs.dot_font = dot_font;
	}
}

// Fonts follow the line's last glyph where they can.
TextSystemAdvanced::EllipsisGlyphs TextSystemAdvanced::_choose_ellipsis(const ShapedTextDataAdvanced *in_sd, const TrimRequest &in_request) {
	const Glyph &last = in_sd->glyphs[in_sd->glyphs.size() - 1];
	const ShapedTextDataAdvanced::Span &span = in_sd->spans[in_sd->spans.size() - 1];
	const bool wanted = in_request.add_ellipsis || in_request.forces_ellipsis();

	EllipsisGlyphs glyphs;
	glyphs.font_size = last.font_size;
	glyphs.dot_font = last.font_rid;
	if (wanted) {
		_choose_dot_font(span, in_sd->el_char, glyphs);
	}
	glyphs.space_font = last.font_rid;
	if (!_font_has_char(glyphs.space_font, ' ')) {
		for (int i = 0; i < span.fonts.size(); i++) {
			if (_font_has_char(span.fonts[i], ' ')) {
				glyphs.space_font = span.fonts[i];
				break;
			}
		}
	}

	if (wanted && glyphs.dot_font.is_valid()) {
		glyphs.dot_index = _font_get_glyph_index(glyphs.dot_font, glyphs.font_size, glyphs.dot_repeat == 1 ? in_sd->el_char : U'.', 0);
		glyphs.dot_advance = _font_get_glyph_advance(glyphs.dot_font, glyphs.font_size, glyphs.dot_index);
	}
	if (glyphs.space_font.is_valid()) {
		glyphs.space_index = _font_get_glyph_index(glyphs.space_font, glyphs.font_size, ' ', 0);
		glyphs.space_advance = _font_get_glyph_advance(glyphs.space_font, glyphs.font_size, glyphs.space_index);
	}
	return glyphs;
}

int TextSystemAdvanced::_measure_ellipsis(const ShapedTextDataAdvanced *in_sd, const EllipsisGlyphs &in_glyphs, const TrimRequest &in_request) const {
	if (!in_request.add_ellipsis || !in_glyphs.space_font.is_valid()) {
		return 0;
	}
	return in_glyphs.dot_repeat * in_glyphs.dot_advance.x + in_sd->extra_spacing[SPACING_GLYPH] + _font_get_spacing(in_glyphs.dot_font, SPACING_GLYPH) + (in_request.per_word ? in_glyphs.space_advance.x : 0);
}

// Sets the ellipsis off from the word it follows.
void TextSystemAdvanced::_append_ellipsis_space(ShapedTextDataAdvanced *in_sd, const EllipsisGlyphs &in_glyphs) const {
	Glyph glyph = make_virtual_glyph(in_glyphs.space_font, in_glyphs.font_size, in_glyphs.space_index, in_glyphs.space_advance.x);
	glyph.flags = GRAPHEME_IS_SPACE | GRAPHEME_IS_BREAK_SOFT | GRAPHEME_IS_VIRTUAL | (in_sd->para_direction == DIRECTION_RTL ? GRAPHEME_IS_RTL : 0);
	in_sd->overrun_trim_data.ellipsis_glyph_buf.append(glyph);
}

void TextSystemAdvanced::_append_ellipsis_dots(ShapedTextDataAdvanced *in_sd, const EllipsisGlyphs &in_glyphs) const {
	Glyph glyph = make_virtual_glyph(in_glyphs.dot_font, in_glyphs.font_size, in_glyphs.dot_index, in_glyphs.dot_advance.x);
	glyph.repeat = in_glyphs.dot_repeat;
	glyph.flags = GRAPHEME_IS_PUNCTUATION | GRAPHEME_IS_VIRTUAL | (in_sd->para_direction == DIRECTION_RTL ? GRAPHEME_IS_RTL : 0);
	in_sd->overrun_trim_data.ellipsis_glyph_buf.append(glyph);
}

// Finds where the line ends and stores what to draw after it.
void TextSystemAdvanced::_trim_line(ShapedTextDataAdvanced *in_sd, const TrimRequest &in_request) {
	const EllipsisGlyphs ellipsis = _choose_ellipsis(in_sd, in_request);
	const bool rtl = in_sd->para_direction == DIRECTION_RTL;
	const bool forced = in_request.forces_ellipsis();
	const int size = in_sd->glyphs.size();

	TrimSearch search(in_request.max_width, in_request.add_ellipsis, forced, in_request.per_word);
	search.ellipsis_width = _measure_ellipsis(in_sd, ellipsis, in_request);
	search.width = in_sd->width;
	search.trim_pos = rtl ? size : 0;
	search.ellipsis_pos = forced ? 0 : -1;
	if (forced && search.width + search.ellipsis_width <= in_request.max_width) {
		search.trim_pos = -1;
		search.ellipsis_pos = rtl ? 0 : size;
	} else {
		search.run(in_sd->glyphs, rtl);
	}

	TrimData &trim = in_sd->overrun_trim_data;
	trim.trim_pos = search.trim_pos;
	trim.ellipsis_pos = search.ellipsis_pos;
	if (search.trim_pos == 0 && forced && in_request.add_ellipsis) {
		trim.ellipsis_pos = 0;
	}
	if (!(search.trim_pos >= 0 && in_sd->width > in_request.max_width) && !forced) {
		return;
	}
	if (in_request.add_ellipsis && (search.ellipsis_pos > 0 || forced)) {
		if (in_request.per_word && search.ellipsis_pos > 0) {
			_append_ellipsis_space(in_sd, ellipsis);
		}
		if (ellipsis.dot_index != 0) {
			_append_ellipsis_dots(in_sd, ellipsis);
		}
	}
	in_sd->text_trimmed = true;
	in_sd->width_trimmed = search.width + ((search.ellipsis_pos != -1) ? search.ellipsis_width : 0);
}

void TextSystemAdvanced::_shaped_text_overrun_trim_to_width(const RID &in_shaped_line, double in_width_arg, BitField<TextSystem::TextOverrunFlag> in_trim_flags) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped_line);
	RETURN_IF_NULL_MSG(sd, "ShapedTextDataAdvanced invalid.");

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		_shaped_text_shape(in_shaped_line);
	}
	if (!sd->line_breaks_valid) {
		_shaped_text_update_breaks(in_shaped_line);
	}

	sd->text_trimmed = false;
	sd->overrun_trim_data.ellipsis_glyph_buf.clear();

	const TrimRequest request = {
		in_width_arg,
		in_trim_flags.has_flag(OVERRUN_ADD_ELLIPSIS),
		in_trim_flags.has_flag(OVERRUN_TRIM_WORD_ONLY),
		in_trim_flags.has_flag(OVERRUN_ENFORCE_ELLIPSIS),
		in_trim_flags.has_flag(OVERRUN_SHORT_STRING_ELLIPSIS),
	};
	const bool trims = (in_trim_flags & OVERRUN_TRIM) != OVERRUN_NO_TRIM;
	const bool overruns = sd->width > in_width_arg || request.enforce_ellipsis;
	if (!trims || !overruns || sd->glyphs.is_empty() || in_width_arg <= 0) {
		sd->overrun_trim_data.trim_pos = -1;
		sd->overrun_trim_data.ellipsis_pos = -1;
		return;
	}
	if (in_trim_flags.has_flag(OVERRUN_JUSTIFICATION_AWARE) && !sd->fit_width_minimum_reached) {
		return;
	}

	// A substring takes its parent's spans to choose fonts from.
	if (sd->parent != RID()) {
		const ShapedTextDataAdvanced *parent = shaped_owner.get_or_null(sd->parent);
		RETURN_IF(!parent || !parent->valid.is_set());
		sd->spans = parent->spans;
	}
	if (!sd->spans.is_empty()) {
		_trim_line(sd, request);
	}
}

int64_t TextSystemAdvanced::_shaped_text_get_trim_pos(const RID &in_shaped) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL_MSG(sd, -1, "ShapedTextDataAdvanced invalid.");

	MutexLock lock(sd->mutex);
	return sd->overrun_trim_data.trim_pos;
}

int64_t TextSystemAdvanced::_shaped_text_get_ellipsis_pos(const RID &in_shaped) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL_MSG(sd, -1, "ShapedTextDataAdvanced invalid.");

	MutexLock lock(sd->mutex);
	return sd->overrun_trim_data.ellipsis_pos;
}

const Glyph *TextSystemAdvanced::_shaped_text_get_ellipsis_glyphs(const RID &in_shaped) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL_MSG(sd, nullptr, "ShapedTextDataAdvanced invalid.");

	MutexLock lock(sd->mutex);
	return sd->overrun_trim_data.ellipsis_glyph_buf.ptr();
}

int64_t TextSystemAdvanced::_shaped_text_get_ellipsis_glyph_count(const RID &in_shaped) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL_MSG(sd, 0, "ShapedTextDataAdvanced invalid.");

	MutexLock lock(sd->mutex);
	return sd->overrun_trim_data.ellipsis_glyph_buf.size();
}

// Adds the positions where one user visible character ends, within a text range.
void TextSystemAdvanced::_append_characters(ShapedTextDataAdvanced *in_sd, const String &in_language, const Vector2i &in_range, int &io_previous) const {
	const String locale = in_language.is_empty() ? TranslationSystem::get_singleton()->get_tool_locale() : in_language;
	// ICU counts in UTF-16. The end is clamped to stay inside the buffer.
	const int64_t first = MIN(_convert_pos_inv(in_sd, in_range.x), int64_t(in_sd->utf16.length()));
	const int64_t end = CLAMP(_convert_pos_inv(in_sd, in_range.y), first, int64_t(in_sd->utf16.length()));
	UErrorCode err = U_ZERO_ERROR;
	UBreakIterator *iterator = ubrk_open(UBRK_CHARACTER, locale.ascii().get_data(), in_sd->utf16.get_data() + first, end - first, &err);
	if (U_FAILURE(err)) {
		for (int i = in_range.x; i < in_range.y; i++) {
			if (io_previous != i) {
				in_sd->chars.push_back(i + 1 + in_sd->start);
			}
			io_previous = i;
		}
		return;
	}
	while (ubrk_next(iterator) != UBRK_DONE) {
		const int position = _convert_pos(in_sd, first + ubrk_current(iterator)) + in_sd->start;
		if (io_previous != position) {
			in_sd->chars.push_back(position);
		}
		io_previous = position;
	}
	ubrk_close(iterator);
}

void TextSystemAdvanced::_update_chars(ShapedTextDataAdvanced *in_sd) const {
	if (in_sd->chars_valid) {
		return;
	}
	in_sd->chars.clear();
	if (in_sd->parent != RID()) {
		const ShapedTextDataAdvanced *parent = shaped_owner.get_or_null(in_sd->parent);
		RETURN_IF(!parent || !parent->valid.is_set());
		in_sd->spans = parent->spans;
	}

	const Vector<ShapedTextDataAdvanced::Span> &spans = in_sd->spans;
	int previous = -1;
	for (int i = 0; i < spans.size() && spans[i].start <= in_sd->end; i++) {
		if (spans[i].end < in_sd->start) {
			continue;
		}
		const int start = MAX(0, spans[i].start - in_sd->start);
		const String language = spans[i].language;
		while (i + 1 < spans.size() && language == spans[i + 1].language) {
			i++;
		}
		const int end = MIN(spans[i].end - in_sd->start, in_sd->text.length());
		_append_characters(in_sd, language, Vector2i(start, end), previous);
	}
	in_sd->chars_valid = true;
}

PackedInt32Array TextSystemAdvanced::_shaped_text_get_character_breaks(const RID &in_shaped) const {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, PackedInt32Array());

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}

	_update_chars(sd);

	return sd->chars;
}

namespace {

// Custom punctuation replaces ICU's idea of it. An underscore is not punctuation.
bool is_punctuation_mark(char32_t in_char, const String &in_custom) {
	if (in_custom.is_empty()) {
		return u_ispunct(in_char) && in_char != 0x005f;
	}
	return in_custom.contains_char(in_char);
}

// Flags that follow from the character a cluster starts with.
uint16_t get_character_flags(char32_t in_char, const String &in_custom_punctuation) {
	uint16_t flags = 0;
	if (in_char == 0x0009 || in_char == 0x000b) {
		flags |= TextSystem::GRAPHEME_IS_TAB;
	}
	if (in_char == 0x00ad) {
		flags |= TextSystem::GRAPHEME_IS_SOFT_HYPHEN;
	}
	if (is_whitespace(in_char)) {
		flags |= TextSystem::GRAPHEME_IS_SPACE;
	}
	if (is_punctuation_mark(in_char, in_custom_punctuation)) {
		flags |= TextSystem::GRAPHEME_IS_PUNCTUATION;
	}
	if (is_underscore(in_char)) {
		flags |= TextSystem::GRAPHEME_IS_UNDERSCORE;
	}
	return flags;
}

// An inline object that stands for no text, such as a color picker swatch.
bool is_empty_object(const Glyph &in_glyph) {
	return has_flags(in_glyph, TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT) && in_glyph.start == in_glyph.end;
}

// True where a space added after the cluster would double one or be in the way.
bool is_virtual_space_blocked(const LocalVector<Glyph> &in_glyphs, int in_index, int in_text_end) {
	const Glyph &glyph = in_glyphs[in_index];
	const int size = in_glyphs.size();
	if (glyph.end == in_text_end) {
		return true;
	}
	const int soft_space = TextSystem::GRAPHEME_IS_SPACE | TextSystem::GRAPHEME_IS_BREAK_SOFT;
	if (glyph.flags & TextSystem::GRAPHEME_IS_RTL) {
		const int next = in_index + glyph.count;
		if (next < size - 1 && has_flags(in_glyphs[next], soft_space)) {
			return true;
		}
	} else if (has_flags(glyph, soft_space)) {
		return true;
	}
	return is_empty_object(glyph) || (in_index + 1 < size && is_empty_object(in_glyphs[in_index + 1]));
}

// A zero width space where a line may break. One after punctuation counts as
// punctuation, so justification leaves it alone.
Glyph make_break_space(const Glyph &in_cluster, char32_t in_char, const String &in_custom_punctuation) {
	Glyph space;
	space.span_index = in_cluster.span_index;
	space.start = in_cluster.start;
	space.end = in_cluster.end;
	space.count = 1;
	space.font_rid = in_cluster.font_rid;
	space.font_size = in_cluster.font_size;
	space.flags = TextSystem::GRAPHEME_IS_BREAK_SOFT | TextSystem::GRAPHEME_IS_VIRTUAL | TextSystem::GRAPHEME_IS_SPACE;
	if (is_punctuation_mark(in_char, in_custom_punctuation)) {
		space.flags |= TextSystem::GRAPHEME_IS_PUNCTUATION;
	}
	space.flags |= in_cluster.flags & TextSystem::GRAPHEME_IS_RTL;
	return space;
}

// Glyphs are in visual order, so right to left text takes the space in front.
void insert_break_space(Glyph *io_cluster, int in_count, const Glyph &in_space) {
	if (!(in_space.flags & TextSystem::GRAPHEME_IS_RTL)) {
		io_cluster[in_count] = in_space;
		return;
	}
	for (int i = in_count - 1; i >= 0; i--) {
		io_cluster[i + 1] = io_cluster[i];
	}
	io_cluster[0] = in_space;
}

} // namespace

// The last span of the run that one line break iterator can take, starting at
// `in_first`. Inline objects and empty spans join any run.
int TextSystemAdvanced::_find_break_run_end(const ShapedTextDataAdvanced *in_sd, int in_first, String &out_language) const {
	const Vector<ShapedTextDataAdvanced::Span> &spans = in_sd->spans;
	bool needs_language = spans[in_first].embedded_key != Variant();
	out_language = spans[in_first].language;
	int last = in_first;
	while (last + 1 < spans.size()) {
		const ShapedTextDataAdvanced::Span &next = spans[last + 1];
		const bool is_object = next.embedded_key != Variant();
		if (!(needs_language || is_object || next.start == next.end || out_language == next.language)) {
			break;
		}
		if (needs_language && !is_object) {
			out_language = next.language;
			needs_language = false;
		}
		last++;
	}
	return last;
}

// Records a break and counts it when a space will have to be added to show it.
void TextSystemAdvanced::_add_iterator_breaks(ShapedTextDataAdvanced *in_sd, UBreakIterator *in_iterator, int in_first) const {
	while (ubrk_next(in_iterator) != UBRK_DONE) {
		const int position = _convert_pos(in_sd, in_first + ubrk_current(in_iterator)) + in_sd->start;
		const int status = ubrk_getRuleStatus(in_iterator);
		if (status >= UBRK_LINE_HARD && status < UBRK_LINE_HARD_LIMIT) {
			in_sd->breaks[position] = true;
		} else if (status >= UBRK_LINE_SOFT && status < UBRK_LINE_SOFT_LIMIT) {
			in_sd->breaks[position] = false;
		}
		const char32_t before = in_sd->text[position - 1 - in_sd->start];
		if (position - in_sd->start != in_sd->end && !is_whitespace(before) && before != 0xfffc) {
			in_sd->break_inserts++;
		}
	}
}

// Stands in for ICU when its data is not loaded.
void TextSystemAdvanced::_add_whitespace_breaks(ShapedTextDataAdvanced *in_sd, const Vector2i &in_range) const {
	for (int i = in_range.x; i < in_range.y; i++) {
		const char32_t c = in_sd->text[i - in_sd->start];
		if (is_whitespace(c)) {
			in_sd->breaks[i + 1] = false;
		}
		// A CR and LF pair breaks once, after the LF.
		if (is_linebreak(c) && (c != 0x000D || in_sd->text[i - in_sd->start + 1] != 0x000A)) {
			in_sd->breaks[i + 1] = true;
		}
	}
}

void TextSystemAdvanced::_add_span_breaks(ShapedTextDataAdvanced *in_sd, const String &in_language, const Vector2i &in_range) const {
	UErrorCode err = U_ZERO_ERROR;
	UBreakIterator *iterator = _create_line_break_iterator_for_locale(in_language, &err);
	// ICU counts in UTF-16. The end is clamped to stay inside the buffer.
	const int64_t first = MIN(_convert_pos_inv(in_sd, in_range.x - in_sd->start), int64_t(in_sd->utf16.length()));
	const int64_t end = CLAMP(_convert_pos_inv(in_sd, in_range.y - in_sd->start), first, int64_t(in_sd->utf16.length()));
	if (!U_FAILURE(err) && iterator) {
		ubrk_setText(iterator, in_sd->utf16.get_data() + first, end - first, &err);
	}
	if (U_FAILURE(err) || !iterator) {
		_add_whitespace_breaks(in_sd, in_range);
	} else {
		_add_iterator_breaks(in_sd, iterator, first);
	}
	if (iterator) {
		ubrk_close(iterator);
	}
}

void TextSystemAdvanced::_find_break_opportunities(ShapedTextDataAdvanced *in_sd) const {
	in_sd->breaks.clear();
	in_sd->break_inserts = 0;
	for (int i = 0; i < in_sd->spans.size(); i++) {
		const int start = in_sd->spans[i].start;
		if (start == in_sd->spans[i].end) {
			continue;
		}
		String language;
		i = _find_break_run_end(in_sd, i, language);
		_add_span_breaks(in_sd, language, Vector2i(start, in_sd->spans[i].end));
	}
	in_sd->break_ops_valid = true;
}

// Flags the cluster and says whether the break after it needs a space of its
// own. Both come from one read of the cluster.
bool TextSystemAdvanced::_mark_cluster(const ShapedTextDataAdvanced *in_sd, int in_index, Glyph &io_first) const {
	const Glyph &glyph = in_sd->glyphs[in_index];
	const char32_t c = in_sd->text[glyph.start - in_sd->start];
	if (c == 0xfffc) {
		return false;
	}
	io_first.flags |= get_character_flags(c, in_sd->custom_punct);

	const bool *mandatory = in_sd->breaks.getptr(glyph.end);
	if (!mandatory) {
		return false;
	}
	if (*mandatory && is_linebreak(c)) {
		io_first.flags |= GRAPHEME_IS_BREAK_HARD;
		return false;
	}
	if (is_whitespace(c) || c == 0x00ad) {
		io_first.flags |= GRAPHEME_IS_BREAK_SOFT;
		return false;
	}
	return !is_virtual_space_blocked(in_sd->glyphs, in_index, in_sd->end);
}

// Flags every cluster. The glyphs are copied only when spaces have to be added.
bool TextSystemAdvanced::_apply_break_flags(ShapedTextDataAdvanced *in_sd) const {
	const int size = in_sd->glyphs.size();
	const int capacity = in_sd->break_inserts;
	LocalVector<Glyph> grown;
	if (capacity > 0) {
		grown.resize(size + capacity);
	}
	Glyph *target = capacity > 0 ? grown.ptr() : in_sd->glyphs.ptr();
	int inserted = 0;

	for (int i = 0; i < size; i++) {
		const Glyph &glyph = in_sd->glyphs[i];
		const int count = glyph.count;
		for (int j = 0; capacity > 0 && j < count; j++) {
			target[inserted + i + j] = in_sd->glyphs[i + j];
		}
		if (count == 0) {
			continue;
		}
		if (_mark_cluster(in_sd, i, target[inserted + i])) {
			RETURN_VALUE_IF_MSG(inserted >= capacity, false, "Invalid break insert count!");
			const char32_t c = in_sd->text[glyph.start - in_sd->start];
			insert_break_space(target + inserted + i, count, make_break_space(glyph, c, in_sd->custom_punct));
			inserted++;
		}
		i += count - 1;
	}

	if (capacity > 0) {
		// A font may draw several breakable characters with one glyph, leaving room unused.
		grown.resize(size + inserted);
		in_sd->glyphs = std::move(grown);
	}
	return true;
}

bool TextSystemAdvanced::_shaped_text_update_breaks(const RID &in_shaped) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		_shaped_text_shape(in_shaped);
	}
	if (sd->line_breaks_valid) {
		return true;
	}
	if (!sd->break_ops_valid) {
		_find_break_opportunities(sd);
	}

	sd->sort_valid = false;
	sd->glyphs_logical.clear();
	if (!_apply_break_flags(sd)) {
		return false;
	}
	sd->line_breaks_valid = true;
	return true;
}

namespace {

constexpr int WORST_KASHIDA_RANK = 6;
constexpr int NO_KASHIDA_RANK = WORST_KASHIDA_RANK + 1;

struct ArabicWord {
	const String &text;
	int64_t start;
	int64_t end;
};

// A place a kashida could go. Lower ranks are preferred.
struct KashidaSpot {
	int rank = NO_KASHIDA_RANK;
	int64_t position = -1;
};

// Ranks of the letters that take a kashida on the side that joins the one before.
int rank_joined_letter(const ArabicWord &in_word, int64_t in_index) {
	const char32_t c = in_word.text[in_index];
	const bool is_final = in_index == in_word.end - 1;
	if (is_teh_marbuta(c) || is_dal(c) || (is_final && is_heh(c))) {
		return 2;
	}
	if (is_alef(c) || (is_final && (is_lam(c) || is_tah(c) || is_kaf(c) || is_gaf(c)))) {
		return 3;
	}
	if (!is_final && is_beh(c) && (is_reh(in_word.text[in_index + 1]) || is_yeh(in_word.text[in_index + 1]))) {
		return 4;
	}
	if (is_waw(c) || (is_final && (is_ain(c) || is_qaf(c) || is_feh(c)))) {
		return 5;
	}
	return is_reh(c) ? 6 : NO_KASHIDA_RANK;
}

KashidaSpot find_kashida_spot(const ArabicWord &in_word, int64_t in_index, char32_t in_previous) {
	const char32_t c = in_word.text[in_index];
	if (c == 0x0640) {
		return { 0, in_index };
	}
	if (in_index < in_word.end - 1 && is_seen_sad(c) && in_word.text[in_index + 1] != 0x200c) {
		return { 1, in_index };
	}
	if (in_index > in_word.start && is_connected_to_prev(c, in_previous)) {
		return { rank_joined_letter(in_word, in_index), in_index - 1 };
	}
	return {};
}

// The best place in the word, the last one when several rank the same, or -1.
int64_t _generate_kashida_justification_opportunities(const String &in_text, int64_t in_start, int64_t in_end) {
	while (in_end > in_start && is_transparent(in_text[in_end - 1])) {
		in_end--;
	}

	const ArabicWord word = { in_text, in_start, in_end };
	int best_rank = WORST_KASHIDA_RANK;
	int64_t best_position = -1;
	char32_t previous = 0;
	for (int64_t i = in_start; i < in_end; i++) {
		const KashidaSpot spot = find_kashida_spot(word, i, previous);
		if (spot.rank <= best_rank) {
			best_rank = spot.rank;
			best_position = spot.position;
		}
		if (!is_transparent(in_text[i])) {
			previous = in_text[i];
		}
	}
	return best_position;
}

} // namespace

// Marks where a kashida may stretch the word between two text positions.
void TextSystemAdvanced::_add_kashida_stop(ShapedTextDataAdvanced *in_sd, int in_from, int in_to) const {
	const int position = _generate_kashida_justification_opportunities(in_sd->text, in_from, in_to);
	if (position != -1) {
		in_sd->jstops[position + in_sd->start] = true;
	}
}

// Stops are word ends, mapped to false, and kashida positions, mapped to true.
void TextSystemAdvanced::_find_justification_stops(ShapedTextDataAdvanced *in_sd) const {
	in_sd->jstops.clear();
	int word_start = 0;
	UErrorCode err = U_ZERO_ERROR;
	UBreakIterator *iterator = ubrk_open(UBRK_WORD, "", in_sd->utf16.get_data(), in_sd->utf16.length(), &err);
	if (U_FAILURE(err)) {
		// Without ICU data, whitespace ends a word and no space is ever added.
		for (int i = 0; i < in_sd->text.length(); i++) {
			if (is_whitespace(in_sd->text[i])) {
				_add_kashida_stop(in_sd, word_start, i);
				word_start = i + 1;
			}
		}
		_add_kashida_stop(in_sd, word_start, in_sd->text.length());
	} else {
		while (ubrk_next(iterator) != UBRK_DONE) {
			if (ubrk_getRuleStatus(iterator) == UBRK_WORD_NONE) {
				continue;
			}
			const int word_end = _convert_pos(in_sd, ubrk_current(iterator));
			in_sd->jstops[word_end + in_sd->start] = false;
			_add_kashida_stop(in_sd, word_start, word_end);
			word_start = word_end;
		}
		ubrk_close(iterator);
	}
	in_sd->js_ops_valid = true;
}

// Returns how many glyphs were added in front of the cluster.
int TextSystemAdvanced::_insert_tatweel(ShapedTextDataAdvanced *in_sd, int in_index) {
	const Glyph cluster = in_sd->glyphs[in_index];
	Glyph tatweel = _shape_single_glyph(in_sd, 0x0640, HB_SCRIPT_ARABIC, HB_DIRECTION_RTL, cluster.font_rid, cluster.font_size);
	if ((cluster.flags & GRAPHEME_IS_VALID) != GRAPHEME_IS_VALID) {
		return 0;
	}
#if HB_VERSION_ATLEAST(5, 1, 0)
	if (in_index > 0 && (in_sd->glyphs[in_index - 1].flags & GRAPHEME_IS_SAFE_TO_INSERT_TATWEEL) != GRAPHEME_IS_SAFE_TO_INSERT_TATWEEL) {
		return 0;
	}
#endif
	tatweel.start = cluster.start;
	tatweel.end = cluster.end;
	tatweel.repeat = 0;
	tatweel.count = 1;
	if (in_sd->orientation == ORIENTATION_HORIZONTAL) {
		tatweel.y_off = cluster.y_off;
	} else {
		tatweel.x_off = cluster.x_off;
	}
	tatweel.flags |= GRAPHEME_IS_ELONGATION | GRAPHEME_IS_VIRTUAL;
	in_sd->glyphs.insert(in_index, tatweel);
	return 1;
}

// Adds an empty space after a word that has none. Returns how far the loop
// over the glyphs has to move to get past it.
int TextSystemAdvanced::_insert_justification_space(ShapedTextDataAdvanced *in_sd, int in_index) const {
	const Glyph cluster = in_sd->glyphs[in_index];
	const int size = in_sd->glyphs.size();
	const bool rtl = cluster.flags & GRAPHEME_IS_RTL;
	if (cluster.end == in_sd->end) {
		return 0;
	}

	// Skip it where a space is already next to the cluster.
	const int neighbor = rtl ? in_index + cluster.count : in_index - 1;
	const int soft_space = GRAPHEME_IS_SPACE | GRAPHEME_IS_BREAK_SOFT;
	const bool in_range = rtl ? neighbor < size - 1 : neighbor >= 0;
	if (in_range && (in_sd->glyphs[neighbor].flags & soft_space) == soft_space) {
		return 0;
	}

	Glyph space;
	space.span_index = cluster.span_index;
	space.start = cluster.start;
	space.end = cluster.end;
	space.count = 1;
	space.font_rid = cluster.font_rid;
	space.font_size = cluster.font_size;
	space.flags = GRAPHEME_IS_SPACE | GRAPHEME_IS_VIRTUAL | (rtl ? GRAPHEME_IS_RTL : 0);
	in_sd->glyphs.insert(rtl ? in_index : in_index + cluster.count, space);
	return cluster.count;
}

// Returns how far the loop over the glyphs has to move past anything added.
int TextSystemAdvanced::_apply_justification_stop(ShapedTextDataAdvanced *in_sd, int in_index) {
	Glyph &cluster = in_sd->glyphs[in_index];
	const char32_t c = in_sd->text[cluster.start - in_sd->start];
	if (c == 0x0640 && cluster.start == cluster.end - 1) {
		cluster.flags |= GRAPHEME_IS_ELONGATION;
	}
	const bool *kashida = in_sd->jstops.getptr(cluster.start);
	if (!kashida || c == 0xfffc || c == 0x00ad) {
		return 0;
	}
	if (*kashida) {
		return c != 0x0640 && cluster.font_rid != RID() ? _insert_tatweel(in_sd, in_index) : 0;
	}
	const bool spaced = (cluster.flags & GRAPHEME_IS_SPACE) == GRAPHEME_IS_SPACE || (cluster.flags & GRAPHEME_IS_PUNCTUATION) == GRAPHEME_IS_PUNCTUATION;
	return spaced ? 0 : _insert_justification_space(in_sd, in_index);
}

bool TextSystemAdvanced::_shaped_text_update_justification_ops(const RID &in_shaped) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		_shaped_text_shape(in_shaped);
	}
	if (!sd->line_breaks_valid) {
		_shaped_text_update_breaks(in_shaped);
	}
	if (sd->justification_ops_valid) {
		return true;
	}
	if (!sd->js_ops_valid) {
		_find_justification_stops(sd);
	}

	sd->sort_valid = false;
	sd->glyphs_logical.clear();
	if (!sd->jstops.is_empty()) {
		// The size grows as glyphs are added.
		for (int i = 0; i < int(sd->glyphs.size()); i++) {
			if (sd->glyphs[i].count > 0) {
				i += _apply_justification_stop(sd, i);
			}
		}
	}
	sd->justification_ops_valid = true;
	return true;
}

Glyph TextSystemAdvanced::_shape_single_glyph(ShapedTextDataAdvanced *in_sd, char32_t in_char, hb_script_t in_script, hb_direction_t in_direction, const RID &in_font, int64_t in_font_size) {
	bool color = false;
	hb_font_t *hb_font = _font_get_hb_handle(in_font, in_font_size, color);
	double scale = _font_get_scale(in_font, in_font_size);
	bool subpos = (scale != 1.0) || (_font_get_subpixel_positioning(in_font) == SUBPIXEL_POSITIONING_ONE_HALF) || (_font_get_subpixel_positioning(in_font) == SUBPIXEL_POSITIONING_ONE_QUARTER) || (_font_get_subpixel_positioning(in_font) == SUBPIXEL_POSITIONING_AUTO && in_font_size <= SUBPIXEL_POSITIONING_ONE_HALF_MAX_SIZE);
	RETURN_VALUE_IF_NULL(hb_font, Glyph());

	hb_buffer_clear_contents(in_sd->hb_buffer);
	hb_buffer_set_direction(in_sd->hb_buffer, in_direction);
	hb_buffer_set_flags(in_sd->hb_buffer, (hb_buffer_flags_t)(HB_BUFFER_FLAG_DEFAULT));
	hb_buffer_set_script(in_sd->hb_buffer, (in_script == HB_TAG('Z', 's', 'y', 'e')) ? HB_SCRIPT_COMMON : in_script);
	hb_buffer_add_utf32(in_sd->hb_buffer, (const uint32_t *)&in_char, 1, 0, 1);

	hb_shape(hb_font, in_sd->hb_buffer, nullptr, 0);

	unsigned int glyph_count = 0;
	hb_glyph_info_t *glyph_info = hb_buffer_get_glyph_infos(in_sd->hb_buffer, &glyph_count);
	hb_glyph_position_t *glyph_pos = hb_buffer_get_glyph_positions(in_sd->hb_buffer, &glyph_count);

	// Process glyphs.
	Glyph gl;

	if (in_direction == HB_DIRECTION_RTL || in_direction == HB_DIRECTION_BTT) {
		gl.flags |= TextSystem::GRAPHEME_IS_RTL;
	}

	gl.font_rid = in_font;
	gl.font_size = in_font_size;

	if (glyph_count > 0) {
		if (in_sd->orientation == ORIENTATION_HORIZONTAL) {
			if (subpos) {
				gl.advance = (double)glyph_pos[0].x_advance / (64.0 / scale) + _get_extra_advance(in_font, in_font_size);
			} else {
				gl.advance = Math::round((double)glyph_pos[0].x_advance / (64.0 / scale) + _get_extra_advance(in_font, in_font_size));
			}
		} else {
			gl.advance = -Math::round((double)glyph_pos[0].y_advance / (64.0 / scale));
		}
		gl.count = 1;

		gl.index = glyph_info[0].codepoint;
		if (subpos) {
			gl.x_off = (double)glyph_pos[0].x_offset / (64.0 / scale);
		} else {
			gl.x_off = Math::round((double)glyph_pos[0].x_offset / (64.0 / scale));
		}
		gl.y_off = -Math::round((double)glyph_pos[0].y_offset / (64.0 / scale));
		if (in_sd->orientation == ORIENTATION_HORIZONTAL) {
			gl.y_off += _font_get_baseline_offset(gl.font_rid) * (double)(_font_get_ascent(gl.font_rid, gl.font_size) + _font_get_descent(gl.font_rid, gl.font_size));
		} else {
			gl.x_off += _font_get_baseline_offset(gl.font_rid) * (double)(_font_get_ascent(gl.font_rid, gl.font_size) + _font_get_descent(gl.font_rid, gl.font_size));
		}

		if ((glyph_info[0].codepoint != 0) || !u_isgraph(in_char)) {
			gl.flags |= GRAPHEME_IS_VALID;
		}
	}
	return gl;
}

_FORCE_INLINE_ void TextSystemAdvanced::_add_features(const Dictionary &in_source, Vector<hb_feature_t> &out_ftrs) {
	for (const KeyValue<Variant, Variant> &key_value : in_source) {
		int32_t value = key_value.value;
		if (value >= 0) {
			hb_feature_t feature;
			if (key_value.key.is_string()) {
				feature.tag = _name_to_tag(key_value.key);
			} else {
				feature.tag = key_value.key;
			}
			feature.value = value;
			feature.start = 0;
			feature.end = -1;
			out_ftrs.push_back(feature);
		}
	}
}

UBreakIterator *TextSystemAdvanced::_create_line_break_iterator_for_locale(const String &in_language, UErrorCode *out_err) const {
	// Creating UBreakIterator (ubrk_open) is surprisingly costly.
	// However, cloning (ubrk_clone) is cheaper, so we keep around blueprints to accelerate creating new ones.

	String language = in_language.is_empty() ? TranslationSystem::get_singleton()->get_tool_locale() : in_language;
	if (!language.contains("@")) {
		if (lb_strictness == LB_LOOSE) {
			language += "@lb=loose";
		} else if (lb_strictness == LB_NORMAL) {
			language += "@lb=normal";
		} else if (lb_strictness == LB_STRICT) {
			language += "@lb=strict";
		}
	}

	_THREAD_SAFE_METHOD_
	const HashMap<String, UBreakIterator *>::Iterator key_value = line_break_iterators_per_language.find(language);
	if (key_value) {
		return ubrk_clone(key_value->value, out_err);
	}
	UBreakIterator *bi = ubrk_open(UBRK_LINE, language.ascii().get_data(), nullptr, 0, out_err);
	if (U_FAILURE(*out_err) || !bi) {
		return nullptr;
	}
	line_break_iterators_per_language.insert(language, bi);
	return ubrk_clone(bi, out_err);
}

int TextSystemAdvanced::_find_span(const ShapedTextDataAdvanced *in_sd, int64_t in_index, int64_t in_span_start, int64_t in_span_end) const {
	if (in_span_start == in_span_end) {
		return in_span_start;
	}
	// Right to left runs name their spans from last to first.
	for (int i = MIN(in_span_start, in_span_end); i <= MAX(in_span_start, in_span_end); i++) {
		if (in_index >= in_sd->spans[i].start && in_index < in_sd->spans[i].end) {
			return i;
		}
	}
	return in_span_start;
}

// What stays the same while one run is shaped, whichever font ends up used.
struct TextSystemAdvanced::RunContext {
	ShapedTextDataAdvanced *sd;
	const String &language;
	hb_script_t script;
	hb_direction_t direction;
	FontPriorityList &fonts;
	int64_t span_start;
	int64_t span_end;

	bool is_rtl() const {
		return direction == HB_DIRECTION_RTL || direction == HB_DIRECTION_BTT;
	}
};

// One pass over part of a run with the next font to try.
struct TextSystemAdvanced::RunAttempt {
	int64_t start = 0;
	int64_t end = 0;
	int64_t font_index = 0;
	int64_t previous_start = 0;
	RID previous_font;
};

// Settings one font gives every glyph of a run.
struct TextSystemAdvanced::RunFont {
	RID rid;
	int size;
	FontAdvanced *data;
	bool horizontal;
	double scale;
	double space_spacing;
	double glyph_spacing;
	double extra_advance;
	float baseline_shift;
	int lcd_mode;
	bool subpixel;
};

bool TextSystemAdvanced::ShapedTextDataAdvanced::is_zero_width(char32_t in_char) const {
	if (preserve_control) {
		return in_char == 0x200B || in_char == 0xFEFF;
	}
	return (in_char >= 0x200B && in_char <= 0x200D) || in_char == 0x2060 || in_char == 0xFEFF;
}

bool TextSystemAdvanced::ShapedTextDataAdvanced::allows_missing_glyph(char32_t in_char, float in_advance) const {
	if (in_char == 0x0009) {
		return true;
	}
	if (u_isblank(in_char)) {
		return in_advance != 0;
	}
	return preserve_control ? is_linebreak(in_char) : !u_isgraph(in_char);
}

bool TextSystemAdvanced::_uses_subpixel(const RID &in_font, int64_t in_size, double in_scale) const {
	const SubpixelPositioning mode = _font_get_subpixel_positioning(in_font);
	return in_scale != 1.0 || mode == SUBPIXEL_POSITIONING_ONE_HALF || mode == SUBPIXEL_POSITIONING_ONE_QUARTER || (mode == SUBPIXEL_POSITIONING_AUTO && in_size <= SUBPIXEL_POSITIONING_ONE_HALF_MAX_SIZE);
}

// The next font to try: the span's own in priority order, then a system one.
RID TextSystemAdvanced::_find_run_font(const RunContext &in_run, const RunAttempt &in_attempt) {
	FontPriorityList &fonts = in_run.fonts;
	const int64_t index = in_attempt.font_index;
	if (index >= 0 && index < fonts.size()) {
		return fonts[index];
	}
	// The system is asked once past the list, then again for each smaller part left over.
	const bool past_list = index == fonts.size() || (index > fonts.size() && in_attempt.start != in_attempt.previous_start);
	if (!OS::get_singleton()->has_feature("system_fonts") || fonts.size() == 0 || !past_list || !_font_is_allow_system_fallback(fonts[0])) {
		return RID();
	}

	_update_chars(in_run.sd);
	int64_t next = in_attempt.end;
	for (const int32_t &position : in_run.sd->chars) {
		if (position > in_attempt.start) {
			next = position;
			break;
		}
	}
	char script_tag[5] = { 0, 0, 0, 0, 0 };
	hb_tag_to_string(hb_script_to_iso15924_tag(in_run.script), script_tag);
	const String text = in_run.sd->text.substr(in_attempt.start, next - in_attempt.start);
	return _find_sys_font_for_text(fonts[0], String(script_tag), in_run.language, text);
}

// The first font that has the raw character, the previous attempt's last.
RID TextSystemAdvanced::_find_raw_font(const RunContext &in_run, char32_t in_char, const RID &in_previous) const {
	for (uint32_t i = 0; i <= in_run.fonts.size(); i++) {
		const RID font = i == in_run.fonts.size() ? in_previous : in_run.fonts[i];
		if (font.is_valid() && _font_has_char(font, in_char)) {
			return font;
		}
	}
	return RID();
}

// Lays out a character HarfBuzz could not shape, straight from the font's tables.
void TextSystemAdvanced::_place_raw_glyph(ShapedTextDataAdvanced *in_sd, char32_t in_char, Glyph &io_glyph) const {
	const RID font = io_glyph.font_rid;
	const int size = io_glyph.font_size;
	io_glyph.index = _font_get_glyph_index(font, size, in_char, 0);
	const Vector2 advance = _font_get_glyph_advance(font, size, io_glyph.index);
	const double baseline = _font_get_baseline_offset(font) * (double)(_font_get_ascent(font, size) + _font_get_descent(font, size));
	if (in_sd->orientation == ORIENTATION_HORIZONTAL) {
		io_glyph.advance = advance.x;
		io_glyph.x_off = 0;
		io_glyph.y_off = baseline;
		in_sd->ascent = MAX(in_sd->ascent, _font_get_ascent(font, size) + _font_get_spacing(font, SPACING_TOP));
		in_sd->descent = MAX(in_sd->descent, _font_get_descent(font, size) + _font_get_spacing(font, SPACING_BOTTOM));
	} else {
		const double half_width = Math::round(advance.x * 0.5);
		io_glyph.advance = advance.y;
		io_glyph.x_off = -half_width + baseline;
		io_glyph.y_off = _font_get_ascent(font, size);
		in_sd->ascent = MAX(in_sd->ascent, half_width);
		in_sd->descent = MAX(in_sd->descent, half_width);
	}
	if (!_uses_subpixel(font, size, _font_get_scale(font, size))) {
		io_glyph.advance = Math::round(io_glyph.advance);
		io_glyph.x_off = Math::round(io_glyph.x_off);
	}
}

// No font has the character, so it is drawn as a box of its hex digits.
void TextSystemAdvanced::_place_hex_box(ShapedTextDataAdvanced *in_sd, char32_t in_char, Glyph &io_glyph) const {
	io_glyph.font_rid = RID();
	io_glyph.index = in_char;
	const Vector2 box = get_hex_code_box_size(io_glyph.font_size, io_glyph.index);
	if (in_sd->orientation == ORIENTATION_HORIZONTAL) {
		io_glyph.advance = box.x;
		in_sd->ascent = MAX(in_sd->ascent, box.y * 0.85);
		in_sd->descent = MAX(in_sd->descent, box.y * 0.15);
	} else {
		const double half_width = Math::round(box.x * 0.5);
		io_glyph.advance = box.y;
		io_glyph.y_off = box.y;
		io_glyph.x_off = -half_width;
		in_sd->ascent = MAX(in_sd->ascent, half_width);
		in_sd->descent = MAX(in_sd->descent, half_width);
	}
}

void TextSystemAdvanced::_add_missing_glyph(const RunContext &in_run, const RunAttempt &in_attempt, int in_index) {
	ShapedTextDataAdvanced *sd = in_run.sd;
	const char32_t c = sd->text[in_index];
	Glyph glyph;
	glyph.span_index = _find_span(sd, in_index + sd->start, in_run.span_start, in_run.span_end);
	glyph.start = in_index + sd->start;
	glyph.end = in_index + 1 + sd->start;
	glyph.count = 1;
	glyph.font_size = sd->spans[in_run.span_start].font_size;
	if (in_run.is_rtl()) {
		glyph.flags |= GRAPHEME_IS_RTL;
	}

	const RID font = _find_raw_font(in_run, c, in_attempt.previous_font);
	if (font.is_valid()) {
		glyph.font_rid = font;
		_place_raw_glyph(sd, c, glyph);
	} else {
		_place_hex_box(sd, c, glyph);
	}
	if (sd->is_zero_width(c)) {
		glyph.index = 0;
		glyph.advance = 0.0;
	}
	sd->width += glyph.advance;
	sd->glyphs.push_back(glyph);
}

// Without a font to shape with, takes each character on its own.
void TextSystemAdvanced::_add_missing_glyphs(const RunContext &in_run, const RunAttempt &in_attempt) {
	const ShapedTextDataAdvanced *sd = in_run.sd;
	const bool forward = in_run.direction != HB_DIRECTION_RTL;
	for (int64_t step = 0; step < in_attempt.end - in_attempt.start; step++) {
		const int i = forward ? in_attempt.start + step : in_attempt.end - 1 - step;
		if (sd->preserve_invalid || (sd->preserve_control && is_control(sd->text[i]))) {
			_add_missing_glyph(in_run, in_attempt, i);
		}
	}
}

TextSystemAdvanced::RunFont TextSystemAdvanced::_read_run_font(const ShapedTextDataAdvanced *in_sd, FontAdvanced *in_data, const RID &in_font, int in_size) const {
	RunFont font;
	font.rid = in_font;
	font.size = in_size;
	font.data = in_data;
	font.horizontal = in_sd->orientation == ORIENTATION_HORIZONTAL;
	font.scale = _font_get_scale(in_font, in_size);
	font.space_spacing = in_sd->extra_spacing[SPACING_SPACE] + _font_get_spacing(in_font, SPACING_SPACE);
	font.glyph_spacing = in_sd->extra_spacing[SPACING_GLYPH] + _font_get_spacing(in_font, SPACING_GLYPH);
	font.extra_advance = _get_extra_advance(in_font, in_size);
	font.baseline_shift = _font_get_baseline_offset(in_font) * (double)(_font_get_ascent(in_font, in_size) + _font_get_descent(in_font, in_size));
	font.subpixel = _uses_subpixel(in_font, in_size, font.scale);
	font.lcd_mode = 0;
	if (in_data->antialiasing == FONT_ANTIALIASING_LCD) {
		const TextSystem::FontLCDSubpixelLayout layout = lcd_subpixel_layout.get();
		if (layout != FONT_LCD_SUBPIXEL_LAYOUT_NONE) {
			font.lcd_mode = (layout << 24);
		}
	}
	return font;
}

void TextSystemAdvanced::_feed_harfbuzz(const RunContext &in_run, const RunAttempt &in_attempt, const RID &in_font, hb_font_t *in_hb_font) {
	const ShapedTextDataAdvanced *sd = in_run.sd;
	hb_buffer_t *buffer = sd->hb_buffer;
	hb_buffer_clear_contents(buffer);
	hb_buffer_set_direction(buffer, in_run.direction);

	int flags = (in_attempt.start == 0 ? HB_BUFFER_FLAG_BOT : 0) | (in_attempt.end == sd->text.length() ? HB_BUFFER_FLAG_EOT : 0);
	flags |= sd->preserve_control ? HB_BUFFER_FLAG_PRESERVE_DEFAULT_IGNORABLES : HB_BUFFER_FLAG_DEFAULT;
#if HB_VERSION_ATLEAST(5, 1, 0)
	flags |= HB_BUFFER_FLAG_PRODUCE_SAFE_TO_INSERT_TATWEEL;
#endif
	hb_buffer_set_flags(buffer, (hb_buffer_flags_t)flags);
	hb_buffer_set_script(buffer, (in_run.script == HB_TAG('Z', 's', 'y', 'e')) ? HB_SCRIPT_COMMON : in_run.script);
	hb_buffer_set_language(buffer, hb_language_from_string(in_run.language.ascii().get_data(), -1));
	hb_buffer_add_utf32(buffer, (const uint32_t *)sd->text.ptr(), sd->text.length(), in_attempt.start, in_attempt.end - in_attempt.start);

	Vector<hb_feature_t> features;
	_add_features(_font_get_opentype_feature_overrides(in_font), features);
	_add_features(sd->spans[in_run.span_start].features, features);
	hb_shape(in_hb_font, buffer, features.is_empty() ? nullptr : &features[0], features.size());
}

// Turns HarfBuzz's 26.6 positions into pixels. Without subpixel positioning the
// rounding error is carried to the next glyph.
void TextSystemAdvanced::_position_glyph(const RunFont &in_font, const hb_glyph_position_t &in_position, double &io_remainder, Glyph &io_glyph) {
	FontGlyph rendered;
	_ensure_glyph(in_font.data, _get_size(in_font.data, in_font.size), io_glyph.index | in_font.lcd_mode, rendered);

	const double unit = 64.0 / in_font.scale;
	const double x_offset = (double)in_position.x_offset / unit;
	const double y_offset = (double)in_position.y_offset / unit;
	if (in_font.subpixel) {
		io_glyph.x_off = x_offset;
	} else {
		io_glyph.x_off = Math::round(in_font.horizontal ? io_remainder + x_offset : x_offset);
	}
	io_glyph.y_off = -Math::round(in_font.horizontal ? y_offset : io_remainder + y_offset);

	if (!in_font.horizontal) {
		const double advance = io_remainder + ((double)in_position.y_advance / unit);
		io_glyph.advance = -Math::round(advance);
		if (in_font.data->keep_rounding_remainders) {
			io_remainder = advance + io_glyph.advance;
		}
		io_glyph.x_off += in_font.baseline_shift;
		return;
	}
	if (in_font.subpixel) {
		io_glyph.advance = (double)in_position.x_advance / unit + in_font.extra_advance;
	} else {
		const double advance = io_remainder + ((double)in_position.x_advance / unit + in_font.extra_advance);
		io_glyph.advance = Math::round(advance);
		if (in_font.data->keep_rounding_remainders) {
			io_remainder = advance - io_glyph.advance;
		}
	}
	io_glyph.y_off += in_font.baseline_shift;
}

// Builds one glyph for each HarfBuzz glyph and groups them into clusters. The
// first glyph of a cluster carries its size and flags.
void TextSystemAdvanced::_read_shaped_glyphs(const RunContext &in_run, const RunAttempt &in_attempt, const RunFont &in_font, LocalVector<Glyph> &out_glyphs) {
	ShapedTextDataAdvanced *sd = in_run.sd;
	unsigned int count = 0;
	const hb_glyph_info_t *infos = hb_buffer_get_glyph_infos(sd->hb_buffer, &count);
	const hb_glyph_position_t *positions = hb_buffer_get_glyph_positions(sd->hb_buffer, &count);
	out_glyphs.resize(count);
	if (count == 0) {
		return;
	}

	// The string's last glyph that moves the pen gets no extra spacing, nor do those after it.
	const bool is_last_run = sd->end == in_attempt.end;
	unsigned int last_advancing = count - 1;
	while (is_last_run && last_advancing > 0 && (in_font.horizontal ? positions[last_advancing].x_advance : positions[last_advancing].y_advance) == 0) {
		last_advancing--;
	}

	const bool rtl = in_run.is_rtl();
	int cluster_end = rtl ? in_attempt.end : 0; // Patched afterwards for left to right.
	unsigned int cluster_first = 0;
	bool cluster_valid = true;
	double remainder = 0.0;
	const auto close_cluster = [&](unsigned int in_next) {
		Glyph &first = out_glyphs[cluster_first];
		first.count = in_next - cluster_first;
		first.flags |= (rtl ? GRAPHEME_IS_RTL : 0) | (cluster_valid ? GRAPHEME_IS_VALID : 0);
	};
	const auto set_ends = [&](unsigned int in_next, int in_end) {
		for (unsigned int i = cluster_first; i < in_next; i++) {
			out_glyphs[i].end = in_end;
		}
	};

	for (unsigned int i = 0; i < count; i++) {
		if (i > 0 && infos[i].cluster != infos[i - 1].cluster) {
			if (rtl) {
				cluster_end = out_glyphs[cluster_first].start;
			} else {
				set_ends(i, infos[i].cluster);
			}
			close_cluster(i);
			cluster_first = i;
			cluster_valid = true;
		}

		Glyph &glyph = out_glyphs[i];
		_init_shaped_glyph(in_run, in_font, infos[i], glyph);
		glyph.end = cluster_end;

		const char32_t c = sd->text[infos[i].cluster];
		const bool zero_width = sd->is_zero_width(c);
		if (zero_width) {
			glyph.index = 0;
			glyph.advance = 0.0;
		}
		if (c == 0x0009 || u_isblank(c) || is_linebreak(c)) {
			remainder = 0.0;
		}
		if (glyph.index != 0) {
			_position_glyph(in_font, positions[i], remainder, glyph);
		}
		if ((!is_last_run || i < last_advancing) && !Math::is_zero_approx(glyph.advance)) {
			glyph.advance += (in_font.space_spacing && is_whitespace(c)) ? in_font.space_spacing : in_font.glyph_spacing;
		}
		cluster_valid = cluster_valid && (infos[i].codepoint != 0 || zero_width || sd->allows_missing_glyph(c, glyph.advance));
	}
	if (!rtl) {
		set_ends(count, in_attempt.end);
	}
	close_cluster(count);
}

void TextSystemAdvanced::_init_shaped_glyph(const RunContext &in_run, const RunFont &in_font, const hb_glyph_info_t &in_info, Glyph &out_glyph) const {
	out_glyph = Glyph();
	out_glyph.span_index = _find_span(in_run.sd, in_info.cluster, in_run.span_start, in_run.span_end);
	out_glyph.start = in_info.cluster;
	out_glyph.font_rid = in_font.rid;
	out_glyph.font_size = in_font.size;
	out_glyph.index = in_info.codepoint;
	if (in_info.mask & HB_GLYPH_FLAG_UNSAFE_TO_BREAK) {
		out_glyph.flags |= GRAPHEME_IS_CONNECTED;
	}
#if HB_VERSION_ATLEAST(5, 1, 0)
	if (in_info.mask & HB_GLYPH_FLAG_SAFE_TO_INSERT_TATWEEL) {
		out_glyph.flags |= GRAPHEME_IS_SAFE_TO_INSERT_TATWEEL;
	}
#endif
}

// Moves a cluster's glyphs into the text, in positions of the parent string.
void TextSystemAdvanced::_append_cluster(ShapedTextDataAdvanced *in_sd, const RunFont &in_font, Glyph *io_cluster) const {
	const int count = io_cluster[0].count;
	in_sd->glyphs.reserve(in_sd->glyphs.size() + count);
	for (int i = 0; i < count; i++) {
		Glyph &glyph = io_cluster[i];
		if (in_font.horizontal) {
			in_sd->ascent = MAX(in_sd->ascent, -glyph.y_off);
			in_sd->descent = MAX(in_sd->descent, glyph.y_off);
		} else {
			const double half_width = Math::round(_font_get_glyph_advance(in_font.rid, in_font.size, glyph.index).x * 0.5);
			in_sd->ascent = MAX(in_sd->ascent, half_width);
			in_sd->descent = MAX(in_sd->descent, half_width);
		}
		in_sd->width += glyph.advance;
		glyph.start += in_sd->start;
		glyph.end += in_sd->start;
		in_sd->glyphs.push_back(glyph);
	}
}

// Keeps the clusters the font could shape and passes each gap to the next font.
void TextSystemAdvanced::_append_shaped_glyphs(const RunContext &in_run, const RunAttempt &in_attempt, const RunFont &in_font, LocalVector<Glyph> &io_glyphs) {
	int gap_start = 0;
	int gap_end = 0;
	const auto clear_gap = [&]() {
		gap_start = in_attempt.end + 1;
		gap_end = in_attempt.start;
	};
	const auto shape_gap = [&]() {
		if (gap_start == in_attempt.end + 1) {
			return;
		}
		const RID previous = (in_attempt.font_index >= in_run.fonts.size()) ? in_font.rid : RID();
		_shape_run(in_run, { gap_start, gap_end, in_attempt.font_index + 1, in_attempt.start, previous });
		clear_gap();
	};

	clear_gap();
	for (unsigned int i = 0; i < io_glyphs.size(); i += io_glyphs[i].count) {
		if ((io_glyphs[i].flags & GRAPHEME_IS_VALID) == GRAPHEME_IS_VALID) {
			shape_gap();
			_append_cluster(in_run.sd, in_font, &io_glyphs[i]);
		} else {
			gap_start = MIN(gap_start, io_glyphs[i].start);
			gap_end = MAX(gap_end, io_glyphs[i].end);
		}
	}
	shape_gap();
}

// Makes room for the font's height and underline.
void TextSystemAdvanced::_grow_to_font(ShapedTextDataAdvanced *in_sd, const RID &in_font, int in_size) const {
	in_sd->ascent = MAX(in_sd->ascent, _font_get_ascent(in_font, in_size) + _font_get_spacing(in_font, SPACING_TOP));
	in_sd->descent = MAX(in_sd->descent, _font_get_descent(in_font, in_size) + _font_get_spacing(in_font, SPACING_BOTTOM));
	in_sd->upos = MAX(in_sd->upos, _font_get_underline_position(in_font, in_size));
	in_sd->uthk = MAX(in_sd->uthk, _font_get_underline_thickness(in_font, in_size));
}

// Stands for text that no font produced any glyph for.
void TextSystemAdvanced::_add_placeholder(const RunContext &in_run, const RunAttempt &in_attempt, const RID &in_font, int in_size) const {
	ShapedTextDataAdvanced *sd = in_run.sd;
	Glyph glyph;
	glyph.start = in_attempt.start + sd->start;
	glyph.end = in_attempt.end + sd->start;
	glyph.span_index = _find_span(sd, glyph.start, in_run.span_start, in_run.span_end);
	glyph.font_rid = in_font;
	glyph.font_size = in_size;
	glyph.flags = GRAPHEME_IS_VALID;
	sd->glyphs.push_back(glyph);
	_grow_to_font(sd, in_font, in_size);
}

void TextSystemAdvanced::_shape_run(const RunContext &in_run, const RunAttempt &in_attempt) {
	ShapedTextDataAdvanced *sd = in_run.sd;
	const int font_size = sd->spans[in_run.span_start].font_size;
	const RID font = _find_run_font(in_run, in_attempt);
	if (!font.is_valid()) {
		_add_missing_glyphs(in_run, in_attempt);
		return;
	}

	FontAdvanced *data = _get_font_data(font);
	RETURN_IF_NULL(data);
	MutexLock lock(data->mutex);
	bool color = false;
	hb_font_t *hb_font = _font_get_hb_handle(font, font_size, color);
	const RunAttempt next = { in_attempt.start, in_attempt.end, in_attempt.font_index + 1, in_attempt.start, font };
	// Color emoji is asked for, so a font without color is passed over.
	if (in_run.script == HB_TAG('Z', 's', 'y', 'e') && !color && _font_is_allow_system_fallback(in_run.fonts[0])) {
		_shape_run(in_run, next);
		return;
	}
	const RunFont run_font = _read_run_font(sd, data, font, font_size);
	RETURN_IF_NULL(hb_font);

	_feed_harfbuzz(in_run, in_attempt, font, hb_font);
	LocalVector<Glyph> shaped;
	_read_shaped_glyphs(in_run, in_attempt, run_font, shaped);
	if (!shaped.is_empty()) {
		_append_shaped_glyphs(in_run, in_attempt, run_font, shaped);
		_grow_to_font(sd, font, font_size);
	} else if (in_attempt.start != in_attempt.end) {
		if (in_attempt.font_index >= in_run.fonts.size()) {
			_add_placeholder(in_run, in_attempt, font, font_size);
		} else {
			_shape_run(in_run, next);
		}
	}
}

// The part of one script that lies in one BiDi run.
struct TextSystemAdvanced::ScriptRun {
	int start;
	int end;
	hb_script_t script;
	String script_code;
	hb_direction_t direction;
	bool left_to_right;
};

// A substring is shaped by cutting its parent's glyphs.
bool TextSystemAdvanced::_shape_from_parent(ShapedTextDataAdvanced *in_sd) {
	_shaped_text_shape(in_sd->parent);
	const ShapedTextDataAdvanced *parent = shaped_owner.get_or_null(in_sd->parent);
	RETURN_VALUE_IF(!parent || !parent->valid.is_set(), false);
	RETURN_VALUE_IF(!_shape_substr(in_sd, parent, in_sd->start, in_sd->end - in_sd->start), false);
	return true;
}

// Text with no direction of its own takes its first strong character's, and
// text without one takes the language's.
void TextSystemAdvanced::_set_paragraph_direction(ShapedTextDataAdvanced *in_sd) const {
	in_sd->base_para_direction = UBIDI_DEFAULT_LTR;
	if (in_sd->direction == DIRECTION_LTR || in_sd->direction == DIRECTION_RTL) {
		in_sd->para_direction = in_sd->direction;
		in_sd->base_para_direction = in_sd->direction == DIRECTION_RTL ? UBIDI_RTL : UBIDI_LTR;
		return;
	}
	const UBiDiDirection detected = ubidi_getBaseDirection(in_sd->utf16.get_data(), in_sd->utf16.length());
	if (detected != UBIDI_NEUTRAL) {
		in_sd->para_direction = detected == UBIDI_RTL ? DIRECTION_RTL : DIRECTION_LTR;
		in_sd->base_para_direction = detected;
		return;
	}
	const bool has_language = !in_sd->spans.is_empty() && !in_sd->spans[0].language.is_empty();
	const bool rtl = _is_locale_right_to_left(has_language ? in_sd->spans[0].language : TranslationSystem::get_singleton()->get_tool_locale());
	in_sd->para_direction = rtl ? DIRECTION_RTL : DIRECTION_LTR;
	in_sd->base_para_direction = rtl ? UBIDI_DEFAULT_RTL : UBIDI_DEFAULT_LTR;
}

UBiDi *TextSystemAdvanced::_open_paragraph_bidi(const ShapedTextDataAdvanced *in_sd, const Vector2i &in_range, Direction in_direction) const {
	UErrorCode err = U_ZERO_ERROR;
	const int length = in_range.y - in_range.x;
	UBiDi *bidi = ubidi_openSized(length, 0, &err);
	if (U_FAILURE(err)) {
		PRINT_ERROR(vformat("BiDi iterator allocation for the paragraph failed: %s", u_errorName(err)));
		return nullptr;
	}
	const UChar *text = (const UChar *)in_sd->utf16.get_data() + in_range.x;
	ubidi_setPara(bidi, text, length, get_bidi_level(text, length, in_direction, in_sd->base_para_direction), nullptr, &err);
	if (U_FAILURE(err)) {
		ubidi_close(bidi);
		PRINT_ERROR(vformat("BiDi reordering for the paragraph failed: %s", u_errorName(err)));
		return nullptr;
	}
	return bidi;
}

// An inline object takes its place in the line as a glyph of its own.
void TextSystemAdvanced::_append_object_glyph(ShapedTextDataAdvanced *in_sd, int in_span) const {
	const ShapedTextDataAdvanced::Span &span = in_sd->spans[in_span];
	ShapedTextDataAdvanced::EmbeddedObject &object = in_sd->objects[span.embedded_key];
	const bool horizontal = in_sd->orientation == ORIENTATION_HORIZONTAL;
	const real_t extent = horizontal ? object.rect.size.x : object.rect.size.y;
	(horizontal ? object.rect.position.x : object.rect.position.y) = in_sd->width;
	in_sd->width += extent;

	Glyph glyph;
	glyph.start = span.start;
	glyph.end = span.end;
	glyph.count = 1;
	glyph.span_index = in_span;
	glyph.flags = GRAPHEME_IS_VALID | GRAPHEME_IS_EMBEDDED_OBJECT;
	glyph.advance = extent;
	in_sd->glyphs.push_back(glyph);
}

// The span's language if it writes this script, else the project's, else the system's.
String TextSystemAdvanced::_pick_run_language(const String &in_language, const String &in_script_code) const {
	TranslationSystem *translations = TranslationSystem::get_singleton();
	if (in_language.contains("force") || (!in_language.is_empty() && translations->is_script_suppored_by_locale(in_language, in_script_code))) {
		return in_language;
	}
	const String project = translations->get_tool_locale();
	if (!project.is_empty() && translations->is_script_suppored_by_locale(project, in_script_code)) {
		return project;
	}
	return os_locale;
}

// Shapes the span at in_first together with the neighbors styled like it.
// Returns the last span taken, in reading order.
int TextSystemAdvanced::_shape_text_spans(ShapedTextDataAdvanced *in_sd, const ScriptRun &in_run, int in_first) {
	const ShapedTextDataAdvanced::Span &span = in_sd->spans[in_first];
	const int empty = span.start == span.end ? 1 : 0;
	const int step = in_run.left_to_right ? 1 : -1;
	int span_start = span.start;
	int span_end = span.end;
	int last = in_first;
	for (int next = in_first + step; next >= 0 && next < in_sd->spans.size(); next += step) {
		const ShapedTextDataAdvanced::Span &neighbor = in_sd->spans[next];
		const bool outside = neighbor.start - in_sd->start >= in_run.end || neighbor.end - in_sd->start <= in_run.start - empty;
		if (outside || !span.has_same_style(neighbor) || neighbor.embedded_key != Variant()) {
			break;
		}
		span_start = MIN(span_start, neighbor.start);
		span_end = MAX(span_end, neighbor.end);
		last = next;
	}

	const String language = _pick_run_language(span.language, in_run.script_code);
	FontPriorityList fonts(this, span.fonts, language.left(3).remove_char('_'), in_run.script_code, in_run.script == HB_TAG('Z', 's', 'y', 'e'));
	const RunContext context = { in_sd, language, in_run.script, in_run.direction, fonts, in_first, last };
	_shape_run(context, { MAX(span_start - in_sd->start, in_run.start), MIN(span_end - in_sd->start, in_run.end), 0, 0, RID() });
	return last;
}

void TextSystemAdvanced::_shape_script_run(ShapedTextDataAdvanced *in_sd, const ScriptRun &in_run) {
	const int count = in_sd->spans.size();
	const int step = in_run.left_to_right ? 1 : -1;
	for (int i = in_run.left_to_right ? 0 : count - 1; i >= 0 && i < count; i += step) {
		const ShapedTextDataAdvanced::Span &span = in_sd->spans[i];
		const int empty = span.start == span.end ? 1 : 0;
		if (span.start - in_sd->start >= in_run.end || span.end - in_sd->start <= in_run.start - empty) {
			continue;
		}
		if (span.embedded_key != Variant()) {
			_append_object_glyph(in_sd, i);
		} else {
			i = _shape_text_spans(in_sd, in_run, i);
		}
	}
}

// Shapes one BiDi run script by script, in the order they are drawn.
void TextSystemAdvanced::_shape_bidi_run(ShapedTextDataAdvanced *in_sd, const Vector2i &in_range, bool in_left_to_right) {
	const bool horizontal = in_sd->orientation == ORIENTATION_HORIZONTAL;
	const auto &scripts = in_sd->script_iter->script_ranges;
	const int count = scripts.size();
	for (int step = 0; step < count; step++) {
		const auto &range = scripts[in_left_to_right ? step : count - 1 - step];
		if (range.start >= in_range.y || range.end <= in_range.x) {
			continue;
		}
		char script_tag[5] = { 0, 0, 0, 0, 0 };
		hb_tag_to_string(hb_script_to_iso15924_tag(range.script), script_tag);

		ScriptRun run;
		run.start = MAX(range.start, in_range.x);
		run.end = MIN(range.end, in_range.y);
		run.script = range.script;
		run.script_code = String(script_tag);
		run.direction = horizontal ? (in_left_to_right ? HB_DIRECTION_LTR : HB_DIRECTION_RTL) : (in_left_to_right ? HB_DIRECTION_TTB : HB_DIRECTION_BTT);
		run.left_to_right = in_left_to_right;
		_shape_script_run(in_sd, run);
	}
}

// Shapes one BiDi range of the paragraph.
void TextSystemAdvanced::_shape_bidi_range(ShapedTextDataAdvanced *in_sd, const Vector3i &in_range) {
	const int start = _convert_pos_inv(in_sd, in_range.x - in_sd->start);
	const int end = _convert_pos_inv(in_sd, in_range.y - in_sd->start);
	if (start < 0 || end - start > in_sd->utf16.length()) {
		// Iterators are looked up by the index of their range.
		in_sd->bidi_iter.push_back(nullptr);
		return;
	}
	UBiDi *bidi = _open_paragraph_bidi(in_sd, Vector2i(start, end), static_cast<Direction>(in_range.z));
	in_sd->bidi_iter.push_back(bidi);

	UErrorCode err = U_ZERO_ERROR;
	int run_count = 1;
	if (bidi) {
		run_count = ubidi_countRuns(bidi, &err);
		if (U_FAILURE(err)) {
			PRINT_ERROR(u_errorName(err));
		}
	}
	for (int i = 0; i < run_count; i++) {
		int32_t run_start = 0;
		int32_t run_length = end - start;
		// Without BiDi data the whole range is read right to left.
		const bool left_to_right = bidi && ubidi_getVisualRun(bidi, i, &run_start, &run_length) == UBIDI_LTR;
		const Vector2i run(_convert_pos(in_sd, start + run_start), _convert_pos(in_sd, start + run_start + run_length));
		_shape_bidi_run(in_sd, run, left_to_right);
	}
}

bool TextSystemAdvanced::_shaped_text_shape(const RID &in_shaped) {
	_THREAD_SAFE_METHOD_
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	MutexLock lock(sd->mutex);
	if (sd->valid.is_set()) {
		return true;
	}

	invalidate(sd, false);
	if (sd->parent != RID()) {
		return _shape_from_parent(sd);
	}
	if (sd->text.is_empty()) {
		sd->valid.set();
		return true;
	}

	sd->utf16 = sd->text.utf16();
	if (sd->script_iter == nullptr) {
		sd->script_iter = heap_new(ScriptIterator(sd->text, 0, sd->text.length()));
	}
	_set_paragraph_direction(sd);

	Vector<Vector3i> ranges = sd->bidi_override;
	if (ranges.is_empty()) {
		ranges.push_back(Vector3i(sd->start, sd->end, DIRECTION_INHERITED));
	}
	sd->runs.clear();
	sd->runs_dirty = true;
	for (const Vector3i &range : ranges) {
		_shape_bidi_range(sd, range);
	}

	_realign(sd);
	sd->valid.set();
	return true;
}

bool TextSystemAdvanced::_shaped_text_is_ready(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, false);

	// Atomic read is safe and faster.
	return sd->valid.is_set();
}

const Glyph *TextSystemAdvanced::_shaped_text_get_glyphs(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, nullptr);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	return sd->glyphs.ptr();
}

int64_t TextSystemAdvanced::_shaped_text_get_glyph_count(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	return sd->glyphs.size();
}

const Glyph *TextSystemAdvanced::_shaped_text_sort_logical(const RID &in_shaped) {
	ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, nullptr);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		_shaped_text_shape(in_shaped);
	}

	if (!sd->sort_valid) {
		sd->glyphs_logical = sd->glyphs;
		sd->glyphs_logical.sort_custom<GlyphCompare>();
		sd->sort_valid = true;
	}

	return sd->glyphs_logical.ptr();
}

Vector2i TextSystemAdvanced::_shaped_text_get_range(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Vector2i());

	MutexLock lock(sd->mutex);
	return Vector2(sd->start, sd->end);
}

Array TextSystemAdvanced::_shaped_text_get_objects(const RID &in_shaped) const {
	Array ret;
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, ret);

	MutexLock lock(sd->mutex);
	for (const KeyValue<Variant, ShapedTextDataAdvanced::EmbeddedObject> &E : sd->objects) {
		ret.push_back(E.key);
	}

	return ret;
}

Rect2 TextSystemAdvanced::_shaped_text_get_object_rect(const RID &in_shaped, const Variant &in_key) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Rect2());

	MutexLock lock(sd->mutex);
	RETURN_VALUE_IF(!sd->objects.has(in_key), Rect2());
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	return sd->objects[in_key].rect;
}

Vector2i TextSystemAdvanced::_shaped_text_get_object_range(const RID &in_shaped, const Variant &in_key) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Vector2i());

	MutexLock lock(sd->mutex);
	RETURN_VALUE_IF(!sd->objects.has(in_key), Vector2i());
	return Vector2i(sd->objects[in_key].start, sd->objects[in_key].end);
}

int64_t TextSystemAdvanced::_shaped_text_get_object_glyph(const RID &in_shaped, const Variant &in_key) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, -1);

	MutexLock lock(sd->mutex);
	RETURN_VALUE_IF(!sd->objects.has(in_key), -1);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	const ShapedTextDataAdvanced::EmbeddedObject &obj = sd->objects[in_key];
	int sd_size = sd->glyphs.size();
	const Glyph *sd_glyphs = sd->glyphs.ptr();
	for (int i = 0; i < sd_size; i++) {
		if (obj.start == sd_glyphs[i].start) {
			return i;
		}
	}
	return -1;
}

Size2 TextSystemAdvanced::_shaped_text_get_size(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, Size2());

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	if (sd->orientation == TextSystem::ORIENTATION_HORIZONTAL) {
		return Size2((sd->text_trimmed ? sd->width_trimmed : sd->width), sd->ascent + sd->descent + sd->extra_spacing[SPACING_TOP] + sd->extra_spacing[SPACING_BOTTOM]).ceil();
	} else {
		return Size2(sd->ascent + sd->descent + sd->extra_spacing[SPACING_TOP] + sd->extra_spacing[SPACING_BOTTOM], (sd->text_trimmed ? sd->width_trimmed : sd->width)).ceil();
	}
}

double TextSystemAdvanced::_shaped_text_get_ascent(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	return sd->ascent + sd->extra_spacing[SPACING_TOP];
}

double TextSystemAdvanced::_shaped_text_get_descent(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	return sd->descent + sd->extra_spacing[SPACING_BOTTOM];
}

double TextSystemAdvanced::_shaped_text_get_width(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}
	return Math::ceil(sd->text_trimmed ? sd->width_trimmed : sd->width);
}

double TextSystemAdvanced::_shaped_text_get_underline_position(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}

	return sd->upos;
}

double TextSystemAdvanced::_shaped_text_get_underline_thickness(const RID &in_shaped) const {
	const ShapedTextDataAdvanced *sd = shaped_owner.get_or_null(in_shaped);
	RETURN_VALUE_IF_NULL(sd, 0.0);

	MutexLock lock(sd->mutex);
	if (!sd->valid.is_set()) {
		const_cast<TextSystemAdvanced *>(this)->_shaped_text_shape(in_shaped);
	}

	return sd->uthk;
}

int64_t TextSystemAdvanced::_is_confusable(const String &in_string_arg, const PackedStringArray &in_dict_arg) const {
#ifndef ICU_STATIC_DATA
	if (!icu_data_loaded) {
		return -1;
	}
#endif
	UErrorCode status = U_ZERO_ERROR;
	int64_t match_index = -1;

	Char16String utf16 = in_string_arg.utf16();
	Vector<UChar *> skeletons;
	skeletons.resize(in_dict_arg.size());

	if (sc_conf == nullptr) {
		sc_conf = uspoof_open(&status);
		uspoof_setChecks(sc_conf, USPOOF_CONFUSABLE, &status);
	}
	for (int i = 0; i < in_dict_arg.size(); i++) {
		Char16String word = in_dict_arg[i].utf16();
		int32_t len = uspoof_getSkeleton(sc_conf, 0, word.get_data(), -1, nullptr, 0, &status);
		skeletons.write[i] = (UChar *)heap_alloc(++len * sizeof(UChar));
		status = U_ZERO_ERROR;
		uspoof_getSkeleton(sc_conf, 0, word.get_data(), -1, skeletons.write[i], len, &status);
	}

	int32_t len = uspoof_getSkeleton(sc_conf, 0, utf16.get_data(), -1, nullptr, 0, &status);
	UChar *skel = (UChar *)heap_alloc(++len * sizeof(UChar));
	status = U_ZERO_ERROR;
	uspoof_getSkeleton(sc_conf, 0, utf16.get_data(), -1, skel, len, &status);
	for (int i = 0; i < skeletons.size(); i++) {
		if (u_strcmp(skel, skeletons[i]) == 0) {
			match_index = i;
			break;
		}
	}
	heap_free(skel);

	for (int i = 0; i < skeletons.size(); i++) {
		heap_free(skeletons.write[i]);
	}

	RETURN_VALUE_IF_MSG(U_FAILURE(status), -1, u_errorName(status));

	return match_index;
}

bool TextSystemAdvanced::_spoof_check(const String &in_string_arg) const {
#ifndef ICU_STATIC_DATA
	if (!icu_data_loaded) {
		return false;
	}
#endif
	UErrorCode status = U_ZERO_ERROR;
	Char16String utf16 = in_string_arg.utf16();

	if (allowed == nullptr) {
		allowed = uset_openEmpty();
		uset_addAll(allowed, uspoof_getRecommendedSet(&status));
		uset_addAll(allowed, uspoof_getInclusionSet(&status));
	}
	if (sc_spoof == nullptr) {
		sc_spoof = uspoof_open(&status);
		uspoof_setAllowedChars(sc_spoof, allowed, &status);
		uspoof_setRestrictionLevel(sc_spoof, USPOOF_MODERATELY_RESTRICTIVE);
	}

	int32_t bitmask = uspoof_check(sc_spoof, utf16.get_data(), -1, nullptr, &status);
	RETURN_VALUE_IF_MSG(U_FAILURE(status), false, u_errorName(status));

	return (bitmask != 0);
}

String TextSystemAdvanced::_strip_diacritics(const String &in_string_arg) const {
#ifndef ICU_STATIC_DATA
	if (!icu_data_loaded) {
		return TextSystem::strip_diacritics(in_string_arg);
	}
#endif
	UErrorCode err = U_ZERO_ERROR;

	// Get NFKD normalizer singleton.
	const UNormalizer2 *unorm = unorm2_getNFKDInstance(&err);
	RETURN_VALUE_IF_MSG(U_FAILURE(err), TextSystem::strip_diacritics(in_string_arg), u_errorName(err));

	// Convert to UTF-16.
	Char16String utf16 = in_string_arg.utf16();

	// Normalize.
	Vector<char16_t> normalized;
	err = U_ZERO_ERROR;
	int32_t len = unorm2_normalize(unorm, utf16.get_data(), -1, nullptr, 0, &err);
	RETURN_VALUE_IF_MSG(err != U_BUFFER_OVERFLOW_ERROR, TextSystem::strip_diacritics(in_string_arg), u_errorName(err));
	normalized.resize(len);
	err = U_ZERO_ERROR;
	unorm2_normalize(unorm, utf16.get_data(), -1, normalized.ptrw(), len, &err);
	RETURN_VALUE_IF_MSG(U_FAILURE(err), TextSystem::strip_diacritics(in_string_arg), u_errorName(err));

	// Convert back to UTF-32.
	String normalized_string = String::utf16(normalized.ptr(), len);

	// Strip combining characters.
	String result;
	for (int i = 0; i < normalized_string.length(); i++) {
		if (u_getCombiningClass(normalized_string[i]) == 0) {
			result = result + normalized_string[i];
		}
	}
	return result;
}

String TextSystemAdvanced::_string_to_upper(const String &in_string_arg, const String &in_language) const {
#ifndef ICU_STATIC_DATA
	if (!icu_data_loaded) {
		return in_string_arg.to_upper();
	}
#endif

	if (in_string_arg.is_empty()) {
		return in_string_arg;
	}
	const String lang = (in_language.is_empty()) ? TranslationSystem::get_singleton()->get_tool_locale() : in_language;

	// Convert to UTF-16.
	Char16String utf16 = in_string_arg.utf16();

	Vector<char16_t> upper;
	UErrorCode err = U_ZERO_ERROR;
	int32_t len = u_strToUpper(nullptr, 0, utf16.get_data(), -1, lang.ascii().get_data(), &err);
	RETURN_VALUE_IF_MSG(err != U_BUFFER_OVERFLOW_ERROR, in_string_arg, u_errorName(err));
	upper.resize(len);
	err = U_ZERO_ERROR;
	u_strToUpper(upper.ptrw(), len, utf16.get_data(), -1, lang.ascii().get_data(), &err);
	RETURN_VALUE_IF_MSG(U_FAILURE(err), in_string_arg, u_errorName(err));

	// Convert back to UTF-32.
	return String::utf16(upper.ptr(), len);
}

String TextSystemAdvanced::_string_to_lower(const String &in_string_arg, const String &in_language) const {
#ifndef ICU_STATIC_DATA
	if (!icu_data_loaded) {
		return in_string_arg.to_lower();
	}
#endif

	if (in_string_arg.is_empty()) {
		return in_string_arg;
	}
	const String lang = (in_language.is_empty()) ? TranslationSystem::get_singleton()->get_tool_locale() : in_language;
	// Convert to UTF-16.
	Char16String utf16 = in_string_arg.utf16();

	Vector<char16_t> lower;
	UErrorCode err = U_ZERO_ERROR;
	int32_t len = u_strToLower(nullptr, 0, utf16.get_data(), -1, lang.ascii().get_data(), &err);
	RETURN_VALUE_IF_MSG(err != U_BUFFER_OVERFLOW_ERROR, in_string_arg, u_errorName(err));
	lower.resize(len);
	err = U_ZERO_ERROR;
	u_strToLower(lower.ptrw(), len, utf16.get_data(), -1, lang.ascii().get_data(), &err);
	RETURN_VALUE_IF_MSG(U_FAILURE(err), in_string_arg, u_errorName(err));

	// Convert back to UTF-32.
	return String::utf16(lower.ptr(), len);
}

String TextSystemAdvanced::_string_to_title(const String &in_string_arg, const String &in_language) const {
#ifndef ICU_STATIC_DATA
	if (!icu_data_loaded) {
		return in_string_arg.capitalize();
	}
#endif

	if (in_string_arg.is_empty()) {
		return in_string_arg;
	}
	const String lang = (in_language.is_empty()) ? TranslationSystem::get_singleton()->get_tool_locale() : in_language;

	// Convert to UTF-16.
	Char16String utf16 = in_string_arg.utf16();

	Vector<char16_t> upper;
	UErrorCode err = U_ZERO_ERROR;
	int32_t len = u_strToTitle(nullptr, 0, utf16.get_data(), -1, nullptr, lang.ascii().get_data(), &err);
	RETURN_VALUE_IF_MSG(err != U_BUFFER_OVERFLOW_ERROR, in_string_arg, u_errorName(err));
	upper.resize(len);
	err = U_ZERO_ERROR;
	u_strToTitle(upper.ptrw(), len, utf16.get_data(), -1, nullptr, lang.ascii().get_data(), &err);
	RETURN_VALUE_IF_MSG(U_FAILURE(err), in_string_arg, u_errorName(err));

	// Convert back to UTF-32.
	return String::utf16(upper.ptr(), len);
}

namespace {

// Ends a word without being part of one. Underscores count as punctuation.
bool is_word_separator(char32_t in_char) {
	return u_ispunct(in_char) || is_underscore(in_char) || in_char == '\t' || in_char == 0xfffc;
}

// Cuts text into lines of at most `limit` characters.
class LineWrapper {
	const String &text;
	const int64_t limit;
	int line_start = 0;
	int last_break = -1;
	int line_length = 0;

	void _add_line(int in_end) {
		ranges.push_back(line_start);
		ranges.push_back(in_end);
	}

	void _start_line(int in_start, int in_length) {
		line_start = in_start;
		line_length = in_length;
		last_break = -1;
	}

	// Ends the full line and returns where reading resumes.
	int _wrap(int in_at) {
		if (last_break == -1) {
			_add_line(in_at);
			_start_line(in_at, 0);
			return in_at;
		}
		int line_end = last_break;
		while (line_end > line_start && is_whitespace(text[line_end - 1])) {
			line_end--;
		}
		if (line_start != line_end) {
			_add_line(line_end);
		}
		int next = last_break;
		while (next < text.length() && is_whitespace(text[next])) {
			next++;
		}
		_start_line(next, next < in_at ? in_at - next : 0);
		return MAX(next, in_at);
	}

public:
	PackedInt32Array ranges;

	LineWrapper(const String &in_text, int64_t in_limit) :
			text(in_text), limit(in_limit) {}

	void wrap_text(const HashSet<int> &in_boundaries) {
		for (int i = 0; i < text.length(); i++) {
			const char32_t c = text[i];
			if (is_linebreak(c)) {
				if (line_length > 0) {
					_add_line(i);
				}
				_start_line(i, 0);
				continue;
			}
			if (in_boundaries.has(i) || is_whitespace(c) || is_word_separator(c)) {
				last_break = i;
			}
			if (line_length == limit) {
				i = _wrap(i);
			}
			line_length++;
		}
		if (line_length > 0) {
			_add_line(text.length());
		}
	}
};

// Start and end pairs of the words between boundaries, spaces and punctuation.
PackedInt32Array split_words(const String &in_text, const HashSet<int> &in_boundaries) {
	PackedInt32Array ranges;
	int word_start = 0; // -1 between words. Leading spaces belong to the first word.
	int word_length = 0;
	const auto end_word = [&](int in_end) {
		if (word_start != -1 && word_length > 0) {
			ranges.push_back(word_start);
			ranges.push_back(in_end);
		}
	};

	for (int i = 0; i < in_text.length(); i++) {
		const char32_t c = in_text[i];
		const bool line_end = is_linebreak(c);
		const bool gap = is_whitespace(c) || is_word_separator(c);
		if (word_start == -1) {
			if (!line_end && !gap) {
				word_start = i;
			}
			continue;
		}
		if (line_end || gap || in_boundaries.has(i)) {
			end_word(i);
			word_start = line_end || gap ? -1 : i;
			word_length = 0;
		}
		word_length++;
	}
	end_word(in_text.length());
	return ranges;
}

} // namespace

// ICU word boundaries as character positions, leaving out the one before the last character.
HashSet<int> TextSystemAdvanced::_find_word_boundaries(const String &in_text, const String &in_language) const {
	HashSet<int> boundaries;
	const Char16String utf16 = in_text.utf16();
	UErrorCode err = U_ZERO_ERROR;
	UBreakIterator *iterator = ubrk_open(UBRK_WORD, in_language.ascii().get_data(), (const UChar *)utf16.get_data(), utf16.length(), &err);
	if (U_FAILURE(err)) {
		return boundaries;
	}
	while (ubrk_next(iterator) != UBRK_DONE) {
		const int position = _convert_pos(in_text, utf16, ubrk_current(iterator));
		if (position != in_text.length() - 1) {
			boundaries.insert(position);
		}
	}
	ubrk_close(iterator);
	return boundaries;
}

PackedInt32Array TextSystemAdvanced::_string_get_word_breaks(const String &in_string_arg, const String &in_language, int64_t in_chars_per_line) const {
	const String language = in_language.is_empty() ? TranslationSystem::get_singleton()->get_tool_locale() : in_language;
	const HashSet<int> boundaries = _find_word_boundaries(in_string_arg, language);
	if (in_chars_per_line <= 0) {
		return split_words(in_string_arg, boundaries);
	}
	LineWrapper wrapper(in_string_arg, in_chars_per_line);
	wrapper.wrap_text(boundaries);
	return wrapper.ranges;
}

PackedInt32Array TextSystemAdvanced::_string_get_character_breaks(const String &in_string_arg, const String &in_language) const {
	const String lang = (in_language.is_empty()) ? TranslationSystem::get_singleton()->get_tool_locale() : in_language;
	// Convert to UTF-16.
	Char16String utf16 = in_string_arg.utf16();

	PackedInt32Array ret;

	UErrorCode err = U_ZERO_ERROR;
	UBreakIterator *bi = ubrk_open(UBRK_CHARACTER, lang.ascii().get_data(), (const UChar *)utf16.get_data(), utf16.length(), &err);
	if (U_SUCCESS(err)) {
		while (ubrk_next(bi) != UBRK_DONE) {
			int pos = _convert_pos(in_string_arg, utf16, ubrk_current(bi));
			ret.push_back(pos);
		}
		ubrk_close(bi);
	} else {
		return TextSystem::string_get_character_breaks(in_string_arg, in_language);
	}

	return ret;
}

namespace {

constexpr char32_t ZERO_WIDTH_NON_JOINER = 0x200C;
constexpr char32_t ZERO_WIDTH_JOINER = 0x200D;
constexpr uint8_t VIRAMA_COMBINING_CLASS = 9;

// Other_ID_Start, plus the underscore identifiers may begin with.
constexpr char32_t EXTRA_START_CHARACTERS[] = { 0x2118, 0x212E, 0x309B, 0x309C, 0x005F };
// Other_ID_Continue and the characters NFKC closure adds.
constexpr char32_t EXTRA_CONTINUE_CHARACTERS[] = { 0x2118, 0x212E, 0x309B, 0x309C, 0x1369, 0x136A, 0x136B, 0x136C, 0x136D, 0x136E, 0x136F, 0x1370, 0x1371, 0x00B7, 0x0387, 0x19DA, 0x0E33, 0x0EB3, 0xFF9E, 0xFF9F };

// What the identifier rules read about one code point.
struct IdentifierChar {
	char32_t code = 0;
	UScriptCode script = USCRIPT_INHERITED;
	uint8_t category = 0;
	int32_t joining_type = 0;
};

enum class JoinerStep {
	OUTSIDE,
	BASE,
	VIRAMA,
	JOINED,
};

enum class JoinerVerdict {
	UNRELATED,
	TAKES_JOINER, // The joiner is allowed here and needs no further checks.
	REJECT,
};

bool is_letter_category(uint8_t in_category) {
	return in_category == U_UPPERCASE_LETTER || in_category == U_LOWERCASE_LETTER || in_category == U_TITLECASE_LETTER || in_category == U_MODIFIER_LETTER || in_category == U_OTHER_LETTER;
}

// The common and inherited scripts mix with everything.
bool is_other_script(UScriptCode in_sequence, UScriptCode in_script) {
	return in_sequence > USCRIPT_INHERITED && in_script > USCRIPT_INHERITED && in_sequence != in_script;
}

// UAX #31 section 2.3, case A1: a non joiner between letters that connect.
class CursiveContext {
	JoinerStep step = JoinerStep::OUTSIDE;
	UScriptCode script = USCRIPT_INHERITED;

	// False when what follows the non joiner does not connect to it.
	bool _try_close(const IdentifierChar &in_char) {
		if (is_other_script(script, in_char.script)) {
			return false;
		}
		if (in_char.joining_type == U_JT_RIGHT_JOINING || in_char.joining_type == U_JT_DUAL_JOINING) {
			step = JoinerStep::OUTSIDE;
			return true;
		}
		return in_char.joining_type == U_JT_TRANSPARENT;
	}

	// True when this is the non joiner the letter before allows.
	bool _try_take_joiner(const IdentifierChar &in_char) {
		if (is_other_script(script, in_char.script)) {
			step = JoinerStep::OUTSIDE;
			return false;
		}
		if (in_char.joining_type == U_JT_TRANSPARENT) {
			return false;
		}
		const bool is_joiner = in_char.code == ZERO_WIDTH_NON_JOINER;
		step = is_joiner ? JoinerStep::JOINED : JoinerStep::OUTSIDE;
		return is_joiner;
	}

public:
	// Advances and reports at once, so each character is read one time.
	[[nodiscard]] JoinerVerdict read(const IdentifierChar &in_char) {
		if (step == JoinerStep::JOINED) {
			if (!_try_close(in_char)) {
				return JoinerVerdict::REJECT;
			}
		} else if (step == JoinerStep::BASE && _try_take_joiner(in_char)) {
			return JoinerVerdict::TAKES_JOINER;
		}
		if (step == JoinerStep::OUTSIDE && (in_char.joining_type == U_JT_LEFT_JOINING || in_char.joining_type == U_JT_DUAL_JOINING)) {
			step = JoinerStep::BASE;
			script = in_char.script;
		}
		return JoinerVerdict::UNRELATED;
	}
};

// UAX #31 section 2.3, cases A2 and B: a joiner after a letter and a virama.
class ViramaContext {
	const char32_t joiner;
	bool (*const may_follow)(const IdentifierChar &);
	JoinerStep step = JoinerStep::OUTSIDE;
	UScriptCode script = USCRIPT_INHERITED;

	// Modifier letters that combine may sit between the parts of a sequence.
	void _advance(const IdentifierChar &in_char) {
		const uint8_t combining_class = u_getCombiningClass(in_char.code);
		const bool modifier = in_char.category == U_MODIFIER_LETTER;
		if (step == JoinerStep::BASE && combining_class == VIRAMA_COMBINING_CLASS) {
			step = JoinerStep::VIRAMA;
		} else if (!modifier || (step == JoinerStep::VIRAMA && combining_class == 0)) {
			step = JoinerStep::OUTSIDE;
		}
	}

public:
	ViramaContext(char32_t in_joiner, bool (*in_may_follow)(const IdentifierChar &)) :
			joiner(in_joiner), may_follow(in_may_follow) {}

	// Advances and reports at once, so each character is read one time.
	[[nodiscard]] JoinerVerdict read(const IdentifierChar &in_char) {
		if (step == JoinerStep::JOINED) {
			if (is_other_script(script, in_char.script) || !may_follow(in_char)) {
				return JoinerVerdict::REJECT;
			}
			step = JoinerStep::OUTSIDE;
		} else if (step != JoinerStep::OUTSIDE) {
			if (is_other_script(script, in_char.script)) {
				step = JoinerStep::OUTSIDE;
			} else if (step == JoinerStep::VIRAMA && in_char.code == joiner) {
				step = JoinerStep::JOINED;
				return JoinerVerdict::TAKES_JOINER;
			} else {
				_advance(in_char);
			}
		}
		if (step == JoinerStep::OUTSIDE && is_letter_category(in_char.category)) {
			step = JoinerStep::BASE;
			script = in_char.script;
		}
		return JoinerVerdict::UNRELATED;
	}
};

bool is_letter_character(const IdentifierChar &in_char) {
	return is_letter_category(in_char.category);
}

bool is_not_dependent_vowel(const IdentifierChar &in_char) {
	return u_getIntPropertyValue(in_char.code, UCHAR_INDIC_SYLLABIC_CATEGORY) != U_INSC_VOWEL_DEPENDENT;
}

template <int N>
bool is_listed(const char32_t (&in_list)[N], char32_t in_code) {
	for (const char32_t listed : in_list) {
		if (listed == in_code) {
			return true;
		}
	}
	return false;
}

bool is_xid_start(const IdentifierChar &in_char) {
	return is_letter_category(in_char.category) || in_char.category == U_LETTER_NUMBER || is_listed(EXTRA_START_CHARACTERS, in_char.code);
}

bool is_xid_continue(const IdentifierChar &in_char) {
	switch (in_char.category) {
		case U_LETTER_NUMBER:
		case U_NON_SPACING_MARK:
		case U_COMBINING_SPACING_MARK:
		case U_DECIMAL_DIGIT_NUMBER:
		case U_CONNECTOR_PUNCTUATION:
			return true;
		default:
			return is_letter_category(in_char.category) || is_listed(EXTRA_CONTINUE_CHARACTERS, in_char.code);
	}
}

// The three contexts, tried in turn until one has a say about the character.
class JoinerRules {
	CursiveContext cursive;
	ViramaContext non_joiner{ ZERO_WIDTH_NON_JOINER, is_letter_character };
	ViramaContext joiner{ ZERO_WIDTH_JOINER, is_not_dependent_vowel };

public:
	[[nodiscard]] JoinerVerdict read(const IdentifierChar &in_char) {
		JoinerVerdict verdict = cursive.read(in_char);
		if (verdict == JoinerVerdict::UNRELATED) {
			verdict = non_joiner.read(in_char);
		}
		if (verdict == JoinerVerdict::UNRELATED) {
			verdict = joiner.read(in_char);
		}
		return verdict;
	}
};

bool is_syntax_or_space(char32_t in_code) {
	return u_hasBinaryProperty(in_code, UCHAR_PATTERN_SYNTAX) || u_hasBinaryProperty(in_code, UCHAR_PATTERN_WHITE_SPACE) || u_hasBinaryProperty(in_code, UCHAR_NONCHARACTER_CODE_POINT);
}

// False when the code point has no script, or one not recommended for identifiers.
bool try_read_identifier_char(char32_t in_code, IdentifierChar &out_char) {
	UErrorCode err = U_ZERO_ERROR;
	out_char.code = in_code;
	out_char.script = uscript_getScript(in_code, &err);
	if (U_FAILURE(err) || uscript_getUsage(out_char.script) != USCRIPT_USAGE_RECOMMENDED) {
		return false;
	}
	out_char.category = u_charType(in_code);
	out_char.joining_type = u_getIntPropertyValue(in_code, UCHAR_JOINING_TYPE);
	return true;
}

bool is_normalized_nfc(const String &in_text) {
	UErrorCode err = U_ZERO_ERROR;
	const Char16String utf16 = in_text.utf16();
	const UNormalizer2 *normalizer = unorm2_getNFCInstance(&err);
	if (U_FAILURE(err)) {
		return false;
	}
	const bool normalized = unorm2_isNormalized(normalizer, utf16.get_data(), utf16.length(), &err);
	return U_SUCCESS(err) && normalized;
}

} // namespace

bool TextSystemAdvanced::_is_valid_identifier(const String &in_string_arg) const {
#ifndef ICU_STATIC_DATA
	if (!icu_data_loaded) {
		PRINT_WARNING_ONCE("ICU data is not loaded, Unicode security and spoofing detection disabled.");
		return TextSystem::is_valid_identifier(in_string_arg);
	}
#endif

	if (in_string_arg.is_empty() || !is_normalized_nfc(in_string_arg)) {
		return false;
	}

	JoinerRules joiners;
	for (int i = 0; i < in_string_arg.length(); i++) {
		IdentifierChar ch;
		if (!try_read_identifier_char(in_string_arg[i], ch)) {
			return false;
		}
		const JoinerVerdict verdict = joiners.read(ch);
		if (verdict == JoinerVerdict::REJECT) {
			return false;
		}
		if (verdict == JoinerVerdict::TAKES_JOINER) {
			continue;
		}
		const bool fits = i == 0 ? is_xid_start(ch) : is_xid_continue(ch);
		if (!fits || is_syntax_or_space(ch.code)) {
			return false;
		}
	}
	return true;
}

bool TextSystemAdvanced::_is_valid_letter(uint64_t in_unicode) const {
#ifndef ICU_STATIC_DATA
	if (!icu_data_loaded) {
		return TextSystem::is_valid_letter(in_unicode);
	}
#endif

	return u_isalpha(in_unicode);
}

void TextSystemAdvanced::_update_settings() {
	lcd_subpixel_layout.set((TextSystem::FontLCDSubpixelLayout)(int)GET_PROJECT_SETTING("gui/theme/lcd_subpixel_layout"));
	lb_strictness = (LineBreakStrictness)(int)GET_PROJECT_SETTING("internationalization/locale/line_breaking_strictness");
}

TextSystemAdvanced::TextSystemAdvanced() {
	os_locale = OS::get_singleton()->get_locale();
	_insert_feature_sets();
	_bmp_create_font_funcs();
	_update_settings();
	ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &TextSystemAdvanced::_update_settings));
}

void TextSystemAdvanced::_font_clear_system_fallback_cache() {
	_THREAD_SAFE_METHOD_
	for (const KeyValue<SystemFontKey, SystemFontCache> &E : system_fonts) {
		const Vector<SystemFontCacheRec> &sysf_cache = E.value.var;
		for (const SystemFontCacheRec &F : sysf_cache) {
			_free_rid(F.rid);
		}
	}
	system_fonts.clear();
	system_font_data.clear();
}

void TextSystemAdvanced::_cleanup() {
	font_clear_system_fallback_cache();
}

TextSystemAdvanced::~TextSystemAdvanced() {
	_bmp_free_font_funcs();
#ifdef MODULE_FREETYPE_ENABLED
	if (ft_library != nullptr) {
		FT_Done_FreeType(ft_library);
	}
#endif
	if (sc_spoof != nullptr) {
		uspoof_close(sc_spoof);
		sc_spoof = nullptr;
	}
	if (sc_conf != nullptr) {
		uspoof_close(sc_conf);
		sc_conf = nullptr;
	}
	if (allowed != nullptr) {
		uset_close(allowed);
		allowed = nullptr;
	}
	for (const KeyValue<String, UBreakIterator *> &bi : line_break_iterators_per_language) {
		ubrk_close(bi.value);
	}

	std::atexit(u_cleanup);
}
