/**************************************************************************/
/*  test_editor_header.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_header)

#ifdef TOOLS_ENABLED

#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_palette.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/editor_title_bar.h"
#include "scene/resources/style_box_flat.h"
#include "scene/scene_string_names.h"

namespace TestEditorHeader {

static const char *const palette_names[] = { "Ember", "Graphite", "Orchid", "Tide" };

static Ref<StyleBoxFlat> menu_box(const Ref<EditorTheme> &in_theme, const StringName &in_state_arg) {
	return in_theme->get_stylebox(in_state_arg, "MainMenuBar");
}

TEST_CASE("[Editor][EditorHeader] A menu is a pill lit by the palette") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> normal = menu_box(theme, "normal");
		const Ref<StyleBoxFlat> hover = menu_box(theme, "hover");
		const Ref<StyleBoxFlat> open = menu_box(theme, "pressed");
		REQUIRE(normal.is_valid());
		REQUIRE(hover.is_valid());
		REQUIRE(open.is_valid());

		CHECK_MESSAGE(normal->get_bg_color().a == 0, name);
		CHECK_MESSAGE(hover->get_bg_color() == palette->raised, name);
		CHECK_MESSAGE(open->get_bg_color() == palette->accent_tint_fill, name);
		CHECK_MESSAGE(menu_box(theme, "hover_pressed")->get_bg_color() == palette->accent_tint_fill, name);

		// A pill is as round as its height allows. 15 is half of 30.
		CHECK_MESSAGE(normal->get_corner_radius(CORNER_TOP_LEFT) >= EDSCALE_RND(15), name);
		CHECK_MESSAGE(open->get_corner_radius(CORNER_BOTTOM_RIGHT) >= EDSCALE_RND(15), name);

		CHECK_MESSAGE(normal->get_content_margin(SIDE_LEFT) == EDSCALE_RND(16), name);
		CHECK_MESSAGE(normal->get_content_margin(SIDE_RIGHT) == EDSCALE_RND(16), name);

		const Ref<Font> font = theme->get_font(SCENE_NAME(font), "MainMenuBar");
		const int font_size = theme->get_font_size(SCENE_NAME(font_size), "MainMenuBar");
		const real_t height = font->get_height(font_size) + normal->get_minimum_size().y;
		CHECK_MESSAGE(Math::abs(height - EDSCALE_RND(30)) <= 1, name);

		CHECK_MESSAGE(theme->get_constant("h_separation", "MainMenuBar") == EDSCALE_RND(4), name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorHeader] The sheet is the window colour under a menu row of the panel colour") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> chrome = theme->get_stylebox(SCENE_NAME(panel), "HeaderChrome");
		const Ref<StyleBoxFlat> sheet = theme->get_stylebox(SCENE_NAME(panel), "HeaderSheet");
		REQUIRE(chrome.is_valid());
		REQUIRE(sheet.is_valid());

		CHECK_MESSAGE(chrome->get_bg_color() == palette->panel, name);
		CHECK_MESSAGE(sheet->get_bg_color() == palette->window, name);
		CHECK_MESSAGE(sheet->get_border_color() == palette->control_edge_lit, name);
		CHECK_MESSAGE(sheet->get_border_width(SIDE_TOP) == 1, name);
		CHECK_MESSAGE(sheet->get_border_width(SIDE_BOTTOM) == 0, name);
		CHECK_MESSAGE(sheet->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(22), name);
		CHECK_MESSAGE(sheet->get_corner_radius(CORNER_TOP_RIGHT) == EDSCALE_RND(22), name);
		CHECK_MESSAGE(sheet->get_corner_radius(CORNER_BOTTOM_LEFT) == 0, name);

		// The switcher and the search chip sit on the sheet.
		const Ref<StyleBoxFlat> switcher = theme->get_stylebox("normal", "HeaderSwitcher");
		CHECK_MESSAGE(switcher->get_bg_color() == palette->window, name);
		CHECK_MESSAGE(switcher->get_border_color() == palette->control_edge_lit, name);
		const Ref<StyleBoxFlat> search = theme->get_stylebox("normal", "HeaderSearchButton");
		CHECK_MESSAGE(search->get_bg_color() == palette->window, name);
		CHECK_MESSAGE(search->get_border_color() == palette->line, name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorHeader] The assistant button has no fill until it is hovered") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> normal = theme->get_stylebox("normal", "HeaderAssistantButton");
		const Ref<StyleBoxFlat> hover = theme->get_stylebox("hover", "HeaderAssistantButton");
		REQUIRE(normal.is_valid());
		REQUIRE(hover.is_valid());

		CHECK_MESSAGE(normal->get_bg_color().a == 0, name);
		CHECK_MESSAGE(normal->get_border_width(SIDE_TOP) == 0, name);
		CHECK_MESSAGE(hover->get_bg_color() == palette->raised, name);
		CHECK_MESSAGE(normal->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(9), name);
		CHECK_MESSAGE(theme->get_color("icon_normal_color", "HeaderAssistantButton") == palette->text_soft, name);
		CHECK_MESSAGE(theme->get_color("icon_hover_color", "HeaderAssistantButton") == palette->text, name);
		CHECK_MESSAGE(theme->has_icon("Assistant", EditorStringName(EditorIcons)), name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorHeader] Play is one pill in two halves that tint together") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> button = theme->get_stylebox("normal", "RunBarPlayButton");
		const Ref<StyleBoxFlat> menu = theme->get_stylebox("normal", "RunBarPlayMenu");
		const Ref<StyleBoxFlat> playing = theme->get_stylebox("normal", "RunBarPlayMenuActive");
		REQUIRE(button.is_valid());
		REQUIRE(menu.is_valid());
		REQUIRE(playing.is_valid());

		const int radius = EDSCALE_RND(10);
		CHECK_MESSAGE(button->get_corner_radius(CORNER_TOP_LEFT) == radius, name);
		CHECK_MESSAGE(button->get_corner_radius(CORNER_TOP_RIGHT) == 0, name);
		CHECK_MESSAGE(menu->get_corner_radius(CORNER_TOP_LEFT) == 0, name);
		CHECK_MESSAGE(menu->get_corner_radius(CORNER_BOTTOM_RIGHT) == radius, name);
		CHECK_MESSAGE(button->get_bg_color() == palette->accent, name);
		CHECK_MESSAGE(menu->get_bg_color() == palette->accent, name);
		// While a game runs, the menu half takes the tint of the button half.
		CHECK_MESSAGE(playing->get_bg_color() == palette->accent_tint_fill, name);
		CHECK_MESSAGE(theme->get_stylebox("pressed", "RunBarPlayButton")->get_class() == "StyleBoxFlat", name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorHeader] The menu row is 44 px with pills and 36 px without") {
	CHECK(EditorTitleBar::get_row_height(true, 0) == EDSCALE_RND(44));
	CHECK(EditorTitleBar::get_row_height(false, 0) == EDSCALE_RND(36));

	// The window buttons may need more room than the row would give.
	CHECK(EditorTitleBar::get_row_height(false, 60) == 60);
	CHECK(EditorTitleBar::get_row_height(true, 60) == 60);
}

} // namespace TestEditorHeader

#endif // TOOLS_ENABLED
