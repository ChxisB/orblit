/**************************************************************************/
/*  resource_importer_dynamic_font.cpp                                    */

#include "resource_importer_dynamic_font.h"

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "editor/import/dynamic_font_import_settings.h"
#include "scene/resources/font.h"
#include "systems/text/text_system.h"

String ResourceImporterDynamicFont::get_importer_name() const {
	return "font_data_dynamic";
}

String ResourceImporterDynamicFont::get_visible_name() const {
	return "Font Data (Dynamic Font)";
}

void ResourceImporterDynamicFont::get_recognized_extensions(List<String> *in_extensions) const {
	if (in_extensions) {
		in_extensions->push_back("ttf");
		in_extensions->push_back("ttc");
		in_extensions->push_back("otf");
		in_extensions->push_back("otc");
		in_extensions->push_back("woff");
		in_extensions->push_back("woff2");
		in_extensions->push_back("pfb");
		in_extensions->push_back("pfm");
	}
}

String ResourceImporterDynamicFont::get_save_extension() const {
	return "fontdata";
}

String ResourceImporterDynamicFont::get_resource_type() const {
	return "FontFile";
}

void ResourceImporterDynamicFont::get_build_dependencies(const String &in_path, HashSet<String> *out_dependencies) {
	Ref<FontFile> font = ResourceLoader::load(in_path);
	if (font.is_valid() && font->is_multichannel_signed_distance_field()) {
		out_dependencies->insert("module_msdfgen_enabled");
	}
}

bool ResourceImporterDynamicFont::get_option_visibility(const String &in_path, const String &in_option, const HashMap<StringName, Variant> &in_options) const {
	if (in_option == "msdf_pixel_range" && !bool(in_options["multichannel_signed_distance_field"])) {
		return false;
	}
	if (in_option == "msdf_size" && !bool(in_options["multichannel_signed_distance_field"])) {
		return false;
	}
	if (in_option == "antialiasing" && bool(in_options["multichannel_signed_distance_field"])) {
		return false;
	}
	if (in_option == "oversampling" && bool(in_options["multichannel_signed_distance_field"])) {
		return false;
	}
	if (in_option == "subpixel_positioning" && bool(in_options["multichannel_signed_distance_field"])) {
		return false;
	}
	if (in_option == "keep_rounding_remainders" && bool(in_options["multichannel_signed_distance_field"])) {
		return false;
	}
	return true;
}

int ResourceImporterDynamicFont::get_preset_count() const {
	return PRESET_MAX;
}

String ResourceImporterDynamicFont::get_preset_name(int in_idx_arg) const {
	switch (in_idx_arg) {
		case PRESET_DYNAMIC:
			return TTR("Dynamically rendered TrueType/OpenType font");
		case PRESET_MSDF:
			return TTR("Prerendered multichannel(+true) signed distance field");
		default:
			return String();
	}
}

void ResourceImporterDynamicFont::get_import_options(const String &in_path, List<ImportOption> *out_options, int in_preset) const {
	bool msdf = in_preset == PRESET_MSDF;

	out_options->push_back(ImportOption(PropertyInfo(Variant::NIL, "Rendering", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_GROUP), Variant()));

	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "antialiasing", PROPERTY_HINT_ENUM, "None,Grayscale,LCD Subpixel"), 1));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "generate_mipmaps"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "disable_embedded_bitmaps"), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "multichannel_signed_distance_field", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), (msdf) ? true : false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "msdf_pixel_range", PROPERTY_HINT_RANGE, "1,100,1"), 8));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "msdf_size", PROPERTY_HINT_RANGE, "1,250,1"), 48));

	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "allow_system_fallback"), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "force_autohinter"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "modulate_color_glyphs"), false));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "hinting", PROPERTY_HINT_ENUM, "None,Light,Normal,Light (Except Pixel Fonts),Normal (Except Pixel Fonts)"), 3));
	out_options->push_back(ImportOption(PropertyInfo(Variant::INT, "subpixel_positioning", PROPERTY_HINT_ENUM, "Disabled,Auto,One Half of a Pixel,One Quarter of a Pixel,Auto (Except Pixel Fonts)"), 4));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "keep_rounding_remainders"), true));
	out_options->push_back(ImportOption(PropertyInfo(Variant::FLOAT, "oversampling", PROPERTY_HINT_RANGE, "0,10,0.1"), 0.0));

	out_options->push_back(ImportOption(PropertyInfo(Variant::NIL, "Fallbacks", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_GROUP), Variant()));
	out_options->push_back(ImportOption(PropertyInfo(Variant::ARRAY, "fallbacks", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("Font")), Array()));

	out_options->push_back(ImportOption(PropertyInfo(Variant::NIL, "Compress", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_GROUP), Variant()));
	out_options->push_back(ImportOption(PropertyInfo(Variant::BOOL, "compress"), true));

	// Hide from the main UI, only for advanced import dialog.
	out_options->push_back(ImportOption(PropertyInfo(Variant::ARRAY, "preload", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), Array()));
	out_options->push_back(ImportOption(PropertyInfo(Variant::DICTIONARY, "language_support", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), Dictionary()));
	out_options->push_back(ImportOption(PropertyInfo(Variant::DICTIONARY, "script_support", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), Dictionary()));
	out_options->push_back(ImportOption(PropertyInfo(Variant::DICTIONARY, "opentype_features", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), Dictionary()));
}

bool ResourceImporterDynamicFont::has_advanced_options() const {
	return true;
}
void ResourceImporterDynamicFont::show_advanced_options(const String &in_path) {
	DynamicFontImportSettingsDialog::get_singleton()->open_settings(in_path);
}

Error ResourceImporterDynamicFont::import(ResourceUID::ID in_source_id, const String &in_source_file, const String &in_save_path, const HashMap<StringName, Variant> &in_options, List<String> *out_platform_variants, List<String> *out_gen_files, Variant *out_metadata) {
	print_verbose("Importing dynamic font from: " + in_source_file);

	int antialiasing = in_options["antialiasing"];
	bool generate_mipmaps = in_options["generate_mipmaps"];
	bool disable_embedded_bitmaps = in_options["disable_embedded_bitmaps"];
	bool msdf = in_options["multichannel_signed_distance_field"];
	int px_range = in_options["msdf_pixel_range"];
	int px_size = in_options["msdf_size"];
	Dictionary ot_ov = in_options["opentype_features"];

	bool autohinter = in_options["force_autohinter"];
	bool modulate_color_glyphs = in_options["modulate_color_glyphs"];
	bool allow_system_fallback = in_options["allow_system_fallback"];
	int hinting = in_options["hinting"];
	int subpixel_positioning = in_options["subpixel_positioning"];
	bool keep_rounding_remainders = in_options["keep_rounding_remainders"];
	real_t oversampling = in_options["oversampling"];
	Array fallbacks = in_options["fallbacks"];

	// Load base font data.
	Vector<uint8_t> data = FileAccess::get_file_as_bytes(in_source_file);

	// Create font.
	Ref<FontFile> font;
	font.instantiate();
	font->set_data(data);
	font->set_antialiasing((TextSystem::FontAntialiasing)antialiasing);
	font->set_disable_embedded_bitmaps(disable_embedded_bitmaps);
	font->set_generate_mipmaps(generate_mipmaps);
	font->set_multichannel_signed_distance_field(msdf);
	font->set_msdf_pixel_range(px_range);
	font->set_msdf_size(px_size);
	font->set_opentype_feature_overrides(ot_ov);
	font->set_fixed_size(0);
	font->set_force_autohinter(autohinter);
	font->set_modulate_color_glyphs(modulate_color_glyphs);
	font->set_allow_system_fallback(allow_system_fallback);
	font->set_oversampling(oversampling);
	font->set_fallbacks(fallbacks);

	// A file the font library cannot open has no faces. Saving it would report an error on every draw that uses it.
	RETURN_VALUE_IF_MSG(font->get_face_count() == 0, ERR_FILE_CORRUPT, vformat("%s: The file is not a valid font.", in_source_file));

	if (subpixel_positioning == 4 || hinting == 3 || hinting == 4) /* Dected Pixel Fonts */ {
		Array rids = font->get_rids();
		if (!rids.is_empty()) {
			PackedInt32Array glyphs = TS->font_get_supported_glyphs(rids[0]);
			bool is_pixel = true;
			for (int32_t gl : glyphs) {
				Dictionary ct = TS->font_get_glyph_contours(rids[0], 16, gl);
				PackedInt32Array contours = ct["contours"];
				PackedVector3Array points = ct["points"];
				int prev_start = 0;
				for (int i = 0; i < contours.size(); i++) {
					for (int j = prev_start; j <= contours[i]; j++) {
						int next_point = (j < contours[i]) ? (j + 1) : prev_start;
						if ((points[j].z != (real_t)TextSystem::CONTOUR_CURVE_TAG_ON) || (!Math::is_equal_approx(points[j].x, points[next_point].x) && !Math::is_equal_approx(points[j].y, points[next_point].y))) {
							is_pixel = false;
							break;
						}
					}
					prev_start = contours[i] + 1;
					if (!is_pixel) {
						break;
					}
				}
				if (!is_pixel) {
					break;
				}
			}
			if (subpixel_positioning == 4) { // Auto (Except Pixel Fonts)
				if (is_pixel && !glyphs.is_empty()) {
					print_line(vformat("%s: Pixel font detected, disabling subpixel positioning.", in_source_file));
					subpixel_positioning = TextSystem::SUBPIXEL_POSITIONING_DISABLED;
				} else {
					subpixel_positioning = TextSystem::SUBPIXEL_POSITIONING_AUTO;
				}
			}
			if (hinting == 3) { // Light (Except Pixel Fonts)
				if (is_pixel && !glyphs.is_empty()) {
					print_line(vformat("%s: Pixel font detected, disabling hinting.", in_source_file));
					hinting = TextSystem::HINTING_NONE;
				} else {
					hinting = TextSystem::HINTING_LIGHT;
				}
			} else if (hinting == 4) { // Normal (Except Pixel Fonts)
				if (is_pixel && !glyphs.is_empty()) {
					print_line(vformat("%s: Pixel font detected, disabling hinting.", in_source_file));
					hinting = TextSystem::HINTING_NONE;
				} else {
					hinting = TextSystem::HINTING_NORMAL;
				}
			}
		}
	}
	font->set_hinting((TextSystem::Hinting)hinting);
	font->set_subpixel_positioning((TextSystem::SubpixelPositioning)subpixel_positioning);
	font->set_keep_rounding_remainders(keep_rounding_remainders);

	Dictionary langs = in_options["language_support"];
	for (const KeyValue<Variant, Variant> &kv : langs) {
		String key = kv.key;
		bool enabled = kv.value;
		font->set_language_support_override(key, enabled);
	}

	Dictionary scripts = in_options["script_support"];
	for (const KeyValue<Variant, Variant> &kv : scripts) {
		String key = kv.key;
		bool enabled = kv.value;
		font->set_script_support_override(key, enabled);
	}

	Array preload_configurations = in_options["preload"];

	for (int i = 0; i < preload_configurations.size(); i++) {
		Dictionary preload_config = preload_configurations[i];

		Dictionary variation = preload_config.has("variation_opentype") ? preload_config["variation_opentype"].operator Dictionary() : Dictionary();
		double embolden = preload_config.has("variation_embolden") ? preload_config["variation_embolden"].operator double() : 0;
		int face_index = preload_config.has("variation_face_index") ? preload_config["variation_face_index"].operator int() : 0;
		Transform2D transform = preload_config.has("variation_transform") ? preload_config["variation_transform"].operator Transform2D() : Transform2D();
		Vector2i size = preload_config.has("size") ? preload_config["size"].operator Vector2i() : Vector2i(16, 0);

		RID conf_rid = font->find_variation(variation, face_index, embolden, transform);

		Array chars = preload_config["chars"];
		for (int j = 0; j < chars.size(); j++) {
			char32_t c = chars[j].operator int();
			TS->font_render_range(conf_rid, size, c, c);
		}

		Array glyphs = preload_config["glyphs"];
		for (int j = 0; j < glyphs.size(); j++) {
			int32_t c = glyphs[j];
			TS->font_render_glyph(conf_rid, size, c);
		}
	}

	int flg = 0;
	if ((bool)in_options["compress"]) {
		flg |= ResourceSaver::SaverFlags::FLAG_COMPRESS;
	}

	print_verbose("Saving to: " + in_save_path + ".fontdata");
	Error err = ResourceSaver::save(font, in_save_path + ".fontdata", flg);
	RETURN_VALUE_IF_MSG(err != OK, err, "Cannot save font to file \"" + in_save_path + ".oresb\".");
	print_verbose("Done saving to: " + in_save_path + ".fontdata");
	return OK;
}
