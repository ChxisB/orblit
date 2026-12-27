/**************************************************************************/
/*  test_editor_depth.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_depth)

#ifdef TOOLS_ENABLED

#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_palette.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/themes/style_box_depth.h"

namespace TestEditorDepth {

struct Floating {
	const char *name;
	const char *type;
};

// Boxes that sit over other boxes.
static const Floating FLOATING[] = {
	{ "panel", "PopupMenu" },
	{ "panel", "PopupPanel" },
	{ "panel", "SwitcherPopup" },
	{ "panel", "TooltipPanel" },
	{ "panel", "PanelContainerButtonGroup" },
	{ "embedded_border", "Window" },
};

struct Margin {
	const char *type;
	const char *name;
};

// The margins that let a dock draw over the padding round it.
static const Margin BLEEDS[] = {
	{ "NoBorderPanel", "margin_left" },
	{ "NoBorderPanel", "margin_right" },
	{ "NoBorderBottomPanel", "margin_bottom" },
	{ "NoBorderHorizontal", "margin_left" },
	{ "NoBorderHorizontal", "margin_right" },
	{ "NoBorderHorizontalBottom", "margin_bottom" },
	{ "NoBorderAnimation", "margin_left" },
	{ "NoBorderAnimation", "margin_right" },
	{ "NoBorderAnimation", "margin_bottom" },
	{ "NoBorderOpenXR", "margin_bottom" },
};

static void check_three_layers(const Ref<EditorTheme> &in_theme, const Floating &in_box) {
	const Ref<StyleBoxDepth> box = in_theme->get_stylebox(in_box.name, in_box.type);
	REQUIRE_MESSAGE(box.is_valid(), in_box.type);
	CHECK_MESSAGE(box->get_border_width(SIDE_LEFT) > 0, in_box.type);
	CHECK_MESSAGE(box->get_contact_shadow_size() > 0, in_box.type);
	CHECK_MESSAGE(box->get_shadow_size() > box->get_contact_shadow_size(), in_box.type);

	const Ref<StyleBoxDepth> copy = box->duplicate();
	REQUIRE_MESSAGE(copy.is_valid(), in_box.type);
	CHECK_MESSAGE(copy->get_contact_shadow_size() == box->get_contact_shadow_size(), in_box.type);
	CHECK_MESSAGE(copy->get_contact_shadow_color() == box->get_contact_shadow_color(), in_box.type);
	CHECK_MESSAGE(copy->get_contact_shadow_offset() == box->get_contact_shadow_offset(), in_box.type);
}

TEST_CASE("[Editor][EditorDepth] A floating box has an edge, a contact shadow and a soft shadow") {
	EditorThemeManager::initialize();
	const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

	for (const Floating &box : FLOATING) {
		check_three_layers(theme, box);
	}

	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorDepth] The contact shadow is drawn outside the box") {
	Ref<StyleBoxDepth> box;
	box.instantiate();
	box->set_contact_shadow(Color(0, 0, 0, 0.5), 4, Point2(0, 2));

	const Rect2 drawn = box->get_draw_rect(Rect2(0, 0, 100, 100));

	CHECK(drawn.position.y == -2);
	CHECK(drawn.get_end().y == 106);
}

TEST_CASE("[Editor][EditorDepth] Surfaces get lighter as they rise") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *preset : { "Ember", "Graphite", "Orchid", "Tide" }) {
		const EditorPalette *palette = EditorPalette::find(preset);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", preset);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		CHECK_MESSAGE(palette->window.get_luminance() < palette->panel.get_luminance(), preset);
		CHECK_MESSAGE(palette->panel.get_luminance() < palette->raised.get_luminance(), preset);
		CHECK_MESSAGE(palette->raised.get_luminance() < palette->lifted.get_luminance(), preset);

		for (const char *type : { "PopupMenu", "PopupPanel", "SwitcherPopup", "TooltipPanel" }) {
			const Ref<StyleBoxFlat> box = theme->get_stylebox("panel", type);
			REQUIRE_MESSAGE(box.is_valid(), type);
			CHECK_MESSAGE(box->get_bg_color() == palette->raised, vformat("%s %s", preset, type));
		}
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorDepth] An island has an edge line round it") {
	EditorThemeManager::initialize();
	const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

	const Ref<StyleBoxFlat> closed = theme->get_stylebox("panel", "BottomPanel");
	CHECK(!closed->is_draw_center_enabled());
	CHECK(closed->get_border_width(SIDE_TOP) == 0);

	const Ref<StyleBoxFlat> bar = theme->get_stylebox("tabbar_background", "DockTabContainer");
	const Ref<StyleBoxFlat> body = theme->get_stylebox("panel", "DockTabContainer");
	for (const Side side : { SIDE_LEFT, SIDE_RIGHT }) {
		CHECK(bar->get_border_width(side) > 0);
		CHECK(body->get_border_width(side) > 0);
	}
	CHECK(bar->get_border_width(SIDE_TOP) > 0);
	CHECK(body->get_border_width(SIDE_BOTTOM) > 0);

	for (const char *type : { "CenterIsland", "SideIsland" }) {
		// A missing style falls back to the default box, which would pass the checks below.
		REQUIRE_MESSAGE(theme->has_stylebox("panel", type), type);
		const Ref<StyleBoxFlat> island = theme->get_stylebox("panel", type);
		for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
			CHECK_MESSAGE(island->get_border_width(side) > 0, type);
		}
	}

	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorDepth] An island holds one frame, and its inner corners follow it") {
	EditorThemeManager::initialize();
	const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

	const Ref<StyleBoxFlat> island = theme->get_stylebox("panel", "CenterIsland");
	const int island_radius = island->get_corner_radius(CORNER_TOP_LEFT);
	const int pad = island->get_content_margin(SIDE_LEFT);

	// The ring rounds the viewport on the island's own center and stops inside its edge line.
	REQUIRE(theme->has_stylebox("panel", "IslandRing"));
	const Ref<StyleBoxFlat> ring = theme->get_stylebox("panel", "IslandRing");
	const int width = ring->get_border_width(SIDE_LEFT);
	CHECK(!ring->is_draw_center_enabled());
	CHECK(width == pad - island->get_border_width(SIDE_LEFT));
	CHECK(ring->get_expand_margin(SIDE_LEFT) == width);
	CHECK(ring->get_corner_radius(CORNER_TOP_LEFT) - width == island_radius - pad);
	CHECK(ring->get_border_color() == island->get_bg_color());

	// The scene tabs and the main screen draw no box. The tabs sit in the title bar.
	REQUIRE(theme->has_stylebox("SceneTabsBackground", "EditorStyles"));
	const Ref<StyleBox> tabs = theme->get_stylebox("SceneTabsBackground", "EditorStyles");
	CHECK(Ref<StyleBoxEmpty>(tabs).is_valid());
	CHECK(Ref<StyleBoxEmpty>(theme->get_stylebox("Content", "EditorStyles")).is_valid());
	const Ref<StyleBoxFlat> group = theme->get_stylebox("tab_group", "TabBar");
	const int grow = group->get_expand_margin(SIDE_LEFT);
	// The tab group grows past its tabs, so the strip keeps that room. Nothing sits above the viewport.
	for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
		CHECK(tabs->get_content_margin(side) == grow);
		CHECK(island->get_content_margin(side) == pad);
	}

	// An open bottom panel and its tabs are one island.
	REQUIRE(theme->has_stylebox("BottomPanelOpenBar", "EditorStyles"));
	const Ref<StyleBoxFlat> open_bar = theme->get_stylebox("BottomPanelOpenBar", "EditorStyles");
	CHECK(open_bar->get_corner_radius(CORNER_TOP_LEFT) == 0);
	CHECK(open_bar->get_corner_radius(CORNER_BOTTOM_LEFT) == island_radius);
	CHECK(open_bar->get_border_width(SIDE_TOP) > 0);
	const Ref<StyleBoxFlat> bottom_bar = theme->get_stylebox("tabbar_background", "BottomPanel");
	CHECK(bottom_bar->get_content_margin(SIDE_LEFT) == bottom_bar->get_content_margin(SIDE_TOP));
	// The open panel is inset evenly, or the ring round its dock would cover the line over the tabs.
	const Ref<StyleBox> open_panel = theme->get_stylebox("BottomPanel", "EditorStyles");
	for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
		CHECK(open_panel->get_content_margin(side) == pad);
	}

	// Dialog tabs close their outline as dock tabs do, and filled panels share the island's center.
	CHECK(theme->get_stylebox("panel", "TabContainerOdd") == theme->get_stylebox("panel", "DockTabContainer"));

	// Tabs inside an island draw no second frame.
	CHECK(theme->is_type_variation("DockTabContainer", "TabContainer"));
	const Ref<StyleBoxFlat> nested = theme->get_stylebox("panel", "TabContainer");
	REQUIRE(nested.is_valid());
	for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
		CHECK(nested->get_border_width(side) == 0);
	}
	CHECK(nested->get_bg_color() == island->get_bg_color());
	CHECK(Ref<StyleBoxEmpty>(theme->get_stylebox("tabbar_background", "TabContainer")).is_valid());
	const Ref<StyleBoxFlat> sidebar = theme->get_stylebox("panel", "TreeSecondary");
	CHECK(sidebar->get_corner_radius(CORNER_TOP_LEFT) == island_radius - pad);

	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorDepth] No dock draws over its island's padding") {
	EditorThemeManager::initialize();
	const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

	for (const Margin &margin : BLEEDS) {
		CHECK_MESSAGE(theme->get_constant(margin.name, margin.type) == 0, margin.type, " ", margin.name);
	}
	REQUIRE(theme->has_stylebox("DockBleed", "EditorStyles"));
	const Ref<StyleBox> bleed = theme->get_stylebox("DockBleed", "EditorStyles");
	for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
		CHECK(bleed->get_margin(side) == 0);
	}

	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorDepth] The classic theme draws no ring, and its docks reach the edges") {
	EditorThemeManager::initialize();
	const Variant old_style = GET_EDITOR_SETTING("interface/theme/style");
	EditorSettings::get_singleton()->set_manually("interface/theme/style", "Classic");
	const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

	CHECK(Ref<StyleBoxEmpty>(theme->get_stylebox("panel", "IslandRing")).is_valid());
	CHECK(theme->has_stylebox("SceneTabsBackground", "EditorStyles"));
	CHECK(theme->has_stylebox("BottomPanelOpenBar", "EditorStyles"));
	CHECK(theme->get_stylebox("DockBleed", "EditorStyles") == theme->get_stylebox("BottomPanel", "EditorStyles"));

	EditorSettings::get_singleton()->set_manually("interface/theme/style", old_style);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorDepth] A preset with no palette has plain versions of the island styles") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *preset : { "Light", "Gray", "Black (OLED)" }) {
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", preset);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		REQUIRE_MESSAGE(theme->has_stylebox("panel", "IslandRing"), preset);
		CHECK_MESSAGE(Ref<StyleBoxEmpty>(theme->get_stylebox("panel", "IslandRing")).is_valid(), preset);
		CHECK_MESSAGE(theme->has_stylebox("SceneTabsBackground", "EditorStyles"), preset);
		CHECK_MESSAGE(theme->has_stylebox("BottomPanelOpenBar", "EditorStyles"), preset);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

} // namespace TestEditorDepth

#endif // TOOLS_ENABLED
