/**************************************************************************/
/*  test_editor_docks.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_docks)

#ifdef TOOLS_ENABLED

#include "editor/docks/editor_dock.h"
#include "editor/docks/floating_docks.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_palette.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/style_box_flat.h"
#include "scene/scene_string_names.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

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
				CHECK_MESSAGE(tab->get_content_margin(SIDE_LEFT) == EDSCALE_RND(12), type);
				CHECK_MESSAGE(tab->get_content_margin(SIDE_RIGHT) == EDSCALE_RND(12), type);
				CHECK_MESSAGE(tab->get_content_margin(SIDE_TOP) == EDSCALE_RND(6), type);
				CHECK_MESSAGE(tab->get_content_margin(SIDE_BOTTOM) == EDSCALE_RND(6), type);
			}
			CHECK_MESSAGE(hover->get_border_width(SIDE_BOTTOM) == 0, type);
		}

		for (const char *type : { "TabContainer", "TabContainerOdd" }) {
			const Ref<StyleBoxFlat> tab_bar = theme->get_stylebox("tabbar_background", type);
			CHECK_MESSAGE(tab_bar->get_border_width(SIDE_BOTTOM) >= 1, type);
			CHECK_MESSAGE(tab_bar->get_border_color() == palette->line, type);
		}
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorDocks] One card shows per side, so the viewport is never buried") {
	FloatingDocks *floating = heap_new(FloatingDocks);
	Stage::get_singleton()->get_root()->add_child(floating);

	EditorDock *left_a = heap_new(EditorDock);
	EditorDock *left_b = heap_new(EditorDock);
	EditorDock *right = heap_new(EditorDock);
	left_a->set_title("A");
	left_b->set_title("B");
	right->set_title("R");
	floating->add_dock(left_a, false)->add_child(left_a);
	floating->add_dock(left_b, false)->add_child(left_b);
	floating->add_dock(right, true)->add_child(right);

	SUBCASE("a new card stays closed") {
		CHECK_FALSE(floating->is_dock_shown(left_a));
		CHECK_FALSE(floating->is_dock_shown(right));
	}

	SUBCASE("showing a card hides the other card on its side only") {
		floating->show_dock(left_a);
		floating->show_dock(right);
		floating->show_dock(left_b);
		CHECK_FALSE(floating->is_dock_shown(left_a));
		CHECK(floating->is_dock_shown(left_b));
		CHECK(floating->is_dock_shown(right));
	}

	SUBCASE("removing a card leaves the others as they were") {
		floating->show_dock(left_a);
		floating->show_dock(right);
		left_b->get_parent()->remove_child(left_b);
		floating->remove_dock(left_b);
		CHECK_FALSE(floating->is_dock_shown(left_b));
		CHECK(floating->is_dock_shown(left_a));
		CHECK(floating->is_dock_shown(right));
		heap_delete(left_b);
	}

	heap_delete(floating);
}

TEST_CASE("[Editor][EditorDocks] The card and the rail are drawn in every palette") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : { "Ember", "Graphite", "Orchid", "Tide" }) {
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> card = theme->get_stylebox(SCENE_NAME(panel), "DockCard");
		const Ref<StyleBoxFlat> rail = theme->get_stylebox(SCENE_NAME(panel), "DockRail");
		REQUIRE(card.is_valid());
		REQUIRE(rail.is_valid());
		CHECK_MESSAGE(card->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(16), name);
		CHECK_MESSAGE(rail->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(26), name);

		const Ref<StyleBoxFlat> rest = theme->get_stylebox("normal", "DockRailButton");
		const Ref<StyleBoxFlat> open = theme->get_stylebox("pressed", "DockRailButton");
		REQUIRE(rest.is_valid());
		REQUIRE(open.is_valid());
		CHECK_MESSAGE(rest->get_bg_color().a == 0.0f, name);
		CHECK_MESSAGE(open->get_bg_color().a > 0.0f, name);
		CHECK_MESSAGE(theme->get_constant("align_to_largest_stylebox", "DockRailButton") == 0, name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

} // namespace TestEditorDocks

#endif // TOOLS_ENABLED
