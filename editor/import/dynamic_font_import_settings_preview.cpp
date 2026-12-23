/**************************************************************************/
/*  dynamic_font_import_settings_preview.cpp                              */

#include "editor/editor_string_names.h"
#include "editor/import/dynamic_font_import_settings.h"
#include "editor/themes/editor_scale.h"
#include "systems/text/text_system.h"

// The choices named "Except Pixel Fonts" turn the feature off for pixel fonts.
static TextSystem::Hinting resolve_font_hinting(int p_choice, bool p_pixel_font) {
	if (p_choice == 3) {
		return p_pixel_font ? TextSystem::HINTING_NONE : TextSystem::HINTING_LIGHT;
	}
	if (p_choice == 4) {
		return p_pixel_font ? TextSystem::HINTING_NONE : TextSystem::HINTING_NORMAL;
	}
	return (TextSystem::Hinting)p_choice;
}

static TextSystem::SubpixelPositioning resolve_font_subpixel(int p_choice, bool p_pixel_font) {
	if (p_choice == 4) {
		return p_pixel_font ? TextSystem::SUBPIXEL_POSITIONING_DISABLED : TextSystem::SUBPIXEL_POSITIONING_AUTO;
	}
	return (TextSystem::SubpixelPositioning)p_choice;
}

struct FontPreviewProperty {
	const char *name;
	// Mipmaps and embedded bitmaps only reach the preview when the user edits them.
	bool applied_on_open;
	void (*apply)(FontFile &r_font, const Variant &p_value, bool p_pixel_font);
};

static const FontPreviewProperty FONT_PREVIEW_PROPERTIES[] = {
	{ "antialiasing", true, [](FontFile &r_font, const Variant &p_value, bool) { r_font.set_antialiasing((TextSystem::FontAntialiasing)p_value.operator int()); } },
	{ "generate_mipmaps", false, [](FontFile &r_font, const Variant &p_value, bool) { r_font.set_generate_mipmaps(p_value); } },
	{ "disable_embedded_bitmaps", false, [](FontFile &r_font, const Variant &p_value, bool) { r_font.set_disable_embedded_bitmaps(p_value); } },
	{ "multichannel_signed_distance_field", true, [](FontFile &r_font, const Variant &p_value, bool) { r_font.set_multichannel_signed_distance_field(p_value); } },
	{ "msdf_pixel_range", true, [](FontFile &r_font, const Variant &p_value, bool) { r_font.set_msdf_pixel_range(p_value); } },
	{ "msdf_size", true, [](FontFile &r_font, const Variant &p_value, bool) { r_font.set_msdf_size(p_value); } },
	{ "allow_system_fallback", true, [](FontFile &r_font, const Variant &p_value, bool) { r_font.set_allow_system_fallback(p_value); } },
	{ "force_autohinter", true, [](FontFile &r_font, const Variant &p_value, bool) { r_font.set_force_autohinter(p_value); } },
	{ "modulate_color_glyphs", true, [](FontFile &r_font, const Variant &p_value, bool) { r_font.set_modulate_color_glyphs(p_value); } },
	{ "hinting", true, [](FontFile &r_font, const Variant &p_value, bool p_pixel_font) { r_font.set_hinting(resolve_font_hinting(p_value, p_pixel_font)); } },
	{ "subpixel_positioning", true, [](FontFile &r_font, const Variant &p_value, bool p_pixel_font) { r_font.set_subpixel_positioning(resolve_font_subpixel(p_value, p_pixel_font)); } },
	{ "keep_rounding_remainders", true, [](FontFile &r_font, const Variant &p_value, bool) { r_font.set_keep_rounding_remainders(p_value); } },
	{ "oversampling", true, [](FontFile &r_font, const Variant &p_value, bool) { r_font.set_oversampling(p_value); } },
};

bool DynamicFontImportSettingsDialog::is_pixel_outline(const PackedVector3Array &p_points, const PackedInt32Array &p_contours) {
	int first = 0;
	for (int i = 0; i < p_contours.size(); i++) {
		const int last = p_contours[i];
		for (int j = first; j <= last; j++) {
			const Vector3 point = p_points[j];
			const Vector3 next = p_points[j < last ? j + 1 : first];
			const bool on_curve = point.z == (real_t)TextSystem::CONTOUR_CURVE_TAG_ON;
			const bool slanted = !Math::is_equal_approx(point.x, next.x) && !Math::is_equal_approx(point.y, next.y);
			if (!on_curve || slanted) {
				return false;
			}
		}
		first = last + 1;
	}
	return true;
}

static bool is_pixel_font(const RID &p_font) {
	const PackedInt32Array glyphs = TS->font_get_supported_glyphs(p_font);
	for (int32_t glyph : glyphs) {
		// Not const, so a missing key reads as empty.
		Dictionary outline = TS->font_get_glyph_contours(p_font, 16, glyph);
		if (!DynamicFontImportSettingsDialog::is_pixel_outline(outline["points"], outline["contours"])) {
			return false;
		}
	}
	return true;
}

// Shows one character of each script the font covers, or its first characters when it covers none.
static String make_font_preview_sample(const Ref<FontFile> &p_font) {
	static const String sample_base = U"12漢字ԱբΑαАбΑαאבابܐܒހށआআਆઆଆஆఆಆആආกิກິༀကႠა한글ሀᎣᐁᚁᚠᜀᜠᝀᝠកᠠᤁᥐAb😀";
	String sample;
	for (int i = 0; i < sample_base.length(); i++) {
		if (p_font->has_char(sample_base[i])) {
			sample += sample_base[i];
		}
	}
	return sample.is_empty() ? p_font->get_supported_chars().substr(0, 6) : sample;
}

void DynamicFontImportSettingsDialog::_load_preview_font(const Vector<uint8_t> &p_data) {
	font_preview.instantiate();
	font_preview->set_data(p_data);

	const Array rids = font_preview->get_rids();
	if (!rids.is_empty()) {
		is_pixel = is_pixel_font(rids[0]);
	}

	font_preview_label->set_text(make_font_preview_sample(font_preview));

	const Ref<Font> bold_font = get_theme_font(CACHED_NAME("bold"), EditorStringName(EditorFonts));
	if (bold_font.is_valid()) {
		font_name_label->add_theme_font_override("bold_font", bold_font);
	}
	font_name_label->set_text(vformat("%s (%s)", font_preview->get_font_name(), font_preview->get_font_style_name()));
}

void DynamicFontImportSettingsDialog::_show_preview_font() {
	font_preview_label->add_theme_font_override(SCENE_NAME(font), font_preview);
	font_preview_label->add_theme_font_size_override(SCENE_NAME(font_size), 200 * EDSCALE);
	font_preview_label->queue_redraw();
}

void DynamicFontImportSettingsDialog::_apply_preview_settings() {
	if (font_preview.is_null()) {
		return;
	}
	for (const FontPreviewProperty &property : FONT_PREVIEW_PROPERTIES) {
		if (property.applied_on_open) {
			property.apply(**font_preview, import_settings_data->get(property.name), is_pixel);
		}
	}
}

void DynamicFontImportSettingsDialog::_main_prop_changed(const String &in_edited_property) {
	if (font_preview.is_valid()) {
		for (const FontPreviewProperty &property : FONT_PREVIEW_PROPERTIES) {
			if (in_edited_property == property.name) {
				property.apply(**font_preview, import_settings_data->get(property.name), is_pixel);
				break;
			}
		}
		// The distance field option changes which configuration properties are shown.
		const bool msdf_changed = in_edited_property == "multichannel_signed_distance_field";
		if (msdf_changed) {
			_variation_selected();
		}
		if (msdf_changed || in_edited_property == "antialiasing" || in_edited_property == "subpixel_positioning") {
			_variations_validate();
		}
	}
	_show_preview_font();
}

// Each note starts with its own line break, after any warning.
String DynamicFontImportSettingsDialog::_get_rendering_notes() const {
	String notes;
	if ((TextSystem::FontAntialiasing)(int)import_settings_data->get("antialiasing") == TextSystem::FONT_ANTIALIASING_LCD) {
		notes += "\n" + TTR("Note: LCD Subpixel antialiasing is selected, each of the glyphs will be pre-rendered for all supported subpixel layouts (5x).");
	}
	if (resolve_font_subpixel(import_settings_data->get("subpixel_positioning"), is_pixel) != TextSystem::SUBPIXEL_POSITIONING_DISABLED) {
		notes += "\n" + TTR("Note: Subpixel positioning is selected, each of the glyphs might be pre-rendered for multiple subpixel offsets (up to 4x).");
	}
	return notes;
}
