/**************************************************************************/
/*  test_editor_docks.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_docks)

#ifdef TOOLS_ENABLED

#include "editor/docks/editor_dock.h"
#include "editor/editor_string_names.h"
#include "editor/scene/stage_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_metrics.h"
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
		CHECK_MESSAGE(radius == EDSCALE_RND(20), name);

		const Ref<StyleBoxFlat> tab_bar = theme->get_stylebox("tabbar_background", "DockTabContainer");
		const Ref<StyleBoxFlat> panel = theme->get_stylebox(SCENE_NAME(panel), "DockTabContainer");
		REQUIRE(tab_bar.is_valid());
		REQUIRE(panel.is_valid());
		CHECK_MESSAGE(tab_bar->get_corner_radius(CORNER_TOP_LEFT) == radius, name);
		CHECK_MESSAGE(panel->get_corner_radius(CORNER_BOTTOM_RIGHT) == radius, name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

static Ref<StyleBoxFlat> flat(const Ref<EditorTheme> &in_theme, const char *in_item, const char *in_type) {
	const Ref<StyleBoxFlat> result = in_theme->get_stylebox(in_item, in_type);
	REQUIRE_MESSAGE(result.is_valid(), in_type);
	return result;
}

static void check_pill(const Ref<StyleBoxFlat> &in_tab, const char *in_type) {
	CHECK_MESSAGE(in_tab->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(EditorMetrics::PILL_RADIUS), in_type);
	CHECK_MESSAGE(in_tab->get_content_margin(SIDE_LEFT) == EDSCALE_RND(12), in_type);
	CHECK_MESSAGE(in_tab->get_content_margin(SIDE_RIGHT) == EDSCALE_RND(12), in_type);
	CHECK_MESSAGE(in_tab->get_content_margin(SIDE_TOP) == EDSCALE_RND(4), in_type);
	CHECK_MESSAGE(in_tab->get_content_margin(SIDE_BOTTOM) == EDSCALE_RND(4), in_type);
	// Bottom tabs are drawn upside down, which only lines up when nothing reaches past the tab.
	CHECK_MESSAGE(in_tab->get_expand_margin(SIDE_TOP) == 0, in_type);
}

TEST_CASE("[Editor][EditorDocks] A tab is a pill in a capsule group, tinted when open") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : { "Ember", "Graphite", "Orchid", "Tide" }) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		for (const char *type : { "TabContainer", "TabContainerOdd", "TabBar", "BottomPanel" }) {
			const Ref<StyleBoxFlat> open = flat(theme, "tab_selected", type);
			const Ref<StyleBoxFlat> idle = flat(theme, "tab_unselected", type);
			const Ref<StyleBoxFlat> hover = flat(theme, "tab_hovered", type);
			for (const Ref<StyleBoxFlat> &tab : { open, idle, hover }) {
				check_pill(tab, type);
			}
			CHECK_MESSAGE(open->get_bg_color() == palette->accent_tint_fill, type);
			CHECK_MESSAGE(open->get_border_color() == palette->accent_tint_edge, type);
			CHECK_MESSAGE(open->get_border_width(SIDE_TOP) == 1, type);
			CHECK_MESSAGE(open->get_border_width(SIDE_BOTTOM) == 1, type);
			CHECK_MESSAGE(!idle->is_draw_center_enabled(), type);
			CHECK_MESSAGE(idle->get_border_width(SIDE_BOTTOM) == 0, type);
			CHECK_MESSAGE(hover->get_bg_color() == palette->raised, type);
			CHECK_MESSAGE(theme->get_color("font_selected_color", type) == palette->accent_text, type);

			const Ref<StyleBoxFlat> group = flat(theme, "tab_group", type);
			CHECK_MESSAGE(group->get_bg_color() == palette->field, type);
			CHECK_MESSAGE(group->get_border_color() == palette->line, type);
			CHECK_MESSAGE(group->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(EditorMetrics::PILL_RADIUS), type);
			CHECK_MESSAGE(group->get_expand_margin(SIDE_LEFT) == EDSCALE_RND(4), type);
			CHECK_MESSAGE(group->get_expand_margin(SIDE_BOTTOM) == EDSCALE_RND(4), type);
		}

		for (const char *type : { "DockTabContainer", "TabContainerOdd" }) {
			const Ref<StyleBoxFlat> tab_bar = flat(theme, "tabbar_background", type);
			// No rule under the pills, so the bar and the panel read as one island.
			CHECK_MESSAGE(tab_bar->get_border_width(SIDE_BOTTOM) == 0, type);
			// The group reaches 4 px past the tabs, and still clears the island's curve.
			CHECK_MESSAGE(tab_bar->get_content_margin(SIDE_LEFT) == EDSCALE_RND(12), type);
			CHECK_MESSAGE(tab_bar->get_content_margin(SIDE_TOP) == EDSCALE_RND(12), type);
			CHECK_MESSAGE(tab_bar->get_content_margin(SIDE_BOTTOM) == EDSCALE_RND(4), type);
		}

		// The inner tabs already sit on a group of their own.
		for (const char *type : { "TabContainerInner", "TabBarInner" }) {
			REQUIRE_MESSAGE(theme->has_stylebox("tab_group", type), type);
			const Ref<StyleBoxFlat> group = theme->get_stylebox("tab_group", type);
			CHECK_MESSAGE(group.is_null(), type);
		}

		const Ref<StyleBoxFlat> panel = flat(theme, "panel", "DockTabContainer");
		for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
			CHECK(panel->get_content_margin(side) == EDSCALE_RND(8));
		}
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorDocks] A selected row is outlined, and the stage tree sets each icon on a chip") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : { "Ember", "Graphite", "Orchid", "Tide" }) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		for (const char *item : { "selected", "hovered_selected" }) {
			const Ref<StyleBoxFlat> row = flat(theme, item, "Tree");
			CHECK_MESSAGE(row->get_border_color() == palette->accent_tint_edge, item);
			CHECK_MESSAGE(row->get_border_width(SIDE_LEFT) == 1, item);
			CHECK_MESSAGE(row->get_border_width(SIDE_TOP) == 1, item);
		}
		CHECK_MESSAGE(flat(theme, "selected", "Tree")->get_bg_color() == palette->accent_tint_fill, name);

		CHECK_MESSAGE(theme->is_type_variation("StageTree", "Tree"), name);
		const Ref<StyleBoxFlat> chip = flat(theme, "icon_chip", "StageTree");
		const Ref<StyleBoxFlat> chosen = flat(theme, "icon_chip_selected", "StageTree");
		CHECK_MESSAGE(chip->get_bg_color() == palette->lifted, name);
		CHECK_MESSAGE(chosen->get_bg_color() == palette->accent, name);
		// The chip reaches 2 px past a 16 px icon, and still fits inside its row.
		CHECK_MESSAGE(chip->get_expand_margin(SIDE_TOP) == EDSCALE_RND(2), name);
		CHECK_MESSAGE(chosen->get_expand_margin(SIDE_TOP) == EDSCALE_RND(2), name);
		// A rounded square, not a dot.
		CHECK_MESSAGE(chip->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(EditorMetrics::ROW_RADIUS - 2), name);
		// Stage rows are 32 px tall, so one chip does not crowd the next.
		CHECK_MESSAGE(theme->get_constant("inner_item_margin_top", "StageTree") == EDSCALE_RND(8), name);
		CHECK_MESSAGE(theme->get_constant("inner_item_margin_bottom", "StageTree") == EDSCALE_RND(8), name);
		// The chip sits as far in from the side of a selected row as from its top.
		CHECK_MESSAGE(theme->get_constant("inner_item_margin_left", "StageTree") == EDSCALE_RND(8), name);
		CHECK_MESSAGE(theme->get_color("icon_chip_selected_modulate", "StageTree") == palette->window, name);

		CHECK_MESSAGE(theme->is_type_variation("StageCount", "Label"), name);
		CHECK_MESSAGE(theme->get_color("font_color", "StageCount") == palette->text_soft, name);
		CHECK_MESSAGE(flat(theme, "normal", "StageCount")->get_content_margin(SIDE_LEFT) == EDSCALE_RND(8), name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorDocks] The add button of the stage is a round accent button") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : { "Ember", "Graphite", "Orchid", "Tide" }) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		CHECK_MESSAGE(theme->is_type_variation("AccentRoundButton", "Button"), name);
		// Otherwise a wider box it inherits would set its width.
		CHECK_MESSAGE(theme->get_constant("align_to_largest_stylebox", "AccentRoundButton") == 0, name);
		for (const char *state : { "normal", "hover", "pressed", "hover_pressed", "disabled", "normal_mirrored", "hover_mirrored", "pressed_mirrored", "hover_pressed_mirrored", "disabled_mirrored" }) {
			const Ref<StyleBoxFlat> box = flat(theme, state, "AccentRoundButton");
			CHECK_MESSAGE(box->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(EditorMetrics::PILL_RADIUS), state);
			// The same margin on every side of a 16 px icon makes a 24 px circle.
			for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
				CHECK_MESSAGE(box->get_content_margin(side) == EDSCALE_RND(4), state);
			}
		}
		CHECK_MESSAGE(flat(theme, "normal", "AccentRoundButton")->get_bg_color() == palette->accent, name);
		CHECK_MESSAGE(theme->get_color("icon_normal_color", "AccentRoundButton") == palette->window, name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorDocks] A dock saved where it cannot sit goes home, or to the right") {
	EditorDock *dock = heap_new(EditorDock);
	// A plugin dock with no default slot sits wherever it was left, but not along the bottom.
	CHECK(dock->get_load_slot(EditorDock::DOCK_SLOT_LEFT_UL) == EditorDock::DOCK_SLOT_LEFT_UL);
	CHECK(dock->get_load_slot(EditorDock::DOCK_SLOT_NONE) == EditorDock::DOCK_SLOT_NONE);
	CHECK(dock->get_load_slot(EditorDock::DOCK_SLOT_BOTTOM) == EditorDock::DOCK_SLOT_RIGHT_UL);
	CHECK(dock->get_load_slot(EditorDock::DOCK_SLOT_BOTTOM_R) == EditorDock::DOCK_SLOT_RIGHT_UL);

	dock->set_default_slot(EditorDock::DOCK_SLOT_LEFT_BR);
	CHECK(dock->get_load_slot(EditorDock::DOCK_SLOT_BOTTOM) == EditorDock::DOCK_SLOT_LEFT_BR);

	dock->set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	CHECK(dock->get_load_slot(EditorDock::DOCK_SLOT_LEFT_UL) == EditorDock::DOCK_SLOT_BOTTOM);
	heap_delete(dock);
}

TEST_CASE("[Editor][EditorDocks] The line under the stage tree counts every thing it lists") {
	Tree *tree = heap_new(Tree);
	CHECK(StageEditor::describe_rows(tree) == "0 things");

	TreeItem *root = tree->create_item();
	CHECK(StageEditor::describe_rows(tree) == "1 thing");

	TreeItem *folded = tree->create_item(root);
	tree->create_item(folded);
	TreeItem *filtered = tree->create_item(root);
	tree->create_item(filtered);
	folded->set_collapsed(true);
	// A folded row is still a thing on the stage.
	CHECK(StageEditor::describe_rows(tree) == "5 things");

	// A filtered row is not listed, and neither is anything under it.
	filtered->set_visible(false);
	CHECK(StageEditor::describe_rows(tree) == "3 things");

	// The stage hides the root when the filter does not match it.
	tree->set_hide_root(true);
	CHECK(StageEditor::describe_rows(tree) == "2 things");

	heap_delete(tree);
}

} // namespace TestEditorDocks

#endif // TOOLS_ENABLED
