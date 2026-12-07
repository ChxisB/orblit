/**************************************************************************/
/*  test_editor_docks.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_docks)

#ifdef TOOLS_ENABLED

#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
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

} // namespace TestEditorDocks

#endif // TOOLS_ENABLED
