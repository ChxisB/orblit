/**************************************************************************/
/*  test_editor_docks.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_docks)

#ifdef TOOLS_ENABLED

#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_palette.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/style_box_flat.h"
#include "scene/scene_string_names.h"

namespace TestEditorDocks {

TEST_CASE("[Editor][EditorDocks] The drop hint is as round as the dock islands") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : { "Ember", "Graphite", "Orchid", "Tide" }) {
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const int radius = theme->get_constant("island_radius", EditorStringName(Editor));
		CHECK_MESSAGE(radius == EDSCALE_RND(12), name);

		const Ref<StyleBoxFlat> tab_bar = theme->get_stylebox("tabbar_background", "TabContainer");
		const Ref<StyleBoxFlat> panel = theme->get_stylebox(SCENE_NAME(panel), "TabContainer");
		REQUIRE(tab_bar.is_valid());
		REQUIRE(panel.is_valid());
		CHECK_MESSAGE(tab_bar->get_corner_radius(CORNER_TOP_LEFT) == radius, name);
		CHECK_MESSAGE(panel->get_corner_radius(CORNER_BOTTOM_RIGHT) == radius, name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorDocks] A tab is text over a rule with an accent rule under the open one") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : { "Ember", "Graphite", "Orchid", "Tide" }) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		for (const char *type : { "TabContainer", "TabContainerOdd", "TabBar", "BottomPanel" }) {
			const Ref<StyleBoxFlat> open = theme->get_stylebox("tab_selected", type);
			const Ref<StyleBoxFlat> idle = theme->get_stylebox("tab_unselected", type);
			const Ref<StyleBoxFlat> hover = theme->get_stylebox("tab_hovered", type);
			REQUIRE_MESSAGE(open.is_valid(), type);
			CHECK_MESSAGE(!open->is_draw_center_enabled(), type);
			CHECK_MESSAGE(open->get_border_width(SIDE_BOTTOM) == EDSCALE_RND(2), type);
			CHECK_MESSAGE(open->get_border_width(SIDE_TOP) == 0, type);
			CHECK_MESSAGE(open->get_border_color() == palette->accent, type);
			CHECK_MESSAGE(open->get_corner_radius(CORNER_TOP_LEFT) == 0, type);
			CHECK_MESSAGE(!idle->is_draw_center_enabled(), type);
			CHECK_MESSAGE(idle->get_border_width(SIDE_BOTTOM) == 0, type);
			CHECK_MESSAGE(hover->get_bg_color() == palette->raised, type);
			for (const Ref<StyleBoxFlat> &tab : { open, idle, hover }) {
				CHECK_MESSAGE(tab->get_content_margin(SIDE_LEFT) == EDSCALE_RND(10), type);
				CHECK_MESSAGE(tab->get_content_margin(SIDE_RIGHT) == EDSCALE_RND(10), type);
				CHECK_MESSAGE(tab->get_content_margin(SIDE_TOP) == EDSCALE_RND(8), type);
				CHECK_MESSAGE(tab->get_content_margin(SIDE_BOTTOM) == EDSCALE_RND(8), type);
			}
			CHECK_MESSAGE(hover->get_border_width(SIDE_BOTTOM) == 0, type);
		}

		for (const char *type : { "TabContainer", "TabContainerOdd" }) {
			const Ref<StyleBoxFlat> tab_bar = theme->get_stylebox("tabbar_background", type);
			CHECK_MESSAGE(tab_bar->get_border_width(SIDE_BOTTOM) >= 1, type);
			CHECK_MESSAGE(tab_bar->get_border_color() == palette->line, type);
			// The first tab starts further in than the island's corner radius.
			CHECK_MESSAGE(tab_bar->get_content_margin(SIDE_LEFT) >= EDSCALE_RND(12), type);
		}

		const Ref<StyleBoxFlat> panel = theme->get_stylebox("panel", "TabContainer");
		for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
			CHECK(panel->get_content_margin(side) == EDSCALE_RND(8));
		}
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

} // namespace TestEditorDocks

#endif // TOOLS_ENABLED
