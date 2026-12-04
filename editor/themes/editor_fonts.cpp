/**************************************************************************/
/*  editor_fonts.cpp                                                      */

#include "editor_fonts.h"

#include "core/io/dir_access.h"
#include "core/os/os.h"
#include "core/string/translation_system.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/builtin_fonts.gen.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/font.h"
#include "scene/scene_string_names.h"

Ref<FontFile> load_external_font(const String &in_path, TextSystem::Hinting in_hinting, TextSystem::FontAntialiasing in_aa, bool in_autohint, TextSystem::SubpixelPositioning in_font_subpixel_positioning, bool in_font_disable_embedded_bitmaps, bool in_msdf = false, TypedArray<Font> *out_fallbacks = nullptr) {
	Ref<FontFile> font;
	font.instantiate();

	Vector<uint8_t> data = FileAccess::get_file_as_bytes(in_path);

	font->set_data(data);
	font->set_multichannel_signed_distance_field(in_msdf);
	font->set_antialiasing(in_aa);
	font->set_hinting(in_hinting);
	font->set_force_autohinter(in_autohint);
	font->set_subpixel_positioning(in_font_subpixel_positioning);
	font->set_disable_embedded_bitmaps(in_font_disable_embedded_bitmaps);

	if (out_fallbacks != nullptr) {
		out_fallbacks->push_back(font);
	}

	return font;
}

Ref<SystemFont> load_system_font(const PackedStringArray &in_names, TextSystem::Hinting in_hinting, TextSystem::FontAntialiasing in_aa, bool in_autohint, TextSystem::SubpixelPositioning in_font_subpixel_positioning, bool in_font_disable_embedded_bitmaps, bool in_msdf = false, TypedArray<Font> *out_fallbacks = nullptr) {
	Ref<SystemFont> font;
	font.instantiate();

	font->set_font_names(in_names);
	font->set_multichannel_signed_distance_field(in_msdf);
	font->set_antialiasing(in_aa);
	font->set_hinting(in_hinting);
	font->set_force_autohinter(in_autohint);
	font->set_subpixel_positioning(in_font_subpixel_positioning);
	font->set_disable_embedded_bitmaps(in_font_disable_embedded_bitmaps);

	if (out_fallbacks != nullptr) {
		out_fallbacks->push_back(font);
	}

	return font;
}

Ref<FontFile> load_internal_font(const uint8_t *in_data_arg, size_t in_size_arg, TextSystem::Hinting in_hinting, TextSystem::FontAntialiasing in_aa, bool in_autohint, TextSystem::SubpixelPositioning in_font_subpixel_positioning, bool in_font_disable_embedded_bitmaps, bool in_msdf = false, TypedArray<Font> *out_fallbacks = nullptr) {
	Ref<FontFile> font;
	font.instantiate();

	font->set_data_ptr(in_data_arg, in_size_arg);
	font->set_multichannel_signed_distance_field(in_msdf);
	font->set_antialiasing(in_aa);
	font->set_hinting(in_hinting);
	font->set_force_autohinter(in_autohint);
	font->set_subpixel_positioning(in_font_subpixel_positioning);
	font->set_disable_embedded_bitmaps(in_font_disable_embedded_bitmaps);

	if (out_fallbacks != nullptr) {
		out_fallbacks->push_back(font);
	}

	return font;
}

Ref<FontVariation> make_bold_font(const Ref<Font> &in_font, double in_embolden, TypedArray<Font> *out_fallbacks = nullptr) {
	Ref<FontVariation> font_var;
	font_var.instantiate();
	font_var->set_base_font(in_font);
	font_var->set_variation_embolden(in_embolden);

	if (out_fallbacks != nullptr) {
		out_fallbacks->push_back(font_var);
	}

	return font_var;
}

void editor_register_fonts(const Ref<Theme> &in_theme) {
	Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);

	TextSystem::FontAntialiasing font_antialiasing = (TextSystem::FontAntialiasing)(int)GET_EDITOR_SETTING("interface/editor/fonts/font_antialiasing");
	int font_hinting_setting = (int)GET_EDITOR_SETTING("interface/editor/fonts/font_hinting");
	TextSystem::SubpixelPositioning font_subpixel_positioning = (TextSystem::SubpixelPositioning)(int)GET_EDITOR_SETTING("interface/editor/fonts/font_subpixel_positioning");
	bool font_disable_embedded_bitmaps = (bool)GET_EDITOR_SETTING("interface/editor/fonts/font_disable_embedded_bitmaps");
	bool font_allow_msdf = (bool)GET_EDITOR_SETTING("interface/editor/fonts/font_allow_msdf");

	TextSystem::Hinting font_hinting;
	TextSystem::Hinting font_mono_hinting;
	switch (font_hinting_setting) {
		case 0:
			// The "Auto" setting uses the setting that best matches the OS' font rendering:
			// - macOS doesn't use font hinting.
			// - Windows uses ClearType, which is in between "Light" and "Normal" hinting.
			// - Linux has configurable font hinting, but most distributions including Ubuntu default to "Light".
#ifdef MACOS_ENABLED
			font_hinting = TextSystem::HINTING_NONE;
			font_mono_hinting = TextSystem::HINTING_NONE;
#else
			font_hinting = TextSystem::HINTING_LIGHT;
			font_mono_hinting = TextSystem::HINTING_LIGHT;
#endif
			break;
		case 1:
			font_hinting = TextSystem::HINTING_NONE;
			font_mono_hinting = TextSystem::HINTING_NONE;
			break;
		case 2:
			font_hinting = TextSystem::HINTING_LIGHT;
			font_mono_hinting = TextSystem::HINTING_LIGHT;
			break;
		default:
			font_hinting = TextSystem::HINTING_NORMAL;
			font_mono_hinting = TextSystem::HINTING_LIGHT;
			break;
	}

	// Load built-in fonts.
	const int default_font_size = int(GET_EDITOR_SETTING("interface/editor/fonts/main_font_size")) * EDSCALE;
	const float embolden_strength = 0.6;

	Ref<Font> default_font = load_internal_font(_font_Inter_Regular, _font_Inter_Regular_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false);
	Ref<Font> default_font_msdf = load_internal_font(_font_Inter_Regular, _font_Inter_Regular_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, font_allow_msdf);

	Dictionary default_features;
	default_features["calt"] = false; // Disable contextual alternates by default.
	default_features["ss04"] = true; // Serifed I, tailed l for better distinction.
	default_features["tnum"] = true; // Tabular numbers for better alignment.

	String noto_cjk_path;
	String noto_cjk_bold_path;
	{
		Vector<String> var_suffix;

		// Note: Most Noto Sans CJK versions support all glyph variations, but select the best matching one in case it's not.
		String locale = TranslationSystem::get_singleton()->get_tool_locale();
		if (!locale.begins_with("zh") && !locale.begins_with("ja") && !locale.begins_with("ko")) {
			locale = OS::get_singleton()->get_locale();
		}
		if (locale.begins_with("zh") && (locale.contains("Hans") || locale.contains("CN") || locale.contains("SG"))) {
			var_suffix = { "SC", "TC", "HK", "KR", "JP" };
		} else if (locale.begins_with("zh") && locale.contains("HK")) {
			var_suffix = { "HK", "TC", "SC", "KR", "JP" };
		} else if (locale.begins_with("zh") && (locale.contains("Hant") || locale.contains("MO") || locale.contains("TW"))) {
			var_suffix = { "TC", "HK", "SC", "KR", "JP" };
		} else if (locale.begins_with("ko")) {
			var_suffix = { "KR", "HK", "SC", "TC", "JP" };
		} else if (locale.begins_with("ja")) {
			var_suffix = { "JP", "HK", "KR", "SC", "TC" };
		} else {
			var_suffix = { "HK", "KR", "SC", "TC", "JP" };
		}
		for (int64_t i = 0; i < var_suffix.size(); i++) {
			if (noto_cjk_path.is_empty()) {
				noto_cjk_path = OS::get_singleton()->get_system_font_path("Noto Sans CJK " + var_suffix[i], 400, 100);
			}
			if (noto_cjk_bold_path.is_empty()) {
				noto_cjk_bold_path = OS::get_singleton()->get_system_font_path("Noto Sans CJK " + var_suffix[i], 800, 100);
			}
		}
	}

	TypedArray<Font> fallbacks;
	Ref<FontFile> arabic_font = load_internal_font(_font_Vazirmatn_Regular, _font_Vazirmatn_Regular_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	Ref<FontFile> bengali_font = load_internal_font(_font_NotoSansBengali_Regular, _font_NotoSansBengali_Regular_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	Ref<FontFile> devanagari_font = load_internal_font(_font_NotoSansDevanagari_Regular, _font_NotoSansDevanagari_Regular_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	Ref<FontFile> georgian_font = load_internal_font(_font_NotoSansGeorgian_Regular, _font_NotoSansGeorgian_Regular_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	Ref<FontFile> hebrew_font = load_internal_font(_font_NotoSansHebrew_Regular, _font_NotoSansHebrew_Regular_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	Ref<FontFile> malayalam_font = load_internal_font(_font_NotoSansMalayalamUI_Regular, _font_NotoSansMalayalamUI_Regular_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	Ref<FontFile> oriya_font = load_internal_font(_font_NotoSansOriya_Regular, _font_NotoSansOriya_Regular_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	Ref<FontFile> sinhala_font = load_internal_font(_font_NotoSansSinhala_Regular, _font_NotoSansSinhala_Regular_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	Ref<FontFile> tamil_font = load_internal_font(_font_NotoSansTamilUI_Regular, _font_NotoSansTamilUI_Regular_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	Ref<FontFile> telugu_font = load_internal_font(_font_NotoSansTeluguUI_Regular, _font_NotoSansTeluguUI_Regular_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	Ref<FontFile> thai_font = load_internal_font(_font_NotoSansThai_Regular, _font_NotoSansThai_Regular_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	if (!noto_cjk_path.is_empty()) {
		load_external_font(noto_cjk_path, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	}
	Ref<FontFile> fallback_font = load_internal_font(_font_DroidSansFallback, _font_DroidSansFallback_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	fallback_font->set_language_support_override("ja", false);
	fallback_font->set_language_support_override("zh", true);
	fallback_font->set_language_support_override("ko", true);
	fallback_font->set_language_support_override("*", false);
	Ref<FontFile> japanese_font = load_internal_font(_font_DroidSansJapanese, _font_DroidSansJapanese_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks);
	japanese_font->set_language_support_override("ja", true);
	japanese_font->set_language_support_override("zh", false);
	japanese_font->set_language_support_override("ko", false);
	japanese_font->set_language_support_override("*", false);
	default_font->set_fallbacks(fallbacks);
	default_font_msdf->set_fallbacks(fallbacks);

	Ref<FontFile> default_font_bold = load_internal_font(_font_Inter_Bold, _font_Inter_Bold_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false);
	Ref<FontFile> default_font_bold_msdf = load_internal_font(_font_Inter_Bold, _font_Inter_Bold_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, font_allow_msdf);

	TypedArray<Font> fallbacks_bold;
	Ref<FontFile> arabic_font_bold = load_internal_font(_font_Vazirmatn_Bold, _font_Vazirmatn_Bold_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks_bold);
	Ref<FontFile> bengali_font_bold = load_internal_font(_font_NotoSansBengali_Bold, _font_NotoSansBengali_Bold_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks_bold);
	Ref<FontFile> devanagari_font_bold = load_internal_font(_font_NotoSansDevanagari_Bold, _font_NotoSansDevanagari_Bold_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks_bold);
	Ref<FontFile> georgian_font_bold = load_internal_font(_font_NotoSansGeorgian_Bold, _font_NotoSansGeorgian_Bold_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks_bold);
	Ref<FontFile> hebrew_font_bold = load_internal_font(_font_NotoSansHebrew_Bold, _font_NotoSansHebrew_Bold_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks_bold);
	Ref<FontFile> malayalam_font_bold = load_internal_font(_font_NotoSansMalayalamUI_Bold, _font_NotoSansMalayalamUI_Bold_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks_bold);
	Ref<FontFile> oriya_font_bold = load_internal_font(_font_NotoSansOriya_Bold, _font_NotoSansOriya_Bold_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks_bold);
	Ref<FontFile> sinhala_font_bold = load_internal_font(_font_NotoSansSinhala_Bold, _font_NotoSansSinhala_Bold_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks_bold);
	Ref<FontFile> tamil_font_bold = load_internal_font(_font_NotoSansTamilUI_Bold, _font_NotoSansTamilUI_Bold_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks_bold);
	Ref<FontFile> telugu_font_bold = load_internal_font(_font_NotoSansTeluguUI_Bold, _font_NotoSansTeluguUI_Bold_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks_bold);
	Ref<FontFile> thai_font_bold = load_internal_font(_font_NotoSansThai_Bold, _font_NotoSansThai_Bold_size, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks_bold);
	if (!noto_cjk_bold_path.is_empty()) {
		load_external_font(noto_cjk_bold_path, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false, &fallbacks_bold);
	}
	Ref<FontVariation> fallback_font_bold = make_bold_font(fallback_font, embolden_strength, &fallbacks_bold);
	Ref<FontVariation> japanese_font_bold = make_bold_font(japanese_font, embolden_strength, &fallbacks_bold);

	if (OS::get_singleton()->has_feature("system_fonts")) {
		PackedStringArray emoji_font_names = {
			"Apple Color Emoji",
			"Segoe UI Emoji",
			"Noto Color Emoji",
			"Twitter Color Emoji",
			"OpenMoji",
			"EmojiOne Color"
		};
		Ref<SystemFont> emoji_font = load_system_font(emoji_font_names, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, false);
		fallbacks.push_back(emoji_font);
		fallbacks_bold.push_back(emoji_font);
	}

	default_font_bold->set_fallbacks(fallbacks_bold);
	default_font_bold_msdf->set_fallbacks(fallbacks_bold);

	Ref<FontFile> default_font_mono = load_internal_font(_font_JetBrainsMono_Regular, _font_JetBrainsMono_Regular_size, font_mono_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps);
	default_font_mono->set_subpixel_positioning(TextSystem::SUBPIXEL_POSITIONING_DISABLED);
	default_font_mono->set_keep_rounding_remainders(false);
	default_font_mono->set_fallbacks(fallbacks);

	// Init base font configs and load custom fonts.
	String custom_font_path = GET_EDITOR_SETTING("interface/editor/fonts/main_font");
	String custom_font_path_bold = GET_EDITOR_SETTING("interface/editor/fonts/main_font_bold");
	String custom_font_path_source = GET_EDITOR_SETTING("interface/editor/fonts/code_font");

	Ref<FontVariation> default_fc;
	default_fc.instantiate();
	if (custom_font_path.length() > 0 && dir->file_exists(custom_font_path)) {
		Ref<FontFile> custom_font = load_external_font(custom_font_path, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps);
		{
			TypedArray<Font> fallback_custom = { default_font };
			custom_font->set_fallbacks(fallback_custom);
		}
		default_fc->set_base_font(custom_font);
	} else {
		EditorSettings::get_singleton()->set_manually("interface/editor/fonts/main_font", "");
		default_fc->set_opentype_features(default_features);
		default_fc->set_base_font(default_font);
	}
	default_fc->set_spacing(TextSystem::SPACING_TOP, -EDSCALE);
	default_fc->set_spacing(TextSystem::SPACING_BOTTOM, -EDSCALE);
	Dictionary default_fc_opentype;
	default_fc_opentype["weight"] = 400;
	default_fc->set_variation_opentype(default_fc_opentype);

	Ref<FontVariation> default_fc_msdf;
	default_fc_msdf.instantiate();
	if (custom_font_path.length() > 0 && dir->file_exists(custom_font_path)) {
		Ref<FontFile> custom_font = load_external_font(custom_font_path, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, font_allow_msdf);
		{
			TypedArray<Font> fallback_custom = { default_font_msdf };
			custom_font->set_fallbacks(fallback_custom);
		}
		default_fc_msdf->set_base_font(custom_font);
	} else {
		EditorSettings::get_singleton()->set_manually("interface/editor/fonts/main_font", "");
		default_fc_msdf->set_opentype_features(default_features);
		default_fc_msdf->set_base_font(default_font_msdf);
	}
	default_fc_msdf->set_spacing(TextSystem::SPACING_TOP, -EDSCALE);
	default_fc_msdf->set_spacing(TextSystem::SPACING_BOTTOM, -EDSCALE);
	default_fc_msdf->set_variation_opentype(default_fc_opentype);

	Ref<FontVariation> bold_fc;
	bold_fc.instantiate();
	if (custom_font_path_bold.length() > 0 && dir->file_exists(custom_font_path_bold)) {
		Ref<FontFile> custom_font = load_external_font(custom_font_path_bold, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps);
		{
			TypedArray<Font> fallback_custom = { default_font_bold };
			custom_font->set_fallbacks(fallback_custom);
		}
		bold_fc->set_base_font(custom_font);
	} else if (custom_font_path.length() > 0 && dir->file_exists(custom_font_path)) {
		Ref<FontFile> custom_font = load_external_font(custom_font_path, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps);
		{
			TypedArray<Font> fallback_custom = { default_font_bold };
			custom_font->set_fallbacks(fallback_custom);
		}
		bold_fc->set_base_font(custom_font);
		if (!custom_font->get_supported_variation_list().has(TS->name_to_tag("wght"))) {
			bold_fc->set_variation_embolden(embolden_strength);
		}
	} else {
		EditorSettings::get_singleton()->set_manually("interface/editor/fonts/main_font_bold", "");
		bold_fc->set_opentype_features(default_features);
		bold_fc->set_base_font(default_font_bold);
	}
	bold_fc->set_spacing(TextSystem::SPACING_TOP, -EDSCALE);
	bold_fc->set_spacing(TextSystem::SPACING_BOTTOM, -EDSCALE);
	Dictionary bold_fc_opentype;
	bold_fc_opentype["weight"] = 700;
	bold_fc->set_variation_opentype(bold_fc_opentype);

	Ref<FontVariation> bold_fc_msdf;
	bold_fc_msdf.instantiate();
	if (custom_font_path_bold.length() > 0 && dir->file_exists(custom_font_path_bold)) {
		Ref<FontFile> custom_font = load_external_font(custom_font_path_bold, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, font_allow_msdf);
		{
			TypedArray<Font> fallback_custom = { default_font_bold_msdf };
			custom_font->set_fallbacks(fallback_custom);
		}
		bold_fc_msdf->set_base_font(custom_font);
	} else if (custom_font_path.length() > 0 && dir->file_exists(custom_font_path)) {
		Ref<FontFile> custom_font = load_external_font(custom_font_path, font_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps, font_allow_msdf);
		{
			TypedArray<Font> fallback_custom = { default_font_bold_msdf };
			custom_font->set_fallbacks(fallback_custom);
		}
		bold_fc_msdf->set_base_font(custom_font);
		if (!custom_font->get_supported_variation_list().has(TS->name_to_tag("wght"))) {
			bold_fc_msdf->set_variation_embolden(embolden_strength);
		}
	} else {
		EditorSettings::get_singleton()->set_manually("interface/editor/fonts/main_font_bold", "");
		bold_fc_msdf->set_opentype_features(default_features);
		bold_fc_msdf->set_base_font(default_font_bold_msdf);
	}
	bold_fc_msdf->set_spacing(TextSystem::SPACING_TOP, -EDSCALE);
	bold_fc_msdf->set_spacing(TextSystem::SPACING_BOTTOM, -EDSCALE);
	bold_fc_msdf->set_variation_opentype(bold_fc_opentype);

	if (!String(GET_EDITOR_SETTING("interface/editor/fonts/main_font_custom_opentype_features")).is_empty()) {
		Vector<String> subtag = String(GET_EDITOR_SETTING("interface/editor/fonts/main_font_custom_opentype_features")).split(",");
		if (!subtag.is_empty()) {
			Dictionary ftrs;
			for (int i = 0; i < subtag.size(); i++) {
				Vector<String> subtag_a = subtag[i].split("=");
				if (subtag_a.size() == 2) {
					ftrs[TS->name_to_tag(subtag_a[0])] = subtag_a[1].to_int();
				} else if (subtag_a.size() == 1) {
					ftrs[TS->name_to_tag(subtag_a[0])] = 1;
				}
			}
			default_fc->set_opentype_features(ftrs);
			default_fc_msdf->set_opentype_features(ftrs);
			bold_fc->set_opentype_features(ftrs);
			bold_fc_msdf->set_opentype_features(ftrs);
		}
	}

	Ref<FontVariation> mono_fc;
	mono_fc.instantiate();
	if (custom_font_path_source.length() > 0 && dir->file_exists(custom_font_path_source)) {
		Ref<FontFile> custom_font = load_external_font(custom_font_path_source, font_mono_hinting, font_antialiasing, true, font_subpixel_positioning, font_disable_embedded_bitmaps);
		custom_font->set_subpixel_positioning(TextSystem::SUBPIXEL_POSITIONING_DISABLED);
		custom_font->set_keep_rounding_remainders(false);
		{
			TypedArray<Font> fallback_custom = { default_font_mono };
			custom_font->set_fallbacks(fallback_custom);
		}
		mono_fc->set_base_font(custom_font);
	} else {
		EditorSettings::get_singleton()->set_manually("interface/editor/fonts/code_font", "");
		mono_fc->set_base_font(default_font_mono);
	}
	mono_fc->set_spacing(TextSystem::SPACING_TOP, -EDSCALE);
	mono_fc->set_spacing(TextSystem::SPACING_BOTTOM, -EDSCALE);

	Ref<FontVariation> mono_other_fc = mono_fc->duplicate();

	// Enable contextual alternates (coding ligatures) and custom features for the source editor font.
	int ot_mode = GET_EDITOR_SETTING("interface/editor/fonts/code_font_contextual_ligatures");
	switch (ot_mode) {
		case 1: { // Disable ligatures.
			Dictionary ftrs;
			ftrs[TS->name_to_tag("calt")] = 0;
			mono_fc->set_opentype_features(ftrs);
		} break;
		case 2: { // Custom.
			Vector<String> subtag = String(GET_EDITOR_SETTING("interface/editor/fonts/code_font_custom_opentype_features")).split(",");
			Dictionary ftrs;
			for (int i = 0; i < subtag.size(); i++) {
				Vector<String> subtag_a = subtag[i].split("=");
				if (subtag_a.size() == 2) {
					ftrs[TS->name_to_tag(subtag_a[0])] = subtag_a[1].to_int();
				} else if (subtag_a.size() == 1) {
					ftrs[TS->name_to_tag(subtag_a[0])] = 1;
				}
			}
			mono_fc->set_opentype_features(ftrs);
		} break;
		default: { // Enabled.
			Dictionary ftrs;
			ftrs[TS->name_to_tag("calt")] = 1;
			mono_fc->set_opentype_features(ftrs);
		} break;
	}

	Vector<String> variation_tags = String(GET_EDITOR_SETTING("interface/editor/fonts/code_font_custom_variations")).split(",");
	Dictionary variations_mono;
	for (int i = 0; i < variation_tags.size(); i++) {
		Vector<String> subtag_a = variation_tags[i].split("=");
		if (subtag_a.size() == 2) {
			variations_mono[TS->name_to_tag(subtag_a[0])] = subtag_a[1].to_float();
		} else if (subtag_a.size() == 1) {
			variations_mono[TS->name_to_tag(subtag_a[0])] = 1;
		}
	}
	if (!variations_mono.is_empty()) {
		mono_fc->set_variation_opentype(variations_mono);
	}

	{
		// Disable contextual alternates (coding ligatures).
		Dictionary ftrs;
		ftrs[TS->name_to_tag("calt")] = 0;
		mono_other_fc->set_opentype_features(ftrs);
	}

	// Use fake bold/italics to style the editor log's `print_rich()` output.
	// Use stronger embolden strength to make bold easier to distinguish from regular text.
	Ref<FontVariation> mono_other_fc_bold = mono_other_fc->duplicate();
	mono_other_fc_bold->set_variation_embolden(0.8);

	Ref<FontVariation> mono_other_fc_italic = mono_other_fc->duplicate();
	mono_other_fc_italic->set_variation_transform(Transform2D(1.0, 0.2, 0.0, 1.0, 0.0, 0.0));

	Ref<FontVariation> mono_other_fc_bold_italic = mono_other_fc->duplicate();
	mono_other_fc_bold_italic->set_variation_embolden(0.8);
	mono_other_fc_bold_italic->set_variation_transform(Transform2D(1.0, 0.2, 0.0, 1.0, 0.0, 0.0));

	Ref<FontVariation> mono_other_fc_mono = mono_other_fc->duplicate();
	// Use a different font style to distinguish `[code]` in rich prints.
	// This emulates the "faint" styling used in ANSI escape codes by using a slightly thinner font.
	mono_other_fc_mono->set_variation_embolden(-0.25);
	mono_other_fc_mono->set_variation_transform(Transform2D(1.0, 0.1, 0.0, 1.0, 0.0, 0.0));

	Ref<FontVariation> italic_fc = default_fc->duplicate();
	italic_fc->set_variation_transform(Transform2D(1.0, 0.2, 0.0, 1.0, 0.0, 0.0));

	Ref<FontVariation> bold_italic_fc = bold_fc->duplicate();
	bold_italic_fc->set_variation_transform(Transform2D(1.0, 0.2, 0.0, 1.0, 0.0, 0.0));

	// Setup theme.

	in_theme->set_default_font(default_fc); // Default theme font config.
	in_theme->set_default_font_size(default_font_size);

	// Main font.

	in_theme->set_font("main", EditorStringName(EditorFonts), default_fc);
	in_theme->set_font("main_msdf", EditorStringName(EditorFonts), default_fc_msdf);
	in_theme->set_font_size("main_size", EditorStringName(EditorFonts), default_font_size);

	in_theme->set_font("bold", EditorStringName(EditorFonts), bold_fc);
	in_theme->set_font("main_bold_msdf", EditorStringName(EditorFonts), bold_fc_msdf);
	in_theme->set_font_size("bold_size", EditorStringName(EditorFonts), default_font_size);

	in_theme->set_font("italic", EditorStringName(EditorFonts), italic_fc);
	in_theme->set_font_size("italic_size", EditorStringName(EditorFonts), default_font_size);

	// Title font.

	in_theme->set_font("title", EditorStringName(EditorFonts), bold_fc);
	in_theme->set_font_size("title_size", EditorStringName(EditorFonts), default_font_size + 1 * EDSCALE);

	in_theme->set_type_variation("MainScreenContainer", "TabContainer");
	in_theme->set_font(SCENE_NAME(font), "MainScreenContainer", bold_fc);
	in_theme->set_font_size(SCENE_NAME(font_size), "MainScreenContainer", default_font_size + 2 * EDSCALE);

	in_theme->set_type_variation("MainScreenButton", "Button");
	in_theme->set_font(SCENE_NAME(font), "MainScreenButton", bold_fc);
	in_theme->set_font_size(SCENE_NAME(font_size), "MainScreenButton", default_font_size + 2 * EDSCALE);

	// Labels.

	in_theme->set_font(SCENE_NAME(font), "Label", default_fc);

	in_theme->set_type_variation("HeaderSmall", "Label");
	in_theme->set_font(SCENE_NAME(font), "HeaderSmall", bold_fc);
	in_theme->set_font_size(SCENE_NAME(font_size), "HeaderSmall", default_font_size);

	in_theme->set_type_variation("HeaderMedium", "Label");
	in_theme->set_font(SCENE_NAME(font), "HeaderMedium", bold_fc);
	in_theme->set_font_size(SCENE_NAME(font_size), "HeaderMedium", default_font_size + 1 * EDSCALE);

	in_theme->set_type_variation("HeaderLarge", "Label");
	in_theme->set_font(SCENE_NAME(font), "HeaderLarge", bold_fc);
	in_theme->set_font_size(SCENE_NAME(font_size), "HeaderLarge", default_font_size + 3 * EDSCALE);

	in_theme->set_font("normal_font", "RichTextLabel", default_fc);
	in_theme->set_font("bold_font", "RichTextLabel", bold_fc);
	in_theme->set_font("italics_font", "RichTextLabel", italic_fc);
	in_theme->set_font("bold_italics_font", "RichTextLabel", bold_italic_fc);

	// Documentation fonts
	in_theme->set_font_size("doc_size", EditorStringName(EditorFonts), int(GET_EDITOR_SETTING("text_editor/help/help_font_size")) * EDSCALE);
	in_theme->set_font("doc", EditorStringName(EditorFonts), default_fc);
	in_theme->set_font("doc_bold", EditorStringName(EditorFonts), bold_fc);
	in_theme->set_font("doc_italic", EditorStringName(EditorFonts), italic_fc);
	in_theme->set_font_size("doc_title_size", EditorStringName(EditorFonts), int(GET_EDITOR_SETTING("text_editor/help/help_title_font_size")) * EDSCALE);
	in_theme->set_font("doc_title", EditorStringName(EditorFonts), bold_fc);
	in_theme->set_font_size("doc_source_size", EditorStringName(EditorFonts), int(GET_EDITOR_SETTING("text_editor/help/help_source_font_size")) * EDSCALE);
	in_theme->set_font("doc_source", EditorStringName(EditorFonts), mono_fc);
	in_theme->set_font_size("doc_keyboard_size", EditorStringName(EditorFonts), (int(GET_EDITOR_SETTING("text_editor/help/help_source_font_size")) - 1) * EDSCALE);
	in_theme->set_font("doc_keyboard", EditorStringName(EditorFonts), mono_fc);

	// Ruler font
	in_theme->set_font_size("rulers_size", EditorStringName(EditorFonts), 8 * EDSCALE);
	in_theme->set_font("rulers", EditorStringName(EditorFonts), default_fc);

	// Rotation widget font
	in_theme->set_font_size("rotation_control_size", EditorStringName(EditorFonts), 13 * EDSCALE);
	in_theme->set_font("rotation_control", EditorStringName(EditorFonts), default_fc);

	// Code font
	in_theme->set_font_size("source_size", EditorStringName(EditorFonts), int(GET_EDITOR_SETTING("interface/editor/fonts/code_font_size")) * EDSCALE);
	in_theme->set_font("source", EditorStringName(EditorFonts), mono_fc);

	in_theme->set_font_size("expression_size", EditorStringName(EditorFonts), (int(GET_EDITOR_SETTING("interface/editor/fonts/code_font_size")) - 1) * EDSCALE);
	in_theme->set_font("expression", EditorStringName(EditorFonts), mono_other_fc);

	in_theme->set_font_size("output_source_size", EditorStringName(EditorFonts), int(GET_EDITOR_SETTING("run/output/font_size")) * EDSCALE);
	in_theme->set_font("output_source", EditorStringName(EditorFonts), mono_other_fc);
	in_theme->set_font("output_source_bold", EditorStringName(EditorFonts), mono_other_fc_bold);
	in_theme->set_font("output_source_italic", EditorStringName(EditorFonts), mono_other_fc_italic);
	in_theme->set_font("output_source_bold_italic", EditorStringName(EditorFonts), mono_other_fc_bold_italic);
	in_theme->set_font("output_source_mono", EditorStringName(EditorFonts), mono_other_fc_mono);

	in_theme->set_font_size("status_source_size", EditorStringName(EditorFonts), default_font_size);
	in_theme->set_font("status_source", EditorStringName(EditorFonts), mono_other_fc);
}
