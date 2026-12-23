/**************************************************************************/
/*  test_editor_depth.cpp                                                 */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             ORBLIT ENGINE                              */
/*                        https://orblitengine.com                        */
/**************************************************************************/
/* Copyright (c) 2026-present Orblit Engine contributors (see AUTHORS.md). */
/*                                                                        */
/* PolyForm Shield License 1.0.0                                          */
/*                                                                        */
/* You may use this software for any purpose except to provide a product  */
/* that competes with it. The full terms are in LICENSE.txt, or at:       */
/* https://polyformproject.org/licenses/shield/1.0.0                      */
/*                                                                        */
/* Making games, apps, tools or services with this software is not        */
/* competition with it.                                                   */
/*                                                                        */
/* As far as the law allows, the software comes as is, without any        */
/* warranty or condition.                                                 */
/**************************************************************************/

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

	const Ref<StyleBoxFlat> bar = theme->get_stylebox("tabbar_background", "TabContainer");
	const Ref<StyleBoxFlat> body = theme->get_stylebox("panel", "TabContainer");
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

} // namespace TestEditorDepth

#endif // TOOLS_ENABLED
