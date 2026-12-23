/**************************************************************************/
/*  test_editor_controls.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_controls)

#ifdef TOOLS_ENABLED

#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_palette.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/style_box_flat.h"
#include "scene/resources/texture.h"
#include "scene/scene_string_names.h"

namespace TestEditorControls {

static const char *const palette_names[] = { "Ember", "Graphite", "Orchid", "Tide" };

static Ref<StyleBoxFlat> box(const Ref<EditorTheme> &in_theme, const StringName &in_state_arg, const StringName &in_type_arg) {
	const Ref<StyleBoxFlat> result = in_theme->get_stylebox(in_state_arg, in_type_arg);
	REQUIRE(result.is_valid());
	return result;
}

TEST_CASE("[Editor][EditorControls] A button is a rounded tile that takes the accent tint when pressed") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		for (const char *suffix : { "", "_mirrored" }) {
			const Ref<StyleBoxFlat> normal = box(theme, vformat("normal%s", suffix), "Button");
			const Ref<StyleBoxFlat> hover = box(theme, vformat("hover%s", suffix), "Button");
			const Ref<StyleBoxFlat> pressed = box(theme, vformat("pressed%s", suffix), "Button");

			CHECK_MESSAGE(normal->get_bg_color() == palette->panel, name);
			CHECK_MESSAGE(normal->get_border_color() == palette->control_edge_lit, name);
			CHECK_MESSAGE(hover->get_bg_color() == palette->raised, name);
			CHECK_MESSAGE(pressed->get_bg_color() == palette->accent_tint_fill, name);
			CHECK_MESSAGE(pressed->get_border_color() == palette->accent_tint_edge, name);
			CHECK_MESSAGE(box(theme, vformat("hover_pressed%s", suffix), "Button")->get_bg_color() == palette->accent_tint_fill, name);
			CHECK_MESSAGE(normal->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(10), name);
			CHECK_MESSAGE(pressed->get_corner_radius(CORNER_BOTTOM_RIGHT) == EDSCALE_RND(10), name);
		}

		// An icon is #e0e0e0, so the selected tool lands on the palette's accent text.
		const Color icon_base(0.878, 0.878, 0.878);
		for (const char *state : { "icon_pressed_color", "icon_hover_pressed_color" }) {
			const Color drawn = (icon_base * theme->get_color(state, "Button")).clamp();
			const Color expected = palette->accent_text;
			CHECK_MESSAGE(Math::abs(drawn.r - expected.r) < 0.02, name);
			CHECK_MESSAGE(Math::abs(drawn.g - expected.g) < 0.02, name);
			CHECK_MESSAGE(Math::abs(drawn.b - expected.b) < 0.02, name);
		}

		CHECK_MESSAGE(box(theme, "disabled", "Button")->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(10), name);
		CHECK_MESSAGE(box(theme, "focus", "Button")->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(10), name);
		CHECK_MESSAGE(box(theme, "normal", "DialogOkButton")->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(10), name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorControls] A field is dark with a hairline and rings in the accent on focus") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> normal = box(theme, "normal", "LineEdit");
		const Ref<StyleBoxFlat> focus = box(theme, "focus", "LineEdit");
		CHECK_MESSAGE(normal->get_bg_color() == palette->field, name);
		CHECK_MESSAGE(normal->get_border_color() == palette->line, name);
		CHECK_MESSAGE(normal->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(10), name);
		CHECK_MESSAGE(focus->get_border_color() == palette->accent, name);
		CHECK_MESSAGE(focus->get_shadow_size() == EDSCALE_RND(3), name);
		CHECK_MESSAGE(box(theme, "read_only", "LineEdit")->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(10), name);

		// A text area is a taller field. A code editor keeps the stock surface.
		const Ref<StyleBoxFlat> area = box(theme, "normal", "TextEdit");
		CHECK_MESSAGE(area->get_bg_color() == palette->field, name);
		CHECK_MESSAGE(area->get_border_color() == palette->line, name);
		CHECK_MESSAGE(area->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(10), name);
		CHECK_MESSAGE(box(theme, "focus", "TextEdit")->get_border_color() == palette->accent, name);
		CHECK_MESSAGE(box(theme, "normal", "CodeEdit")->get_bg_color() != palette->field, name);
		CHECK_MESSAGE(box(theme, "normal", "CodeEdit")->get_corner_radius(CORNER_TOP_LEFT) != EDSCALE_RND(10), name);

		// A drop-down is a field with an arrow.
		const Ref<StyleBoxFlat> option = box(theme, "normal", "OptionButton");
		CHECK_MESSAGE(option->get_bg_color() == palette->field, name);
		CHECK_MESSAGE(option->get_border_color() == palette->line, name);
		CHECK_MESSAGE(option->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(10), name);
		CHECK_MESSAGE(box(theme, "hover", "OptionButton")->get_border_color() == palette->control_edge_lit, name);
		CHECK_MESSAGE(box(theme, "pressed", "OptionButton")->get_border_color() == palette->accent, name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorControls] A switch is 34 by 20 and a check box is 16 square") {
	EditorThemeManager::initialize();
	const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

	for (const char *icon : { "GuiToggleOn", "GuiToggleOff", "GuiToggleOnMirrored", "GuiToggleOffDisabled" }) {
		const Ref<Texture2D> texture = theme->get_icon(icon, EditorStringName(EditorIcons));
		REQUIRE_MESSAGE(texture.is_valid(), icon);
		CHECK_MESSAGE(texture->get_width() * 20 == texture->get_height() * 34, icon);
	}
	for (const char *icon : { "GuiChecked", "GuiUnchecked", "GuiIndeterminate" }) {
		const Ref<Texture2D> texture = theme->get_icon(icon, EditorStringName(EditorIcons));
		REQUIRE_MESSAGE(texture.is_valid(), icon);
		CHECK_MESSAGE(texture->get_width() == texture->get_height(), icon);
	}

	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorControls] A dialog is a panel card with a filled primary button and a ghost Cancel") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> body = box(theme, SCENE_NAME(panel), "AcceptDialog");
		CHECK_MESSAGE(body->get_bg_color() == palette->panel, name);
		CHECK_MESSAGE(body->get_content_margin(SIDE_LEFT) == EDSCALE_RND(20), name);
		CHECK_MESSAGE(box(theme, "embedded_border", "Window")->get_bg_color() == palette->panel, name);
		CHECK_MESSAGE(box(theme, "embedded_border", "Window")->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(20), name);
		CHECK_MESSAGE(theme->get_constant("buttons_min_height", "AcceptDialog") == EDSCALE_RND(32), name);

		// The board's footer is the midpoint of the window and panel colors, with a rule on top.
		const Ref<StyleBoxFlat> footer = box(theme, "footer", "AcceptDialog");
		CHECK_MESSAGE(footer->get_bg_color().is_equal_approx(palette->window.lerp(palette->panel, 0.5)), name);
		CHECK_MESSAGE(footer->get_border_color() == palette->line, name);
		CHECK_MESSAGE(footer->get_border_width(SIDE_TOP) == 1, name);
		CHECK_MESSAGE(footer->get_border_width(SIDE_BOTTOM) == 0, name);
		CHECK_MESSAGE(footer->get_content_margin(SIDE_LEFT) == EDSCALE_RND(20), name);
		CHECK_MESSAGE(footer->get_content_margin(SIDE_TOP) == EDSCALE_RND(12), name);
		CHECK_MESSAGE(footer->get_content_margin(SIDE_BOTTOM) == EDSCALE_RND(12), name);

		CHECK_MESSAGE(box(theme, "normal", "DialogOkButton")->get_bg_color() == palette->accent, name);
		const Ref<StyleBoxFlat> cancel = box(theme, "normal", "DialogCancelButton");
		CHECK_MESSAGE(cancel->get_bg_color().a == 0, name);
		CHECK_MESSAGE(cancel->get_border_width(SIDE_LEFT) == 0, name);
		CHECK_MESSAGE(box(theme, "hover", "DialogCancelButton")->get_bg_color() == palette->raised, name);
		CHECK_MESSAGE(theme->get_color("font_color", "DialogCancelButton") == palette->text_soft, name);

		const Ref<StyleBoxFlat> close = box(theme, "normal", "DialogCloseButton");
		CHECK_MESSAGE(close->get_bg_color().a == 0, name);
		CHECK_MESSAGE(close->get_border_color() == palette->control_edge_lit, name);
		for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
			CHECK_MESSAGE(close->get_border_width(side) == 1, name);
		}
		CHECK_MESSAGE(box(theme, "hover", "DialogCloseButton")->get_bg_color() == palette->raised, name);
		CHECK_MESSAGE(theme->get_color("font_color", "DialogCloseButton") == palette->text, name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorControls] A menu and a tooltip are rounded raised cards with a button edge") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> menu = box(theme, SCENE_NAME(panel), "PopupMenu");
		CHECK_MESSAGE(menu->get_bg_color() == palette->raised, name);
		CHECK_MESSAGE(menu->get_border_color() == palette->control_edge_lit, name);
		CHECK_MESSAGE(menu->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(16), name);
		CHECK_MESSAGE(menu->get_content_margin(SIDE_TOP) == EDSCALE_RND(8), name);
		CHECK_MESSAGE(box(theme, "hover", "PopupMenu")->get_bg_color() == palette->accent_tint_fill, name);

		const Ref<StyleBoxFlat> tooltip = box(theme, SCENE_NAME(panel), "TooltipPanel");
		CHECK_MESSAGE(tooltip->get_bg_color() == palette->raised, name);
		CHECK_MESSAGE(tooltip->get_border_color() == palette->control_edge_lit, name);
		CHECK_MESSAGE(tooltip->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(8), name);
		CHECK_MESSAGE(tooltip->get_content_margin(SIDE_LEFT) == EDSCALE_RND(12), name);
		CHECK_MESSAGE(tooltip->get_content_margin(SIDE_TOP) == EDSCALE_RND(8), name);
		// The arrow draws in the shadow margin, so the margin must exist.
		CHECK_MESSAGE(tooltip->get_shadow_size() > 0, name);

		const Ref<Texture2D> tick = theme->get_icon(CACHED_NAME("GuiMenuChecked"), EditorStringName(EditorIcons));
		REQUIRE_MESSAGE(tick.is_valid(), name);
		CHECK_MESSAGE(theme->get_icon("checked", "PopupMenu") == tick, name);
		CHECK_MESSAGE(theme->get_icon("unchecked", "PopupMenu")->get_width() == 0, name);
		CHECK_MESSAGE(theme->get_icon("radio_unchecked", "PopupMenu")->get_width() > 0, name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorControls] A vector number is a sunk field and the axis letters share one colour set") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		const EditorPalette *palette = EditorPalette::find(name);
		REQUIRE(palette != nullptr);
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		const Ref<StyleBoxFlat> field = box(theme, "flat_bg", "EditorSpinSlider");
		CHECK_MESSAGE(field->get_bg_color() == palette->field, name);
		CHECK_MESSAGE(field->get_border_color() == palette->line, name);
		CHECK_MESSAGE(field->get_corner_radius(CORNER_TOP_LEFT) == EDSCALE_RND(10), name);
		CHECK_MESSAGE(Object::cast_to<StyleBoxEmpty>(theme->get_stylebox("label_bg", "EditorSpinSlider").ptr()) != nullptr, name);

		CHECK_MESSAGE(theme->get_color("property_color_x", EditorStringName(Editor)) == Color::html("#FF8FA3"), name);
		CHECK_MESSAGE(theme->get_color("property_color_y", EditorStringName(Editor)) == Color::html("#4CC38A"), name);
		CHECK_MESSAGE(theme->get_color("property_color_z", EditorStringName(Editor)) == Color::html("#8DB8FF"), name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorControls] Every palette shares the board's four status colors") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		CHECK_MESSAGE(theme->get_color("success_color", EditorStringName(Editor)) == Color::html("#4CC38A"), name);
		CHECK_MESSAGE(theme->get_color("warning_color", EditorStringName(Editor)) == Color::html("#FFC81E"), name);
		CHECK_MESSAGE(theme->get_color("error_color", EditorStringName(Editor)) == Color::html("#FF8FA3"), name);
		CHECK_MESSAGE(theme->get_color("note_color", "EditorHelp") == Color::html("#8DB8FF"), name);
		CHECK_MESSAGE(theme->get_color("error_color_dark_background", EditorStringName(Editor)) == Color::html("#FF8FA3"), name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

TEST_CASE("[Editor][EditorControls] Scroll bars draw nothing and take no room") {
	EditorThemeManager::initialize();
	const Variant old_preset = GET_EDITOR_SETTING("interface/theme/color_preset");

	for (const char *name : palette_names) {
		EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", name);
		const Ref<EditorTheme> theme = EditorThemeManager::generate_theme();

		for (const StringName &type : { CACHED_NAME("HScrollBar"), CACHED_NAME("VScrollBar") }) {
			for (const StringName &state : { CACHED_NAME("scroll"), CACHED_NAME("grabber"), CACHED_NAME("grabber_highlight"), CACHED_NAME("grabber_pressed") }) {
				const Ref<StyleBox> style = theme->get_stylebox(state, type);
				CHECK_MESSAGE(style->get_class() == "StyleBoxEmpty", name);
				CHECK_MESSAGE(style->get_minimum_size() == Size2(), name);
			}
			CHECK_MESSAGE(theme->get_icon("increment", type)->get_size() == Size2(), name);
		}
		CHECK_MESSAGE(theme->get_constant("padding_left", "VScrollBar") == 0, name);
		CHECK_MESSAGE(theme->get_constant("padding_right", "VScrollBar") == 0, name);
		CHECK_MESSAGE(theme->get_constant("padding_top", "HScrollBar") == 0, name);
		CHECK_MESSAGE(theme->get_constant("padding_bottom", "HScrollBar") == 0, name);
	}

	EditorSettings::get_singleton()->set_manually("interface/theme/color_preset", old_preset);
	EditorThemeManager::finalize();
}

} // namespace TestEditorControls

#endif // TOOLS_ENABLED
