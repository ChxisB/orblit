/**************************************************************************/
/*  dynamic_font_import_settings.cpp                                      */

#include "dynamic_font_import_settings.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/settings/editor_settings.h"

// The keys of the saved parameters, in the order they are collected. The configurations go between
// the two groups.
static const char *const FONT_RENDERING_KEYS[] = {
	"face_index", "antialiasing", "generate_mipmaps", "disable_embedded_bitmaps",
	"multichannel_signed_distance_field", "msdf_pixel_range", "msdf_size", "allow_system_fallback",
	"force_autohinter", "modulate_color_glyphs", "hinting", "subpixel_positioning",
	"keep_rounding_remainders", "oversampling", "fallbacks", "compress"
};
static const char *const FONT_METADATA_KEYS[] = { "language_support", "script_support", "opentype_features" };

DynamicFontImportSettingsDialog *DynamicFontImportSettingsDialog::singleton = nullptr;

DynamicFontImportSettingsDialog *DynamicFontImportSettingsDialog::get_singleton() {
	return singleton;
}

void DynamicFontImportSettingsDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			connect(SCENE_NAME(confirmed), member_callable(this, &DynamicFontImportSettingsDialog::_re_import));
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			const String theme_style = GET_EDITOR_SETTING("interface/theme/style");
			const String type_variation = theme_style == "Classic" ? "TabContainerOdd" : "TabContainerInner";
			main_pages->set_theme_type_variation(type_variation);
			preload_pages->set_theme_type_variation(type_variation);

			add_var->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
			label_warn->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
			glyph_tree->add_theme_color_override(CACHED_NAME("font_disabled_color"), glyph_tree->get_theme_color(SCENE_NAME(font_color)));
		} break;
	}
}

void DynamicFontImportSettingsDialog::_load_locale_list() {
	locale_tree->clear();
	locale_root = locale_tree->create_item();
	RETURN_IF_NULL(locale_root);

	const Vector<String> translations = GET_PROJECT_SETTING("internationalization/locale/translations");
	for (const String &path : translations) {
		TreeItem *item = locale_tree->create_item(locale_root);
		RETURN_IF_NULL(item);
		item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
		item->set_text(0, path);
	}
}

// Loads the second copy of the font and empties everything that showed the previous one.
void DynamicFontImportSettingsDialog::_reset_for_font(const Vector<uint8_t> &p_data) {
	font_main.instantiate();
	font_main->set_data(p_data);
	font_main->set_multichannel_signed_distance_field(false);
	text_edit->add_theme_font_override(SCENE_NAME(font), font_main);

	inspector_vars->edit(nullptr);
	inspector_text->edit(nullptr);
	inspector_general->edit(nullptr);

	text_settings_data.instantiate();
	RETURN_IF(text_settings_data.is_null());
	text_settings_data->owner = this;
	for (const ResourceImporter::ImportOption &entry : options_text) {
		text_settings_data->defaults[entry.option.name] = entry.default_value;
	}
	text_settings_data->fd = font_main;
	text_settings_data->options = options_text;
	inspector_text->edit(text_settings_data.ptr());

	glyph_table->clear();
	vars_list->clear();
	glyph_tree->set_selected(glyph_root->get_child(0));
	vars_list_root = vars_list->create_item();
}

void DynamicFontImportSettingsDialog::_load_import_settings(const String &p_path) {
	import_settings_data->settings.clear();
	import_settings_data->defaults.clear();
	for (const ResourceImporter::ImportOption &entry : options_general) {
		import_settings_data->defaults[entry.option.name] = entry.default_value;
	}

	Ref<ConfigFile> config;
	config.instantiate();
	RETURN_IF(config.is_null());

	const Error err = config->load(p_path + ".import");
	print_verbose("Loading import settings:");
	if (err != OK) {
		return;
	}
	// The saved values become the defaults, so only later edits count as settings.
	for (const String &key : config->get_section_keys("params")) {
		const Variant value = config->get_value("params", key);
		print_verbose(String("    ") + key + " == " + String(value));
		if (key == "preload") {
			_load_configurations(value);
		} else {
			import_settings_data->defaults[key] = value;
		}
	}
}

void DynamicFontImportSettingsDialog::open_settings(const String &in_path) {
	const Vector<uint8_t> font_data = FileAccess::get_file_as_bytes(in_path);

	_load_locale_list();
	_load_preview_font(font_data);
	base_path = in_path;
	_reset_for_font(font_data);
	_load_import_settings(in_path);

	import_settings_data->fd = font_main;
	import_settings_data->options = options_general;
	inspector_general->edit(import_settings_data.ptr());
	import_settings_data->notify_property_list_changed();

	_apply_preview_settings();
	_show_preview_font();
	_variations_validate();

	popup_centered_ratio();
	set_title(vformat(TTR("Advanced Import Settings for '%s'"), base_path.get_file()));
}

void DynamicFontImportSettingsDialog::_re_import() {
	HashMap<StringName, Variant> main_settings;
	for (const char *key : FONT_RENDERING_KEYS) {
		main_settings[key] = import_settings_data->get(key);
	}

	Array configurations;
	for (TreeItem *vars_item = vars_list_root->get_first_child(); vars_item; vars_item = vars_item->get_next()) {
		Ref<DynamicFontImportSettingsData> import_variation_data = vars_item->get_metadata(0);
		RETURN_IF(import_variation_data.is_null());
		configurations.push_back(import_variation_data->to_preload_config(vars_item->get_text(0)));
	}
	main_settings["preload"] = configurations;

	for (const char *key : FONT_METADATA_KEYS) {
		main_settings[key] = import_settings_data->get(key);
	}

	if (OS::get_singleton()->is_stdout_verbose()) {
		print_line("Import settings:");
		for (const KeyValue<StringName, Variant> &setting : main_settings) {
			print_line(String("    ") + String(setting.key).utf8().get_data() + " == " + String(setting.value).utf8().get_data());
		}
	}

	EditorFileSystem::get_singleton()->reimport_file_with_custom_parameters(base_path, "font_data_dynamic", main_settings);
}
