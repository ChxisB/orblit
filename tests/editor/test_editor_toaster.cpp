/**************************************************************************/
/*  test_editor_toaster.cpp                                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_toaster)

#ifdef TOOLS_ENABLED

#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/resources/style_box_flat.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

class TestEditorToasterAccessor {
public:
	static Ref<StyleBoxFlat> background(const EditorToaster *in_toaster, EditorToaster::Severity in_severity) {
		const Ref<StyleBoxFlat> styles[] = { in_toaster->info_panel_style_background, in_toaster->warning_panel_style_background, in_toaster->error_panel_style_background };
		return styles[in_severity];
	}

	static Ref<StyleBoxFlat> progress(const EditorToaster *in_toaster, EditorToaster::Severity in_severity) {
		const Ref<StyleBoxFlat> styles[] = { in_toaster->info_panel_style_progress, in_toaster->warning_panel_style_progress, in_toaster->error_panel_style_progress };
		return styles[in_severity];
	}
};

namespace TestEditorToaster {

static const char *const palette_names[] = { "Ember", "Graphite", "Orchid", "Tide" };

static Color tone(const Ref<EditorTheme> &in_theme, const char *in_name_arg) {
	return in_theme->get_color(in_name_arg, EditorStringName(Editor));
}

TEST_CASE("[Stage][Editor][EditorToaster] A toast is a banner tinted by its severity with a hairline border") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();
		const Color base = tone(theme, "base_color");
		const Color severities[] = { tone(theme, "info_color"), tone(theme, "warning_color"), tone(theme, "error_color") };

		EditorToaster *toaster = heap_new(EditorToaster);
		toaster->set_theme(theme);
		Stage::get_singleton()->get_root()->add_child(toaster);

		for (int i = 0; i < 3; i++) {
			const EditorToaster::Severity severity = EditorToaster::Severity(i);
			const Ref<StyleBoxFlat> background = TestEditorToasterAccessor::background(toaster, severity);
			const Ref<StyleBoxFlat> progress = TestEditorToasterAccessor::progress(toaster, severity);
			REQUIRE_MESSAGE(background.is_valid(), name);
			REQUIRE_MESSAGE(progress.is_valid(), name);

			CHECK_MESSAGE(background->get_bg_color().is_equal_approx(base.lerp(severities[i], 0.16)), name);
			CHECK_MESSAGE(background->get_border_color().is_equal_approx(base.lerp(severities[i], 0.4)), name);
			CHECK_MESSAGE(progress->get_bg_color().is_equal_approx(base.lerp(severities[i], 0.26)), name);
			CHECK_MESSAGE(progress->get_border_color().is_equal_approx(background->get_border_color()), name);

			for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
				CHECK_MESSAGE(background->get_border_width(side) == 1, name);
			}
			CHECK_MESSAGE(background->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(10), name);
			CHECK_MESSAGE(progress->get_corner_radius(CORNER_BOTTOM_RIGHT) == EDSCALE_RND(10), name);
		}

		heap_delete(toaster);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorToaster] Every theme names an info color for the toast to tint with") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : { "Ember", "Breeze Dark", "Light", "Black (OLED)" }) {
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();
		CHECK_MESSAGE(tone(theme, "info_color").a > 0.0, name);
		CHECK_MESSAGE(tone(theme, "info_color") != Color(), name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

} // namespace TestEditorToaster

#endif // TOOLS_ENABLED
