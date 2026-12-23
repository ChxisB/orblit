/**************************************************************************/
/*  test_editor_metrics.cpp                                               */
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

TEST_FORCE_LINK(test_editor_metrics)

#ifdef TOOLS_ENABLED

#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_metrics.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/style_box_flat.h"
#include "scene/scene_string_names.h"

namespace TestEditorMetrics {

// Lines of one or two units draw edges and are not spacing.
static bool is_on_grid(float in_value) {
	const int value = Math::round(Math::abs(in_value) / EDSCALE);
	return value <= 2 || value % 4 == 0;
}

static Vector<String> off_grid_margins(const Ref<EditorTheme> &in_theme) {
	Vector<String> found;
	List<StringName> types;
	in_theme->get_stylebox_type_list(&types);
	for (const StringName &type : types) {
		List<StringName> names;
		in_theme->get_stylebox_list(type, &names);
		for (const StringName &name : names) {
			const Ref<StyleBox> box = in_theme->get_stylebox(name, type);
			for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
				// A negative margin means the box leaves it to its border.
				const float margin = box->get_content_margin(side);
				if (margin >= 0 && !is_on_grid(margin)) {
					found.push_back(vformat("%s/%s side %d: %f", type, name, int(side), margin));
				}
			}
		}
	}
	return found;
}

static bool is_spacing_constant(const String &in_name_arg) {
	for (const char *word : { "separation", "margin", "padding", "spacing" }) {
		if (in_name_arg.contains(word)) {
			return true;
		}
	}
	return false;
}

static Vector<String> off_grid_constants(const Ref<EditorTheme> &in_theme) {
	Vector<String> found;
	List<StringName> types;
	in_theme->get_constant_type_list(&types);
	for (const StringName &type : types) {
		List<StringName> names;
		in_theme->get_constant_list(type, &names);
		for (const StringName &name : names) {
			const int value = in_theme->get_constant(name, type);
			if (is_spacing_constant(name) && !is_on_grid(value)) {
				found.push_back(vformat("%s/%s: %d", type, name, value));
			}
		}
	}
	return found;
}

TEST_CASE("[Editor][EditorMetrics] Margins and separations sit on the 4-point grid") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *preset : { "Ember", "Graphite", "Orchid", "Tide" }) {
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", preset);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		CHECK_MESSAGE(off_grid_margins(theme).is_empty(), String("\n").join(off_grid_margins(theme)));
		CHECK_MESSAGE(off_grid_constants(theme).is_empty(), String("\n").join(off_grid_constants(theme)));
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

// A box and one drawn inside it.
struct Nest {
	const char *outer_name;
	const char *outer_type;
	const char *inner_name;
	const char *inner_type;
};

static const Nest NESTS[] = {
	{ "panel", "TabContainer", "selected", "Tree" },
	{ "panel", "PopupMenu", "hover", "PopupMenu" },
	{ "panel", "SwitcherPopup", "normal", "SwitcherRow" },
	{ "panel", "SwitcherSegments", "normal", "SwitcherSegment" },
};

TEST_CASE("[Editor][EditorMetrics] A box inside a rounded box shares its corner center") {
	EditorThemeManager::initialize();
	const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

	for (const Nest &nest : NESTS) {
		const Ref<StyleBoxFlat> outer = theme->get_stylebox(nest.outer_name, nest.outer_type);
		const Ref<StyleBoxFlat> inner = theme->get_stylebox(nest.inner_name, nest.inner_type);
		REQUIRE_MESSAGE(outer.is_valid(), nest.outer_type);
		REQUIRE_MESSAGE(inner.is_valid(), nest.inner_type);
		const int gap = outer->get_content_margin(SIDE_BOTTOM);
		const int corner = outer->get_corner_radius(CORNER_BOTTOM_LEFT);
		// A capsule's radius follows its height, so a capsule inside a capsule is concentric as it is.
		const int expected = corner == EDSCALE_RND(EditorMetrics::PILL_RADIUS) ? corner : corner - gap;
		CHECK_MESSAGE(inner->get_corner_radius(CORNER_BOTTOM_LEFT) == expected, vformat("%s in %s", nest.inner_type, nest.outer_type));
	}

	const int island = theme->get_constant("island_radius", EditorStringName(Editor));
	CHECK(island == EDSCALE_RND(EditorMetrics::ISLAND_RADIUS));

	EditorThemeManager::finalize();
}

} // namespace TestEditorMetrics

#endif // TOOLS_ENABLED
