/**************************************************************************/
/*  editor_theme_config.cpp                                               */

#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/style_box_flat.h"
#include "systems/display/display_system.h"

namespace {

// A negative contrast suits light themes, as it follows the natural order of elevation.
constexpr float LIGHT_CONTRAST = -0.06;

// A color preset that is not one of the palettes.
struct ThemeColorPreset {
	const char *name;
	Color accent;
	Color base;
	float contrast = EditorThemeSettings::default_contrast;
	float icon_saturation = 2.0;
	bool extra_borders = false;
};

const ThemeColorPreset *_find_fixed_preset(const String &in_name) {
	static const ThemeColorPreset presets[] = {
		// Contrast has no effect on a fully black theme.
		{ "Black (OLED)", Color(0.45, 0.75, 1.0), Color(0, 0, 0), 0.0, 2.0, true },
		{ "Breeze Dark", Color(0.239, 0.682, 0.914), Color(0.1255, 0.1373, 0.149) },
		{ "Gray", Color(0.44, 0.73, 0.98), Color(0.24, 0.24, 0.24) },
		{ "Light", Color(0.18, 0.50, 1.00), Color(0.9, 0.9, 0.9), LIGHT_CONTRAST, 1 },
		{ "Orblit 2", Color(0.53, 0.67, 0.89), Color(0.24, 0.23, 0.27), EditorThemeSettings::default_contrast, 1 },
		{ "Orblit 3", Color(0.44, 0.73, 0.98), Color(0.21, 0.24, 0.29), EditorThemeSettings::default_contrast, 1 },
		{ "Solarized (Dark)", Color(0.15, 0.55, 0.82), Color(0.03, 0.21, 0.26), 0.23 },
		{ "Solarized (Light)", Color(0.15, 0.55, 0.82), Color(0.89, 0.86, 0.79), LIGHT_CONTRAST },
	};
	for (const ThemeColorPreset &preset : presets) {
		if (in_name == preset.name) {
			return &preset;
		}
	}
	return nullptr;
}

// Without system colors to go by, only dark mode says which theme the system uses.
bool _system_prefers_dark() {
	const DisplaySystem *display = DisplaySystem::get_singleton();
	const Color base = display->get_base_color();
	if (base == Color(0, 0, 0, 0)) {
		return display->is_dark_mode_supported() && display->is_dark_mode();
	}
	return base.get_luminance() < 0.5;
}

} // namespace

void EditorThemeManager::ThemeConfiguration::_read_settings() {
	style = GET_EDITOR_SETTING("interface/theme/style");
	preset = GET_EDITOR_SETTING("interface/theme/color_preset");
	spacing_preset = GET_EDITOR_SETTING("interface/theme/spacing_preset");

	base_color = GET_EDITOR_SETTING("interface/theme/base_color");
	accent_color = GET_EDITOR_SETTING("interface/theme/accent_color");
	contrast = GET_EDITOR_SETTING("interface/theme/contrast");
	icon_saturation = GET_EDITOR_SETTING("interface/theme/icon_saturation");
	corner_radius = GET_EDITOR_SETTING("interface/theme/corner_radius");
	draw_extra_borders = GET_EDITOR_SETTING("interface/theme/draw_extra_borders");
	draw_relationship_lines = GET_EDITOR_SETTING("interface/theme/draw_relationship_lines");
	relationship_line_opacity = GET_EDITOR_SETTING("interface/theme/relationship_line_opacity");

	base_spacing = GET_EDITOR_SETTING("interface/theme/base_spacing");
	extra_spacing = GET_EDITOR_SETTING("interface/theme/additional_spacing");
	// Borders stay visible at editor scales below 100%.
	border_width = CLAMP((int)GET_EDITOR_SETTING("interface/theme/border_size"), 0, 2) * MAX(1, EDSCALE);

	thumb_size = GET_EDITOR_SETTING("filesystem/file_dialog/thumbnail_size");
	enable_touch_optimizations = GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations");
	gizmo_handle_scale = GET_EDITOR_SETTING("interface/touchscreen/scale_gizmo_handles");
	subresource_hue_tint = GET_EDITOR_SETTING("docks/property_editor/subresource_hue_tint");
	dragging_hover_wait_msec = (float)GET_EDITOR_SETTING("interface/editor/timers/dragging_hover_wait_seconds") * 1000;
	max_sticky_tree_items = GET_EDITOR_SETTING("interface/editor/appearance/max_sticky_tree_items");
}

// Each style has its own tree lines and corners, unless the colors are custom.
void EditorThemeManager::ThemeConfiguration::_apply_style_defaults() {
	if (preset == "Custom") {
		return;
	}
	const bool classic = style == "Classic";
	draw_relationship_lines = classic ? RELATIONSHIP_ALL : RELATIONSHIP_SELECTED_ONLY;
	corner_radius = classic ? 3 : 8;

	EditorSettings *settings = EditorSettings::get_singleton();
	settings->set_initial_value("interface/theme/draw_relationship_lines", draw_relationship_lines);
	settings->set_initial_value("interface/theme/corner_radius", corner_radius);
	// Put the values back in case they were adjusted or overridden.
	settings->set_manually("interface/theme/draw_relationship_lines", draw_relationship_lines);
	settings->set_manually("interface/theme/corner_radius", corner_radius);
}

void EditorThemeManager::ThemeConfiguration::_apply_color_preset() {
	if ((bool)GET_EDITOR_SETTING("interface/theme/follow_system_theme")) {
		preset = _system_prefers_dark() ? "Ember" : "Light";
	}

	EditorSettings *settings = EditorSettings::get_singleton();
	if (preset != "Custom") {
		const ThemeColorPreset *fixed = _find_fixed_preset(preset);
		ThemeColorPreset chosen = {};
		if (fixed) {
			chosen = *fixed;
		} else {
			// One of our palettes. Saved "Default" and unknown names open in Ember.
			palette = EditorPalette::find(preset);
			if (!palette) {
				palette = EditorPalette::find("Ember");
			}
			preset = palette->name;
			chosen.accent = palette->accent;
			chosen.base = palette->panel;
		}

		accent_color = chosen.accent;
		base_color = chosen.base;
		contrast = chosen.contrast;
		draw_extra_borders = chosen.extra_borders;
		icon_saturation = chosen.icon_saturation;

		settings->set_initial_value("interface/theme/accent_color", accent_color);
		settings->set_initial_value("interface/theme/base_color", base_color);
		settings->set_initial_value("interface/theme/contrast", contrast);
		settings->set_initial_value("interface/theme/draw_extra_borders", draw_extra_borders);
		settings->set_initial_value("interface/theme/icon_saturation", icon_saturation);
	}

	const Color system_accent = DisplaySystem::get_singleton()->get_accent_color();
	if ((bool)GET_EDITOR_SETTING("interface/theme/use_system_accent_color") && system_accent != Color(0, 0, 0, 0)) {
		accent_color = system_accent;
		preset = "Custom";
	}

	settings->set_manually("interface/theme/color_preset", preset);
	settings->set_manually("interface/theme/accent_color", accent_color);
	settings->set_manually("interface/theme/base_color", base_color);
	settings->set_manually("interface/theme/contrast", contrast);
	settings->set_manually("interface/theme/draw_extra_borders", draw_extra_borders);
	settings->set_manually("interface/theme/icon_saturation", icon_saturation);
}

void EditorThemeManager::ThemeConfiguration::_apply_spacing_preset() {
	EditorSettings *settings = EditorSettings::get_singleton();
	if (spacing_preset != "Custom") {
		if (spacing_preset == "Compact") {
			base_spacing = 2;
			extra_spacing = 2;
			dialogs_buttons_min_size = Size2(90, 26);
		} else if (spacing_preset == "Spacious") {
			base_spacing = 6;
			extra_spacing = 2;
			dialogs_buttons_min_size = Size2(112, 36);
		} else {
			base_spacing = 4;
			extra_spacing = 0;
			dialogs_buttons_min_size = Size2(105, 34);
		}
		settings->set_initial_value("interface/theme/base_spacing", base_spacing);
		settings->set_initial_value("interface/theme/additional_spacing", extra_spacing);
	}
	settings->set_manually("interface/theme/spacing_preset", spacing_preset);
	settings->set_manually("interface/theme/base_spacing", base_spacing);
	settings->set_manually("interface/theme/additional_spacing", extra_spacing);
}

void EditorThemeManager::ThemeConfiguration::_derive_metrics() {
	class_icon_size = 16 * EDSCALE;
	base_margin = base_spacing;
	increased_margin = base_spacing + extra_spacing * 0.75;
	separation_margin = (base_spacing + extra_spacing / 2) * EDSCALE;
	popup_margin = base_margin * 2.4 * EDSCALE;
	// Keeps content off the window decorations.
	window_border_margin = MAX(1, base_margin * EDSCALE);
	// An even v_separation splits into equal space above and below. The extra 6 px looks more modern.
	const int separation = increased_margin + 6;
	forced_even_separation = separation + (separation % 2);
}

void EditorThemeManager::ThemeConfiguration::load() {
	_read_settings();
	_apply_style_defaults();
	_apply_color_preset();
	_apply_spacing_preset();
	// These read the base color setting, so they come after the presets write it.
	dark_theme = is_dark_theme();
	dark_icon_and_font = is_dark_icon_and_font();
	_derive_metrics();
}

uint32_t EditorThemeManager::ThemeConfiguration::hash() const {
	uint32_t result = hash_murmur3_one_float(EDSCALE);
	for (const String &text : { style, preset, spacing_preset }) {
		result = hash_murmur3_one_32(text.hash(), result);
	}
	for (const Color &color : { base_color, accent_color }) {
		result = hash_murmur3_one_32(color.to_rgba32(), result);
	}
	for (float value : { contrast, icon_saturation, relationship_line_opacity, gizmo_handle_scale, subresource_hue_tint }) {
		result = hash_murmur3_one_float(value, result);
	}
	for (int value : { base_spacing, extra_spacing, border_width, corner_radius, thumb_size, class_icon_size, inspector_property_height, int(draw_extra_borders), int(enable_touch_optimizations), int(dark_theme), int(dark_icon_and_font) }) {
		result = hash_murmur3_one_32(value, result);
	}
	return result;
}

uint32_t EditorThemeManager::ThemeConfiguration::hash_icons() const {
	uint32_t result = hash_murmur3_one_float(EDSCALE);
	result = hash_murmur3_one_32(accent_color.to_rgba32(), result);
	result = hash_murmur3_one_float(icon_saturation, result);
	result = hash_murmur3_one_float(gizmo_handle_scale, result);
	result = hash_murmur3_one_32(thumb_size, result);
	return hash_murmur3_one_32(int(dark_icon_and_font), result);
}
