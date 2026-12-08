/**************************************************************************/
/*  test_editor_theme_config.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_theme_config)

#ifdef TOOLS_ENABLED

#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_theme_manager.h"

namespace TestEditorThemeConfig {

// Loading a preset writes back to these, so each test puts them back.
struct ThemeSettingsGuard {
	static constexpr const char *keys[] = {
		"interface/theme/style",
		"interface/theme/color_preset",
		"interface/theme/spacing_preset",
		"interface/theme/follow_system_theme",
		"interface/theme/use_system_accent_color",
		"interface/theme/base_color",
		"interface/theme/accent_color",
		"interface/theme/contrast",
		"interface/theme/draw_extra_borders",
		"interface/theme/icon_saturation",
		"interface/theme/draw_relationship_lines",
		"interface/theme/corner_radius",
		"interface/theme/base_spacing",
		"interface/theme/additional_spacing",
	};
	Vector<Variant> values;

	ThemeSettingsGuard() {
		for (const char *key : keys) {
			values.push_back(EditorSettings::get_singleton()->get_setting(key));
		}
	}
	~ThemeSettingsGuard() {
		for (int i = 0; i < values.size(); i++) {
			EditorSettings::get_singleton()->set_manually(keys[i], values[i]);
		}
	}
};

static EditorThemeManager::ThemeConfiguration load_config(const String &p_style, const String &p_colors, const String &p_spacing) {
	EditorSettings *settings = EditorSettings::get_singleton();
	settings->set_manually("interface/theme/style", p_style);
	settings->set_manually("interface/theme/color_preset", p_colors);
	settings->set_manually("interface/theme/spacing_preset", p_spacing);
	settings->set_manually("interface/theme/follow_system_theme", false);
	settings->set_manually("interface/theme/use_system_accent_color", false);
	EditorThemeManager::ThemeConfiguration config;
	config.load();
	return config;
}

TEST_CASE("[Editor] Theme presets decide the colors, corners and spacing") {
	const ThemeSettingsGuard guard;

	const EditorThemeManager::ThemeConfiguration classic = load_config("Classic", "Breeze Dark", "Compact");
	CHECK(classic.accent_color.is_equal_approx(Color(0.239, 0.682, 0.914)));
	CHECK(classic.dark_theme);
	CHECK(classic.corner_radius == 3);
	CHECK(classic.draw_relationship_lines == EditorThemeManager::RELATIONSHIP_ALL);
	CHECK(classic.base_spacing == 2);
	CHECK(classic.dialogs_buttons_min_size == Size2(90, 26));

	const EditorThemeManager::ThemeConfiguration unknown = load_config("Modern", "No such preset", "Spacious");
	CHECK(unknown.preset == "Ember");
	CHECK(unknown.palette != nullptr);
	CHECK(unknown.corner_radius == 8);
	CHECK(unknown.base_spacing == 6);
	CHECK(unknown.hash() != classic.hash());
	CHECK(unknown.hash_icons() != classic.hash_icons());
}

} // namespace TestEditorThemeConfig

#endif // TOOLS_ENABLED
