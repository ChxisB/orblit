/**************************************************************************/
/*  editor_theme_manager.cpp                                              */

#include "editor_theme_manager.h"

#include "core/error/error_macros.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_color_map.h"
#include "editor/themes/editor_fonts.h"
#include "editor/themes/editor_icons.h"
#include "editor/themes/editor_metrics.h"
#include "editor/themes/editor_palette.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme.h"
#include "editor/themes/theme_classic.h"
#include "editor/themes/theme_modern.h"
#include "scene/resources/style_box_flat.h"
#include "scene/resources/style_box_line.h"
#include "scene/resources/style_box_texture.h"
#include "scene/resources/texture.h"
#include "scene/scene_string_names.h"
#include "systems/display/display_system.h"

// Theme configuration.

uint32_t EditorThemeManager::ThemeConfiguration::hash() {
	uint32_t hash = hash_murmur3_one_float(EDSCALE);

	// Basic properties.

	hash = hash_murmur3_one_32(style.hash(), hash);
	hash = hash_murmur3_one_32(preset.hash(), hash);
	hash = hash_murmur3_one_32(spacing_preset.hash(), hash);

	hash = hash_murmur3_one_32(base_color.to_rgba32(), hash);
	hash = hash_murmur3_one_32(accent_color.to_rgba32(), hash);
	hash = hash_murmur3_one_float(contrast, hash);
	hash = hash_murmur3_one_float(icon_saturation, hash);

	// Extra properties.

	hash = hash_murmur3_one_32(base_spacing, hash);
	hash = hash_murmur3_one_32(extra_spacing, hash);
	hash = hash_murmur3_one_32(border_width, hash);
	hash = hash_murmur3_one_32(corner_radius, hash);

	hash = hash_murmur3_one_32((int)draw_extra_borders, hash);
	hash = hash_murmur3_one_float(relationship_line_opacity, hash);
	hash = hash_murmur3_one_32(thumb_size, hash);
	hash = hash_murmur3_one_32(class_icon_size, hash);
	hash = hash_murmur3_one_32((int)enable_touch_optimizations, hash);
	hash = hash_murmur3_one_float(gizmo_handle_scale, hash);
	hash = hash_murmur3_one_32(inspector_property_height, hash);
	hash = hash_murmur3_one_float(subresource_hue_tint, hash);

	hash = hash_murmur3_one_float(default_contrast, hash);

	// Generated properties.

	hash = hash_murmur3_one_32((int)dark_theme, hash);
	hash = hash_murmur3_one_32((int)dark_icon_and_font, hash);

	return hash;
}

uint32_t EditorThemeManager::ThemeConfiguration::hash_fonts() {
	uint32_t hash = hash_murmur3_one_float(EDSCALE);

	// TODO: Implement the hash based on what editor_register_fonts() uses.

	return hash;
}

uint32_t EditorThemeManager::ThemeConfiguration::hash_icons() {
	uint32_t hash = hash_murmur3_one_float(EDSCALE);

	hash = hash_murmur3_one_32(accent_color.to_rgba32(), hash);
	hash = hash_murmur3_one_float(icon_saturation, hash);

	hash = hash_murmur3_one_32(thumb_size, hash);
	hash = hash_murmur3_one_float(gizmo_handle_scale, hash);

	hash = hash_murmur3_one_32((int)dark_icon_and_font, hash);

	return hash;
}

// Benchmarks.

int EditorThemeManager::benchmark_run = 0;

String EditorThemeManager::get_benchmark_key() {
	if (benchmark_run == 0) {
		return "EditorTheme (Startup)";
	}

	return vformat("EditorTheme (Run %d)", benchmark_run);
}

// Generation helper methods.

Ref<StyleBoxTexture> EditorThemeManager::make_stylebox(Ref<Texture2D> in_texture, float in_left_arg, float in_top, float in_right_arg, float in_bottom, float in_margin_left, float in_margin_top, float in_margin_right, float in_margin_bottom, bool in_draw_center) {
	Ref<StyleBoxTexture> style(heap_new(StyleBoxTexture));
	style->set_texture(in_texture);
	style->set_texture_margin_individual(in_left_arg * EDSCALE, in_top * EDSCALE, in_right_arg * EDSCALE, in_bottom * EDSCALE);
	style->set_content_margin_individual((in_left_arg + in_margin_left) * EDSCALE, (in_top + in_margin_top) * EDSCALE, (in_right_arg + in_margin_right) * EDSCALE, (in_bottom + in_margin_bottom) * EDSCALE);
	style->set_draw_center(in_draw_center);
	return style;
}

Ref<StyleBoxEmpty> EditorThemeManager::make_empty_stylebox(float in_margin_left, float in_margin_top, float in_margin_right, float in_margin_bottom) {
	Ref<StyleBoxEmpty> style(heap_new(StyleBoxEmpty));
	style->set_content_margin_individual(in_margin_left * EDSCALE, in_margin_top * EDSCALE, in_margin_right * EDSCALE, in_margin_bottom * EDSCALE);
	return style;
}

Ref<StyleBoxFlat> EditorThemeManager::make_flat_stylebox(Color in_color, float in_margin_left, float in_margin_top, float in_margin_right, float in_margin_bottom, int in_corner_width) {
	Ref<StyleBoxFlat> style(heap_new(StyleBoxFlat));
	style->set_bg_color(in_color);
	// Adjust level of detail based on the corners' effective sizes.
	style->set_corner_detail(Math::ceil(0.8 * in_corner_width * EDSCALE));
	style->set_corner_radius_all(in_corner_width * EDSCALE);
	style->set_content_margin_individual(in_margin_left * EDSCALE, in_margin_top * EDSCALE, in_margin_right * EDSCALE, in_margin_bottom * EDSCALE);
	return style;
}

Ref<StyleBoxLine> EditorThemeManager::make_line_stylebox(Color in_color, int in_thickness, float in_grow_begin, float in_grow_end, bool in_vertical) {
	Ref<StyleBoxLine> style(heap_new(StyleBoxLine));
	style->set_color(in_color);
	style->set_grow_begin(in_grow_begin);
	style->set_grow_end(in_grow_end);
	style->set_thickness(in_thickness);
	style->set_vertical(in_vertical);
	return style;
}

// Theme generation and population routines.

Ref<EditorTheme> EditorThemeManager::_create_base_theme(const Ref<EditorTheme> &in_old_theme) {
	OS::get_singleton()->benchmark_begin_measure(get_benchmark_key(), "Create Base Theme");

	Ref<EditorTheme> theme = heap_new(EditorTheme);
	ThemeConfiguration config = _create_theme_config();
	theme->set_generated_hash(config.hash());
	theme->set_generated_fonts_hash(config.hash_fonts());
	theme->set_generated_icons_hash(config.hash_icons());

	print_verbose(vformat("EditorTheme: Generating new theme for the config '%d'.", theme->get_generated_hash()));

	bool is_default_style = config.style == "Modern";
	if (is_default_style) {
		ThemeModern::populate_shared_styles(theme, config);
	} else {
		ThemeClassic::populate_shared_styles(theme, config);
	}

	// Register icons.
	{
		OS::get_singleton()->benchmark_begin_measure(get_benchmark_key(), "Register Icons");

		// External functions, see editor_icons.cpp.
		editor_configure_icons(config.dark_icon_and_font);

		// If settings are comparable to the old theme, then just copy existing icons over.
		// Otherwise, regenerate them.
		bool keep_old_icons = (in_old_theme.is_valid() && theme->get_generated_icons_hash() == in_old_theme->get_generated_icons_hash());
		if (keep_old_icons) {
			print_verbose("EditorTheme: Can keep old icons, copying.");
			editor_copy_icons(theme, in_old_theme);
		} else {
			print_verbose("EditorTheme: Generating new icons.");
			editor_register_icons(theme, config.dark_icon_and_font, config.icon_saturation, config.thumb_size, config.gizmo_handle_scale);
		}

		OS::get_singleton()->benchmark_end_measure(get_benchmark_key(), "Register Icons");
	}

	// Register fonts.
	{
		OS::get_singleton()->benchmark_begin_measure(get_benchmark_key(), "Register Fonts");

		// TODO: Check if existing font definitions from the old theme are usable and copy them.

		// External function, see editor_fonts.cpp.
		print_verbose("EditorTheme: Generating new fonts.");
		editor_register_fonts(theme);

		OS::get_singleton()->benchmark_end_measure(get_benchmark_key(), "Register Fonts");
	}

	// TODO: Check if existing style definitions from the old theme are usable and copy them.

	print_verbose("EditorTheme: Generating new styles.");

	if (is_default_style) {
		ThemeModern::populate_standard_styles(theme, config);
		ThemeModern::populate_editor_styles(theme, config);
	} else {
		ThemeClassic::populate_standard_styles(theme, config);
		ThemeClassic::populate_editor_styles(theme, config);
	}

	_populate_text_editor_styles(theme, config);
	_populate_visual_shader_styles(theme, config);
	_populate_dock_styles(theme, config);

	OS::get_singleton()->benchmark_end_measure(get_benchmark_key(), "Create Base Theme");
	return theme;
}

EditorThemeManager::ThemeConfiguration EditorThemeManager::_create_theme_config() {
	ThemeConfiguration config;

	// Basic properties.

	config.style = GET_EDITOR_SETTING("interface/theme/style");
	config.preset = GET_EDITOR_SETTING("interface/theme/color_preset");
	config.spacing_preset = GET_EDITOR_SETTING("interface/theme/spacing_preset");

	config.base_color = GET_EDITOR_SETTING("interface/theme/base_color");
	config.accent_color = GET_EDITOR_SETTING("interface/theme/accent_color");
	config.contrast = GET_EDITOR_SETTING("interface/theme/contrast");
	config.icon_saturation = GET_EDITOR_SETTING("interface/theme/icon_saturation");
	config.corner_radius = GET_EDITOR_SETTING("interface/theme/corner_radius");

	// Extra properties.

	config.base_spacing = GET_EDITOR_SETTING("interface/theme/base_spacing");
	config.extra_spacing = GET_EDITOR_SETTING("interface/theme/additional_spacing");
	// Ensure borders are visible when using an editor scale below 100%.
	config.border_width = CLAMP((int)GET_EDITOR_SETTING("interface/theme/border_size"), 0, 2) * MAX(1, EDSCALE);

	config.draw_extra_borders = GET_EDITOR_SETTING("interface/theme/draw_extra_borders");
	config.draw_relationship_lines = GET_EDITOR_SETTING("interface/theme/draw_relationship_lines");
	config.relationship_line_opacity = GET_EDITOR_SETTING("interface/theme/relationship_line_opacity");
	config.thumb_size = GET_EDITOR_SETTING("filesystem/file_dialog/thumbnail_size");
	config.class_icon_size = 16 * EDSCALE;
	config.enable_touch_optimizations = GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations");
	config.gizmo_handle_scale = GET_EDITOR_SETTING("interface/touchscreen/scale_gizmo_handles");
	config.subresource_hue_tint = GET_EDITOR_SETTING("docks/property_editor/subresource_hue_tint");
	config.dragging_hover_wait_msec = (float)GET_EDITOR_SETTING("interface/editor/timers/dragging_hover_wait_seconds") * 1000;
	config.max_sticky_tree_items = GET_EDITOR_SETTING("interface/editor/appearance/max_sticky_tree_items");

	// Handle theme style.
	if (config.preset != "Custom") {
		if (config.style == "Classic") {
			config.draw_relationship_lines = RELATIONSHIP_ALL;
			config.corner_radius = 3;
		} else { // Default
			config.draw_relationship_lines = config.default_relationship_lines;
			config.corner_radius = config.default_corner_radius;
		}

		EditorSettings::get_singleton()->set_initial_value("interface/theme/draw_relationship_lines", config.draw_relationship_lines);
		EditorSettings::get_singleton()->set_initial_value("interface/theme/corner_radius", config.corner_radius);

		// Enforce values in case they were adjusted or overridden.
		EditorSettings::get_singleton()->set_manually("interface/theme/draw_relationship_lines", config.draw_relationship_lines);
		EditorSettings::get_singleton()->set_manually("interface/theme/corner_radius", config.corner_radius);
	}

	// Handle color preset.
	{
		const bool follow_system_theme = GET_EDITOR_SETTING("interface/theme/follow_system_theme");
		const bool use_system_accent_color = GET_EDITOR_SETTING("interface/theme/use_system_accent_color");
		DisplaySystem *display_system = DisplaySystem::get_singleton();
		Color system_base_color = display_system->get_base_color();
		Color system_accent_color = display_system->get_accent_color();

		if (follow_system_theme) {
			String dark_theme = "Ember";
			String light_theme = "Light";

			config.preset = light_theme; // Assume light theme if we can't detect system theme attributes.

			if (system_base_color == Color(0, 0, 0, 0)) {
				if (display_system->is_dark_mode_supported() && display_system->is_dark_mode()) {
					config.preset = dark_theme;
				}
			} else {
				if (system_base_color.get_luminance() < 0.5) {
					config.preset = dark_theme;
				}
			}
		}

		if (config.preset != "Custom") {
			Color preset_accent_color;
			Color preset_base_color;
			float preset_contrast = config.default_contrast;
			bool preset_draw_extra_borders = false;
			float preset_icon_saturation = config.default_icon_saturation;

			// A negative contrast rate looks better for light themes, since it better follows the natural order of UI "elevation".
			const float light_contrast = -0.06;

			// Please use alphabetical order if you're adding a new color preset here.
			if (config.preset == "Black (OLED)") {
				preset_accent_color = Color(0.45, 0.75, 1.0);
				preset_base_color = Color(0, 0, 0);
				// The contrast rate value is irrelevant on a fully black theme.
				preset_contrast = 0.0;
				preset_draw_extra_borders = true;
			} else if (config.preset == "Breeze Dark") {
				preset_accent_color = Color(0.239, 0.682, 0.914);
				preset_base_color = Color(0.1255, 0.1373, 0.149);
			} else if (config.preset == "Orblit 2") {
				preset_accent_color = Color(0.53, 0.67, 0.89);
				preset_base_color = Color(0.24, 0.23, 0.27);
				preset_icon_saturation = 1;
			} else if (config.preset == "Orblit 3") {
				preset_accent_color = Color(0.44, 0.73, 0.98);
				preset_base_color = Color(0.21, 0.24, 0.29);
				preset_icon_saturation = 1;
			} else if (config.preset == "Gray") {
				preset_accent_color = Color(0.44, 0.73, 0.98);
				preset_base_color = Color(0.24, 0.24, 0.24);
			} else if (config.preset == "Light") {
				preset_accent_color = Color(0.18, 0.50, 1.00);
				preset_base_color = Color(0.9, 0.9, 0.9);
				preset_contrast = light_contrast;
				preset_icon_saturation = 1;
			} else if (config.preset == "Solarized (Dark)") {
				preset_accent_color = Color(0.15, 0.55, 0.82);
				preset_base_color = Color(0.03, 0.21, 0.26);
				preset_contrast = 0.23;
			} else if (config.preset == "Solarized (Light)") {
				preset_accent_color = Color(0.15, 0.55, 0.82);
				preset_base_color = Color(0.89, 0.86, 0.79);
				preset_contrast = light_contrast;
			} else {
				// A palette of ours. "Default" was the name Ember replaced, so saved settings and unknown names open in Ember.
				config.palette = EditorPalette::find(config.preset);
				if (config.palette == nullptr) {
					config.palette = EditorPalette::find("Ember");
				}
				config.preset = config.palette->name;
				preset_accent_color = config.palette->accent;
				preset_base_color = config.palette->panel;
			}

			config.accent_color = preset_accent_color;
			config.base_color = preset_base_color;
			config.contrast = preset_contrast;
			config.draw_extra_borders = preset_draw_extra_borders;
			config.icon_saturation = preset_icon_saturation;

			EditorSettings::get_singleton()->set_initial_value("interface/theme/accent_color", config.accent_color);
			EditorSettings::get_singleton()->set_initial_value("interface/theme/base_color", config.base_color);
			EditorSettings::get_singleton()->set_initial_value("interface/theme/contrast", config.contrast);
			EditorSettings::get_singleton()->set_initial_value("interface/theme/draw_extra_borders", config.draw_extra_borders);
			EditorSettings::get_singleton()->set_initial_value("interface/theme/icon_saturation", config.icon_saturation);
		}

		if (use_system_accent_color && system_accent_color != Color(0, 0, 0, 0)) {
			config.accent_color = system_accent_color;
			config.preset = "Custom";
		}

		// Enforce values in case they were adjusted or overridden.
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", config.preset);
		EditorSettings::get_singleton()->set_manually("interface/theme/accent_color", config.accent_color);
		EditorSettings::get_singleton()->set_manually("interface/theme/base_color", config.base_color);
		EditorSettings::get_singleton()->set_manually("interface/theme/contrast", config.contrast);
		EditorSettings::get_singleton()->set_manually("interface/theme/draw_extra_borders", config.draw_extra_borders);
		EditorSettings::get_singleton()->set_manually("interface/theme/icon_saturation", config.icon_saturation);
	}

	// Handle theme spacing preset.
	{
		if (config.spacing_preset != "Custom") {
			int preset_base_spacing = 0;
			int preset_extra_spacing = 0;
			Size2 preset_dialogs_buttons_min_size;

			if (config.spacing_preset == "Compact") {
				preset_base_spacing = 2;
				preset_extra_spacing = 2;
				preset_dialogs_buttons_min_size = Size2(90, 26);
			} else if (config.spacing_preset == "Spacious") {
				preset_base_spacing = 6;
				preset_extra_spacing = 2;
				preset_dialogs_buttons_min_size = Size2(112, 36);
			} else { // Default
				preset_base_spacing = 4;
				preset_extra_spacing = 0;
				preset_dialogs_buttons_min_size = Size2(105, 34);
			}

			config.base_spacing = preset_base_spacing;
			config.extra_spacing = preset_extra_spacing;
			config.dialogs_buttons_min_size = preset_dialogs_buttons_min_size;

			EditorSettings::get_singleton()->set_initial_value("interface/theme/base_spacing", config.base_spacing);
			EditorSettings::get_singleton()->set_initial_value("interface/theme/additional_spacing", config.extra_spacing);
		}

		// Enforce values in case they were adjusted or overridden.
		EditorSettings::get_singleton()->set_manually("interface/theme/spacing_preset", config.spacing_preset);
		EditorSettings::get_singleton()->set_manually("interface/theme/base_spacing", config.base_spacing);
		EditorSettings::get_singleton()->set_manually("interface/theme/additional_spacing", config.extra_spacing);
	}

	// Generated properties.

	config.dark_theme = is_dark_theme();
	config.dark_icon_and_font = is_dark_icon_and_font();

	config.base_margin = config.base_spacing;
	config.increased_margin = config.base_spacing + config.extra_spacing * 0.75;
	config.separation_margin = (config.base_spacing + config.extra_spacing / 2) * EDSCALE;
	config.popup_margin = config.base_margin * 2 * EDSCALE;
	// Make sure content doesn't stick to window decorations; this can be fixed in future with layout changes.
	config.window_border_margin = MAX(1, config.base_margin * EDSCALE);

	// Force the v_separation to be even so that the spacing on top and bottom is even.
	// If the vsep is odd and cannot be split into 2 even groups (of pixels), then it will be lopsided.
	const int separation_base = config.increased_margin + 4;
	config.forced_even_separation = separation_base + (separation_base % 2);

	return config;
}

void _load_text_editor_theme() {
	EditorSettings *settings = EditorSettings::get_singleton();
	const String theme_name = settings->get_setting("text_editor/theme/color_theme");

	RETURN_IF(EditorSettings::is_default_text_editor_theme(theme_name.get_file().to_lower()));

	const String theme_path = EditorPaths::get_singleton()->get_text_editor_themes_dir().path_join(theme_name + ".tet");

	Ref<ConfigFile> cf;
	cf.instantiate();
	Error err = cf->load(theme_path);
	RETURN_IF_MSG(err != OK, vformat("Failed to load text editor theme file '%s': %s", theme_name, error_names[err]));

	const PackedStringArray keys = cf->get_section_keys("color_theme");

	for (const String &key : keys) {
		const String setting_key = "text_editor/theme/highlighting/" + key;
		// Don't load if it's not an actual setting, or if it isn't a color setting.
		if (!settings->has_setting(setting_key) || !key.contains("color")) {
			continue;
		}
		const String val = cf->get_value("color_theme", key);
		// Make sure it is actually a color.
		if (val.is_valid_html_color()) {
			const Color color_value = Color::html(val);
			// Change manually to prevent settings_changed spam.
			settings->set_initial_value(setting_key, color_value);
			settings->set_manually(setting_key, color_value);
		}
	}
	// If it doesn't load a setting just use what is currently loaded.
}

void EditorThemeManager::_populate_text_editor_styles(const Ref<EditorTheme> &in_theme, ThemeConfiguration &in_config) {
	const String text_editor_color_theme = GET_EDITOR_SETTING("text_editor/theme/color_theme");
	const bool is_default_theme = text_editor_color_theme == "Default";
	const bool is_orblit2_theme = text_editor_color_theme == "Orblit 2";
	const bool is_custom_theme = text_editor_color_theme == "Custom";
	if (is_default_theme || is_orblit2_theme || is_custom_theme) {
		HashMap<StringName, Color> colors;
		if (is_default_theme || is_custom_theme) {
			// Adaptive colors for comments and elements with lower relevance.
			const Color dim_color = Color(in_config.font_color, 0.5);
			const float mono_value = in_config.mono_color.r;
			const Color alpha1 = Color(mono_value, mono_value, mono_value, 0.07);
			const Color alpha2 = Color(mono_value, mono_value, mono_value, 0.14);
			const Color alpha3 = Color(mono_value, mono_value, mono_value, 0.27);

			// Syntax highlight token colors.
			colors["text_editor/theme/highlighting/symbol_color"] = in_config.dark_icon_and_font ? Color(0.67, 0.79, 1) : Color(0, 0, 0.61);
			colors["text_editor/theme/highlighting/keyword_color"] = in_config.dark_icon_and_font ? Color(1.0, 0.44, 0.52) : Color(0.9, 0.135, 0.51);
			colors["text_editor/theme/highlighting/control_flow_keyword_color"] = in_config.dark_icon_and_font ? Color(1.0, 0.55, 0.8) : Color(0.743, 0.12, 0.8);
			colors["text_editor/theme/highlighting/base_type_color"] = in_config.dark_icon_and_font ? Color(0.26, 1.0, 0.76) : Color(0, 0.6, 0.2);
			colors["text_editor/theme/highlighting/engine_type_color"] = in_config.dark_icon_and_font ? Color(0.56, 1, 0.86) : Color(0.11, 0.55, 0.4);
			colors["text_editor/theme/highlighting/user_type_color"] = in_config.dark_icon_and_font ? Color(0.78, 1, 0.93) : Color(0.18, 0.45, 0.4);
			colors["text_editor/theme/highlighting/comment_color"] = in_config.dark_icon_and_font ? dim_color : Color(0.08, 0.08, 0.08, 0.5);
			colors["text_editor/theme/highlighting/doc_comment_color"] = in_config.dark_icon_and_font ? Color(0.6, 0.7, 0.8, 0.8) : Color(0.15, 0.15, 0.4, 0.7);
			colors["text_editor/theme/highlighting/string_color"] = in_config.dark_icon_and_font ? Color(1, 0.93, 0.63) : Color(0.6, 0.42, 0);
			colors["text_editor/theme/highlighting/string_placeholder_color"] = in_config.dark_icon_and_font ? Color(1, 0.75, 0.4) : Color(0.93, 0.6, 0.33);

			// Use the brightest background color on a light theme (which generally uses a negative contrast rate).
			colors["text_editor/theme/highlighting/background_color"] = in_config.base_color.lerp(Color(0, 0, 0), in_config.contrast * (in_config.dark_icon_and_font ? 1.2 : 1.8)).clamp();
			colors["text_editor/theme/highlighting/completion_background_color"] = in_config.base_color.lerp(Color(0, 0, 0), in_config.contrast * 0.3).clamp();
			colors["text_editor/theme/highlighting/completion_selected_color"] = alpha1;
			colors["text_editor/theme/highlighting/completion_existing_color"] = alpha2;
			// Same opacity as the scroll grabber editor icon.
			colors["text_editor/theme/highlighting/completion_scroll_color"] = Color(mono_value, mono_value, mono_value, 0.29);
			colors["text_editor/theme/highlighting/completion_scroll_hovered_color"] = Color(mono_value, mono_value, mono_value, 0.4);
			colors["text_editor/theme/highlighting/completion_font_color"] = in_config.font_color;
			colors["text_editor/theme/highlighting/text_color"] = in_config.font_color;
			colors["text_editor/theme/highlighting/line_number_color"] = dim_color;
			colors["text_editor/theme/highlighting/safe_line_number_color"] = in_config.dark_icon_and_font ? (dim_color * Color(1, 1.2, 1, 1.5)) : Color(0, 0.4, 0, 0.75);
			colors["text_editor/theme/highlighting/caret_color"] = in_config.mono_color;
			colors["text_editor/theme/highlighting/caret_background_color"] = in_config.mono_color.inverted();
			colors["text_editor/theme/highlighting/text_selected_color"] = Color(0, 0, 0, 0);
			colors["text_editor/theme/highlighting/selection_color"] = in_config.selection_color;
			colors["text_editor/theme/highlighting/brace_mismatch_color"] = in_config.dark_icon_and_font ? in_config.error_color : Color(1, 0.08, 0, 1);
			colors["text_editor/theme/highlighting/current_line_color"] = alpha1;
			// Contrast is positive in dark themes and negative in light themes. Lerping with a negative weight
			// gives us lighter lines than base_color in dark themes and darker lines in light themes.
			colors["text_editor/theme/highlighting/line_length_guideline_color"] = in_config.base_color.lerp(Color(0, 0, 0), in_config.contrast * -1.25).clamp();
			colors["text_editor/theme/highlighting/word_highlighted_color"] = alpha1;
			colors["text_editor/theme/highlighting/number_color"] = in_config.dark_icon_and_font ? Color(0.63, 1, 0.88) : Color(0, 0.55, 0.28, 1);
			colors["text_editor/theme/highlighting/function_color"] = in_config.dark_icon_and_font ? Color(0.34, 0.7, 1.0) : Color(0, 0.225, 0.9, 1);
			colors["text_editor/theme/highlighting/member_variable_color"] = in_config.dark_icon_and_font ? Color(0.34, 0.7, 1.0).lerp(in_config.mono_color, 0.6) : Color(0, 0.4, 0.68, 1);
			colors["text_editor/theme/highlighting/mark_color"] = Color(in_config.error_color.r, in_config.error_color.g, in_config.error_color.b, 0.3);
			colors["text_editor/theme/highlighting/warning_color"] = Color(in_config.warning_color.r, in_config.warning_color.g, in_config.warning_color.b, 0.15);
			colors["text_editor/theme/highlighting/bookmark_color"] = Color(0.08, 0.49, 0.98);
			colors["text_editor/theme/highlighting/breakpoint_color"] = in_config.dark_icon_and_font ? in_config.error_color : Color(1, 0.27, 0.2, 1);
			colors["text_editor/theme/highlighting/executing_line_color"] = Color(0.98, 0.89, 0.27);
			colors["text_editor/theme/highlighting/code_folding_color"] = alpha3;
			colors["text_editor/theme/highlighting/folded_code_region_color"] = Color(0.68, 0.46, 0.77, 0.2);
			colors["text_editor/theme/highlighting/search_result_color"] = alpha1;
			colors["text_editor/theme/highlighting/search_result_border_color"] = in_config.dark_icon_and_font ? Color(0.41, 0.61, 0.91, 0.38) : Color(0, 0.4, 1, 0.38);
			colors["text_editor/theme/highlighting/warning_underline_color"] = Color(0.89, 0.7, 0.2);
			colors["text_editor/theme/highlighting/error_underline_color"] = Color(1.0, 0.0, 0.0);
		} else if (is_orblit2_theme) {
			colors = EditorSettings::get_orblit2_text_editor_theme();
		}
		EditorSettings *settings = EditorSettings::get_singleton();
		for (const KeyValue<StringName, Color> &setting : colors) {
			settings->set_initial_value(setting.key, setting.value);
			if (is_default_theme || is_orblit2_theme) {
				settings->set_manually(setting.key, setting.value);
			}
		}
	} else {
		// Custom user theme.
		_load_text_editor_theme();
	}

	// Now theme is loaded, apply it to CodeEdit.
	in_theme->set_font(SCENE_NAME(font), "CodeEdit", in_theme->get_font(CACHED_NAME("source"), EditorStringName(EditorFonts)));
	in_theme->set_font_size(SCENE_NAME(font_size), "CodeEdit", in_theme->get_font_size(CACHED_NAME("source_size"), EditorStringName(EditorFonts)));

	/* clang-format off */
	in_theme->set_icon("tab",                  "CodeEdit", in_theme->get_icon(CACHED_NAME("GuiTab"), EditorStringName(EditorIcons)));
	in_theme->set_icon("space",                "CodeEdit", in_theme->get_icon(CACHED_NAME("GuiSpace"), EditorStringName(EditorIcons)));
	in_theme->set_icon("folded",               "CodeEdit", in_theme->get_icon(CACHED_NAME("CodeFoldedRightArrow"), EditorStringName(EditorIcons)));
	in_theme->set_icon("can_fold",             "CodeEdit", in_theme->get_icon(CACHED_NAME("CodeFoldDownArrow"), EditorStringName(EditorIcons)));
	in_theme->set_icon("folded_code_region",   "CodeEdit", in_theme->get_icon(CACHED_NAME("CodeRegionFoldedRightArrow"), EditorStringName(EditorIcons)));
	in_theme->set_icon("can_fold_code_region", "CodeEdit", in_theme->get_icon(CACHED_NAME("CodeRegionFoldDownArrow"), EditorStringName(EditorIcons)));
	in_theme->set_icon("executing_line",       "CodeEdit", in_theme->get_icon(CACHED_NAME("TextEditorPlay"), EditorStringName(EditorIcons)));
	in_theme->set_icon("breakpoint",           "CodeEdit", in_theme->get_icon(CACHED_NAME("Breakpoint"), EditorStringName(EditorIcons)));
	/* clang-format on */

	in_theme->set_constant("line_spacing", "CodeEdit", GET_EDITOR_SETTING("text_editor/appearance/whitespace/line_spacing"));

	const Color background_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/background_color");
	Ref<StyleBoxFlat> code_edit_stylebox = make_flat_stylebox(background_color, 0, in_config.widget_margin.y, in_config.widget_margin.x, in_config.widget_margin.y, in_config.corner_radius);
	in_theme->set_stylebox(CoreStringName(normal), "CodeEdit", code_edit_stylebox);
	in_theme->set_stylebox("read_only", "CodeEdit", code_edit_stylebox);
	in_theme->set_stylebox("focus", "CodeEdit", heap_new(StyleBoxEmpty));

	/* clang-format off */
	in_theme->set_color("completion_background_color",     "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/completion_background_color"));
	in_theme->set_color("completion_selected_color",       "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/completion_selected_color"));
	in_theme->set_color("completion_existing_color",       "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/completion_existing_color"));
	in_theme->set_color("completion_scroll_color",         "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/completion_scroll_color"));
	in_theme->set_color("completion_scroll_hovered_color", "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/completion_scroll_hovered_color"));
	in_theme->set_color(SCENE_NAME(font_color),                      "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/text_color"));
	in_theme->set_color("line_number_color",               "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/line_number_color"));
	in_theme->set_color("caret_color",                     "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/caret_color"));
	in_theme->set_color("font_selected_color",             "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/text_selected_color"));
	in_theme->set_color("selection_color",                 "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/selection_color"));
	in_theme->set_color("brace_mismatch_color",            "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/brace_mismatch_color"));
	in_theme->set_color("current_line_color",              "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/current_line_color"));
	in_theme->set_color("line_length_guideline_color",     "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/line_length_guideline_color"));
	in_theme->set_color("word_highlighted_color",          "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/word_highlighted_color"));
	in_theme->set_color("bookmark_color",                  "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/bookmark_color"));
	in_theme->set_color("breakpoint_color",                "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/breakpoint_color"));
	in_theme->set_color("executing_line_color",            "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/executing_line_color"));
	in_theme->set_color("code_folding_color",              "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/code_folding_color"));
	in_theme->set_color("folded_code_region_color",        "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/folded_code_region_color"));
	in_theme->set_color("search_result_color",             "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/search_result_color"));
	in_theme->set_color("search_result_border_color",      "CodeEdit", GET_EDITOR_SETTING("text_editor/theme/highlighting/search_result_border_color"));
	/* clang-format on */
}

void EditorThemeManager::_populate_visual_shader_styles(const Ref<EditorTheme> &in_theme, ThemeConfiguration &in_config) {
	EditorSettings *ed_settings = EditorSettings::get_singleton();
	String visual_shader_color_theme = ed_settings->get("editors/visual_editors/color_theme");
	if (visual_shader_color_theme == "Default") {
		// Connection type colors
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/scalar_color", Color(0.55, 0.55, 0.55), true);
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/vector2_color", Color(0.44, 0.43, 0.64), true);
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/vector3_color", Color(0.337, 0.314, 0.71), true);
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/vector4_color", Color(0.7, 0.65, 0.147), true);
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/boolean_color", Color(0.243, 0.612, 0.349), true);
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/transform_color", Color(0.71, 0.357, 0.64), true);
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/sampler_color", Color(0.659, 0.4, 0.137), true);

		// Entity category colors (used for the node headers)
		ed_settings->set_initial_value("editors/visual_editors/category_colors/output_color", Color(0.26, 0.10, 0.15), true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/color_color", Color(0.5, 0.5, 0.1), true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/conditional_color", Color(0.208, 0.522, 0.298), true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/input_color", Color(0.502, 0.2, 0.204), true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/scalar_color", Color(0.1, 0.5, 0.6), true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/textures_color", Color(0.5, 0.3, 0.1), true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/transform_color", Color(0.5, 0.3, 0.5), true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/utility_color", Color(0.2, 0.2, 0.2), true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/vector_color", Color(0.2, 0.2, 0.5), true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/special_color", Color(0.098, 0.361, 0.294), true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/particle_color", Color(0.12, 0.358, 0.8), true);

	} else if (visual_shader_color_theme == "Legacy") {
		// Connection type colors
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/scalar_color", Color(0.38, 0.85, 0.96), true);
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/vector2_color", Color(0.74, 0.57, 0.95), true);
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/vector3_color", Color(0.84, 0.49, 0.93), true);
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/vector4_color", Color(1.0, 0.125, 0.95), true);
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/boolean_color", Color(0.55, 0.65, 0.94), true);
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/transform_color", Color(0.96, 0.66, 0.43), true);
		ed_settings->set_initial_value("editors/visual_editors/connection_colors/sampler_color", Color(1.0, 1.0, 0.0), true);

		// Entity category colors (used for the node headers)
		Ref<StyleBoxFlat> gn_panel_style = in_theme->get_stylebox(SCENE_NAME(panel), "GraphNode");
		Color gn_bg_color = gn_panel_style->get_bg_color();
		ed_settings->set_initial_value("editors/visual_editors/category_colors/output_color", gn_bg_color, true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/color_color", gn_bg_color, true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/conditional_color", gn_bg_color, true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/input_color", gn_bg_color, true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/scalar_color", gn_bg_color, true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/textures_color", gn_bg_color, true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/transform_color", gn_bg_color, true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/utility_color", gn_bg_color, true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/vector_color", gn_bg_color, true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/special_color", gn_bg_color, true);
		ed_settings->set_initial_value("editors/visual_editors/category_colors/particle_color", gn_bg_color, true);
	}
}

static Ref<StyleBoxFlat> _dock_box(const Color &in_fill, const Color &in_edge, int in_radius, int in_pad) {
	Ref<StyleBoxFlat> box;
	box.instantiate();
	box->set_bg_color(in_fill);
	box->set_content_margin_all(EDSCALE_RND(in_pad));
	box->set_corner_radius_all(EDSCALE_RND(in_radius));
	box->set_border_color(in_edge);
	box->set_border_width_all(in_edge.a > 0 ? 1 : 0);
	return box;
}

// The cards, banners and main buttons of the bottom panels. Both theme styles share them.
// A preset with no palette of its own gets the same shapes in the configured colors.
void EditorThemeManager::_populate_dock_styles(const Ref<EditorTheme> &in_theme, const ThemeConfiguration &in_config) {
	const EditorPalette *palette = in_config.palette;
	const Color accent = in_config.accent_color;
	const Color card_fill = palette ? palette->field : in_config.dark_color_1;
	const Color card_edge = palette ? palette->line : in_config.separator_color;
	const Color tint_fill = palette ? palette->accent_tint_fill : Color(accent, 0.15);
	const Color tint_edge = palette ? palette->accent_tint_edge : Color(accent, 0.5);
	const Color on_accent = palette ? palette->window : (accent.get_luminance() > 0.5 ? Color(0, 0, 0) : Color(1, 1, 1));

	in_theme->set_type_variation("DockCard", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "DockCard", _dock_box(card_fill, card_edge, EditorMetrics::CARD_RADIUS, 8));
	in_theme->set_type_variation("DockBanner", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "DockBanner", _dock_box(tint_fill, tint_edge, EditorMetrics::CARD_RADIUS, 12));
	in_theme->set_color("dock_tint_color", EditorStringName(Editor), tint_fill);

	in_theme->set_type_variation("DockNote", "Label");
	in_theme->set_color(SCENE_NAME(font_color), "DockNote", palette ? palette->text_dim : in_config.font_placeholder_color);

	// Text and trees that sit inside a card draw no panel of their own.
	in_theme->set_type_variation("DockCardText", "RichTextLabel");
	in_theme->set_stylebox("normal", "DockCardText", make_empty_stylebox(0, 0, 0, 0));

	in_theme->set_type_variation("DockCardTree", "Tree");
	in_theme->set_stylebox(SCENE_NAME(panel), "DockCardTree", make_empty_stylebox(0, 0, 0, 0));

	const Ref<StyleBoxFlat> primary = _dock_box(accent, Color(0, 0, 0, 0), EditorMetrics::PILL_RADIUS, 12);
	const Ref<StyleBoxFlat> primary_hover = _dock_box(accent.lightened(0.12), Color(0, 0, 0, 0), EditorMetrics::PILL_RADIUS, 12);
	in_theme->set_type_variation("DockPrimaryButton", "Button");
	in_theme->set_stylebox("normal", "DockPrimaryButton", primary);
	in_theme->set_stylebox("hover", "DockPrimaryButton", primary_hover);
	in_theme->set_stylebox("pressed", "DockPrimaryButton", primary_hover);
	in_theme->set_stylebox("hover_pressed", "DockPrimaryButton", primary_hover);
	for (const char *name : { "font_color", "font_hover_color", "font_pressed_color", "font_hover_pressed_color", "font_focus_color", "icon_normal_color", "icon_hover_color", "icon_pressed_color", "icon_hover_pressed_color", "icon_focus_color" }) {
		in_theme->set_color(name, "DockPrimaryButton", on_accent);
	}
}

void EditorThemeManager::set_inspector_styles(const Ref<EditorTheme> &in_theme, const Color &in_class_color, const Color &in_changed_color) {
	for (const char *card : { "EditorInspectorCard", "EditorInspectorSubCard" }) {
		in_theme->set_type_variation(card, "PanelContainer");
		in_theme->set_stylebox(SCENE_NAME(panel), card, make_empty_stylebox(0, 0, 0, 0));
	}
	in_theme->set_type_variation("ObjectSelectorChip", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "ObjectSelectorChip", make_empty_stylebox(0, 0, 0, 0));
	in_theme->set_color("icon_color", "ObjectSelectorChip", Color(1, 1, 1));
	in_theme->set_stylebox("icon_chip", "EditorInspectorCategory", make_empty_stylebox(0, 0, 0, 0));
	in_theme->set_stylebox("changed_pill", "EditorInspectorCategory", make_empty_stylebox(0, 0, 0, 0));
	in_theme->set_color("class_color", "EditorInspectorCategory", in_class_color);
	in_theme->set_color("changed_color", "EditorInspectorCategory", in_changed_color);

	in_theme->set_type_variation("LayerChip", "Button");
	in_theme->set_type_variation("EditorLayerNote", "Label");
	in_theme->set_color("on_fill", "EditorLayerDisc", in_changed_color);
	in_theme->set_color("on_text", "EditorLayerDisc", Color(0, 0, 0));
	in_theme->set_color("off_fill", "EditorLayerDisc", Color(0.5, 0.5, 0.5, 0.25));
	in_theme->set_color("off_text", "EditorLayerDisc", in_class_color);
}

void EditorThemeManager::_reset_dirty_flag() {
	outdated_cache_dirty = true;
}

// Public interface for theme generation.

Ref<EditorTheme> EditorThemeManager::generate_theme(const Ref<EditorTheme> &in_old_theme) {
	OS::get_singleton()->benchmark_begin_measure(get_benchmark_key(), "Generate Theme");

	Ref<EditorTheme> theme = _create_base_theme(in_old_theme);

	OS::get_singleton()->benchmark_begin_measure(get_benchmark_key(), "Merge Custom Theme");

	const String custom_theme_path = GET_EDITOR_SETTING("interface/theme/custom_theme");
	if (!custom_theme_path.is_empty()) {
		Ref<Theme> custom_theme = ResourceLoader::load(custom_theme_path);
		if (custom_theme.is_valid()) {
			theme->merge_with(custom_theme);
		}
	}

	OS::get_singleton()->benchmark_end_measure(get_benchmark_key(), "Merge Custom Theme");

	OS::get_singleton()->benchmark_end_measure(get_benchmark_key(), "Generate Theme");
	benchmark_run++;

	return theme;
}

bool EditorThemeManager::is_generated_theme_outdated() {
	// This list includes settings used by files in the editor/themes folder.
	// Note that the editor scale is purposefully omitted because it cannot be changed
	// without a restart, so there is no point regenerating the theme.

	if (outdated_cache_dirty) {
		// TODO: We can use this information more intelligently to do partial theme updates and speed things up.
		outdated_cache = EditorSettings::get_singleton()->check_changed_settings_in_group("interface/theme") ||
				EditorSettings::get_singleton()->check_changed_settings_in_group("interface/editor/fonts") ||
				EditorSettings::get_singleton()->check_changed_settings_in_group("interface/editor/appearance/max_sticky_tree_items") ||
				EditorSettings::get_singleton()->check_changed_settings_in_group("interface/touchscreen/enable_touch_optimizations") ||
				EditorSettings::get_singleton()->check_changed_settings_in_group("editors/visual_editors") ||
				EditorSettings::get_singleton()->check_changed_settings_in_group("text_editor/theme") ||
				EditorSettings::get_singleton()->check_changed_settings_in_group("text_editor/help/help") ||
				EditorSettings::get_singleton()->check_changed_settings_in_group("docks/property_editor/subresource_hue_tint") ||
				EditorSettings::get_singleton()->check_changed_settings_in_group("filesystem/file_dialog/thumbnail_size") ||
				EditorSettings::get_singleton()->check_changed_settings_in_group("run/output/font_size");

		// The outdated flag is relevant at the moment of changing editor settings.
		static_callable(&EditorThemeManager::_reset_dirty_flag).call_deferred();
		outdated_cache_dirty = false;
	}

	return outdated_cache;
}

void EditorThemeManager::set_theme_outdated() {
	static_callable(&EditorThemeManager::_reset_dirty_flag).call_deferred();
	outdated_cache_dirty = false;
	outdated_cache = true;
}

bool EditorThemeManager::is_dark_theme() {
	Color base_color = GET_EDITOR_SETTING("interface/theme/base_color");
	return base_color.get_luminance() < 0.5;
}

bool EditorThemeManager::is_dark_icon_and_font() {
	int icon_font_color_setting = GET_EDITOR_SETTING("interface/theme/icon_and_font_color");
	if (icon_font_color_setting == ColorMode::AUTO_COLOR) {
		return is_dark_theme();
	}

	return icon_font_color_setting == ColorMode::LIGHT_COLOR;
}

void EditorThemeManager::initialize() {
	EditorColorMap::create();
	EditorTheme::initialize();
}

void EditorThemeManager::finalize() {
	EditorColorMap::finish();
	EditorTheme::finalize();
}
