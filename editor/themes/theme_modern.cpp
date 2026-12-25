/**************************************************************************/
/*  theme_modern.cpp                                                      */

#include "theme_modern.h"

#include "core/math/math_defs.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_metrics.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/themes/style_box_depth.h"
#include "scene/resources/dpi_texture.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/style_box_flat.h"
#include "scene/resources/style_box_line.h"
#include "scene/ui/graph_edit.h"

// Helper.
static Color _get_base_color(EditorThemeManager::ThemeConfiguration &in_config, float in_dimness_ofs = 0.0, float in_saturation_mult = 1.0) {
	Color color = in_config.base_color;
	const float final_contrast = (in_dimness_ofs < 0) ? CLAMP(in_config.contrast, -0.1, 0.5) : in_config.contrast;
	color.set_v(CLAMP(Math::lerp(color.get_v(), 0, final_contrast * in_dimness_ofs), 0, 1));
	color.set_s(color.get_s() * in_saturation_mult);
	return color;
}

// Every palette shares one set of status colors. Each reads on all four window colors.
static void _apply_status_colors(const Ref<EditorTheme> &in_theme, EditorThemeManager::ThemeConfiguration &in_config) {
	in_config.info_color = Color::hex(0x8DB8FFff);
	in_config.success_color = Color::hex(0x4CC38Aff);
	in_config.warning_color = Color::hex(0xFFC81Eff);
	in_config.error_color = Color::hex(0xFF8FA3ff);

	in_theme->set_color("info_color", EditorStringName(Editor), in_config.info_color);
	in_theme->set_color("success_color", EditorStringName(Editor), in_config.success_color);
	in_theme->set_color("warning_color", EditorStringName(Editor), in_config.warning_color);
	in_theme->set_color("error_color", EditorStringName(Editor), in_config.error_color);
	in_theme->set_color("success_color_dark_background", EditorStringName(Editor), in_config.success_color);
	in_theme->set_color("warning_color_dark_background", EditorStringName(Editor), in_config.warning_color);
	in_theme->set_color("error_color_dark_background", EditorStringName(Editor), in_config.error_color);
}

// The palette fixes the tones that the base colour and contrast would otherwise mix. It runs after those are
// derived, so it also pushes again the ones already stored in the theme.
static void _apply_palette(const Ref<EditorTheme> &in_theme, EditorThemeManager::ThemeConfiguration &in_config) {
	const EditorPalette &palette = *in_config.palette;

	in_config.dark_color_1 = palette.field;
	in_config.dark_color_3 = palette.window;
	in_config.contrast_color_1 = palette.raised;
	in_config.contrast_color_2 = palette.lifted;

	in_config.surface_popup_color = palette.panel;
	in_config.surface_lowest_color = palette.window;
	in_config.surface_lower_color = palette.field;
	in_config.surface_low_color = palette.field.lerp(palette.panel, 0.5);
	in_config.surface_base_color = palette.panel;
	in_config.surface_high_color = palette.raised;
	in_config.surface_higher_color = palette.lifted;
	in_config.surface_highest_color = palette.lifted_lit;

	in_config.button_normal_color = palette.raised;
	in_config.button_hover_color = palette.lifted;
	// A pressed toggle or a selected row reads as the accent tint, as in the design board.
	in_config.button_pressed_color = palette.accent_tint_fill;
	in_config.button_disabled_color = palette.field;
	in_config.button_border_normal_color = palette.control_edge_lit;
	in_config.button_border_hover_color = palette.control_edge;
	in_config.button_border_pressed_color = palette.accent_tint_edge;

	in_config.flat_button_hover_color = palette.raised;
	in_config.flat_button_pressed_color = palette.accent_tint_fill.lerp(palette.accent_tint_edge, 0.35);
	in_config.flat_button_hover_pressed_color = palette.accent_tint_fill.lerp(palette.accent_tint_edge, 0.6);

	in_config.separator_color = palette.line;

	in_config.font_color = palette.text_soft;
	in_config.font_secondary_color = palette.text_dim;
	in_config.font_focus_color = palette.text;
	in_config.font_hover_color = palette.text;
	in_config.font_pressed_color = palette.text;
	in_config.font_hover_pressed_color = palette.text;
	in_config.font_disabled_color = palette.text_dim * Color(1, 1, 1, 0.55);
	in_config.font_readonly_color = palette.text_soft;
	in_config.font_placeholder_color = palette.text_dim * Color(1, 1, 1, 0.8);

	in_theme->set_color("dark_color_1", EditorStringName(Editor), in_config.dark_color_1);
	in_theme->set_color("dark_color_3", EditorStringName(Editor), in_config.dark_color_3);
	in_theme->set_color("contrast_color_1", EditorStringName(Editor), in_config.contrast_color_1);
	in_theme->set_color("contrast_color_2", EditorStringName(Editor), in_config.contrast_color_2);
	in_theme->set_color("separator_color", EditorStringName(Editor), in_config.separator_color);

	in_theme->set_color(SCENE_NAME(font_color), EditorStringName(Editor), in_config.font_color);
	in_theme->set_color("font_focus_color", EditorStringName(Editor), in_config.font_focus_color);
	in_theme->set_color("font_hover_color", EditorStringName(Editor), in_config.font_hover_color);
	in_theme->set_color("font_pressed_color", EditorStringName(Editor), in_config.font_pressed_color);
	in_theme->set_color("font_hover_pressed_color", EditorStringName(Editor), in_config.font_hover_pressed_color);
	in_theme->set_color("font_disabled_color", EditorStringName(Editor), in_config.font_disabled_color);
	in_theme->set_color("font_readonly_color", EditorStringName(Editor), in_config.font_readonly_color);
	in_theme->set_color("font_placeholder_color", EditorStringName(Editor), in_config.font_placeholder_color);

	// Icons are drawn in #e0e0e0, so the scale brings the product back to the accent text.
	in_config.icon_pressed_color = palette.accent_text * 1.15;
	in_config.icon_pressed_color.a = 1.0;
	in_theme->set_color("icon_pressed_color", EditorStringName(Editor), in_config.icon_pressed_color);

	_apply_status_colors(in_theme, in_config);
}

static Ref<StyleBoxFlat> _box(const Color &in_fill, const Color &in_edge, int in_radius, int in_pad_h) {
	Ref<StyleBoxFlat> box;
	box.instantiate();
	box->set_bg_color(in_fill);
	box->set_border_color(in_edge);
	box->set_border_width_all(in_edge.a > 0 ? 1 : 0);
	box->set_corner_radius_all(in_radius);
	box->set_content_margin_individual(EDSCALE_RND(in_pad_h), EDSCALE_RND(4), EDSCALE_RND(in_pad_h), EDSCALE_RND(4));
	return box;
}

// A corner radius past half the height gives a capsule, whatever the control's height.
static int _capsule_radius() {
	return EDSCALE_RND(EditorMetrics::PILL_RADIUS);
}

// How far a floating surface stands above what is under it, in unscaled pixels.
struct Lift {
	int blur = 0;
	int drop = 0;
	float shade = 0;
};

static constexpr Lift LIFT_CARD = { 12, 3, 0.16f };
static constexpr Lift LIFT_PILL = { 6, 2, 0.14f };
// A tooltip's arrow draws in its shadow margin, so the shadow is only as deep as the arrow is tall.
static constexpr Lift LIFT_TIP = { 6, 0, 0.2f };

// A floating surface has three layers of depth: a lit edge, a tight shadow where it meets what is under it
// and a soft one further out. Both stay faint, because cards also float over a bright sky.
static Ref<StyleBoxDepth> _floating_box(const Color &in_fill, const Color &in_edge, int in_radius, const Lift &in_lift) {
	Ref<StyleBoxDepth> box;
	box.instantiate();
	box->set_bg_color(in_fill);
	box->set_border_color(in_edge);
	box->set_border_width_all(1);
	box->set_corner_radius_all(in_radius);
	box->set_contact_shadow(Color(0, 0, 0, 0.16), EDSCALE_RND(2), Vector2(0, EDSCALE_RND(1)));
	box->set_shadow_color(Color(0, 0, 0, in_lift.shade));
	box->set_shadow_size(EDSCALE_RND(in_lift.blur));
	box->set_shadow_offset(Vector2(0, EDSCALE_RND(in_lift.drop)));
	return box;
}

static void _set_button_states(const Ref<EditorTheme> &in_theme, const StringName &in_type_arg, const Ref<StyleBoxFlat> &in_normal, const Ref<StyleBoxFlat> &in_hover, const Ref<StyleBoxFlat> &in_pressed) {
	in_theme->set_stylebox("normal", in_type_arg, in_normal);
	in_theme->set_stylebox("hover", in_type_arg, in_hover);
	in_theme->set_stylebox("pressed", in_type_arg, in_pressed);
	in_theme->set_stylebox("hover_pressed", in_type_arg, in_pressed);
	in_theme->set_stylebox("focus", in_type_arg, in_hover);
}

static void _set_color_set(const Ref<EditorTheme> &in_theme, const StringName &in_type_arg, const Vector<StringName> &in_names, const Color &in_color) {
	for (const StringName &name : in_names) {
		in_theme->set_color(name, in_type_arg, in_color);
	}
}

// One half of the Play pill. Its inner corners are square, and it has no inner edge.
static Ref<StyleBoxFlat> _play_half(const Color &in_fill, const Color &in_edge, bool in_left_arg, int in_pad_h) {
	const int radius = EDSCALE_RND(EditorMetrics::HEADER_RADIUS);
	Ref<StyleBoxFlat> box = _box(in_fill, in_edge, radius, in_pad_h);
	if (in_left_arg) {
		box->set_corner_radius_individual(radius, 0, 0, radius);
		box->set_border_width(SIDE_RIGHT, 0);
	} else {
		box->set_corner_radius_individual(0, radius, radius, 0);
		box->set_border_width(SIDE_LEFT, 0);
	}
	return box;
}

static void _shape_play_half(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette, const StringName &in_type_arg, bool in_left_arg, bool in_playing) {
	const Color clear(0, 0, 0, 0);
	const int pad_h = in_left_arg ? 16 : 8;
	const Ref<StyleBoxFlat> play = _play_half(in_palette.accent, clear, in_left_arg, pad_h);
	const Ref<StyleBoxFlat> play_hover = _play_half(in_palette.accent.lightened(0.12), clear, in_left_arg, pad_h);
	const Ref<StyleBoxFlat> tint = _play_half(in_palette.accent_tint_fill, in_palette.accent_tint_edge, in_left_arg, pad_h);

	in_theme->set_type_variation(in_type_arg, "FlatMenuButton");
	// While a game runs, the whole pill takes the accent tint.
	_set_button_states(in_theme, in_type_arg, in_playing ? tint : play, in_playing ? tint : play_hover, tint);
	in_theme->set_stylebox("disabled", in_type_arg, in_playing ? tint : play);
	_set_color_set(in_theme, in_type_arg, { CACHED_NAME("font_color"), CACHED_NAME("font_hover_color"), CACHED_NAME("icon_normal_color"), CACHED_NAME("icon_hover_color") }, in_playing ? in_palette.accent : in_palette.window);
	_set_color_set(in_theme, in_type_arg, { CACHED_NAME("font_pressed_color"), CACHED_NAME("font_hover_pressed_color"), CACHED_NAME("icon_pressed_color"), CACHED_NAME("icon_hover_pressed_color") }, in_palette.accent);
}

// Play is a button and a menu side by side. The button is the left half and the menu the right.
static void _shape_play_split(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	_shape_play_half(in_theme, in_palette, "RunBarPlayButton", true, false);
	_shape_play_half(in_theme, in_palette, "RunBarPlayMenu", false, false);
	_shape_play_half(in_theme, in_palette, "RunBarPlayMenuActive", false, true);
}

// Scroll bars draw nothing and take no room. The wheel and the trackpad still scroll.
static void _hide_scrollbars(const Ref<EditorTheme> &in_theme) {
	const Ref<Texture2D> no_icon = heap_new(ImageTexture);
	for (const StringName &type : { CACHED_NAME("HScrollBar"), CACHED_NAME("VScrollBar") }) {
		for (const StringName &state : { CACHED_NAME("scroll"), CACHED_NAME("scroll_focus"), CACHED_NAME("grabber"), CACHED_NAME("grabber_highlight"), CACHED_NAME("grabber_pressed") }) {
			in_theme->set_stylebox(state, type, heap_new(StyleBoxEmpty));
		}
		for (const StringName &icon : { CACHED_NAME("increment"), CACHED_NAME("increment_highlight"), CACHED_NAME("increment_pressed"), CACHED_NAME("decrement"), CACHED_NAME("decrement_highlight"), CACHED_NAME("decrement_pressed") }) {
			in_theme->set_icon(icon, type, no_icon);
		}
	}
	for (const StringName &side : { CACHED_NAME("padding_top"), CACHED_NAME("padding_bottom") }) {
		in_theme->set_constant(side, "HScrollBar", 0);
	}
	for (const StringName &side : { CACHED_NAME("padding_left"), CACHED_NAME("padding_right") }) {
		in_theme->set_constant(side, "VScrollBar", 0);
	}
}

// The header holds a field-like switcher, a search button and a filled Play button.
static void _shape_header(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const int radius = EDSCALE_RND(EditorMetrics::HEADER_RADIUS);

	// The switcher is a button on the header colour. Search is a field, so it takes the field colour.
	const Ref<StyleBoxFlat> switcher = _box(in_palette.panel, in_palette.control_edge_lit, radius, 16);
	const Ref<StyleBoxFlat> search = _box(in_palette.field, in_palette.control_edge_lit, radius, 16);
	const Ref<StyleBoxFlat> field_hover = _box(in_palette.raised, in_palette.control_edge_lit, radius, 16);
	// The field takes an accent edge while its list is open.
	const Ref<StyleBoxFlat> field_open = _box(in_palette.panel, in_palette.accent, radius, 16);
	in_theme->set_type_variation("HeaderSwitcher", "Button");
	_set_button_states(in_theme, "HeaderSwitcher", switcher, field_hover, field_open);

	in_theme->set_type_variation("HeaderSearchButton", "Button");
	_set_button_states(in_theme, "HeaderSearchButton", search, field_hover, field_hover);
	in_theme->set_color(SCENE_NAME(font_color), "HeaderSearchButton", in_palette.text_soft);

	_shape_play_split(in_theme, in_palette);
}

// A menu in the header is a button with the same corners as a field. The palette lights it while it is open.
static void _shape_menu_bar(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Color clear(0, 0, 0, 0);
	const int radius = EDSCALE_RND(EditorMetrics::HEADER_RADIUS);
	const int font_size = EDSCALE_RND(13);

	const Ref<StyleBoxFlat> normal = _box(clear, clear, radius, 8);
	const Ref<StyleBoxFlat> hover = _box(in_palette.raised, clear, radius, 8);
	const Ref<StyleBoxFlat> open = _box(in_palette.accent_tint_fill, clear, radius, 8);
	for (const Ref<StyleBoxFlat> &box : { normal, hover, open }) {
		box->set_content_margin(SIDE_TOP, EDSCALE_RND(8));
		box->set_content_margin(SIDE_BOTTOM, EDSCALE_RND(8));
	}
	_set_button_states(in_theme, "MainMenuBar", normal, hover, open);

	in_theme->set_font_size(SCENE_NAME(font_size), "MainMenuBar", font_size);
	in_theme->set_constant("h_separation", "MainMenuBar", EDSCALE_RND(4));
	for (const StringName &color : { CACHED_NAME("font_color"), CACHED_NAME("font_hover_color"), CACHED_NAME("font_pressed_color"), CACHED_NAME("font_hover_pressed_color"), CACHED_NAME("font_focus_color") }) {
		in_theme->set_color(color, "MainMenuBar", in_palette.text);
	}
}

static void _set_label_look(const Ref<EditorTheme> &in_theme, const StringName &in_type_arg, const Color &in_color, const StringName &in_font, int in_size_arg) {
	in_theme->set_type_variation(in_type_arg, "Label");
	in_theme->set_color(SCENE_NAME(font_color), in_type_arg, in_color);
	in_theme->set_font(SCENE_NAME(font), in_type_arg, in_theme->get_font(in_font, EditorStringName(EditorFonts)));
	in_theme->set_font_size(SCENE_NAME(font_size), in_type_arg, EDSCALE_RND(in_size_arg));
}

static void _set_label_space(const Ref<EditorTheme> &in_theme, const StringName &in_type_arg, int in_top, int in_bottom) {
	Ref<StyleBoxFlat> space = _box(Color(0, 0, 0, 0), Color(0, 0, 0, 0), 0, 0);
	space->set_content_margin_individual(0, EDSCALE_RND(in_top), 0, EDSCALE_RND(in_bottom));
	in_theme->set_stylebox(CoreStringName(normal), in_type_arg, space);
}

// The picture on the launcher is dark in every palette, so the words over it stay light.
static const Color LAUNCHER_ART_TEXT = Color(0.98f, 0.96f, 0.94f);

// The text of the launcher pages.
static void _shape_launcher_text(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	_set_label_look(in_theme, "LauncherPageHeading", in_palette.text, "bold", 26);
	_set_label_look(in_theme, "LauncherArtHeading", LAUNCHER_ART_TEXT, "bold", 38);
	// The headline wraps in a narrow window, and the default leading would pull its lines apart.
	in_theme->set_constant("line_spacing", "LauncherArtHeading", -EDSCALE_RND(8));
	_set_label_look(in_theme, "LauncherArtLead", Color(LAUNCHER_ART_TEXT, 0.78f), "main", 15);
	_set_label_look(in_theme, "LauncherArtCredit", Color(LAUNCHER_ART_TEXT, 0.45f), "main", 11);
	_set_label_look(in_theme, "LauncherCardTitle", in_palette.text, "bold", 15);
	_set_label_look(in_theme, "LauncherCardLine", in_palette.text_soft, "main", 13);
	for (const StringName &label : { CACHED_NAME("LauncherPageHeading"), CACHED_NAME("LauncherArtHeading"), CACHED_NAME("LauncherArtLead"), CACHED_NAME("LauncherArtCredit"), CACHED_NAME("LauncherCardTitle"), CACHED_NAME("LauncherCardLine") }) {
		_set_label_space(in_theme, label, 0, 0);
	}
}

// The switcher list is a floating card of rows. A row is lit while it holds the open screen.
static void _shape_switcher(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Color clear(0, 0, 0, 0);
	const Ref<StyleBoxDepth> card = _floating_box(in_palette.raised, in_palette.control_edge_lit, EDSCALE_RND(EditorMetrics::POPUP_RADIUS), LIFT_CARD);
	card->set_content_margin_all(EDSCALE_RND(EditorMetrics::POPUP_PAD));
	in_theme->set_type_variation("SwitcherPopup", "PopupPanel");
	in_theme->set_stylebox(SCENE_NAME(panel), "SwitcherPopup", card);

	const int row_radius = EDSCALE_RND(EditorMetrics::ITEM_RADIUS);
	const Ref<StyleBoxFlat> row_hover = _box(in_palette.lifted, clear, row_radius, 12);
	in_theme->set_type_variation("SwitcherRow", "Button");
	_set_button_states(in_theme, "SwitcherRow", _box(clear, clear, row_radius, 12), row_hover, _box(in_palette.accent_tint_fill, clear, row_radius, 12));
	in_theme->set_color(SCENE_NAME(font_color), "SwitcherRow", in_palette.text_soft);

	const int segment_radius = _capsule_radius();
	const Ref<StyleBoxFlat> group = _box(in_palette.field, in_palette.line, segment_radius, 0);
	group->set_content_margin_all(EDSCALE_RND(4));
	in_theme->set_type_variation("SwitcherSegments", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "SwitcherSegments", group);

	in_theme->set_type_variation("SwitcherSegment", "Button");
	_set_button_states(in_theme, "SwitcherSegment", _box(clear, clear, segment_radius, 8), _box(in_palette.raised, clear, segment_radius, 8), _box(in_palette.lifted, clear, segment_radius, 8));
	for (const StringName &color : { CACHED_NAME("font_color"), CACHED_NAME("icon_normal_color") }) {
		in_theme->set_color(color, "SwitcherSegment", in_palette.text_soft);
	}
	for (const StringName &color : { CACHED_NAME("font_hover_color"), CACHED_NAME("icon_hover_color") }) {
		in_theme->set_color(color, "SwitcherSegment", in_palette.text);
	}
	for (const StringName &color : { CACHED_NAME("font_pressed_color"), CACHED_NAME("font_hover_pressed_color"), CACHED_NAME("icon_pressed_color"), CACHED_NAME("icon_hover_pressed_color") }) {
		in_theme->set_color(color, "SwitcherSegment", in_palette.accent);
	}

	_set_label_look(in_theme, "SwitcherPlace", in_palette.text, "bold", 13);
	_set_label_look(in_theme, "SwitcherMode", in_palette.text_dim, "main", 13);
	_set_label_look(in_theme, "SwitcherTitle", in_palette.text, "bold", 13);
	_set_label_look(in_theme, "SwitcherNote", in_palette.text_soft, "main", 12);
	_set_label_look(in_theme, "SwitcherKey", in_palette.text_dim, "source", 11);
	// A label's own margin would push the title and the note apart.
	for (const StringName &label : { CACHED_NAME("SwitcherPlace"), CACHED_NAME("SwitcherMode"), CACHED_NAME("SwitcherTitle"), CACHED_NAME("SwitcherNote"), CACHED_NAME("SwitcherKey") }) {
		in_theme->set_stylebox(CoreStringName(normal), label, in_theme->get_stylebox(CoreStringName(normal), "LabelNoMargin"));
	}
}

// The header is three cards that float over the view: the scene on the left, Play in the middle and the
// editors on the right.
static void _shape_header_cards(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Ref<StyleBoxDepth> card = _floating_box(in_palette.panel, in_palette.line, EDSCALE_RND(EditorMetrics::ISLAND_RADIUS), LIFT_CARD);
	card->set_content_margin_all(EDSCALE_RND(EditorMetrics::ISLAND_PAD));
	in_theme->set_type_variation("HeaderCard", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "HeaderCard", card);

	// The panel buttons stay quiet beside Play. They only take a fill under the pointer.
	const Ref<StyleBoxFlat> quiet = _box(Color(0, 0, 0, 0), Color(0, 0, 0, 0), EDSCALE_RND(EditorMetrics::HEADER_RADIUS), 0);
	const Ref<StyleBoxFlat> quiet_hover = _box(in_palette.raised, Color(0, 0, 0, 0), EDSCALE_RND(EditorMetrics::HEADER_RADIUS), 0);
	in_theme->set_type_variation("HeaderPanelButton", "Button");
	_set_button_states(in_theme, "HeaderPanelButton", quiet, quiet_hover, quiet_hover);
	_set_color_set(in_theme, "HeaderPanelButton", { "icon_normal_color", "icon_focus_color" }, in_palette.text_soft);
	_set_color_set(in_theme, "HeaderPanelButton", { "icon_hover_color" }, in_palette.text);
	// A button holds its panel open, so it takes the accent while it is down.
	_set_color_set(in_theme, "HeaderPanelButton", { "icon_pressed_color", "icon_hover_pressed_color" }, in_palette.accent);
}

// The name in the corner is a button in plain clothes, so a press opens the about box.
static void _set_wordmark(const Ref<EditorTheme> &in_theme, const StringName &in_type_arg, const Color &in_color) {
	const Color clear(0, 0, 0, 0);
	const int radius = _capsule_radius();
	in_theme->set_type_variation(in_type_arg, "Button");
	// No side padding, so the name lines up with the words beneath it. The inherited disabled box would otherwise set the padding.
	in_theme->set_constant("align_to_largest_stylebox", in_type_arg, 0);
	_set_button_states(in_theme, in_type_arg, _box(clear, clear, radius, 0), _box(clear, clear, radius, 0), _box(clear, clear, radius, 0));
	// The wordmark picture is white and orange. The tint matches its white letters to the page's text colour.
	_set_color_set(in_theme, in_type_arg, { "icon_normal_color", "icon_hover_color", "icon_pressed_color", "icon_hover_pressed_color", "icon_focus_color" }, in_color);
}

// The launcher buttons: a filled accent button, an outlined one and the wordmark.
static void _shape_launcher_buttons(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const int radius = _capsule_radius();
	const Color clear(0, 0, 0, 0);

	Ref<StyleBoxFlat> accent = _box(in_palette.accent, clear, radius, 16);
	Ref<StyleBoxFlat> accent_hover = _box(in_palette.accent.lightened(0.12), clear, radius, 16);
	in_theme->set_type_variation("LauncherAccentButton", "Button");
	_set_button_states(in_theme, "LauncherAccentButton", accent, accent_hover, accent_hover);
	_set_color_set(in_theme, "LauncherAccentButton", { "font_color", "font_hover_color", "font_pressed_color", "font_hover_pressed_color", "font_focus_color", "icon_normal_color", "icon_hover_color", "icon_pressed_color", "icon_hover_pressed_color", "icon_focus_color" }, in_palette.window);

	in_theme->set_type_variation("LauncherOutlineButton", "Button");
	_set_button_states(in_theme, "LauncherOutlineButton", _box(clear, in_palette.control_edge, radius, 16), _box(in_palette.raised, in_palette.control_edge_lit, radius, 16), _box(in_palette.raised, in_palette.control_edge_lit, radius, 16));
	_set_color_set(in_theme, "LauncherOutlineButton", { "font_color", "font_hover_color", "font_pressed_color", "font_hover_pressed_color", "font_focus_color" }, in_palette.text);

	_set_wordmark(in_theme, "LauncherWordmark", in_palette.text);
	_set_wordmark(in_theme, "LauncherArtWordmark", LAUNCHER_ART_TEXT);
}

// A bottom panel is made of raised cards, and an empty one of an icon in a ring over its words.
static void _shape_boards(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	// The card radius and the island's padding add up to the island's own radius.
	const Ref<StyleBoxFlat> card = _box(in_palette.raised, in_palette.line, EDSCALE_RND(EditorMetrics::CARD_RADIUS), 0);
	card->set_content_margin_all(EDSCALE_RND(12));
	in_theme->set_type_variation("BoardCard", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "BoardCard", card);

	const Ref<StyleBoxFlat> ring = _box(in_palette.raised, in_palette.control_edge, _capsule_radius(), 0);
	ring->set_content_margin_all(EDSCALE_RND(12));
	in_theme->set_type_variation("BoardIconRing", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "BoardIconRing", ring);

	_set_label_look(in_theme, "BoardCardTitle", in_palette.text, "bold", 13);
	_set_label_look(in_theme, "BoardTitle", in_palette.text, "bold", 15);
	_set_label_look(in_theme, "BoardNote", in_palette.text_soft, "main", 12);
	for (const StringName &label : { CACHED_NAME("BoardCardTitle"), CACHED_NAME("BoardTitle"), CACHED_NAME("BoardNote") }) {
		in_theme->set_stylebox(CoreStringName(normal), label, in_theme->get_stylebox(CoreStringName(normal), "LabelNoMargin"));
	}
}

// A label that carries its own space above and below, since a box container gaps every child the same.

// A pill is a label in a round box. Quiet pills sit on the field colour, and the others take a status colour.
static void _set_pill(const Ref<EditorTheme> &in_theme, const StringName &in_type_arg, const Color &in_fill, const Color &in_edge, const Color &in_text) {
	_set_label_look(in_theme, in_type_arg, in_text, "bold", 11);
	Ref<StyleBoxFlat> box = _box(in_fill, in_edge, EDSCALE_RND(EditorMetrics::PILL_RADIUS), 8);
	in_theme->set_stylebox(CoreStringName(normal), in_type_arg, box);
}

// A project is a panel card with its picture on top. The hover, selected and focus styles draw over it.
static void _shape_project_cards(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const int radius = EDSCALE_RND(16);
	const Color clear(0, 0, 0, 0);

	Ref<StyleBoxFlat> card = _box(in_palette.panel, in_palette.line, radius, 0);
	card->set_content_margin_all(EDSCALE_RND(8));
	in_theme->set_type_variation("LauncherProjectCard", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "LauncherProjectCard", card);

	Ref<StyleBoxFlat> picture = _box(in_palette.field, clear, EDSCALE_RND(8), 0);
	picture->set_content_margin_all(0);
	in_theme->set_type_variation("LauncherCardPicture", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "LauncherCardPicture", picture);

	const int menu_radius = _capsule_radius();
	in_theme->set_type_variation("LauncherRowMenu", "Button");
	_set_button_states(in_theme, "LauncherRowMenu", _box(clear, clear, menu_radius, 8), _box(in_palette.raised, clear, menu_radius, 8), _box(in_palette.lifted, clear, menu_radius, 8));
	_set_color_set(in_theme, "LauncherRowMenu", { "icon_normal_color", "icon_focus_color" }, in_palette.text_dim);
	_set_color_set(in_theme, "LauncherRowMenu", { "icon_hover_color", "icon_pressed_color", "icon_hover_pressed_color" }, in_palette.text);

	_set_label_look(in_theme, "LauncherRowTitle", in_palette.text, "bold", 15);
	_set_label_look(in_theme, "LauncherRowMeta", in_palette.text_dim, "main", 13);
	for (const StringName &label : { CACHED_NAME("LauncherRowTitle"), CACHED_NAME("LauncherRowMeta") }) {
		_set_label_space(in_theme, label, 0, 0);
	}

	const Color warning = in_theme->get_color("warning_color", EditorStringName(Editor));
	const Color error = in_theme->get_color("error_color", EditorStringName(Editor));
	_set_pill(in_theme, "LauncherPill", in_palette.field, in_palette.line, in_palette.text_soft);
	_set_pill(in_theme, "LauncherPillWarn", Color(warning, 0.14), Color(warning, 0.4), warning);
	_set_pill(in_theme, "LauncherPillError", Color(error, 0.14), Color(error, 0.4), error);

	// A tag keeps the colored edge it has in the dialogs. Its body is a quiet pill.
	const int tag_radius = EDSCALE_RND(8);
	const auto set_tag = [&](const StringName &in_state_arg, const Color &in_fill) {
		Ref<StyleBoxFlat> box = _box(in_fill, clear, 0, 8);
		box->set_corner_radius_individual(0, tag_radius, tag_radius, 0);
		in_theme->set_stylebox(in_state_arg, "ProjectTagButton", box);
	};
	set_tag("normal", in_palette.field);
	set_tag("hover", in_palette.raised);
	set_tag("pressed", in_palette.lifted);
	in_theme->set_font(SCENE_NAME(font), "ProjectTagButton", in_theme->get_font("bold", EditorStringName(EditorFonts)));
	in_theme->set_font_size(SCENE_NAME(font_size), "ProjectTagButton", EDSCALE_RND(11));
	_set_color_set(in_theme, "ProjectTagButton", { "font_color", "font_focus_color", "font_hover_color", "font_pressed_color", "font_hover_pressed_color" }, in_palette.text_soft);

	Ref<StyleBoxFlat> selected = _box(in_palette.accent_tint_fill, in_palette.accent_tint_edge, radius, 0);
	in_theme->set_stylebox("hovered", "ProjectList", _box(Color(1, 1, 1, 0.04), clear, radius, 0));
	in_theme->set_stylebox("selected", "ProjectList", selected);
	in_theme->set_stylebox("hover_pressed", "ProjectList", selected);
	in_theme->set_stylebox("focus", "ProjectList", _box(clear, in_palette.accent, radius, 0));
}

// The steps of the New project dialog: a numbered row, a heading, the renderer cards and the summary.
static void _shape_project_steps(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Color clear(0, 0, 0, 0);
	const int circle = _capsule_radius();

	// A lit marker is the accent with the window colour on it. One that is still ahead is a dark ring.
	const Ref<StyleBoxFlat> lit = _box(in_palette.accent, clear, circle, 0);
	const Ref<StyleBoxFlat> ring = _box(in_palette.field, in_palette.control_edge_lit, circle, 0);
	lit->set_content_margin_all(0);
	ring->set_content_margin_all(0);
	in_theme->set_type_variation("StepMarkerOn", "Button");
	_set_button_states(in_theme, "StepMarkerOn", lit, lit, lit);
	in_theme->set_type_variation("StepMarkerOff", "Button");
	_set_button_states(in_theme, "StepMarkerOff", ring, ring, ring);
	// The button sizes itself to its largest box, so a state left unset would bring the default margins.
	in_theme->set_stylebox("disabled", "StepMarkerOn", lit);
	in_theme->set_stylebox("disabled", "StepMarkerOff", ring);
	for (const StringName &marker : { CACHED_NAME("StepMarkerOn"), CACHED_NAME("StepMarkerOff") }) {
		in_theme->set_font(SCENE_NAME(font), marker, in_theme->get_font("bold", EditorStringName(EditorFonts)));
		in_theme->set_font_size(SCENE_NAME(font_size), marker, EDSCALE_RND(12));
		// A tick has no text beside it, and a capped icon keeps the marker a circle.
		in_theme->set_constant("h_separation", marker, 0);
		in_theme->set_constant("icon_max_width", marker, EDSCALE_RND(14));
	}
	_set_color_set(in_theme, "StepMarkerOn", { "font_color", "font_hover_color", "font_pressed_color", "font_hover_pressed_color", "font_focus_color", "icon_normal_color", "icon_hover_color", "icon_pressed_color", "icon_hover_pressed_color", "icon_focus_color" }, in_palette.window);
	_set_color_set(in_theme, "StepMarkerOff", { "font_color", "font_hover_color", "font_pressed_color", "font_hover_pressed_color", "font_focus_color" }, in_palette.text_soft);

	_set_label_look(in_theme, "StepLabel", in_palette.text_soft, "main", 13);
	_set_label_look(in_theme, "StepLabelCurrent", in_palette.text, "bold", 13);
	in_theme->set_type_variation("StepLine", "Panel");
	in_theme->set_stylebox(SCENE_NAME(panel), "StepLine", _box(in_palette.control_edge_lit, clear, 0, 0));
	in_theme->set_type_variation("StepLineDone", "Panel");
	in_theme->set_stylebox(SCENE_NAME(panel), "StepLineDone", _box(in_palette.accent_tint_edge, clear, 0, 0));

	_set_label_look(in_theme, "ProjectStepHeading", in_palette.text, "bold", 28);
	_set_label_space(in_theme, "ProjectStepHeading", 32, 0);
	_set_label_look(in_theme, "ProjectStepLead", in_palette.text_soft, "main", 13);
	_set_label_space(in_theme, "ProjectStepLead", 4, 24);
	_set_label_look(in_theme, "FieldLabel", in_palette.text_soft, "bold", 12);
	_set_label_space(in_theme, "FieldLabel", 8, 2);
	_set_label_look(in_theme, "ProjectSummaryKey", in_palette.text_dim, "main", 13);
	_set_label_look(in_theme, "ProjectSummaryValue", in_palette.text, "bold", 13);
	_set_label_look(in_theme, "ProjectSummaryPath", in_palette.text, "source", 13);
	_set_label_look(in_theme, "ProjectFormMessage", in_palette.text_dim, "main", 13);
	_set_label_space(in_theme, "ProjectFormMessage", 4, 0);

	// A switch on a card lines up with the fields instead of sitting inside its own padding.
	in_theme->set_type_variation("ProjectFormSwitch", "CheckButton");
	const Ref<StyleBoxFlat> flush = _box(clear, clear, 0, 0);
	for (const char *state : { "normal", "pressed", "disabled", "hover", "hover_pressed", "focus", "normal_mirrored", "pressed_mirrored", "disabled_mirrored", "hover_mirrored", "hover_pressed_mirrored" }) {
		in_theme->set_stylebox(state, "ProjectFormSwitch", flush);
	}

	// The details and the summary sit on a card. The renderer step lays its own cards straight on the page.
	const int card_radius = EDSCALE_RND(EditorMetrics::ISLAND_RADIUS);
	const Ref<StyleBoxFlat> form_card = _box(in_palette.panel, in_palette.line, card_radius, 20);
	// The first field label brings 8 more above itself, so the card pads less at the top.
	form_card->set_content_margin(SIDE_TOP, EDSCALE_RND(12));
	form_card->set_content_margin(SIDE_BOTTOM, EDSCALE_RND(20));
	in_theme->set_type_variation("ProjectFormCard", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "ProjectFormCard", form_card);
	in_theme->set_type_variation("ProjectFormBare", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "ProjectFormBare", _box(clear, clear, 0, 0));

	// A summary row ends in a hairline, and the last row has none.
	in_theme->set_type_variation("SummaryRule", "Panel");
	in_theme->set_stylebox(SCENE_NAME(panel), "SummaryRule", _box(in_palette.line, clear, 0, 0));

	// A renderer is a card. The button under it draws the box and takes the click. The chosen card
	// has an accent edge and a ring just outside it.
	const Ref<StyleBoxFlat> idle = _box(in_palette.panel, in_palette.line, card_radius, 0);
	const Ref<StyleBoxFlat> hover = _box(in_palette.panel, in_palette.control_edge_lit, card_radius, 0);
	const Ref<StyleBoxFlat> chosen = _box(in_palette.panel, in_palette.accent, card_radius, 0);
	chosen->set_shadow_color(in_palette.accent_tint_edge);
	chosen->set_shadow_size(EDSCALE_RND(2));
	in_theme->set_type_variation("RendererCard", "Button");
	_set_button_states(in_theme, "RendererCard", idle, hover, chosen);
	in_theme->set_stylebox("disabled", "RendererCard", _box(in_palette.field, in_palette.line, card_radius, 0));

	in_theme->set_type_variation("RendererCardBody", "MarginContainer");
	for (const char *margin : { "margin_left", "margin_top", "margin_right", "margin_bottom" }) {
		in_theme->set_constant(margin, "RendererCardBody", EDSCALE_RND(20));
	}
	in_theme->set_color("icon_color", "RendererCardBody", in_palette.accent.lightened(0.22));
	_set_label_look(in_theme, "RendererCardTitle", in_palette.text, "bold", 15);
	_set_label_space(in_theme, "RendererCardTitle", 12, 4);
	_set_label_look(in_theme, "RendererCardDetail", in_palette.text_soft, "main", 13);
	_set_label_space(in_theme, "RendererCardDetail", 0, 0);

	// A template card shares the renderer card's box. Its text sits under a picture that runs edge to edge.
	in_theme->set_type_variation("TemplateCardText", "MarginContainer");
	for (const char *margin : { "margin_left", "margin_right" }) {
		in_theme->set_constant(margin, "TemplateCardText", EDSCALE_RND(12));
	}
	in_theme->set_constant("margin_top", "TemplateCardText", EDSCALE_RND(12));
	in_theme->set_constant("margin_bottom", "TemplateCardText", EDSCALE_RND(12));
	_set_label_look(in_theme, "TemplateCardTitle", in_palette.text, "bold", 13);
	_set_label_space(in_theme, "TemplateCardTitle", 0, 4);
	_set_label_look(in_theme, "TemplateCardBlurb", in_palette.text_soft, "main", 12);
	_set_label_space(in_theme, "TemplateCardBlurb", 0, 0);

	// The template page has two sections, each with a title and a line under it. The space above the
	// second section comes from the page, so the first title sits close under the lead.
	_set_label_look(in_theme, "TemplateSectionTitle", in_palette.text, "bold", 17);
	_set_label_space(in_theme, "TemplateSectionTitle", 0, 2);
	_set_label_look(in_theme, "TemplateSectionNote", in_palette.text_soft, "main", 13);
	_set_label_space(in_theme, "TemplateSectionNote", 0, 12);

	// Cancel and Back are quiet beside the filled button for the next step.
	in_theme->set_type_variation("PageGhostButton", "Button");
	const int ghost_radius = _capsule_radius();
	_set_button_states(in_theme, "PageGhostButton", _box(clear, clear, ghost_radius, 16), _box(in_palette.raised, clear, ghost_radius, 16), _box(in_palette.lifted, clear, ghost_radius, 16));
	_set_color_set(in_theme, "PageGhostButton", { "font_color", "font_focus_color" }, in_palette.text_soft);
	_set_color_set(in_theme, "PageGhostButton", { "font_hover_color", "font_pressed_color", "font_hover_pressed_color" }, in_palette.text);
}

// The launcher is a picture beside a page. The page sits straight on the window colour.
static void _shape_launcher(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	// The empty list shows a folder in a tile, 56 px square.
	const Ref<StyleBoxFlat> tile = _box(in_palette.raised, in_palette.control_edge, EDSCALE_RND(16), 0);
	in_theme->set_type_variation("LauncherEmptyTile", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "LauncherEmptyTile", tile);

	_shape_launcher_text(in_theme, in_palette);
	_shape_launcher_buttons(in_theme, in_palette);
	_shape_project_cards(in_theme, in_palette);
	_shape_project_steps(in_theme, in_palette);
}

// A dock's tabs are pills that share one dark capsule. The open tab takes the accent tint.
static void _shape_tabs(const Ref<EditorTheme> &in_theme, const EditorThemeManager::ThemeConfiguration &in_config) {
	const EditorPalette &palette = *in_config.palette;
	const int capsule = _capsule_radius();

	Ref<StyleBoxFlat> selected = _box(palette.accent_tint_fill, palette.accent_tint_edge, capsule, 12);
	const Color no_edge(0, 0, 0, 0);
	Ref<StyleBoxFlat> idle = _box(palette.panel, no_edge, capsule, 12);
	idle->set_draw_center(false);
	Ref<StyleBoxFlat> hovered = _box(palette.raised, no_edge, capsule, 12);
	Ref<StyleBoxFlat> focus = in_config.focus_style->duplicate();
	focus->set_corner_radius_all(capsule);

	// The capsule reaches past its tabs. Bottom tabs are drawn upside down, so a tab itself must not.
	Ref<StyleBoxFlat> group = _box(palette.field, palette.line, capsule, 0);
	group->set_expand_margin_all(EDSCALE_RND(4));

	for (const StringName &type : { CACHED_NAME("TabContainer"), CACHED_NAME("TabContainerOdd"), CACHED_NAME("TabBar"), CACHED_NAME("BottomPanel") }) {
		in_theme->set_stylebox("tab_selected", type, selected);
		in_theme->set_stylebox("tab_hovered", type, hovered);
		in_theme->set_stylebox("tab_unselected", type, idle);
		in_theme->set_stylebox("tab_disabled", type, idle);
		in_theme->set_stylebox("tab_focus", type, focus);
		in_theme->set_stylebox("tab_group", type, group);
		in_theme->set_color("font_selected_color", type, palette.accent_text);
		in_theme->set_color("font_hovered_color", type, palette.text);
		in_theme->set_color("font_unselected_color", type, palette.text_soft);
	}

	// The inner tabs sit on a strip of their own.
	for (const StringName &type : { CACHED_NAME("TabContainerInner"), CACHED_NAME("TabBarInner") }) {
		in_theme->set_stylebox("tab_group", type, EditorThemeManager::make_empty_stylebox());
		in_theme->set_color("font_selected_color", type, in_config.font_color);
		in_theme->set_color("font_hovered_color", type, in_config.font_hover_color);
		in_theme->set_color("font_unselected_color", type, in_config.font_secondary_color);
	}
}

// The design board draws each dock as an island: rounded, with a pill for the open tab. The gaps keep the
// base spacing, so docks sit as close as they always did. It runs last, so it restyles what the standard
// and editor styles built.
static void _shape_islands(const Ref<EditorTheme> &in_theme, const EditorThemeManager::ThemeConfiguration &in_config) {
	const EditorPalette &palette = *in_config.palette;
	const int island_radius = EDSCALE_RND(EditorMetrics::ISLAND_RADIUS);

	// The dock drop hint reads this, so its outline is as round as the dock under it.
	in_theme->set_constant("island_radius", EditorStringName(Editor), island_radius);
	const int edge_width = MAX(1, EDSCALE_RND(1));

	// Only docks draw the island. Tabs nested inside one would draw a second frame.
	in_theme->set_type_variation("DockTabContainer", "TabContainer");

	Ref<StyleBoxFlat> tab_bar = in_theme->get_stylebox("tabbar_background", "TabContainer")->duplicate();
	tab_bar->set_bg_color(palette.panel);
	tab_bar->set_corner_radius_individual(island_radius, island_radius, 0, 0);
	// The left and top margins clear the rounded corner and the tab group. The menu button is last in the bar,
	// so its right margin is smaller.
	tab_bar->set_content_margin_individual(EDSCALE_RND(12), EDSCALE_RND(12), EDSCALE_RND(8), EDSCALE_RND(4));
	// An island has an edge line. Its header and body are two boxes, so a shadow would fall between them.
	tab_bar->set_border_width_all(edge_width);
	tab_bar->set_border_width(SIDE_BOTTOM, 0);
	tab_bar->set_border_color(palette.line);
	in_theme->set_stylebox("tabbar_background", "DockTabContainer", tab_bar);
	// The odd variation sits in dialogs and copied the card tabs before this ran.
	in_theme->set_stylebox("tabbar_background", "TabContainerOdd", tab_bar);
	// The tab group reaches 4 past its tabs.
	in_theme->set_stylebox("tabbar_background", "TabContainer", EditorThemeManager::make_empty_stylebox(4, 4, 4, 4));

	Ref<StyleBoxFlat> panel = in_theme->get_stylebox(SCENE_NAME(panel), "TabContainer")->duplicate();
	panel->set_bg_color(palette.panel);
	panel->set_corner_radius_individual(0, 0, island_radius, island_radius);
	// Content sits in from every edge, so rows and highlights stay clear of the rounded bottom corners.
	panel->set_content_margin_all(EDSCALE_RND(EditorMetrics::ISLAND_PAD));
	panel->set_border_width_all(edge_width);
	// The tab bar closes the top.
	panel->set_border_width(SIDE_TOP, 0);
	panel->set_border_color(palette.line);
	in_theme->set_stylebox(SCENE_NAME(panel), "DockTabContainer", panel);
	// Dialog tabs need the body too, or the bar's edge line stops half way round.
	in_theme->set_stylebox(SCENE_NAME(panel), "TabContainerOdd", panel);

	// The center column is one island.
	const int pad = EDSCALE_RND(EditorMetrics::ISLAND_PAD);
	Ref<StyleBoxFlat> center = _box(palette.panel, palette.line, island_radius, 0);
	center->set_border_width_all(edge_width);
	center->set_content_margin_all(pad);
	in_theme->set_type_variation("CenterIsland", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "CenterIsland", center);

	// The tab group grows 4 past its tabs. These margins keep its pill inside the strip's own box.
	in_theme->set_stylebox("SceneTabsBackground", EditorStringName(EditorStyles),
			EditorThemeManager::make_empty_stylebox(4, 4, 4, 4));
	in_theme->set_stylebox("Content", EditorStringName(EditorStyles), EditorThemeManager::make_empty_stylebox(0, 0, 0, 0));

	// The viewport and scrolled dock content are square. This ring lies over their corners in the island's
	// colour. Its inner radius is the island's less the gap to the edge, and it stops inside the edge line.
	const int ring_width = pad - edge_width;
	Ref<StyleBoxFlat> ring = _box(palette.panel, palette.panel, island_radius - edge_width, 0);
	ring->set_draw_center(false);
	ring->set_border_width_all(ring_width);
	ring->set_expand_margin_all(ring_width);
	in_theme->set_type_variation("IslandRing", "Panel");
	in_theme->set_stylebox(SCENE_NAME(panel), "IslandRing", ring);

	// A dock that drew over its island's padding would be cut square by the rounded corners.
	for (const char *type : { "NoBorderPanel", "NoBorderBottomPanel", "NoBorderHorizontal", "NoBorderHorizontalBottom", "NoBorderAnimation", "NoBorderOpenXR" }) {
		for (const char *margin : { "margin_left", "margin_right", "margin_bottom" }) {
			in_theme->set_constant(margin, type, 0);
		}
	}
	in_theme->set_stylebox("DockBleed", EditorStringName(EditorStyles), EditorThemeManager::make_empty_stylebox(0, 0, 0, 0));

	// A side panel is an island of its own at the far right. It has no tab bar, so all four corners are round.
	Ref<StyleBoxFlat> side = _box(palette.panel, palette.line, island_radius, 0);
	side->set_border_width_all(edge_width);
	side->set_content_margin_all(EDSCALE_RND(12));
	in_theme->set_type_variation("SideIsland", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "SideIsland", side);

	// The bottom bar is its own island. The open panel and the tab strip share the panel colour.
	Ref<StyleBoxFlat> bottom_bar = _box(palette.panel, palette.line, island_radius, 8);
	bottom_bar->set_border_width_all(edge_width);
	Ref<StyleBoxFlat> bottom_open = bottom_bar->duplicate();
	bottom_open->set_corner_radius_individual(island_radius, island_radius, 0, 0);
	// The tab bar below draws the line between the two.
	bottom_open->set_border_width(SIDE_BOTTOM, 0);
	// A closed panel keeps its room and draws nothing, or its edge line would show as a sliver.
	Ref<StyleBoxFlat> bottom_closed = bottom_open->duplicate();
	bottom_closed->set_draw_center(false);
	bottom_closed->set_border_width_all(0);
	// Inset evenly, so the ring round the dock stays clear of the line over the tabs.
	bottom_open->set_content_margin_all(pad);
	// The strip holds the tab group, so it is padded more than the panel above it.
	// The tab group grows 4, so its pill is 4 from every edge and follows the bar's curve.
	bottom_bar->set_content_margin_all(EDSCALE_RND(8));
	in_theme->set_stylebox("tabbar_background", "BottomPanel", bottom_bar);
	// With the panel open the two are one island. The bar's top edge is the line between them.
	Ref<StyleBoxFlat> bottom_bar_open = bottom_bar->duplicate();
	bottom_bar_open->set_corner_radius_individual(0, 0, island_radius, island_radius);
	in_theme->set_stylebox("BottomPanelOpenBar", EditorStringName(EditorStyles), bottom_bar_open);
	in_theme->set_stylebox(SCENE_NAME(panel), "BottomPanel", bottom_closed);
	in_theme->set_stylebox("BottomPanel", EditorStringName(EditorStyles), bottom_open);

	_shape_tabs(in_theme, in_config);
}

// Rows in a dock or a toolbar get room above and below their text, and toolbar rows that wrap sit 8 px apart.
static void _shape_island_rows(const Ref<EditorTheme> &in_theme, const EditorThemeManager::ThemeConfiguration &in_config) {
	const int row_margin = EDSCALE_RND(in_config.base_margin);
	in_theme->set_constant("inner_item_margin_top", "Tree", row_margin);
	in_theme->set_constant("inner_item_margin_bottom", "Tree", row_margin);
	in_theme->set_constant("v_separation", "HFlowContainer", EDSCALE_RND(8));
}

// The stage tree sets each icon on a chip. Its rows are taller than other trees, to hold the chips apart.
static void _shape_stage_tree(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const int expand = 2;
	const Ref<StyleBoxFlat> chip = _box(in_palette.lifted, Color(0, 0, 0, 0), EDSCALE_RND(EditorMetrics::ROW_RADIUS - expand), 0);
	chip->set_expand_margin_all(EDSCALE_RND(expand));
	Ref<StyleBoxFlat> chosen = chip->duplicate();
	chosen->set_bg_color(in_palette.accent);

	in_theme->set_type_variation("StageTree", "Tree");
	in_theme->set_stylebox("icon_chip", "StageTree", chip);
	in_theme->set_stylebox("icon_chip_selected", "StageTree", chosen);
	// The icon turns dark on the accent chip.
	in_theme->set_color("icon_chip_selected_modulate", "StageTree", in_palette.window);
	// The same margin at the sides keeps the chip concentric with the corner of a selected row.
	const int row_margin = in_theme->get_constant("inner_item_margin_top", "Tree") * 2;
	for (const char *side : { "inner_item_margin_top", "inner_item_margin_bottom", "inner_item_margin_left" }) {
		in_theme->set_constant(side, "StageTree", row_margin);
	}

	// The count of things under the tree.
	_set_label_look(in_theme, "StageCount", in_palette.text_soft, "main", 12);
	in_theme->set_stylebox(CoreStringName(normal), "StageCount", _box(Color(0, 0, 0, 0), Color(0, 0, 0, 0), 0, 8));
}

// A selected row is the accent tint inside its outline.
static void _shape_trees(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	Ref<StyleBoxFlat> selected = in_theme->get_stylebox("selected", "Tree")->duplicate();
	selected->set_bg_color(in_palette.accent_tint_fill);
	selected->set_border_color(in_palette.accent_tint_edge);
	selected->set_border_width_all(1);
	Ref<StyleBoxFlat> hovered = selected->duplicate();
	hovered->set_bg_color(in_palette.accent_tint_fill.lerp(in_palette.accent_tint_edge, 0.35));
	in_theme->set_stylebox("selected", "Tree", selected);
	in_theme->set_stylebox("hovered_selected", "Tree", hovered);
	_shape_stage_tree(in_theme, in_palette);
}

// The one button in a dock that adds something is a small accent circle.
static void _shape_round_accent_button(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Color clear(0, 0, 0, 0);
	const Ref<StyleBoxFlat> normal = _box(in_palette.accent, clear, _capsule_radius(), 4);
	const Ref<StyleBoxFlat> lit = _box(in_palette.accent.lightened(0.12), clear, _capsule_radius(), 4);
	in_theme->set_type_variation("AccentRoundButton", "Button");
	// A box it inherits from Button is wider, and would stretch the circle.
	in_theme->set_constant("align_to_largest_stylebox", "AccentRoundButton", 0);
	_set_button_states(in_theme, "AccentRoundButton", normal, lit, lit);
	in_theme->set_stylebox("disabled", "AccentRoundButton", _box(in_palette.lifted, clear, _capsule_radius(), 4));
	for (const char *state : { "normal", "hover", "pressed", "hover_pressed", "disabled" }) {
		in_theme->set_stylebox(vformat("%s_mirrored", state), "AccentRoundButton", in_theme->get_stylebox(state, "AccentRoundButton"));
	}
	_set_color_set(in_theme, "AccentRoundButton", { "icon_normal_color", "icon_hover_color", "icon_pressed_color", "icon_hover_pressed_color", "icon_focus_color" }, in_palette.window);
}

// A toolbar group is a dark pill with a hairline edge. The board puts one pill around each run of related tools.
static void _shape_toolbar_groups(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Ref<StyleBoxDepth> pill = _floating_box(in_palette.field, in_palette.line, EDSCALE_RND(18), LIFT_PILL);
	pill->set_content_margin_all(EDSCALE_RND(4));
	in_theme->set_stylebox(SCENE_NAME(panel), "PanelContainerButtonGroup", pill);

	Ref<StyleBoxLine> divider = in_theme->get_stylebox("separator", "VSeparatorButtonGroup")->duplicate();
	divider->set_color(in_palette.line);
	in_theme->set_stylebox("separator", "VSeparatorButtonGroup", divider);
}

// A log filter is a chip. It is lit while its kind of message shows and outlined only while hidden.
static void _shape_log_chips(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const int radius = _capsule_radius();
	const Ref<StyleBoxFlat> hidden = _box(Color(0, 0, 0, 0), in_palette.line, radius, 8);
	const Ref<StyleBoxFlat> hover = _box(in_palette.lifted, in_palette.control_edge, radius, 8);
	const Ref<StyleBoxFlat> shown = _box(in_palette.raised, in_palette.control_edge_lit, radius, 8);
	for (const Ref<StyleBoxFlat> &chip : { hidden, hover, shown }) {
		chip->set_content_margin(SIDE_TOP, EDSCALE_RND(2));
		chip->set_content_margin(SIDE_BOTTOM, EDSCALE_RND(2));
	}
	_set_button_states(in_theme, "EditorLogFilterButton", hidden, hover, shown);
	in_theme->set_color(SCENE_NAME(font_color), "EditorLogFilterButton", in_palette.text_dim);
	in_theme->set_color("font_hover_color", "EditorLogFilterButton", in_palette.text_soft);
	for (const StringName &color : { CACHED_NAME("font_pressed_color"), CACHED_NAME("font_hover_pressed_color") }) {
		in_theme->set_color(color, "EditorLogFilterButton", in_palette.text);
	}
}

// Keeps the margins of the stock style and gives it the board's shape.
static Ref<StyleBoxFlat> _reshape(const Ref<EditorTheme> &in_theme, const StringName &in_name_arg, const StringName &in_type_arg, int in_radius, const Color &in_fill, const Color &in_edge) {
	Ref<StyleBoxFlat> box = in_theme->get_stylebox(in_name_arg, in_type_arg)->duplicate();
	box->set_corner_radius_all(in_radius);
	box->set_bg_color(in_fill);
	box->set_border_color(in_edge);
	box->set_border_width_all(1);
	return box;
}

// A button is a capsule. It lifts on hover and takes the accent tint when pressed.
static void _shape_buttons(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const int radius = _capsule_radius();
	const Ref<StyleBoxFlat> normal = _reshape(in_theme, CoreStringName(normal), "Button", radius, in_palette.panel, in_palette.control_edge_lit);
	const Ref<StyleBoxFlat> hover = _reshape(in_theme, SCENE_NAME(hover), "Button", radius, in_palette.raised, in_palette.control_edge_lit);
	const Ref<StyleBoxFlat> pressed = _reshape(in_theme, SCENE_NAME(pressed), "Button", radius, in_palette.accent_tint_fill, in_palette.accent_tint_edge);
	for (const char *suffix : { "", "_mirrored" }) {
		in_theme->set_stylebox(vformat("normal%s", suffix), "Button", normal);
		in_theme->set_stylebox(vformat("hover%s", suffix), "Button", hover);
		in_theme->set_stylebox(vformat("pressed%s", suffix), "Button", pressed);
		in_theme->set_stylebox(vformat("hover_pressed%s", suffix), "Button", pressed);
	}

	// The keyboard ring and the disabled tile keep their look and take the new corner.
	for (const char *name : { "focus", "disabled", "disabled_mirrored" }) {
		Ref<StyleBoxFlat> box = in_theme->get_stylebox(name, "Button")->duplicate();
		box->set_corner_radius_all(radius);
		in_theme->set_stylebox(name, "Button", box);
	}
}

// A focused field keeps its edge in the accent and gains a soft ring.
static void _shape_inputs(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const int radius = _capsule_radius();
	in_theme->set_stylebox(CoreStringName(normal), "LineEdit", _reshape(in_theme, CoreStringName(normal), "LineEdit", radius, in_palette.field, in_palette.line));
	// A read-only field keeps its dimmer fill and takes the new corner.
	Ref<StyleBoxFlat> read_only = in_theme->get_stylebox("read_only", "LineEdit")->duplicate();
	read_only->set_corner_radius_all(radius);
	in_theme->set_stylebox("read_only", "LineEdit", read_only);

	Ref<StyleBoxFlat> focus = in_theme->get_stylebox(CoreStringName(normal), "LineEdit")->duplicate();
	focus->set_draw_center(false);
	focus->set_border_color(in_palette.accent);
	focus->set_shadow_color(Color(in_palette.accent, 0.22));
	focus->set_shadow_size(EDSCALE_RND(3));
	in_theme->set_stylebox("focus", "LineEdit", focus);

	// A text area is a taller field with card corners, since a capsule that tall would pinch its first and last
	// lines. A code editor inherits from it, so it keeps the stock surface first.
	for (const char *name : { "normal", "focus", "read_only" }) {
		in_theme->set_stylebox(name, "CodeEdit", in_theme->get_stylebox(name, "TextEdit"));
		Ref<StyleBoxFlat> area = in_theme->get_stylebox(name, "LineEdit")->duplicate();
		area->set_corner_radius_all(EDSCALE_RND(EditorMetrics::CARD_RADIUS));
		in_theme->set_stylebox(name, "TextEdit", area);
	}

	// A drop-down is a field with an arrow, so it takes the field's fill and edges.
	const Ref<StyleBoxFlat> normal = _box(in_palette.field, in_palette.line, radius, 12);
	const Ref<StyleBoxFlat> hover = _box(in_palette.field, in_palette.control_edge_lit, radius, 12);
	const Ref<StyleBoxFlat> open = _box(in_palette.field, in_palette.accent, radius, 12);
	_set_button_states(in_theme, "OptionButton", normal, hover, open);
}

// A window the editor embeds draws its own title strip. It takes the body color so the two read as one card.
// Its top corners are round. The content covers the bottom ones, so they stay square.
static void _shape_window_frame(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Ref<StyleBoxFlat> stock = in_theme->get_stylebox("embedded_border", "Window");
	const Ref<StyleBoxDepth> frame = _floating_box(in_palette.panel, in_palette.control_edge_lit, 0, LIFT_CARD);
	const int radius = EDSCALE_RND(EditorMetrics::DIALOG_RADIUS);
	frame->set_corner_radius_individual(radius, radius, 0, 0);
	for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT, SIDE_BOTTOM }) {
		frame->set_content_margin(side, stock->get_content_margin(side));
		// The edge draws just outside the content, which covers the rest of the frame.
		frame->set_expand_margin(side, 1);
	}
	// The title strip.
	frame->set_expand_margin(SIDE_TOP, stock->get_expand_margin(SIDE_TOP));
	in_theme->set_stylebox("embedded_border", "Window", frame);
	in_theme->set_stylebox("embedded_unfocused_border", "Window", frame);
	in_theme->set_color("title_color", "Window", in_palette.text);
}

// A dialog body is the panel surface. The primary button of a dialog is a filled accent button and Cancel is a ghost.
static void _shape_dialogs(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Color clear(0, 0, 0, 0);
	Ref<StyleBoxFlat> body = _box(in_palette.panel, clear, 0, 20);
	body->set_content_margin(SIDE_TOP, EDSCALE_RND(16));
	body->set_content_margin(SIDE_BOTTOM, EDSCALE_RND(16));
	in_theme->set_stylebox(SCENE_NAME(panel), "AcceptDialog", body);
	in_theme->set_stylebox(SCENE_NAME(panel), "PopupDialog", body);
	in_theme->set_constant("buttons_min_height", "AcceptDialog", EDSCALE_RND(32));
	in_theme->set_constant("buttons_min_width", "AcceptDialog", 0);

	// The buttons sit at the right end of a strip a little darker than the body, closed off by a rule.
	Ref<StyleBoxFlat> footer = _box(in_palette.window.lerp(in_palette.panel, 0.5), in_palette.line, 0, 20);
	footer->set_border_width_all(0);
	footer->set_border_width(SIDE_TOP, 1);
	footer->set_content_margin(SIDE_TOP, EDSCALE_RND(12));
	footer->set_content_margin(SIDE_BOTTOM, EDSCALE_RND(12));
	in_theme->set_stylebox("footer", "AcceptDialog", footer);

	_shape_window_frame(in_theme, in_palette);

	const int radius = _capsule_radius();
	in_theme->set_type_variation("DialogOkButton", "Button");
	const Ref<StyleBoxFlat> ok = _box(in_palette.accent, clear, radius, 16);
	const Ref<StyleBoxFlat> ok_hover = _box(in_palette.accent.lightened(0.12), clear, radius, 16);
	_set_button_states(in_theme, "DialogOkButton", ok, ok_hover, _box(in_palette.accent.darkened(0.1), clear, radius, 16));
	in_theme->set_stylebox("disabled", "DialogOkButton", _box(Color(in_palette.accent, 0.4), clear, radius, 16));
	in_theme->set_font(SCENE_NAME(font), "DialogOkButton", in_theme->get_font("bold", EditorStringName(EditorFonts)));
	_set_color_set(in_theme, "DialogOkButton", { "font_color", "font_hover_color", "font_pressed_color", "font_hover_pressed_color", "font_focus_color" }, in_palette.window);
	in_theme->set_color("font_disabled_color", "DialogOkButton", Color(in_palette.window, 0.6));

	in_theme->set_type_variation("DialogCancelButton", "Button");
	_set_button_states(in_theme, "DialogCancelButton", _box(clear, clear, radius, 16), _box(in_palette.raised, clear, radius, 16), _box(in_palette.lifted, clear, radius, 16));
	in_theme->set_stylebox("disabled", "DialogCancelButton", _box(clear, clear, radius, 16));
	_set_color_set(in_theme, "DialogCancelButton", { "font_color", "font_hover_color", "font_pressed_color", "font_hover_pressed_color", "font_focus_color" }, in_palette.text_soft);

	// A settings sheet saves as you type, so its Close only dismisses. It is an outline, not the accent action.
	in_theme->set_type_variation("DialogCloseButton", "Button");
	const Ref<StyleBoxFlat> close = _box(clear, in_palette.control_edge_lit, radius, 16);
	_set_button_states(in_theme, "DialogCloseButton", close, _box(in_palette.raised, in_palette.control_edge_lit, radius, 16), _box(in_palette.lifted, in_palette.control_edge_lit, radius, 16));
	in_theme->set_stylebox("disabled", "DialogCloseButton", close);
	in_theme->set_font(SCENE_NAME(font), "DialogCloseButton", in_theme->get_font("bold", EditorStringName(EditorFonts)));
	_set_color_set(in_theme, "DialogCloseButton", { "font_color", "font_hover_color", "font_pressed_color", "font_hover_pressed_color", "font_focus_color" }, in_palette.text);
}

// A menu is a raised card that floats. A row lights with the accent tint and a heading is small.
static void _shape_menus(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Ref<StyleBoxDepth> card = _floating_box(in_palette.raised, in_palette.control_edge_lit, EDSCALE_RND(EditorMetrics::POPUP_RADIUS), LIFT_CARD);
	card->set_content_margin_all(EDSCALE_RND(EditorMetrics::POPUP_PAD));
	in_theme->set_stylebox(SCENE_NAME(panel), "PopupMenu", card);

	in_theme->set_stylebox(SCENE_NAME(panel), "PopupPanel", card->duplicate());

	// The row under the pointer lifts. The chosen row keeps the accent tint.
	const int row_radius = EDSCALE_RND(EditorMetrics::ITEM_RADIUS);
	in_theme->set_stylebox(SCENE_NAME(hover), "PopupMenu", _box(in_palette.lifted, Color(0, 0, 0, 0), row_radius, 0));
	in_theme->set_stylebox("checked_row", "PopupMenu", _box(in_palette.accent_tint_fill, Color(0, 0, 0, 0), row_radius, 0));
	const Ref<StyleBoxLine> separator = EditorThemeManager::make_line_stylebox(in_palette.line, EDSCALE_RND(1), EDSCALE_RND(-8), EDSCALE_RND(-8));
	for (const StringName &name : { CACHED_NAME("separator"), CACHED_NAME("labeled_separator_left"), CACHED_NAME("labeled_separator_right") }) {
		in_theme->set_stylebox(name, "PopupMenu", separator);
	}
	in_theme->set_font("font_separator", "PopupMenu", in_theme->get_font("bold", EditorStringName(EditorFonts)));
	in_theme->set_font_size("font_separator_size", "PopupMenu", EDSCALE_RND(11));
	in_theme->set_color("font_separator_color", "PopupMenu", in_palette.text_dim);
	in_theme->set_color("font_hover_color", "PopupMenu", in_palette.text);
	in_theme->set_constant("v_separation", "PopupMenu", EDSCALE_RND(12));

	// A checked row carries a bare accent tick and an unchecked row carries nothing. Radio rows keep their dots.
	const Ref<Texture2D> tick = in_theme->get_icon(CACHED_NAME("GuiMenuChecked"), EditorStringName(EditorIcons));
	const Ref<Texture2D> blank = heap_new(ImageTexture);
	in_theme->set_icon("checked", "PopupMenu", tick);
	in_theme->set_icon("checked_disabled", "PopupMenu", tick);
	in_theme->set_icon("unchecked", "PopupMenu", blank);
	in_theme->set_icon("unchecked_disabled", "PopupMenu", blank);
}

// A tooltip is a small raised card. It stays dark because documentation tooltips draw their own light text on it.
static void _shape_tooltips(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Ref<StyleBoxDepth> card = _floating_box(in_palette.raised, in_palette.control_edge_lit, EDSCALE_RND(EditorMetrics::ITEM_RADIUS), LIFT_TIP);
	card->set_content_margin_individual(EDSCALE_RND(12), EDSCALE_RND(8), EDSCALE_RND(12), EDSCALE_RND(8));
	in_theme->set_stylebox(SCENE_NAME(panel), "TooltipPanel", card);
	in_theme->set_font_size(SCENE_NAME(font_size), "TooltipLabel", EDSCALE_RND(12));
	in_theme->set_color(SCENE_NAME(font_color), "TooltipLabel", in_palette.text);
}

// A step in a graph script is a raised card with a lit edge, so it stands off the grid. Its title is one
// shade lighter than its body, and its rows get room around them.
static void _shape_graph_steps(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const int radius = EDSCALE_RND(10);
	const int selected_edge = MAX(2, EDSCALE_RND(2));
	in_theme->set_type_variation("GraphStepNode", "GraphNode");

	Ref<StyleBoxFlat> title = _box(in_palette.lifted, in_palette.control_edge_lit, 0, 16);
	title->set_corner_radius_individual(radius, radius, 0, 0);
	title->set_border_width(SIDE_BOTTOM, 0);
	title->set_content_margin(SIDE_TOP, EDSCALE_RND(8));
	title->set_content_margin(SIDE_BOTTOM, EDSCALE_RND(8));
	Ref<StyleBoxFlat> title_selected = title->duplicate();
	title_selected->set_border_color(in_palette.accent);
	for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_RIGHT }) {
		title_selected->set_border_width(side, selected_edge);
	}

	Ref<StyleBoxFlat> body = _box(in_palette.raised, in_palette.control_edge_lit, 0, 0);
	body->set_corner_radius_individual(0, 0, radius, radius);
	body->set_border_width(SIDE_TOP, 0);
	body->set_content_margin(SIDE_TOP, EDSCALE_RND(8));
	body->set_content_margin(SIDE_BOTTOM, EDSCALE_RND(12));
	// The title draws over the body, so only the body casts the shadow. It falls below the card.
	body->set_shadow_color(Color(0, 0, 0, 0.5));
	body->set_shadow_size(EDSCALE_RND(12));
	body->set_shadow_offset(Vector2(0, EDSCALE_RND(6)));
	Ref<StyleBoxFlat> body_selected = body->duplicate();
	body_selected->set_border_color(in_palette.accent);
	for (const Side side : { SIDE_LEFT, SIDE_BOTTOM, SIDE_RIGHT }) {
		body_selected->set_border_width(side, selected_edge);
	}

	in_theme->set_stylebox("titlebar", "GraphStepNode", title);
	in_theme->set_stylebox("titlebar_selected", "GraphStepNode", title_selected);
	in_theme->set_stylebox(SCENE_NAME(panel), "GraphStepNode", body);
	in_theme->set_stylebox("panel_selected", "GraphStepNode", body_selected);
	in_theme->set_stylebox("slot", "GraphStepNode", EditorThemeManager::make_empty_stylebox(16, 0, 16, 0));
	in_theme->set_constant("separation", "GraphStepNode", EDSCALE_RND(8));
}

// A number field of a vector is a sunk field of its own. The axis letters use one colour set on every palette.
static void _shape_inspector(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Ref<StyleBoxFlat> field = _box(in_palette.field, in_palette.line, _capsule_radius(), 0);
	in_theme->set_stylebox("flat_bg", "EditorSpinSlider", field);
	in_theme->set_stylebox("label_bg", "EditorSpinSlider", heap_new(StyleBoxEmpty));

	in_theme->set_color("property_color_x", EditorStringName(Editor), Color::html("#FF8FA3"));
	in_theme->set_color("property_color_y", EditorStringName(Editor), Color::html("#4CC38A"));
	in_theme->set_color("property_color_z", EditorStringName(Editor), Color::html("#8DB8FF"));
}

// Each class of the inspected thing is a raised card with its head above its rows. The head's radius is the
// card's less its padding, so the two curves run together.
static void _shape_inspector_cards(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Ref<StyleBoxFlat> card = _box(in_palette.raised, in_palette.line, EDSCALE_RND(EditorMetrics::CARD_RADIUS), 0);
	card->set_content_margin_all(EDSCALE_RND(EditorMetrics::CARD_PAD));
	in_theme->set_stylebox(SCENE_NAME(panel), "EditorInspectorCard", card);

	const Color clear = Color(0, 0, 0, 0);
	const Ref<StyleBoxFlat> header_chip = _box(in_palette.accent, clear, EDSCALE_RND(EditorMetrics::ROW_RADIUS), 8);
	header_chip->set_content_margin_all(EDSCALE_RND(8));
	in_theme->set_stylebox(SCENE_NAME(panel), "ObjectSelectorChip", header_chip);
	in_theme->set_color("icon_color", "ObjectSelectorChip", in_palette.window);
	in_theme->set_stylebox("bg", "EditorInspectorCategory", _box(in_palette.raised, clear, EDSCALE_RND(EditorMetrics::ROW_RADIUS), 8));
	in_theme->set_stylebox("icon_chip", "EditorInspectorCategory", _box(in_palette.lifted, clear, EDSCALE_RND(4), 4));
	const Ref<StyleBoxFlat> pill = _box(clear, in_palette.accent, _capsule_radius(), 8);
	pill->set_content_margin(SIDE_TOP, 0);
	pill->set_content_margin(SIDE_BOTTOM, 0);
	in_theme->set_stylebox("changed_pill", "EditorInspectorCategory", pill);
	in_theme->set_color("class_color", "EditorInspectorCategory", in_palette.text_dim);
	in_theme->set_color("changed_color", "EditorInspectorCategory", in_palette.accent);
}

// A layer that is on is a chip in the accent tint. The picker's discs sit on the popup.
static void _shape_layers(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Ref<StyleBoxFlat> chip = _box(in_palette.accent_tint_fill, in_palette.accent_tint_edge, _capsule_radius(), 8);
	chip->set_content_margin(SIDE_LEFT, EDSCALE_RND(4));
	Ref<StyleBoxFlat> lit = chip->duplicate();
	lit->set_border_color(in_palette.accent);
	_set_button_states(in_theme, "LayerChip", chip, lit, lit);

	in_theme->set_color("on_text", "EditorLayerDisc", in_palette.window);
	in_theme->set_color("off_fill", "EditorLayerDisc", in_palette.lifted);
	in_theme->set_color("off_text", "EditorLayerDisc", in_palette.text_soft);
	_set_label_look(in_theme, "EditorLayerNote", in_palette.text_soft, "main", 12);
}

// The Files dock has a path pill, an accent button for new things and a badge in its foot.
static void _shape_files(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Color clear(0, 0, 0, 0);
	in_theme->set_type_variation("PathCrumbs", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "PathCrumbs", _box(in_palette.field, in_palette.line, _capsule_radius(), 4));
	const Ref<StyleBoxFlat> crumb = _box(in_palette.accent_tint_fill, in_palette.accent_tint_edge, _capsule_radius(), 8);
	in_theme->set_type_variation("PathCrumbCurrent", "Button");
	_set_button_states(in_theme, "PathCrumbCurrent", crumb, crumb, crumb);

	const Ref<StyleBoxFlat> accent = _box(in_palette.accent, clear, _capsule_radius(), 12);
	const Ref<StyleBoxFlat> lit = _box(in_palette.accent.lightened(0.12), clear, _capsule_radius(), 12);
	in_theme->set_type_variation("FilesNewButton", "Button");
	_set_button_states(in_theme, "FilesNewButton", accent, lit, lit);
	_set_color_set(in_theme, "FilesNewButton", { "font_color", "font_hover_color", "font_pressed_color", "font_hover_pressed_color", "font_focus_color", "icon_normal_color", "icon_hover_color", "icon_pressed_color", "icon_hover_pressed_color", "icon_focus_color" }, in_palette.window);

	in_theme->set_type_variation("FootBadge", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "FootBadge", _box(in_palette.accent, clear, EDSCALE_RND(EditorMetrics::ITEM_RADIUS), 8));
	in_theme->set_color("icon_color", "FootBadge", in_palette.window);
}

// Each file in the grid is a rounded tile. The picked one has an accent edge and a filled name.
static void _shape_file_tiles(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Color clear(0, 0, 0, 0);
	const int radius = EDSCALE_RND(EditorMetrics::ROW_RADIUS);
	in_theme->set_type_variation("FileTiles", "ItemListSecondary");
	in_theme->set_stylebox("tile", "FileTiles", _box(in_palette.raised, clear, radius, 0));
	const Ref<StyleBoxFlat> picked = _box(in_palette.raised, in_palette.accent, radius, 0);
	picked->set_border_width_all(EDSCALE_RND(2));
	in_theme->set_stylebox("tile_selected", "FileTiles", picked);
	in_theme->set_stylebox("name_selected", "FileTiles", _box(in_palette.accent, clear, _capsule_radius(), 0));
	in_theme->set_stylebox("badge", "FileTiles", _box(in_palette.window, clear, _capsule_radius(), 0));

	// The tile and the name show what is picked, so the row behind them stays clear.
	Ref<StyleBoxEmpty> none;
	none.instantiate();
	for (const char *state : { "selected", "selected_focus", "hovered_selected", "hovered_selected_focus" }) {
		in_theme->set_stylebox(state, "FileTiles", none);
	}
	// The keyboard still needs to show where it is. A mouse click already shows on the tile.
	in_theme->set_stylebox("cursor", "FileTiles", _box(clear, in_palette.control_edge_lit, radius, 0));
	in_theme->set_stylebox("cursor_unfocused", "FileTiles", none);
	_set_color_set(in_theme, "FileTiles", { "font_selected_color", "font_hovered_selected_color" }, in_palette.window);
	in_theme->set_constant("icon_margin", "FileTiles", EDSCALE_RND(8));
	in_theme->set_constant("v_separation", "FileTiles", EDSCALE_RND(8));
}

// A slider is a thin capsule, filled with the accent up to a round knob.
static void _shape_sliders(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	const Ref<StyleBoxFlat> fill = _box(in_palette.accent, Color(0, 0, 0, 0), _capsule_radius(), 0);
	fill->set_content_margin_all(0);
	const Ref<Texture2D> knob = in_theme->get_icon(CACHED_NAME("GuiSliderKnob"), EditorStringName(EditorIcons));
	const Ref<Texture2D> lit_knob = in_theme->get_icon(CACHED_NAME("GuiSliderKnobHl"), EditorStringName(EditorIcons));
	for (const StringName &type : { CACHED_NAME("HSlider"), CACHED_NAME("VSlider") }) {
		// The stock margins set the track's thickness.
		Ref<StyleBoxFlat> track = in_theme->get_stylebox("slider", type)->duplicate();
		track->set_bg_color(in_palette.lifted);
		track->set_corner_radius_all(_capsule_radius());
		in_theme->set_stylebox("slider", type, track);
		in_theme->set_stylebox("grabber_area", type, fill);
		in_theme->set_stylebox("grabber_area_highlight", type, fill);
		in_theme->set_icon("grabber", type, knob);
		in_theme->set_icon("grabber_highlight", type, lit_knob);
	}
}

// The darker accent keeps the percentage readable on both sides of the fill.
static void _shape_progress(const Ref<EditorTheme> &in_theme, const EditorPalette &in_palette) {
	for (const StringName &type : { CACHED_NAME("ProgressBar"), CACHED_NAME("PopupProgressBar") }) {
		Ref<StyleBoxFlat> fill = in_theme->get_stylebox("fill", type)->duplicate();
		fill->set_bg_color(in_palette.accent_tint_edge);
		in_theme->set_stylebox("fill", type, fill);
	}
}

// These controls take their boxes from the editor's shared ones, which follow the corner radius setting.
static const char *const MODERN_CAPSULE_TYPES[] = {
	"BottomPanelButton",
	"EditorInspectorButton",
	"EditorInspectorFlatButton",
	"FlatButton",
	"FlatMenuButton",
	"PanelBackgroundButton",
	"PopupProgressBar",
	"ProfilerAutostartIndicator",
	"ProgressBar",
	"RunBarButton",
	"RunBarButtonMovieMakerEnabled",
	"TouchActionsPanelButton",
};

// A shared box is also a tree row or a list row, so each control rounds a copy of its own.
static void _round_to_capsules(const Ref<EditorTheme> &in_theme, const StringName &in_type_arg) {
	List<StringName> names;
	in_theme->get_stylebox_list(in_type_arg, &names);
	for (const StringName &name : names) {
		const Ref<StyleBoxFlat> shared = in_theme->get_stylebox(name, in_type_arg);
		if (shared.is_null()) {
			continue;
		}
		Ref<StyleBoxFlat> capsule = shared->duplicate();
		capsule->set_corner_radius_all(_capsule_radius());
		in_theme->set_stylebox(name, in_type_arg, capsule);
	}
}

void ThemeModern::populate_shared_styles(const Ref<EditorTheme> &in_theme, EditorThemeManager::ThemeConfiguration &in_config) {
	// Colors.
	{
		// Base colors.

		in_theme->set_color("base_color", EditorStringName(Editor), in_config.base_color);
		in_theme->set_color("accent_color", EditorStringName(Editor), in_config.accent_color);

		// White (dark theme) or black (light theme), will be used to generate the rest of the colors
		in_config.mono_color = in_config.dark_theme ? Color(1, 1, 1) : Color(0, 0, 0);
		in_config.mono_color_font = in_config.dark_icon_and_font ? Color(1, 1, 1) : Color(0, 0, 0);
		in_config.mono_color_inv = in_config.dark_theme ? Color(0, 0, 0) : Color(1, 1, 1);

		// Ensure base colors are in the 0..1 luminance range to avoid 8-bit integer overflow or text rendering issues.
		// Some places in the editor use 8-bit integer colors.
		in_config.dark_color_1 = in_config.base_color.lerp(Color(0, 0, 0, 1), in_config.contrast * 1.15).clamp();
		in_config.dark_color_2 = in_config.dark_theme ? Color(0, 0, 0, 0.3) : Color(1, 1, 1, 0.3);
		in_config.dark_color_3 = _get_base_color(in_config, 0.8, 0.9);

		in_config.contrast_color_1 = in_config.base_color.lerp(in_config.mono_color, MAX(in_config.contrast * 1.15, in_config.default_contrast * 1.15));
		in_config.contrast_color_2 = in_config.base_color.lerp(in_config.mono_color, MAX(in_config.contrast * 1.725, in_config.default_contrast * 1.725));

		in_config.highlight_color = Color(in_config.accent_color.r, in_config.accent_color.g, in_config.accent_color.b, 0.275);
		in_config.highlight_disabled_color = in_config.highlight_color.lerp(in_config.dark_theme ? Color(0, 0, 0) : Color(1, 1, 1), 0.5);

		in_config.info_color = Color(0.7, 0.8, 1);
		in_config.success_color = Color(0.45, 0.95, 0.5);
		in_config.warning_color = Color(0.83, 0.78, 0.62);
		in_config.error_color = Color(1, 0.47, 0.42);

		// Keep dark theme colors accessible for use in the frame time gradient in the 3D editor.
		// This frame time gradient is used to colorize text for a dark background, so it should keep using bright colors
		// even when using a light theme.
		in_theme->set_color("success_color_dark_background", EditorStringName(Editor), in_config.success_color);
		in_theme->set_color("warning_color_dark_background", EditorStringName(Editor), in_config.warning_color);
		in_theme->set_color("error_color_dark_background", EditorStringName(Editor), in_config.error_color);

		if (!in_config.dark_icon_and_font) {
			// Darken some colors to be readable on a light background.
			in_config.info_color = Color(0.35, 0.6, 0.9);
			in_config.success_color = in_config.success_color.lerp(in_config.mono_color_font, 0.35);
			in_config.warning_color = Color(0.83, 0.49, 0.01);
			in_config.error_color = Color(0.8, 0.22, 0.22);
		}

		in_theme->set_color("mono_color", EditorStringName(Editor), in_config.mono_color);
		in_theme->set_color("dark_color_1", EditorStringName(Editor), in_config.dark_color_1);
		in_theme->set_color("dark_color_2", EditorStringName(Editor), in_config.dark_color_2);
		in_theme->set_color("dark_color_3", EditorStringName(Editor), in_config.dark_color_3);
		in_theme->set_color("contrast_color_1", EditorStringName(Editor), in_config.contrast_color_1);
		in_theme->set_color("contrast_color_2", EditorStringName(Editor), in_config.contrast_color_2);
		in_theme->set_color("highlight_color", EditorStringName(Editor), in_config.highlight_color);
		in_theme->set_color("highlight_disabled_color", EditorStringName(Editor), in_config.highlight_disabled_color);
		in_theme->set_color("info_color", EditorStringName(Editor), in_config.info_color);
		in_theme->set_color("success_color", EditorStringName(Editor), in_config.success_color);
		in_theme->set_color("warning_color", EditorStringName(Editor), in_config.warning_color);
		in_theme->set_color("error_color", EditorStringName(Editor), in_config.error_color);
		in_theme->set_color("ruler_color", EditorStringName(Editor), in_config.base_color.lerp(in_config.mono_color_inv, 0.3) * Color(1, 1, 1, 0.8));

		// Only used when the Draw Extra Borders editor setting is enabled.
		in_config.extra_border_color_1 = in_config.dark_theme ? Color(1, 1, 1, 0.4) : Color(0, 0, 0, 0.4);
		in_config.extra_border_color_2 = in_config.dark_theme ? Color(1, 1, 1, 0.2) : Color(0, 0, 0, 0.2);

		in_theme->set_color("extra_border_color_1", EditorStringName(Editor), in_config.extra_border_color_1);
		in_theme->set_color("extra_border_color_2", EditorStringName(Editor), in_config.extra_border_color_2);

		// Font colors.

		in_config.font_color = in_config.mono_color_font * Color(1, 1, 1, 0.75);
		in_config.font_secondary_color = in_config.mono_color_font * Color(1, 1, 1, 0.55);
		in_config.font_focus_color = in_config.mono_color_font;
		in_config.font_hover_color = in_config.mono_color_font * Color(1, 1, 1, 0.85);
		in_config.font_pressed_color = in_config.mono_color_font * Color(1, 1, 1, 0.85);
		in_config.font_hover_pressed_color = in_config.mono_color_font;
		in_config.font_disabled_color = in_config.mono_color_font * Color(1, 1, 1, in_config.dark_icon_and_font ? 0.35 : 0.5);
		in_config.font_readonly_color = Color(in_config.mono_color_font.r, in_config.mono_color_font.g, in_config.mono_color_font.b, 0.65);
		in_config.font_placeholder_color = in_config.font_disabled_color;
		in_config.font_outline_color = Color(1, 1, 1, 0);

		// Colors designed for dark backgrounds, even when using a light theme.
		// This is used for 3D editor overlay texts.
		if (in_config.dark_theme) {
			in_config.font_dark_background_color = in_config.font_color;
			in_config.font_dark_background_focus_color = in_config.font_focus_color;
			in_config.font_dark_background_hover_color = in_config.font_hover_color;
			in_config.font_dark_background_pressed_color = in_config.font_pressed_color;
			in_config.font_dark_background_hover_pressed_color = in_config.font_hover_pressed_color;
		} else {
			in_config.font_dark_background_color = in_config.mono_color.inverted().lerp(in_config.base_color, 0.75);
			in_config.font_dark_background_focus_color = in_config.mono_color.inverted().lerp(in_config.base_color, 0.25);
			in_config.font_dark_background_hover_color = in_config.mono_color.inverted().lerp(in_config.base_color, 0.25);
			in_config.font_dark_background_pressed_color = in_config.font_dark_background_color.lerp(in_config.accent_color, 0.74);
			in_config.font_dark_background_hover_pressed_color = in_config.font_dark_background_color.lerp(in_config.accent_color, 0.5);
		}

		in_theme->set_color(SCENE_NAME(font_color), EditorStringName(Editor), in_config.font_color);
		in_theme->set_color("font_focus_color", EditorStringName(Editor), in_config.font_focus_color);
		in_theme->set_color("font_hover_color", EditorStringName(Editor), in_config.font_hover_color);
		in_theme->set_color("font_pressed_color", EditorStringName(Editor), in_config.font_pressed_color);
		in_theme->set_color("font_hover_pressed_color", EditorStringName(Editor), in_config.font_hover_pressed_color);
		in_theme->set_color("font_disabled_color", EditorStringName(Editor), in_config.font_disabled_color);
		in_theme->set_color("font_readonly_color", EditorStringName(Editor), in_config.font_readonly_color);
		in_theme->set_color("font_placeholder_color", EditorStringName(Editor), in_config.font_placeholder_color);
		in_theme->set_color("font_outline_color", EditorStringName(Editor), in_config.font_outline_color);

		in_theme->set_color("font_dark_background_color", EditorStringName(Editor), in_config.font_dark_background_color);
		in_theme->set_color("font_dark_background_focus_color", EditorStringName(Editor), in_config.font_dark_background_focus_color);
		in_theme->set_color("font_dark_background_hover_color", EditorStringName(Editor), in_config.font_dark_background_hover_color);
		in_theme->set_color("font_dark_background_pressed_color", EditorStringName(Editor), in_config.font_dark_background_pressed_color);
		in_theme->set_color("font_dark_background_hover_pressed_color", EditorStringName(Editor), in_config.font_dark_background_hover_pressed_color);

		// Icon colors.

		in_config.icon_normal_color = Color(1, 1, 1, in_config.dark_icon_and_font ? 0.85 : 0.95);
		in_config.icon_secondary_color = Color(1, 1, 1, in_config.dark_icon_and_font ? 0.6 : 0.75);
		in_config.icon_focus_color = Color(1, 1, 1);
		in_config.icon_hover_color = Color(1, 1, 1);
		in_config.icon_pressed_color = in_config.accent_color * (in_config.dark_icon_and_font ? 1.15 : 3.5);
		in_config.icon_pressed_color.a = 1.0;
		in_config.icon_disabled_color = Color(1, 1, 1, in_config.dark_icon_and_font ? 0.35 : 0.5);

		in_theme->set_color("icon_normal_color", EditorStringName(Editor), in_config.icon_normal_color);
		in_theme->set_color("icon_focus_color", EditorStringName(Editor), in_config.icon_focus_color);
		in_theme->set_color("icon_hover_color", EditorStringName(Editor), in_config.icon_hover_color);
		in_theme->set_color("icon_pressed_color", EditorStringName(Editor), in_config.icon_pressed_color);
		in_theme->set_color("icon_disabled_color", EditorStringName(Editor), in_config.icon_disabled_color);

		// Additional GUI colors.

		in_config.surface_popup_color = _get_base_color(in_config, 1.9, 0.9);
		in_config.surface_lowest_color = _get_base_color(in_config, 1.7, 0.9);
		in_config.surface_lower_color = _get_base_color(in_config, 1.1, 0.9);
		in_config.surface_low_color = _get_base_color(in_config, 0.8);
		in_config.surface_base_color = _get_base_color(in_config);
		in_config.surface_high_color = _get_base_color(in_config, -1.3, 0.8);
		in_config.surface_higher_color = _get_base_color(in_config, -1.5, 0.8);
		in_config.surface_highest_color = _get_base_color(in_config, -2.2, 0.6);

		in_config.button_normal_color = _get_base_color(in_config, -2.0, 0.85);
		in_config.button_hover_color = _get_base_color(in_config, -2.9, 0.75);
		in_config.button_pressed_color = _get_base_color(in_config, -3.2, 0.75);
		in_config.button_disabled_color = _get_base_color(in_config, -1.4, 0.75);
		in_config.button_border_normal_color = _get_base_color(in_config, -2.5, 0.75);
		in_config.button_border_hover_color = _get_base_color(in_config, -3.4, 0.75);
		in_config.button_border_pressed_color = _get_base_color(in_config, -3.7, 0.75);

		in_config.flat_button_hover_color = _get_base_color(in_config, -1.2, 0.75);
		in_config.flat_button_pressed_color = _get_base_color(in_config, -2.0, 0.75);
		in_config.flat_button_hover_pressed_color = _get_base_color(in_config, -2.4, 0.75);

		in_config.shadow_color = Color(0, 0, 0, in_config.dark_theme ? 0.3 : 0.1);
		in_config.selection_color = in_config.accent_color * Color(1, 1, 1, 0.4);
		in_config.disabled_border_color = in_config.mono_color.inverted().lerp(in_config.base_color, 0.7);
		in_config.disabled_bg_color = in_config.mono_color.inverted().lerp(in_config.base_color, 0.9);
		in_config.separator_color = in_config.dark_theme ? Color(0, 0, 0, 0.4) : Color(0, 0, 0, 0.2);

		in_theme->set_color("selection_color", EditorStringName(Editor), in_config.selection_color);
		in_theme->set_color("disabled_border_color", EditorStringName(Editor), in_config.disabled_border_color);
		in_theme->set_color("disabled_bg_color", EditorStringName(Editor), in_config.disabled_bg_color);
		in_theme->set_color("separator_color", EditorStringName(Editor), in_config.separator_color);

		// Additional editor colors.

		in_theme->set_color("box_selection_fill_color", EditorStringName(Editor), Color(0.65, 0.65, 0.65, 0.15));
		in_theme->set_color("box_selection_stroke_color", EditorStringName(Editor), Color(0.55, 0.55, 0.55, 0.55));

		in_theme->set_color("axis_x_color", EditorStringName(Editor), Color(0.96, 0.20, 0.32));
		in_theme->set_color("axis_y_color", EditorStringName(Editor), Color(0.53, 0.84, 0.01));
		in_theme->set_color("axis_z_color", EditorStringName(Editor), Color(0.16, 0.55, 0.96));
		in_theme->set_color("axis_w_color", EditorStringName(Editor), Color(0.55, 0.55, 0.55));
		in_theme->set_color("axis_view_plane_color", EditorStringName(Editor), Color(0.75, 0.75, 0.75, 0.33));

		in_theme->set_color("property_color_x", EditorStringName(Editor), in_config.dark_icon_and_font ? Color(0.88, 0.38, 0.47) : Color(0.40, 0.04, 0.09));
		in_theme->set_color("property_color_y", EditorStringName(Editor), in_config.dark_icon_and_font ? Color(0.76, 0.93, 0.40) : Color(0.27, 0.37, 0.06));
		in_theme->set_color("property_color_z", EditorStringName(Editor), in_config.dark_icon_and_font ? Color(0.42, 0.67, 0.96) : Color(0.08, 0.22, 0.38));
		in_theme->set_color("property_color_w", EditorStringName(Editor), in_config.font_color);

		// Special colors for rendering methods.

		in_theme->set_color("forward_plus_color", EditorStringName(Editor), Color::hex(0x5d8c3fff));
		in_theme->set_color("mobile_color", EditorStringName(Editor), Color::hex(0xa5557dff));
		in_theme->set_color("gl_compatibility_color", EditorStringName(Editor), Color::hex(0x5586a4ff));

		if (in_config.palette != nullptr) {
			_apply_palette(in_theme, in_config);
		}
	}

	// Constants.
	{
		// Can't save single float in theme, so using Color.
		in_theme->set_color("icon_saturation", EditorStringName(Editor), Color(in_config.icon_saturation, in_config.icon_saturation, in_config.icon_saturation));

		// Controls may rely on the scale for their internal drawing logic.
		in_theme->set_default_base_scale(EDSCALE);
		in_theme->set_constant("scale", EditorStringName(Editor), EDSCALE);

		in_theme->set_constant("thumb_size", EditorStringName(Editor), in_config.thumb_size);
		in_theme->set_constant("class_icon_size", EditorStringName(Editor), in_config.class_icon_size);
		in_theme->set_constant("gizmo_handle_scale", EditorStringName(Editor), in_config.gizmo_handle_scale);

		in_theme->set_constant("base_margin", EditorStringName(Editor), in_config.base_margin);
		in_theme->set_constant("increased_margin", EditorStringName(Editor), in_config.increased_margin);
		// The floating cards sit this far inside the window and this far apart.
		in_theme->set_constant("window_border_margin", EditorStringName(Editor), 2 * in_config.window_border_margin);

		in_theme->set_constant("dark_theme", EditorStringName(Editor), in_config.dark_theme);
	}

	// Styleboxes.
	{
		// This is the basic stylebox, used as a base for most other styleboxes (through `duplicate()`).
		in_config.base_style = EditorThemeManager::make_flat_stylebox(in_config.base_color, in_config.base_margin * 2, in_config.base_margin * 2, in_config.base_margin * 2, in_config.base_margin * 2, in_config.corner_radius);

		in_config.focus_style = in_config.base_style->duplicate();
		in_config.focus_style->set_draw_center(false);
		in_config.focus_style->set_border_color(in_config.accent_color * Color(1, 1, 1, 0.8));
		in_config.focus_style->set_border_width_all(2);

		in_config.base_empty_style = EditorThemeManager::make_empty_stylebox();

		in_config.base_empty_wide_style = EditorThemeManager::make_empty_stylebox();
		// Ensure minimum margin for wide flat buttons otherwise the topbar looks broken.
		float base_empty_wide_margin = MAX(in_config.base_margin, 4.0);
		in_config.base_empty_wide_style->set_content_margin_individual(EDSCALE_RND(base_empty_wide_margin * 2), EDSCALE_RND(base_empty_wide_margin), EDSCALE_RND(base_empty_wide_margin * 2), EDSCALE_RND(base_empty_wide_margin));

		// Button styles.
		{
			in_config.widget_margin = Vector2(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin));

			in_config.button_style = in_config.base_style->duplicate();
			in_config.button_style->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin));
			in_config.button_style->set_bg_color(in_config.button_normal_color);
			in_config.button_style->set_border_width_all(EDSCALE_RND(1));
			in_config.button_style->set_shadow_color(in_config.dark_theme ? Color(0, 0, 0, 0.005) : Color(1, 1, 1, 0.005));
			in_config.button_style->set_shadow_size(EDSCALE_RND(8));
			in_config.button_style->set_shadow_offset(Vector2(0, EDSCALE_RND(4)));
			if (in_config.draw_extra_borders) {
				in_config.button_style->set_border_color(in_config.extra_border_color_1);
			} else {
				in_config.button_style->set_border_color(in_config.button_border_normal_color);
			}

			in_config.button_style_disabled = in_config.button_style->duplicate();
			in_config.button_style_disabled->set_bg_color(in_config.button_disabled_color);
			if (in_config.draw_extra_borders) {
				in_config.button_style_disabled->set_border_color(in_config.extra_border_color_2 * Color(1, 1, 1, 0.5));
			} else {
				in_config.button_style_disabled->set_border_width_all(0);
			}

			in_config.button_style_pressed = in_config.button_style->duplicate();
			in_config.button_style_pressed->set_bg_color(in_config.button_pressed_color);
			if (in_config.draw_extra_borders) {
				in_config.button_style_pressed->set_border_color(in_config.extra_border_color_1);
			} else {
				in_config.button_style_pressed->set_border_color(in_config.button_border_pressed_color);
			}

			in_config.button_style_hover = in_config.button_style->duplicate();
			in_config.button_style_hover->set_bg_color(in_config.button_hover_color);
			if (in_config.draw_extra_borders) {
				in_config.button_style_pressed->set_border_color(in_config.extra_border_color_1);
			} else {
				in_config.button_style_hover->set_border_color(in_config.button_border_hover_color);
			}

			in_config.flat_button_hover = in_config.base_style->duplicate();
			in_config.flat_button_hover->set_bg_color(in_config.flat_button_hover_color);
			// This affects buttons in Tree so top and bottom margins should be kept low.
			in_config.flat_button_hover->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin));
			if (in_config.draw_extra_borders) {
				in_config.button_style_hover->set_border_color(in_config.extra_border_color_1);
			}

			in_config.flat_button_pressed = in_config.flat_button_hover->duplicate();
			in_config.flat_button_pressed->set_bg_color(in_config.flat_button_pressed_color);
			if (in_config.draw_extra_borders) {
				in_config.flat_button_pressed->set_border_color(in_config.extra_border_color_1);
			}

			in_config.flat_button_hover_pressed = in_config.flat_button_hover->duplicate();
			in_config.flat_button_hover_pressed->set_bg_color(in_config.flat_button_hover_pressed_color);
			if (in_config.draw_extra_borders) {
				in_config.flat_button_hover_pressed->set_border_color(in_config.extra_border_color_1);
			}

			in_config.flat_button = in_config.flat_button_hover->duplicate();
			in_config.flat_button->set_draw_center(false);
		}

		// Windows and popups.
		{
			in_config.popup_panel_style = in_config.base_style->duplicate();
			in_config.popup_panel_style->set_bg_color(in_config.surface_popup_color);
			in_config.popup_panel_style->set_shadow_color(Color(0, 0, 0, 0.3));
			in_config.popup_panel_style->set_shadow_size(EDSCALE_RND(in_config.base_margin * 0.75));
			in_config.popup_panel_style->set_content_margin_all(EDSCALE_RND(in_config.popup_margin));
			in_config.popup_panel_style->set_corner_radius_all(0);
			if (in_config.draw_extra_borders) {
				in_config.popup_panel_style->set_border_width_all(EDSCALE_RND(1));
				in_config.popup_panel_style->set_border_color(in_config.extra_border_color_2);
			}

			in_config.window_style = in_config.base_style->duplicate();
			in_config.window_style->set_content_margin_all(in_config.popup_margin);
			in_config.window_style->set_shadow_color(in_config.shadow_color);
			in_config.window_style->set_shadow_size(EDSCALE_RND(4));
			in_config.window_style->set_border_color(in_config.base_color);
			in_config.window_style->set_border_width(SIDE_TOP, EDSCALE_RND(24));
			in_config.window_style->set_expand_margin(SIDE_TOP, EDSCALE_RND(24));
			in_config.window_style->set_corner_radius_all(0);

			in_config.window_complex_style = in_config.window_style->duplicate();
			in_config.window_complex_style->set_bg_color(in_config.surface_lowest_color);

			in_config.dialog_style = in_config.base_style->duplicate();
			in_config.dialog_style->set_content_margin_all(in_config.popup_margin);
			in_config.dialog_style->set_corner_radius_all(0);
		}

		// Panels.
		{
			in_config.panel_container_style = in_config.button_style->duplicate();
			in_config.panel_container_style->set_draw_center(false);
			in_config.panel_container_style->set_border_width_all(0);

			// Content panel for tabs and similar containers.

			// Compensate for the border.
			const int content_panel_margin = EDSCALE_RND(in_config.base_margin) + in_config.border_width;

			in_config.content_panel_style = in_config.base_style->duplicate();
			in_config.content_panel_style->set_border_color(in_config.dark_color_3);
			in_config.content_panel_style->set_border_width_all(in_config.border_width);
			in_config.content_panel_style->set_border_width(Side::SIDE_TOP, 0);
			in_config.content_panel_style->set_corner_radius(CORNER_TOP_LEFT, 0);
			in_config.content_panel_style->set_corner_radius(CORNER_TOP_RIGHT, 0);
			in_config.content_panel_style->set_content_margin_individual(content_panel_margin, content_panel_margin * 2, content_panel_margin, content_panel_margin);

			in_config.tab_container_style = in_config.base_style->duplicate();
			in_config.tab_container_style->set_content_margin_all(EDSCALE_RND(in_config.increased_margin));
			in_config.tab_container_style->set_corner_radius_individual(0, 0, EDSCALE_RND(in_config.corner_radius), EDSCALE_RND(in_config.corner_radius));

			in_config.foreground_panel = in_config.tab_container_style->duplicate();
			in_config.foreground_panel->set_corner_radius(CORNER_TOP_LEFT, in_config.tab_container_style->get_corner_radius(CORNER_BOTTOM_LEFT));
			in_config.foreground_panel->set_corner_radius(CORNER_TOP_RIGHT, in_config.tab_container_style->get_corner_radius(CORNER_BOTTOM_RIGHT));

			// Trees and similarly inset panels.

			in_config.tree_panel_style = in_config.base_style->duplicate();
			// Make Trees easier to distinguish from other controls by using a darker background color.
			in_config.tree_panel_style->set_bg_color(in_config.dark_color_1.lerp(in_config.dark_color_2, 0.5));
			if (in_config.draw_extra_borders) {
				in_config.tree_panel_style->set_border_width_all(EDSCALE_RND(1));
				in_config.tree_panel_style->set_border_color(in_config.extra_border_color_2);
			} else {
				in_config.tree_panel_style->set_border_color(in_config.dark_color_3);
			}
		}
	}
}

void ThemeModern::populate_standard_styles(const Ref<EditorTheme> &in_theme, EditorThemeManager::ThemeConfiguration &in_config) {
	// Panels.
	{
		// Panel.
		in_theme->set_stylebox(SCENE_NAME(panel), "Panel", EditorThemeManager::make_flat_stylebox(in_config.dark_color_1, 8, 4, 8, 4, in_config.corner_radius));

		// PanelContainer.
		in_theme->set_stylebox(SCENE_NAME(panel), "PanelContainer", in_config.base_empty_wide_style);

		// TooltipPanel & TooltipLabel.
		{
			// TooltipPanel is also used for custom tooltips, while TooltipLabel
			// is only relevant for default tooltips.

			in_theme->set_stylebox(CoreStringName(normal), "TooltipLabel", in_config.base_empty_style);
			in_theme->set_color(SCENE_NAME(font_color), "TooltipLabel", in_config.font_hover_color);
			in_theme->set_color("font_shadow_color", "TooltipLabel", Color(1, 1, 1, 0));

			Ref<StyleBoxFlat> tooltip_style = in_config.base_style->duplicate();
			tooltip_style->set_bg_color(in_config.surface_popup_color);
			tooltip_style->set_corner_radius_all(0);
			if (in_config.draw_extra_borders) {
				tooltip_style->set_border_width_all(EDSCALE_RND(1));
				tooltip_style->set_border_color(in_config.extra_border_color_2);
			}
			in_theme->set_stylebox(SCENE_NAME(panel), "TooltipPanel", tooltip_style);
		}

		// PopupPanel
		Ref<StyleBoxFlat> popup_panel_style = in_config.base_style->duplicate();
		popup_panel_style->set_bg_color(in_config.surface_popup_color);
		popup_panel_style->set_shadow_color(Color(0, 0, 0, 0.3));
		popup_panel_style->set_shadow_size(EDSCALE_RND(in_config.base_margin * 0.75));
		popup_panel_style->set_content_margin_all(in_config.popup_margin);
		popup_panel_style->set_corner_radius_all(0);
		if (in_config.draw_extra_borders) {
			popup_panel_style->set_border_width_all(EDSCALE_RND(1));
			popup_panel_style->set_border_color(in_config.extra_border_color_2);
		}
		in_theme->set_stylebox(SCENE_NAME(panel), "PopupPanel", in_config.popup_panel_style);
	}

	// Buttons.
	{
		// Button.

		in_theme->set_stylebox(CoreStringName(normal), "Button", in_config.button_style);
		in_theme->set_stylebox(SCENE_NAME(hover), "Button", in_config.button_style_hover);
		in_theme->set_stylebox(SCENE_NAME(pressed), "Button", in_config.button_style_pressed);
		in_theme->set_stylebox("hover_pressed", "Button", in_config.button_style_pressed);
		in_theme->set_stylebox("focus", "Button", in_config.focus_style);
		in_theme->set_stylebox("disabled", "Button", in_config.button_style_disabled);

		in_theme->set_stylebox("normal_mirrored", "Button", in_config.button_style);
		in_theme->set_stylebox("hover_mirrored", "Button", in_config.button_style_hover);
		in_theme->set_stylebox("pressed_mirrored", "Button", in_config.button_style_pressed);
		in_theme->set_stylebox("hover_pressed_mirrored", "Button", in_config.button_style_pressed);
		in_theme->set_stylebox("disabled_mirrored", "Button", in_config.button_style_disabled);

		in_theme->set_color(SCENE_NAME(font_color), "Button", in_config.font_color);
		in_theme->set_color("font_hover_color", "Button", in_config.font_hover_color);
		in_theme->set_color("font_hover_pressed_color", "Button", in_config.font_hover_pressed_color);
		in_theme->set_color("font_focus_color", "Button", in_config.font_focus_color);
		in_theme->set_color("font_pressed_color", "Button", in_config.font_pressed_color);
		in_theme->set_color("font_disabled_color", "Button", in_config.font_disabled_color);
		in_theme->set_color("font_outline_color", "Button", in_config.font_outline_color);

		in_theme->set_color("icon_normal_color", "Button", in_config.icon_normal_color);
		in_theme->set_color("icon_hover_color", "Button", in_config.icon_hover_color);
		in_theme->set_color("icon_focus_color", "Button", in_config.icon_focus_color);
		in_theme->set_color("icon_hover_pressed_color", "Button", in_config.icon_pressed_color);
		in_theme->set_color("icon_pressed_color", "Button", in_config.icon_pressed_color);
		in_theme->set_color("icon_disabled_color", "Button", in_config.icon_disabled_color);

		in_theme->set_constant("h_separation", "Button", EDSCALE_RND(4));
		in_theme->set_constant("outline_size", "Button", 0);

		in_theme->set_constant("outline_size", "Button", 0);
		in_theme->set_constant("align_to_largest_stylebox", "Button", 1); // Enabled.

#ifdef ANDROID_ENABLED
		// Use a larger click margin on the Android editor to improve touchscreen usability.
		const int click_margin = Math::round(4 * EDSCALE);
#else
		const int click_margin = Math::round(2 * EDSCALE);
#endif
		in_theme->set_constant("click_margin", "BaseButton", click_margin);

		// MenuBar.

		in_theme->set_stylebox(CoreStringName(normal), "MenuBar", in_config.button_style);
		in_theme->set_stylebox(SCENE_NAME(hover), "MenuBar", in_config.button_style_hover);
		in_theme->set_stylebox(SCENE_NAME(pressed), "MenuBar", in_config.button_style_pressed);
		in_theme->set_stylebox("disabled", "MenuBar", in_config.button_style_disabled);

		in_theme->set_color(SCENE_NAME(font_color), "MenuBar", in_config.font_color);
		in_theme->set_color("font_hover_color", "MenuBar", in_config.font_hover_color);
		in_theme->set_color("font_hover_pressed_color", "MenuBar", in_config.font_hover_pressed_color);
		in_theme->set_color("font_focus_color", "MenuBar", in_config.font_focus_color);
		in_theme->set_color("font_pressed_color", "MenuBar", in_config.font_pressed_color);
		in_theme->set_color("font_disabled_color", "MenuBar", in_config.font_disabled_color);
		in_theme->set_color("font_outline_color", "MenuBar", in_config.font_outline_color);

		in_theme->set_constant("h_separation", "MenuBar", EDSCALE_RND(4));
		in_theme->set_constant("outline_size", "MenuBar", 0);

		// OptionButton.

		in_theme->set_icon("arrow", "OptionButton", in_theme->get_icon(CACHED_NAME("GuiOptionArrow"), EditorStringName(EditorIcons)));
		in_theme->set_constant("arrow_margin", "OptionButton", EDSCALE_RND(in_config.base_margin * 2));
		in_theme->set_constant("modulate_arrow", "OptionButton", true);
		in_theme->set_constant("h_separation", "OptionButton", EDSCALE_RND(4));

		// CheckButton.

		in_theme->set_stylebox(CoreStringName(normal), "CheckButton", in_config.panel_container_style);
		in_theme->set_stylebox(SCENE_NAME(pressed), "CheckButton", in_config.panel_container_style);
		in_theme->set_stylebox("disabled", "CheckButton", in_config.panel_container_style);
		in_theme->set_stylebox(SCENE_NAME(hover), "CheckButton", in_config.panel_container_style);
		in_theme->set_stylebox("hover_pressed", "CheckButton", in_config.panel_container_style);

		in_theme->set_stylebox("normal_mirrored", "CheckButton", in_config.panel_container_style);
		in_theme->set_stylebox("pressed_mirrored", "CheckButton", in_config.panel_container_style);
		in_theme->set_stylebox("disabled_mirrored", "CheckButton", in_config.panel_container_style);
		in_theme->set_stylebox("hover_mirrored", "CheckButton", in_config.panel_container_style);
		in_theme->set_stylebox("hover_pressed_mirrored", "CheckButton", in_config.panel_container_style);

		in_theme->set_icon("checked", "CheckButton", in_theme->get_icon(CACHED_NAME("GuiToggleOn"), EditorStringName(EditorIcons)));
		in_theme->set_icon("checked_disabled", "CheckButton", in_theme->get_icon(CACHED_NAME("GuiToggleOnDisabled"), EditorStringName(EditorIcons)));
		in_theme->set_icon("unchecked", "CheckButton", in_theme->get_icon(CACHED_NAME("GuiToggleOff"), EditorStringName(EditorIcons)));
		in_theme->set_icon("unchecked_disabled", "CheckButton", in_theme->get_icon(CACHED_NAME("GuiToggleOffDisabled"), EditorStringName(EditorIcons)));

		in_theme->set_icon("checked_mirrored", "CheckButton", in_theme->get_icon(CACHED_NAME("GuiToggleOnMirrored"), EditorStringName(EditorIcons)));
		in_theme->set_icon("checked_disabled_mirrored", "CheckButton", in_theme->get_icon(CACHED_NAME("GuiToggleOnDisabledMirrored"), EditorStringName(EditorIcons)));
		in_theme->set_icon("unchecked_mirrored", "CheckButton", in_theme->get_icon(CACHED_NAME("GuiToggleOffMirrored"), EditorStringName(EditorIcons)));
		in_theme->set_icon("unchecked_disabled_mirrored", "CheckButton", in_theme->get_icon(CACHED_NAME("GuiToggleOffDisabledMirrored"), EditorStringName(EditorIcons)));

		in_theme->set_constant("h_separation", "CheckButton", EDSCALE_RND(8));
		in_theme->set_constant("check_v_offset", "CheckButton", 0);
		in_theme->set_constant("outline_size", "CheckButton", 0);

		// CheckBox.
		{
			Ref<StyleBoxFlat> checkbox_style = in_config.panel_container_style->duplicate();
			checkbox_style->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin));
			Ref<StyleBoxFlat> checkbox_style_normal = checkbox_style->duplicate();
			checkbox_style_normal->set_draw_center(false);

			in_theme->set_stylebox(CoreStringName(normal), "CheckBox", checkbox_style_normal);
			in_theme->set_stylebox(SCENE_NAME(pressed), "CheckBox", checkbox_style);
			in_theme->set_stylebox("disabled", "CheckBox", checkbox_style);
			in_theme->set_stylebox(SCENE_NAME(hover), "CheckBox", checkbox_style);
			in_theme->set_stylebox("hover_pressed", "CheckBox", checkbox_style);

			in_theme->set_stylebox("normal_mirrored", "CheckBox", checkbox_style_normal);
			in_theme->set_stylebox("pressed_mirrored", "CheckBox", checkbox_style);
			in_theme->set_stylebox("disabled_mirrored", "CheckBox", checkbox_style);
			in_theme->set_stylebox("hover_mirrored", "CheckBox", checkbox_style);
			in_theme->set_stylebox("hover_pressed_mirrored", "CheckBox", checkbox_style);

			in_theme->set_icon("checked", "CheckBox", in_theme->get_icon(CACHED_NAME("GuiChecked"), EditorStringName(EditorIcons)));

			in_theme->set_icon("unchecked", "CheckBox", in_theme->get_icon(CACHED_NAME("GuiUnchecked"), EditorStringName(EditorIcons)));
			in_theme->set_icon("radio_checked", "CheckBox", in_theme->get_icon(CACHED_NAME("GuiRadioChecked"), EditorStringName(EditorIcons)));
			in_theme->set_icon("radio_unchecked", "CheckBox", in_theme->get_icon(CACHED_NAME("GuiRadioUnchecked"), EditorStringName(EditorIcons)));
			in_theme->set_icon("checked_disabled", "CheckBox", in_theme->get_icon(CACHED_NAME("GuiCheckedDisabled"), EditorStringName(EditorIcons)));
			in_theme->set_icon("unchecked_disabled", "CheckBox", in_theme->get_icon(CACHED_NAME("GuiUncheckedDisabled"), EditorStringName(EditorIcons)));
			in_theme->set_icon("radio_checked_disabled", "CheckBox", in_theme->get_icon(CACHED_NAME("GuiRadioCheckedDisabled"), EditorStringName(EditorIcons)));
			in_theme->set_icon("radio_unchecked_disabled", "CheckBox", in_theme->get_icon(CACHED_NAME("GuiRadioUncheckedDisabled"), EditorStringName(EditorIcons)));

			in_theme->set_constant("h_separation", "CheckBox", EDSCALE_RND(8));
			in_theme->set_constant("check_v_offset", "CheckBox", 0);
			in_theme->set_constant("outline_size", "CheckBox", 0);
		}

		// LinkButton.

		in_theme->set_stylebox("focus", "LinkButton", in_config.base_empty_style);

		in_theme->set_color(SCENE_NAME(font_color), "LinkButton", in_config.font_color);
		in_theme->set_color("font_hover_color", "LinkButton", in_config.font_hover_color);
		in_theme->set_color("font_hover_pressed_color", "LinkButton", in_config.font_hover_pressed_color);
		in_theme->set_color("font_focus_color", "LinkButton", in_config.font_focus_color);
		in_theme->set_color("font_pressed_color", "LinkButton", in_config.font_pressed_color);
		in_theme->set_color("font_disabled_color", "LinkButton", in_config.font_disabled_color);
		in_theme->set_color("font_outline_color", "LinkButton", in_config.font_outline_color);

		in_theme->set_constant("outline_size", "LinkButton", 0);
	}

	// Tree & ItemList.
	{
		// Tree.
		{
			// Use empty stylebox for trees to avoid drawing unnecessary borders in docks.
			Ref<StyleBoxEmpty> style_tree_panel = in_config.base_empty_style->duplicate();
			style_tree_panel->set_content_margin_individual(EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2));

			Ref<StyleBoxFlat> style_button_pressed = in_config.flat_button_pressed->duplicate();
			style_button_pressed->set_content_margin_individual(in_config.base_margin, 0, in_config.base_margin, 0);

			in_theme->set_icon("checked", "Tree", in_theme->get_icon(CACHED_NAME("GuiChecked"), EditorStringName(EditorIcons)));
			in_theme->set_icon("checked_disabled", "Tree", in_theme->get_icon(CACHED_NAME("GuiCheckedDisabled"), EditorStringName(EditorIcons)));
			in_theme->set_icon("indeterminate", "Tree", in_theme->get_icon(CACHED_NAME("GuiIndeterminate"), EditorStringName(EditorIcons)));
			in_theme->set_icon("indeterminate_disabled", "Tree", in_theme->get_icon(CACHED_NAME("GuiIndeterminateDisabled"), EditorStringName(EditorIcons)));
			in_theme->set_icon("unchecked", "Tree", in_theme->get_icon(CACHED_NAME("GuiUnchecked"), EditorStringName(EditorIcons)));
			in_theme->set_icon("unchecked_disabled", "Tree", in_theme->get_icon(CACHED_NAME("GuiUncheckedDisabled"), EditorStringName(EditorIcons)));
			in_theme->set_icon("arrow", "Tree", in_theme->get_icon(CACHED_NAME("GuiTreeArrowDown"), EditorStringName(EditorIcons)));
			in_theme->set_icon("arrow_collapsed", "Tree", in_theme->get_icon(CACHED_NAME("GuiTreeArrowRight"), EditorStringName(EditorIcons)));
			in_theme->set_icon("arrow_collapsed_mirrored", "Tree", in_theme->get_icon(CACHED_NAME("GuiTreeArrowLeft"), EditorStringName(EditorIcons)));
			in_theme->set_icon("updown", "Tree", in_theme->get_icon(CACHED_NAME("GuiTreeUpdown"), EditorStringName(EditorIcons)));
			in_theme->set_icon("select_arrow", "Tree", in_theme->get_icon(CACHED_NAME("GuiDropdown"), EditorStringName(EditorIcons)));

			in_theme->set_stylebox(SCENE_NAME(panel), "Tree", style_tree_panel);
			in_theme->set_stylebox("focus", "Tree", in_config.focus_style);
			in_theme->set_stylebox("button_pressed", "Tree", style_button_pressed);
			in_theme->set_stylebox("custom_button", "Tree", in_config.flat_button);
			in_theme->set_stylebox("custom_button_pressed", "Tree", style_button_pressed);

			in_theme->set_color("custom_button_font_highlight", "Tree", in_config.font_hover_color);
			in_theme->set_color(SCENE_NAME(font_color), "Tree", in_config.font_color);
			in_theme->set_color("font_hovered_color", "Tree", in_config.font_hover_color);
			in_theme->set_color("font_hovered_dimmed_color", "Tree", in_config.font_hover_color);
			in_theme->set_color("font_hovered_selected_color", "Tree", in_config.mono_color_font);
			in_theme->set_color("font_selected_color", "Tree", in_config.mono_color_font);
			in_theme->set_color("font_disabled_color", "Tree", in_config.font_disabled_color);
			in_theme->set_color("font_outline_color", "Tree", in_config.font_outline_color);
			in_theme->set_color("title_button_color", "Tree", in_config.font_color);

			int tree_v_sep = in_config.enable_touch_optimizations ? (in_config.separation_margin * 0.9) : Math::pow(EDSCALE_RND(in_config.base_margin * 0.175), 3);
			in_theme->set_constant("v_separation", "Tree", tree_v_sep);
			in_theme->set_constant("h_separation", "Tree", EDSCALE_RND(in_config.base_margin * 2));
			in_theme->set_constant("guide_width", "Tree", in_config.border_width);
			in_theme->set_constant("item_margin", "Tree", EDSCALE_RND(MAX(3 * in_config.increased_margin, 12)));
			in_theme->set_constant("inner_item_margin_top", "Tree", EDSCALE_RND(in_config.base_margin));
			in_theme->set_constant("inner_item_margin_bottom", "Tree", EDSCALE_RND(in_config.base_margin));
			in_theme->set_constant("inner_item_margin_left", "Tree", EDSCALE_RND(in_config.base_margin));
			in_theme->set_constant("inner_item_margin_right", "Tree", EDSCALE_RND(in_config.base_margin));
			in_theme->set_constant("check_h_separation", "Tree", EDSCALE_RND(in_config.base_margin * 2));
			in_theme->set_constant("icon_h_separation", "Tree", EDSCALE_RND(in_config.base_margin * 2));
			in_theme->set_constant("button_margin", "Tree", EDSCALE_RND(in_config.base_margin));
			in_theme->set_constant("dragging_unfold_wait_msec", "Tree", in_config.dragging_hover_wait_msec);
			in_theme->set_constant("scroll_max_sticky_items", "Tree", in_config.max_sticky_tree_items);
			in_theme->set_constant("scroll_border", "Tree", EDSCALE_RND(40));
			in_theme->set_constant("scroll_speed", "Tree", 12);
			in_theme->set_constant("outline_size", "Tree", 0);
			in_theme->set_constant("scrollbar_margin_left", "Tree", 0);
			in_theme->set_constant("scrollbar_margin_top", "Tree", 0);
			in_theme->set_constant("scrollbar_margin_right", "Tree", 0);
			in_theme->set_constant("scrollbar_margin_bottom", "Tree", 0);
			in_theme->set_constant("scrollbar_h_separation", "Tree", EDSCALE_RND(1));
			in_theme->set_constant("scrollbar_v_separation", "Tree", EDSCALE_RND(1));

			Color relationship_line_color = in_config.mono_color * Color(1, 1, 1, in_config.relationship_line_opacity);
			Color highlight_line_color = in_config.mono_color * Color(1, 1, 1, in_config.relationship_line_opacity * 2);

			int draw_relationship_lines = 0;
			int relationship_line_width = 0;
			int highlighted_line_width = MAX(1, EDSCALE_RND(1));
			if (in_config.draw_relationship_lines == EditorThemeManager::RELATIONSHIP_ALL) {
				draw_relationship_lines = 1;
				relationship_line_width = 1;
			} else if (in_config.draw_relationship_lines == EditorThemeManager::RELATIONSHIP_SELECTED_ONLY) {
				draw_relationship_lines = 1;
			}

			in_theme->set_constant("draw_guides", "Tree", 0);
			in_theme->set_constant("draw_relationship_lines", "Tree", draw_relationship_lines && in_config.relationship_line_opacity >= 0.01);
			in_theme->set_constant("relationship_line_width", "Tree", relationship_line_width);
			in_theme->set_constant("parent_hl_line_width", "Tree", highlighted_line_width);
			in_theme->set_constant("children_hl_line_width", "Tree", 1);
			in_theme->set_constant("parent_hl_line_margin", "Tree", 4);
			in_theme->set_color("relationship_line_color", "Tree", relationship_line_color);
			in_theme->set_color("parent_hl_line_color", "Tree", highlight_line_color);
			in_theme->set_color("children_hl_line_color", "Tree", relationship_line_color);
			in_theme->set_color("drop_on_item_color", "Tree", in_config.accent_color);
			in_theme->set_color("drop_position_color", "Tree", in_config.mono_color * Color(1, 1, 1, 0.9));
			in_theme->set_color("guide_color", "Tree", Color(1, 1, 1, 0));
			in_theme->set_color("scroll_hint_color", "Tree", Color(0, 0, 0, in_config.dark_theme ? 1.0 : 0.5));

			Ref<StyleBoxFlat> style_tree_hover = in_config.flat_button_hover->duplicate();
			style_tree_hover->set_content_margin_all(0);
			// A row sits straight in an island, so its corner shares the island's center.
			const int row_radius = EDSCALE_RND(EditorMetrics::CARD_RADIUS);
			style_tree_hover->set_corner_radius_all(row_radius);

			in_theme->set_stylebox("button_hover", "Tree", style_tree_hover);
			in_theme->set_stylebox("hovered", "Tree", style_tree_hover);
			in_theme->set_stylebox("hovered_dimmed", "Tree", style_tree_hover);
			in_theme->set_stylebox("custom_button_hover", "Tree", style_tree_hover);

			Ref<StyleBoxFlat> style_tree_selected = in_config.flat_button_pressed->duplicate();
			style_tree_selected->set_content_margin_all(0);
			style_tree_selected->set_corner_radius_all(row_radius);

			in_theme->set_stylebox("selected", "Tree", style_tree_selected);
			in_theme->set_stylebox("selected_focus", "Tree", in_config.focus_style);

			Ref<StyleBoxFlat> style_tree_hovered_selected = in_config.flat_button_hover_pressed->duplicate();
			style_tree_hovered_selected->set_content_margin_all(0);
			style_tree_hovered_selected->set_corner_radius_all(row_radius);

			in_theme->set_stylebox("hovered_selected", "Tree", style_tree_hovered_selected);
			in_theme->set_stylebox("hovered_selected_focus", "Tree", in_config.focus_style);

			// Cursor is drawn on top of the item so it needs to be transparent.
			Ref<StyleBoxFlat> style_tree_cursor = in_config.base_style->duplicate();
			style_tree_cursor->set_bg_color(in_config.mono_color * Color(1, 1, 1, 0.04));

			Ref<StyleBoxFlat> style_tree_title = in_config.base_style->duplicate();
			style_tree_title->set_bg_color(in_config.surface_lower_color);
			// Use a transparent border to separate rounded column titles.
			style_tree_title->set_border_color(Color(in_config.surface_lower_color, 0));
			style_tree_title->set_border_width(SIDE_LEFT, MAX(1, EDSCALE_RND(1)));
			style_tree_title->set_border_width(SIDE_RIGHT, MAX(1, EDSCALE_RND(1)));

			in_theme->set_stylebox("cursor", "Tree", style_tree_cursor);
			in_theme->set_stylebox("cursor_unfocused", "Tree", style_tree_cursor);
			in_theme->set_stylebox("title_button_normal", "Tree", style_tree_title);
			in_theme->set_stylebox("title_button_hover", "Tree", style_tree_title);
			in_theme->set_stylebox("title_button_pressed", "Tree", style_tree_title);
		}

		// ProjectList.
		{
			Ref<StyleBoxFlat> style_project_list_hover = in_config.flat_button_hover->duplicate();
			style_project_list_hover->set_bg_color(_get_base_color(in_config, -0.2, 0.75));
			style_project_list_hover->set_content_margin_all(0);

			Ref<StyleBoxFlat> style_project_list_selected = style_project_list_hover->duplicate();
			style_project_list_selected->set_bg_color(_get_base_color(in_config, -1.0, 0.75));

			Ref<StyleBoxFlat> style_project_list_hover_pressed = style_project_list_selected->duplicate();
			style_project_list_hover_pressed->set_bg_color(_get_base_color(in_config, -1.2, 0.75));

			in_theme->set_stylebox("hovered", "ProjectList", style_project_list_hover);
			in_theme->set_stylebox("selected", "ProjectList", style_project_list_selected);
			in_theme->set_stylebox("hover_pressed", "ProjectList", style_project_list_hover_pressed);
			in_theme->set_stylebox("focus", "ProjectList", in_config.focus_style);

			in_theme->set_color(SCENE_NAME(font_color), "ProjectList", in_config.font_color);
			in_theme->set_color("guide_color", "ProjectList", Color(1, 1, 1, 0));
		}

		// ItemList.
		{
			Ref<StyleBoxFlat> style_itemlist_bg = in_config.base_style->duplicate();
			style_itemlist_bg->set_content_margin_all(EDSCALE_RND(in_config.base_margin * 2));
			Ref<StyleBoxFlat> style_itemlist_cursor = in_config.base_style->duplicate();
			style_itemlist_cursor->set_bg_color(in_config.mono_color * Color(1, 1, 1, 0.04));

			in_theme->set_stylebox(SCENE_NAME(panel), "ItemList", style_itemlist_bg);
			in_theme->set_stylebox("focus", "ItemList", in_config.focus_style);
			in_theme->set_stylebox("cursor", "ItemList", style_itemlist_cursor);
			in_theme->set_stylebox("cursor_unfocused", "ItemList", style_itemlist_cursor);
			in_theme->set_stylebox("selected_focus", "ItemList", in_config.focus_style);
			in_theme->set_stylebox("selected", "ItemList", in_config.flat_button_pressed);
			in_theme->set_stylebox("hovered", "ItemList", in_config.flat_button_hover);
			in_theme->set_stylebox("hovered_selected", "ItemList", in_config.flat_button_hover_pressed);
			in_theme->set_stylebox("hovered_selected_focus", "ItemList", in_config.focus_style);
			in_theme->set_color(SCENE_NAME(font_color), "ItemList", in_config.font_color);
			in_theme->set_color("font_hovered_color", "ItemList", in_config.font_hover_color);
			in_theme->set_color("font_hovered_selected_color", "ItemList", in_config.font_hover_pressed_color);
			in_theme->set_color("font_selected_color", "ItemList", in_config.font_pressed_color);
			in_theme->set_color("font_outline_color", "ItemList", in_config.font_outline_color);
			in_theme->set_color("guide_color", "ItemList", Color(1, 1, 1, 0));
			in_theme->set_color("scroll_hint_color", "ItemList", Color(0, 0, 0, in_config.dark_theme ? 1.0 : 0.5));
			in_theme->set_constant("v_separation", "ItemList", EDSCALE_RND(in_config.base_margin * 2));
			in_theme->set_constant("h_separation", "ItemList", EDSCALE_RND(in_config.base_margin * 2));
			in_theme->set_constant("scrollbar_margin_left", "ItemList", 0);
			in_theme->set_constant("scrollbar_margin_top", "ItemList", 0);
			in_theme->set_constant("scrollbar_margin_right", "ItemList", 0);
			in_theme->set_constant("scrollbar_margin_bottom", "ItemList", 0);
			in_theme->set_constant("scrollbar_h_separation", "ItemList", EDSCALE_RND(1));
			in_theme->set_constant("icon_margin", "ItemList", EDSCALE_RND(in_config.base_margin * 2));
			in_theme->set_constant(SCENE_NAME(line_separation), "ItemList", in_config.separation_margin);
			in_theme->set_constant("outline_size", "ItemList", 0);
		}
	}

	// TabBar & TabContainer.
	{
		Ref<StyleBoxFlat> style_tab_selected = in_config.base_style->duplicate();
		style_tab_selected->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 4), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin * 4), EDSCALE_RND(in_config.base_margin * 2));
		style_tab_selected->set_corner_radius_individual(EDSCALE_RND(in_config.corner_radius), EDSCALE_RND(in_config.corner_radius), 0, 0);

		Ref<StyleBoxFlat> style_tab_focus = style_tab_selected->duplicate();
		style_tab_focus->set_bg_color(in_config.base_color);
		style_tab_focus->set_border_color(in_config.accent_color);

		Ref<StyleBoxFlat> style_tab_unselected = style_tab_selected->duplicate();
		style_tab_unselected->set_bg_color(in_config.surface_lowest_color);
		style_tab_unselected->set_border_width_all(0);

		Ref<StyleBoxFlat> style_tab_hovered = style_tab_unselected->duplicate();
		style_tab_hovered->set_bg_color(in_config.surface_base_color * Color(1, 1, 1, 0.6));

		Color drop_mark_color = in_config.dark_color_2.lerp(in_config.accent_color, 0.75);

		Ref<StyleBoxFlat> style_tabbar_background = in_config.base_style->duplicate();
		style_tabbar_background->set_bg_color(in_config.surface_lowest_color);
		style_tabbar_background->set_corner_radius(CORNER_BOTTOM_LEFT, 0);
		style_tabbar_background->set_corner_radius(CORNER_BOTTOM_RIGHT, 0);
		style_tabbar_background->set_content_margin_individual(0, 0, EDSCALE_RND(in_config.base_margin * 0.25), 0);

		in_theme->set_stylebox("tabbar_background", "TabContainer", style_tabbar_background);
		in_theme->set_stylebox("SceneTabsBackground", EditorStringName(EditorStyles), style_tabbar_background);
		in_theme->set_stylebox(SCENE_NAME(panel), "TabContainer", in_config.tab_container_style);

		in_theme->set_stylebox("tab_selected", "TabContainer", style_tab_selected);
		in_theme->set_stylebox("tab_hovered", "TabContainer", style_tab_hovered);
		in_theme->set_stylebox("tab_unselected", "TabContainer", style_tab_unselected);
		in_theme->set_stylebox("tab_disabled", "TabContainer", style_tab_unselected);
		in_theme->set_stylebox("tab_focus", "TabContainer", in_config.focus_style);
		in_theme->set_stylebox("tab_selected", "TabBar", style_tab_selected);
		in_theme->set_stylebox("tab_hovered", "TabBar", style_tab_hovered);
		in_theme->set_stylebox("tab_unselected", "TabBar", style_tab_unselected);
		in_theme->set_stylebox("tab_disabled", "TabBar", style_tab_unselected);
		in_theme->set_stylebox("tab_focus", "TabBar", in_config.focus_style);
		in_theme->set_stylebox("button_pressed", "TabBar", in_config.panel_container_style);
		in_theme->set_stylebox("button_highlight", "TabBar", in_config.panel_container_style);

		in_theme->set_color("font_selected_color", "TabContainer", in_config.font_color);
		in_theme->set_color("font_hovered_color", "TabContainer", in_config.font_hover_color);
		in_theme->set_color("font_unselected_color", "TabContainer", in_config.font_secondary_color);
		in_theme->set_color("font_disabled_color", "TabContainer", in_config.font_disabled_color * Color(1, 1, 1, 0.55));
		in_theme->set_color("font_outline_color", "TabContainer", in_config.font_outline_color);
		in_theme->set_color("font_selected_color", "TabBar", in_config.font_color);
		in_theme->set_color("font_hovered_color", "TabBar", in_config.font_hover_color);
		in_theme->set_color("font_unselected_color", "TabBar", in_config.font_secondary_color);
		in_theme->set_color("font_disabled_color", "TabBar", in_config.font_disabled_color * Color(1, 1, 1, 0.55));
		in_theme->set_color("font_outline_color", "TabBar", in_config.font_outline_color);
		in_theme->set_color("drop_mark_color", "TabContainer", drop_mark_color);
		in_theme->set_color("drop_mark_color", "TabBar", drop_mark_color);

		in_theme->set_color("icon_selected_color", "TabContainer", in_config.icon_normal_color);
		in_theme->set_color("icon_hovered_color", "TabContainer", in_config.icon_hover_color);
		in_theme->set_color("icon_unselected_color", "TabContainer", in_config.icon_secondary_color);
		in_theme->set_color("icon_disabled_color", "TabContainer", in_config.icon_disabled_color * Color(1, 1, 1, 0.55));
		in_theme->set_color("icon_selected_color", "TabBar", in_config.icon_normal_color);
		in_theme->set_color("icon_hovered_color", "TabBar", in_config.icon_hover_color);
		in_theme->set_color("icon_unselected_color", "TabBar", in_config.icon_secondary_color);
		in_theme->set_color("icon_disabled_color", "TabBar", in_config.icon_disabled_color * Color(1, 1, 1, 0.55));

		in_theme->set_icon("menu", "TabContainer", in_theme->get_icon(CACHED_NAME("GuiTabMenu"), EditorStringName(EditorIcons)));
		in_theme->set_icon("menu_highlight", "TabContainer", in_theme->get_icon(CACHED_NAME("GuiTabMenuHl"), EditorStringName(EditorIcons)));
		in_theme->set_icon("close", "TabBar", in_theme->get_icon(CACHED_NAME("GuiClose"), EditorStringName(EditorIcons)));
		in_theme->set_icon("increment", "TabContainer", in_theme->get_icon(CACHED_NAME("GuiScrollArrowRight"), EditorStringName(EditorIcons)));
		in_theme->set_icon("decrement", "TabContainer", in_theme->get_icon(CACHED_NAME("GuiScrollArrowLeft"), EditorStringName(EditorIcons)));
		in_theme->set_icon("increment", "TabBar", in_theme->get_icon(CACHED_NAME("GuiScrollArrowRight"), EditorStringName(EditorIcons)));
		in_theme->set_icon("decrement", "TabBar", in_theme->get_icon(CACHED_NAME("GuiScrollArrowLeft"), EditorStringName(EditorIcons)));
		in_theme->set_icon("increment_highlight", "TabBar", in_theme->get_icon(CACHED_NAME("GuiScrollArrowRightHl"), EditorStringName(EditorIcons)));
		in_theme->set_icon("decrement_highlight", "TabBar", in_theme->get_icon(CACHED_NAME("GuiScrollArrowLeftHl"), EditorStringName(EditorIcons)));
		in_theme->set_icon("increment_highlight", "TabContainer", in_theme->get_icon(CACHED_NAME("GuiScrollArrowRightHl"), EditorStringName(EditorIcons)));
		in_theme->set_icon("decrement_highlight", "TabContainer", in_theme->get_icon(CACHED_NAME("GuiScrollArrowLeftHl"), EditorStringName(EditorIcons)));
		in_theme->set_icon("drop_mark", "TabContainer", in_theme->get_icon(CACHED_NAME("GuiTabDropMark"), EditorStringName(EditorIcons)));
		in_theme->set_icon("drop_mark", "TabBar", in_theme->get_icon(CACHED_NAME("GuiTabDropMark"), EditorStringName(EditorIcons)));

		in_theme->set_constant("side_margin", "TabContainer", 0);
		in_theme->set_constant("outline_size", "TabContainer", 0);
		in_theme->set_constant("h_separation", "TabBar", EDSCALE_RND(4));
		in_theme->set_constant("outline_size", "TabBar", 0);
		in_theme->set_constant("hover_switch_wait_msec", "TabBar", in_config.dragging_hover_wait_msec);
	}

	// Separators.
	{
		Ref<StyleBoxLine> style_h_separator = EditorThemeManager::make_line_stylebox(in_config.separator_color, EDSCALE_RND(2), EDSCALE_RND(in_config.base_margin * -1), EDSCALE_RND(in_config.base_margin * -1));
		in_theme->set_stylebox("separator", "HSeparator", style_h_separator);

		Ref<StyleBoxLine> style_v_separator = style_h_separator->duplicate();
		style_v_separator->set_vertical(true);
		in_theme->set_stylebox("separator", "VSeparator", style_v_separator);

		in_theme->set_constant("separation", "Separator", EDSCALE_RND(in_config.base_margin * 2));
	}

	// LineEdit & TextEdit.
	{
		Ref<StyleBoxFlat> text_editor_style = in_config.base_style->duplicate();
		text_editor_style->set_bg_color(in_config.surface_lower_color);
		text_editor_style->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND((in_config.base_margin * 0.75) + 1), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND((in_config.base_margin * 0.75) + 1));
		if (in_config.palette != nullptr) {
			// Every palette draws a field with its own edge, whatever the extra borders setting says.
			text_editor_style->set_border_width_all(EDSCALE_RND(1));
			text_editor_style->set_border_color(in_config.palette->control_edge);
		} else if (in_config.draw_extra_borders) {
			text_editor_style->set_border_width_all(EDSCALE_RND(1));
			text_editor_style->set_border_color(in_config.extra_border_color_1);
		}

		Ref<StyleBoxFlat> text_editor_disabled_style = text_editor_style->duplicate();
		// Using transparent background for readonly otherwise it looks bad in the master audio bus.
		text_editor_disabled_style->set_bg_color(in_config.dark_theme ? Color(0, 0, 0, 0.2) : Color(1, 1, 1, 0.5));

		// LineEdit.

		in_theme->set_stylebox(CoreStringName(normal), "LineEdit", text_editor_style);
		in_theme->set_stylebox("focus", "LineEdit", in_config.focus_style);
		in_theme->set_stylebox("read_only", "LineEdit", text_editor_disabled_style);

		in_theme->set_icon("clear", "LineEdit", in_theme->get_icon(CACHED_NAME("GuiClose"), EditorStringName(EditorIcons)));

		in_theme->set_color(SCENE_NAME(font_color), "LineEdit", in_config.font_color);
		in_theme->set_color("font_selected_color", "LineEdit", in_config.font_pressed_color);
		in_theme->set_color("font_uneditable_color", "LineEdit", in_config.font_readonly_color);
		in_theme->set_color("font_placeholder_color", "LineEdit", in_config.font_placeholder_color);
		in_theme->set_color("font_outline_color", "LineEdit", in_config.font_outline_color);
		in_theme->set_color("caret_color", "LineEdit", in_config.font_color);
		in_theme->set_color("selection_color", "LineEdit", in_config.selection_color);
		in_theme->set_color("clear_button_color", "LineEdit", in_config.font_color);
		in_theme->set_color("clear_button_color_pressed", "LineEdit", in_config.accent_color);

		in_theme->set_constant("minimum_character_width", "LineEdit", 4);
		in_theme->set_constant("outline_size", "LineEdit", 0);
		in_theme->set_constant("caret_width", "LineEdit", 1);

		// TextEdit.

		in_theme->set_stylebox(CoreStringName(normal), "TextEdit", text_editor_style);
		in_theme->set_stylebox("focus", "TextEdit", in_config.focus_style);
		in_theme->set_stylebox("read_only", "TextEdit", text_editor_disabled_style);

		in_theme->set_icon("tab", "TextEdit", in_theme->get_icon(CACHED_NAME("GuiTab"), EditorStringName(EditorIcons)));
		in_theme->set_icon("space", "TextEdit", in_theme->get_icon(CACHED_NAME("GuiSpace"), EditorStringName(EditorIcons)));

		in_theme->set_color(SCENE_NAME(font_color), "TextEdit", in_config.font_color);
		in_theme->set_color("font_readonly_color", "TextEdit", in_config.font_readonly_color);
		in_theme->set_color("font_placeholder_color", "TextEdit", in_config.font_placeholder_color);
		in_theme->set_color("font_outline_color", "TextEdit", in_config.font_outline_color);
		in_theme->set_color("caret_color", "TextEdit", in_config.font_color);
		in_theme->set_color("selection_color", "TextEdit", in_config.selection_color);

		in_theme->set_constant("line_spacing", "TextEdit", EDSCALE_RND(4));
		in_theme->set_constant("outline_size", "TextEdit", 0);
		in_theme->set_constant("caret_width", "TextEdit", 1);
	}

	// Containers.
	{
		in_theme->set_constant("separation", "BoxContainer", in_config.separation_margin);
		in_theme->set_constant("separation", "HBoxContainer", in_config.separation_margin);
		in_theme->set_constant("separation", "VBoxContainer", in_config.separation_margin);
		in_theme->set_constant("margin_left", "MarginContainer", 0);
		in_theme->set_constant("margin_top", "MarginContainer", 0);
		in_theme->set_constant("margin_right", "MarginContainer", 0);
		in_theme->set_constant("margin_bottom", "MarginContainer", 0);
		in_theme->set_constant("h_separation", "GridContainer", in_config.separation_margin);
		in_theme->set_constant("v_separation", "GridContainer", in_config.separation_margin);
		in_theme->set_constant("h_separation", "FlowContainer", in_config.separation_margin);
		in_theme->set_constant("v_separation", "FlowContainer", in_config.separation_margin);
		in_theme->set_constant("h_separation", "HFlowContainer", in_config.separation_margin);
		in_theme->set_constant("v_separation", "HFlowContainer", in_config.separation_margin);
		in_theme->set_constant("h_separation", "VFlowContainer", in_config.separation_margin);
		in_theme->set_constant("v_separation", "VFlowContainer", in_config.separation_margin);

		// SplitContainer.

		in_theme->set_icon("h_grabber", "SplitContainer", in_theme->get_icon(CACHED_NAME("GuiHsplitter"), EditorStringName(EditorIcons)));
		in_theme->set_icon("v_grabber", "SplitContainer", in_theme->get_icon(CACHED_NAME("GuiVsplitter"), EditorStringName(EditorIcons)));
		in_theme->set_icon("grabber", "VSplitContainer", in_theme->get_icon(CACHED_NAME("GuiVsplitter"), EditorStringName(EditorIcons)));
		in_theme->set_icon("grabber", "HSplitContainer", in_theme->get_icon(CACHED_NAME("GuiHsplitter"), EditorStringName(EditorIcons)));

		in_theme->set_constant("separation", "SplitContainer", EDSCALE_RND(in_config.base_margin));
		in_theme->set_constant("separation", "HSplitContainer", EDSCALE_RND(in_config.base_margin));
		in_theme->set_constant("separation", "VSplitContainer", EDSCALE_RND(in_config.base_margin));

		in_theme->set_constant("autohide", "SplitContainer", 1);
		in_theme->set_constant("autohide", "HSplitContainer", 1);
		in_theme->set_constant("autohide", "VSplitContainer", 1);

		in_theme->set_constant("minimum_grab_thickness", "SplitContainer", EDSCALE_RND(in_config.base_margin * 2));
		in_theme->set_constant("minimum_grab_thickness", "HSplitContainer", EDSCALE_RND(in_config.base_margin * 2));
		in_theme->set_constant("minimum_grab_thickness", "VSplitContainer", EDSCALE_RND(in_config.base_margin * 2));

		// FoldableContainer

		Ref<StyleBoxFlat> foldable_container_title = EditorThemeManager::make_flat_stylebox(in_config.dark_color_1.darkened(0.125), in_config.base_margin, in_config.base_margin, in_config.base_margin, in_config.base_margin);
		foldable_container_title->set_corner_radius(CORNER_BOTTOM_LEFT, 0);
		foldable_container_title->set_corner_radius(CORNER_BOTTOM_RIGHT, 0);
		in_theme->set_stylebox("title_panel", "FoldableContainer", foldable_container_title);
		Ref<StyleBoxFlat> foldable_container_hover = EditorThemeManager::make_flat_stylebox(in_config.dark_color_1.lerp(in_config.base_color, 0.4), in_config.base_margin, in_config.base_margin, in_config.base_margin, in_config.base_margin);
		foldable_container_hover->set_corner_radius(CORNER_BOTTOM_LEFT, 0);
		foldable_container_hover->set_corner_radius(CORNER_BOTTOM_RIGHT, 0);
		in_theme->set_stylebox("title_hover_panel", "FoldableContainer", foldable_container_hover);
		in_theme->set_stylebox("title_collapsed_panel", "FoldableContainer", EditorThemeManager::make_flat_stylebox(in_config.dark_color_1.darkened(0.125), in_config.base_margin, in_config.base_margin, in_config.base_margin, in_config.base_margin));
		in_theme->set_stylebox("title_collapsed_hover_panel", "FoldableContainer", EditorThemeManager::make_flat_stylebox(in_config.dark_color_1.lerp(in_config.base_color, 0.4), in_config.base_margin, in_config.base_margin, in_config.base_margin, in_config.base_margin));
		Ref<StyleBoxFlat> foldable_container_panel = EditorThemeManager::make_flat_stylebox(in_config.dark_color_1, in_config.base_margin, in_config.base_margin, in_config.base_margin, in_config.base_margin);
		foldable_container_panel->set_corner_radius(CORNER_TOP_LEFT, 0);
		foldable_container_panel->set_corner_radius(CORNER_TOP_RIGHT, 0);
		in_theme->set_stylebox(SCENE_NAME(panel), "FoldableContainer", foldable_container_panel);
		in_theme->set_stylebox("focus", "FoldableContainer", in_config.focus_style);

		in_theme->set_font(SCENE_NAME(font), "FoldableContainer", in_theme->get_font(SCENE_NAME(font), CACHED_NAME("HeaderSmall")));
		in_theme->set_font_size(SCENE_NAME(font_size), "FoldableContainer", in_theme->get_font_size(SCENE_NAME(font_size), CACHED_NAME("HeaderSmall")));

		in_theme->set_color(SCENE_NAME(font_color), "FoldableContainer", in_config.font_color);
		in_theme->set_color("hover_font_color", "FoldableContainer", in_config.font_hover_color);
		in_theme->set_color("collapsed_font_color", "FoldableContainer", in_config.font_pressed_color);
		in_theme->set_color("font_outline_color", "FoldableContainer", in_config.font_outline_color);

		in_theme->set_icon("expanded_arrow", "FoldableContainer", in_theme->get_icon(CACHED_NAME("GuiTreeArrowDown"), EditorStringName(EditorIcons)));
		in_theme->set_icon("expanded_arrow_mirrored", "FoldableContainer", in_theme->get_icon(CACHED_NAME("GuiArrowUp"), EditorStringName(EditorIcons)));
		in_theme->set_icon("folded_arrow", "FoldableContainer", in_theme->get_icon(CACHED_NAME("GuiTreeArrowRight"), EditorStringName(EditorIcons)));
		in_theme->set_icon("folded_arrow_mirrored", "FoldableContainer", in_theme->get_icon(CACHED_NAME("GuiTreeArrowLeft"), EditorStringName(EditorIcons)));

		in_theme->set_constant("outline_size", "FoldableContainer", 0);
		in_theme->set_constant("h_separation", "FoldableContainer", in_config.separation_margin);
	}

	// Window and dialogs.
	{
		// Window.

		in_theme->set_stylebox("embedded_border", "Window", in_config.window_style);
		in_theme->set_stylebox("embedded_unfocused_border", "Window", in_config.window_style);

		in_theme->set_color("title_color", "Window", in_config.font_color);
		in_theme->set_icon("close", "Window", in_theme->get_icon(CACHED_NAME("GuiClose"), EditorStringName(EditorIcons)));
		in_theme->set_icon("close_pressed", "Window", in_theme->get_icon(CACHED_NAME("GuiClose"), EditorStringName(EditorIcons)));
		in_theme->set_constant("close_h_offset", "Window", EDSCALE_RND(22));
		in_theme->set_constant("close_v_offset", "Window", EDSCALE_RND(20));
		in_theme->set_constant("title_height", "Window", EDSCALE_RND(24));
		in_theme->set_constant("resize_margin", "Window", EDSCALE_RND(4));
		in_theme->set_font("title_font", "Window", in_theme->get_font(CACHED_NAME("title"), EditorStringName(EditorFonts)));
		in_theme->set_font_size("title_font_size", "Window", in_theme->get_font_size(CACHED_NAME("title_size"), EditorStringName(EditorFonts)));

		// AcceptDialog.
		in_theme->set_stylebox(SCENE_NAME(panel), "AcceptDialog", in_config.dialog_style);
		in_theme->set_constant("buttons_separation", "AcceptDialog", EDSCALE_RND(8));
		// Make buttons with short texts such as "OK" easier to click/tap.
		in_theme->set_constant("buttons_min_width", "AcceptDialog", EDSCALE_RND(in_config.dialogs_buttons_min_size.x));
		in_theme->set_constant("buttons_min_height", "AcceptDialog", EDSCALE_RND(in_config.dialogs_buttons_min_size.y));

		// FileDialog.
		in_theme->set_icon("folder", "FileDialog", in_theme->get_icon("Folder", EditorStringName(EditorIcons)));
		in_theme->set_icon("file", "FileDialog", in_theme->get_icon("File", EditorStringName(EditorIcons)));
		in_theme->set_icon("folder_thumbnail", "FileDialog", in_theme->get_icon("FolderBigThumb", EditorStringName(EditorIcons)));
		in_theme->set_icon("file_thumbnail", "FileDialog", in_theme->get_icon("FileBigThumb", EditorStringName(EditorIcons)));
		in_theme->set_icon("parent_folder", "FileDialog", in_theme->get_icon("ArrowUp", EditorStringName(EditorIcons)));
		in_theme->set_icon("back_folder", "FileDialog", in_theme->get_icon("Back", EditorStringName(EditorIcons)));
		in_theme->set_icon("forward_folder", "FileDialog", in_theme->get_icon("Forward", EditorStringName(EditorIcons)));
		in_theme->set_icon("reload", "FileDialog", in_theme->get_icon("Reload", EditorStringName(EditorIcons)));
		in_theme->set_icon("toggle_hidden", "FileDialog", in_theme->get_icon("GuiVisibilityVisible", EditorStringName(EditorIcons)));
		in_theme->set_icon("toggle_filename_filter", "FileDialog", in_theme->get_icon("FilenameFilter", EditorStringName(EditorIcons)));
		in_theme->set_icon("thumbnail_mode", "FileDialog", in_theme->get_icon("FileThumbnail", EditorStringName(EditorIcons)));
		in_theme->set_icon("list_mode", "FileDialog", in_theme->get_icon("FileList", EditorStringName(EditorIcons)));
		in_theme->set_icon("sort", "FileDialog", in_theme->get_icon("Sort", EditorStringName(EditorIcons)));
		in_theme->set_icon("favorite", "FileDialog", in_theme->get_icon("Favorites", EditorStringName(EditorIcons)));
		in_theme->set_icon("favorite_up", "FileDialog", in_theme->get_icon("MoveUp", EditorStringName(EditorIcons)));
		in_theme->set_icon("favorite_down", "FileDialog", in_theme->get_icon("MoveDown", EditorStringName(EditorIcons)));
		in_theme->set_icon("create_folder", "FileDialog", in_theme->get_icon("FolderCreate", EditorStringName(EditorIcons)));

		in_theme->set_icon("menu_copy_path", "FileDialog", in_theme->get_icon("ActionCopy", EditorStringName(EditorIcons)));
		in_theme->set_icon("menu_delete", "FileDialog", in_theme->get_icon("Remove", EditorStringName(EditorIcons)));
		in_theme->set_icon("menu_refresh", "FileDialog", in_theme->get_icon("Reload", EditorStringName(EditorIcons)));
		in_theme->set_icon("menu_new_folder", "FileDialog", in_theme->get_icon("Folder", EditorStringName(EditorIcons)));
		in_theme->set_icon("menu_show_in_file_manager", "FileDialog", in_theme->get_icon("Filesystem", EditorStringName(EditorIcons)));
		in_theme->set_icon("menu_open_bundle", "FileDialog", in_theme->get_icon("FolderBrowse", EditorStringName(EditorIcons)));
		// Use a different color for folder icons to make them easier to distinguish from files.
		// On a light theme, the icon will be dark, so we need to lighten it before blending it with the accent color.
		in_theme->set_color("folder_icon_color", "FileDialog", (in_config.dark_icon_and_font ? Color(1, 1, 1) : Color(4.25, 4.25, 4.25)).lerp(in_config.accent_color, 0.7));
		in_theme->set_color("file_disabled_color", "FileDialog", in_config.font_disabled_color);

		in_theme->set_constant("thumbnail_size", "EditorFileDialog", in_config.thumb_size);

		// PopupDialog.
		in_theme->set_stylebox(SCENE_NAME(panel), "PopupDialog", in_config.dialog_style);

		// PopupMenu.
		{
			Ref<StyleBoxFlat> style_popup_menu = in_config.base_style->duplicate();
			style_popup_menu->set_bg_color(in_config.surface_popup_color);
			style_popup_menu->set_content_margin_all(in_config.popup_margin);
			style_popup_menu->set_corner_radius_all(0);
			if (in_config.draw_extra_borders) {
				style_popup_menu->set_border_width_all(EDSCALE_RND(1));
				style_popup_menu->set_border_color(in_config.extra_border_color_2);
			}
			in_theme->set_stylebox(SCENE_NAME(panel), "PopupMenu", style_popup_menu);

			Ref<StyleBoxFlat> style_popup_hover = in_config.flat_button_hover->duplicate();
			style_popup_hover->set_bg_color(_get_base_color(in_config, -0.5, 0.75));

			in_theme->set_stylebox(SCENE_NAME(hover), "PopupMenu", style_popup_hover);

			Ref<StyleBoxLine> style_popup_separator = EditorThemeManager::make_line_stylebox(in_config.mono_color * Color(1, 1, 1, in_config.dark_theme ? 0.075 : 0.125), EDSCALE_RND(2), EDSCALE_RND(in_config.base_margin * -2), EDSCALE_RND(in_config.base_margin * -2));

			in_theme->set_stylebox("separator", "PopupMenu", style_popup_separator);
			in_theme->set_stylebox("labeled_separator_left", "PopupMenu", style_popup_separator);
			in_theme->set_stylebox("labeled_separator_right", "PopupMenu", style_popup_separator);

			in_theme->set_color(SCENE_NAME(font_color), "PopupMenu", in_config.font_color);
			in_theme->set_color("font_hover_color", "PopupMenu", in_config.font_hover_color);
			in_theme->set_color("font_accelerator_color", "PopupMenu", in_config.font_disabled_color);
			in_theme->set_color("font_disabled_color", "PopupMenu", in_config.font_disabled_color);
			in_theme->set_color("font_separator_color", "PopupMenu", in_config.font_disabled_color);
			in_theme->set_color("font_outline_color", "PopupMenu", in_config.font_outline_color);

			in_theme->set_icon("checked", "PopupMenu", in_theme->get_icon(CACHED_NAME("GuiChecked"), EditorStringName(EditorIcons)));
			in_theme->set_icon("unchecked", "PopupMenu", in_theme->get_icon(CACHED_NAME("GuiUnchecked"), EditorStringName(EditorIcons)));
			in_theme->set_icon("indeterminate", "PopupMenu", in_theme->get_icon(CACHED_NAME("GuiIndeterminate"), EditorStringName(EditorIcons)));
			in_theme->set_icon("radio_checked", "PopupMenu", in_theme->get_icon(CACHED_NAME("GuiRadioChecked"), EditorStringName(EditorIcons)));
			in_theme->set_icon("radio_unchecked", "PopupMenu", in_theme->get_icon(CACHED_NAME("GuiRadioUnchecked"), EditorStringName(EditorIcons)));
			in_theme->set_icon("checked_disabled", "PopupMenu", in_theme->get_icon(CACHED_NAME("GuiCheckedDisabled"), EditorStringName(EditorIcons)));
			in_theme->set_icon("unchecked_disabled", "PopupMenu", in_theme->get_icon(CACHED_NAME("GuiUncheckedDisabled"), EditorStringName(EditorIcons)));
			in_theme->set_icon("indeterminate_disabled", "PopupMenu", in_theme->get_icon(CACHED_NAME("GuiIndeterminateDisabled"), EditorStringName(EditorIcons)));
			in_theme->set_icon("radio_checked_disabled", "PopupMenu", in_theme->get_icon(CACHED_NAME("GuiRadioCheckedDisabled"), EditorStringName(EditorIcons)));
			in_theme->set_icon("radio_unchecked_disabled", "PopupMenu", in_theme->get_icon(CACHED_NAME("GuiRadioUncheckedDisabled"), EditorStringName(EditorIcons)));
			in_theme->set_icon("submenu", "PopupMenu", in_theme->get_icon(CACHED_NAME("ArrowRight"), EditorStringName(EditorIcons)));
			in_theme->set_icon("submenu_mirrored", "PopupMenu", in_theme->get_icon(CACHED_NAME("ArrowLeft"), EditorStringName(EditorIcons)));
			in_theme->set_icon("search", "PopupMenu", in_theme->get_icon(CACHED_NAME("Search"), EditorStringName(EditorIcons)));

			in_theme->set_constant("h_separation", "PopupMenu", EDSCALE_RND(in_config.base_margin * 2));
			int v_sep = EDSCALE_RND(in_config.enable_touch_optimizations ? 12 : in_config.base_margin * 2);
			in_theme->set_constant("v_separation", "PopupMenu", v_sep);
			in_theme->set_constant("search_bar_separation", "PopupMenu", v_sep);
			in_theme->set_constant("outline_size", "PopupMenu", 0);
			in_theme->set_constant("item_start_padding", "PopupMenu", in_config.popup_margin);
			in_theme->set_constant("item_end_padding", "PopupMenu", in_config.popup_margin);
		}
	}

	// Sliders and scrollbars.
	{
		Ref<Texture2D> empty_icon = heap_new(ImageTexture);

		Ref<StyleBoxFlat> grabber_style = in_config.base_style->duplicate();
		grabber_style->set_bg_color(in_config.mono_color * Color(1, 1, 1, 0.225));

		Ref<StyleBoxFlat> grabber_hl_style = in_config.base_style->duplicate();
		grabber_hl_style->set_bg_color(in_config.mono_color * Color(1, 1, 1, 0.5));

		int scroll_margin = EDSCALE_RND(in_config.enable_touch_optimizations ? 13 : 3);

		// HScrollBar.

		Ref<StyleBoxEmpty> h_scroll_style = in_config.base_empty_style->duplicate();
		h_scroll_style->set_content_margin_individual(0, scroll_margin, 0, scroll_margin);

		in_theme->set_stylebox("scroll", "HScrollBar", h_scroll_style);
		in_theme->set_stylebox("scroll_focus", "HScrollBar", in_config.focus_style);
		in_theme->set_stylebox("grabber", "HScrollBar", grabber_style);
		in_theme->set_stylebox("grabber_highlight", "HScrollBar", grabber_hl_style);
		in_theme->set_stylebox("grabber_pressed", "HScrollBar", grabber_hl_style);

		in_theme->set_icon("increment", "HScrollBar", empty_icon);
		in_theme->set_icon("increment_highlight", "HScrollBar", empty_icon);
		in_theme->set_icon("increment_pressed", "HScrollBar", empty_icon);
		in_theme->set_icon("decrement", "HScrollBar", empty_icon);
		in_theme->set_icon("decrement_highlight", "HScrollBar", empty_icon);
		in_theme->set_icon("decrement_pressed", "HScrollBar", empty_icon);

		in_theme->set_constant("padding_top", "HScrollBar", EDSCALE_RND(in_config.base_margin));
		in_theme->set_constant("padding_bottom", "HScrollBar", EDSCALE_RND(in_config.base_margin));

		// VScrollBar.

		Ref<StyleBoxEmpty> v_scroll_style = in_config.base_empty_style->duplicate();
		v_scroll_style->set_content_margin_individual(scroll_margin, 0, scroll_margin, 0);

		in_theme->set_stylebox("scroll", "VScrollBar", v_scroll_style);
		in_theme->set_stylebox("scroll_focus", "VScrollBar", in_config.focus_style);
		in_theme->set_stylebox("grabber", "VScrollBar", grabber_style);
		in_theme->set_stylebox("grabber_highlight", "VScrollBar", grabber_hl_style);
		in_theme->set_stylebox("grabber_pressed", "VScrollBar", grabber_hl_style);

		in_theme->set_icon("increment", "VScrollBar", empty_icon);
		in_theme->set_icon("increment_highlight", "VScrollBar", empty_icon);
		in_theme->set_icon("increment_pressed", "VScrollBar", empty_icon);
		in_theme->set_icon("decrement", "VScrollBar", empty_icon);
		in_theme->set_icon("decrement_highlight", "VScrollBar", empty_icon);
		in_theme->set_icon("decrement_pressed", "VScrollBar", empty_icon);

		in_theme->set_constant("padding_left", "VScrollBar", EDSCALE_RND(in_config.base_margin));
		in_theme->set_constant("padding_right", "VScrollBar", EDSCALE_RND(in_config.base_margin));

		// Slider
		const int background_margin = MAX(2, in_config.base_margin / 2);

		Ref<StyleBoxFlat> style_h_slider = in_config.base_style->duplicate();
		style_h_slider->set_bg_color(in_config.mono_color_inv * Color(1, 1, 1, 0.35));
		style_h_slider->set_content_margin_individual(0, EDSCALE_RND(2), 0, EDSCALE_RND(2));

		// HSlider.
		in_theme->set_icon("grabber_highlight", "HSlider", in_theme->get_icon(CACHED_NAME("GuiSliderGrabberHl"), EditorStringName(EditorIcons)));
		in_theme->set_icon("grabber", "HSlider", in_theme->get_icon(CACHED_NAME("GuiSliderGrabber"), EditorStringName(EditorIcons)));
		in_theme->set_stylebox("slider", "HSlider", style_h_slider);
		in_theme->set_stylebox("grabber_area", "HSlider", EditorThemeManager::make_flat_stylebox(in_config.contrast_color_1, 0, background_margin, 0, background_margin, in_config.corner_radius));
		in_theme->set_stylebox("grabber_area_highlight", "HSlider", EditorThemeManager::make_flat_stylebox(in_config.contrast_color_1, 0, background_margin, 0, background_margin));
		in_theme->set_constant("center_grabber", "HSlider", 0);
		in_theme->set_constant("grabber_offset", "HSlider", 0);

		Ref<StyleBoxFlat> style_v_slider = style_h_slider->duplicate();
		style_v_slider->set_content_margin_individual(EDSCALE_RND(2), 0, EDSCALE_RND(2), 0);

		// VSlider.
		in_theme->set_icon("grabber", "VSlider", in_theme->get_icon(CACHED_NAME("GuiSliderGrabber"), EditorStringName(EditorIcons)));
		in_theme->set_icon("grabber_highlight", "VSlider", in_theme->get_icon(CACHED_NAME("GuiSliderGrabberHl"), EditorStringName(EditorIcons)));
		in_theme->set_stylebox("slider", "VSlider", style_v_slider);
		in_theme->set_stylebox("grabber_area", "VSlider", EditorThemeManager::make_flat_stylebox(in_config.contrast_color_1, background_margin, 0, background_margin, 0, in_config.corner_radius));
		in_theme->set_stylebox("grabber_area_highlight", "VSlider", EditorThemeManager::make_flat_stylebox(in_config.contrast_color_1, background_margin, 0, background_margin, 0));
		in_theme->set_constant("center_grabber", "VSlider", 0);
		in_theme->set_constant("grabber_offset", "VSlider", 0);
	}

	// Labels.
	{
		// RichTextLabel.

		Ref<StyleBoxFlat> rich_text_style = in_config.base_style->duplicate();
		rich_text_style->set_bg_color(in_config.surface_low_color);
		rich_text_style->set_content_margin_all(EDSCALE_RND(in_config.base_margin * 2));

		in_theme->set_stylebox(CoreStringName(normal), "RichTextLabel", rich_text_style);
		in_theme->set_stylebox("focus", "RichTextLabel", EditorThemeManager::make_empty_stylebox());

		in_theme->set_color("default_color", "RichTextLabel", in_config.font_color);
		in_theme->set_color("font_shadow_color", "RichTextLabel", Color(1, 1, 1, 0));
		in_theme->set_color("font_outline_color", "RichTextLabel", in_config.font_outline_color);
		in_theme->set_color("selection_color", "RichTextLabel", in_config.selection_color);

		in_theme->set_constant("shadow_offset_x", "RichTextLabel", EDSCALE_RND(1));
		in_theme->set_constant("shadow_offset_y", "RichTextLabel", EDSCALE_RND(1));
		in_theme->set_constant("shadow_outline_size", "RichTextLabel", EDSCALE_RND(1));
		in_theme->set_constant("outline_size", "RichTextLabel", 0);

		// Label.

		Ref<StyleBoxEmpty> label_style = in_config.base_empty_style->duplicate();
		label_style->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin));

		in_theme->set_stylebox(CoreStringName(normal), "Label", label_style);
		in_theme->set_stylebox("focus", "Label", in_config.focus_style);

		in_theme->set_color(SCENE_NAME(font_color), "Label", in_config.font_color);
		in_theme->set_color("font_shadow_color", "Label", Color(1, 1, 1, 0));
		in_theme->set_color("font_outline_color", "Label", in_config.font_outline_color);

		in_theme->set_constant("shadow_offset_x", "Label", EDSCALE_RND(1));
		in_theme->set_constant("shadow_offset_y", "Label", EDSCALE_RND(1));
		in_theme->set_constant("shadow_outline_size", "Label", EDSCALE_RND(1));
		in_theme->set_constant("line_spacing", "Label", EDSCALE_RND(4));
		in_theme->set_constant("outline_size", "Label", 0);

		// Label with different margins.

		in_theme->set_type_variation("LabelNoMargin", "Label");
		in_theme->set_stylebox(CoreStringName(normal), "LabelNoMargin", in_config.base_empty_style);

		in_theme->set_type_variation("LabelNoMarginVertical", "Label");
		Ref<StyleBoxEmpty> no_v_margin_style = label_style->duplicate();
		no_v_margin_style->set_content_margin(SIDE_TOP, 0);
		no_v_margin_style->set_content_margin(SIDE_BOTTOM, 0);
		in_theme->set_stylebox(CoreStringName(normal), "LabelNoMarginVertical", no_v_margin_style);
	}

	// SpinBox.
	{
		in_theme->set_icon("up", "SpinBox", in_theme->get_icon(CACHED_NAME("GuiSpinboxUp"), EditorStringName(EditorIcons)));
		in_theme->set_icon("up_hover", "SpinBox", in_theme->get_icon(CACHED_NAME("GuiSpinboxUp"), EditorStringName(EditorIcons)));
		in_theme->set_icon("up_pressed", "SpinBox", in_theme->get_icon(CACHED_NAME("GuiSpinboxUp"), EditorStringName(EditorIcons)));
		in_theme->set_icon("up_disabled", "SpinBox", in_theme->get_icon(CACHED_NAME("GuiSpinboxUp"), EditorStringName(EditorIcons)));
		in_theme->set_icon("down", "SpinBox", in_theme->get_icon(CACHED_NAME("GuiSpinboxDown"), EditorStringName(EditorIcons)));
		in_theme->set_icon("down_hover", "SpinBox", in_theme->get_icon(CACHED_NAME("GuiSpinboxDown"), EditorStringName(EditorIcons)));
		in_theme->set_icon("down_pressed", "SpinBox", in_theme->get_icon(CACHED_NAME("GuiSpinboxDown"), EditorStringName(EditorIcons)));
		in_theme->set_icon("down_disabled", "SpinBox", in_theme->get_icon(CACHED_NAME("GuiSpinboxDown"), EditorStringName(EditorIcons)));

		in_theme->set_stylebox("up_background", "SpinBox", EditorThemeManager::make_empty_stylebox());
		in_theme->set_stylebox("up_background_hovered", "SpinBox", in_config.button_style_hover);
		in_theme->set_stylebox("up_background_pressed", "SpinBox", in_config.button_style_pressed);
		in_theme->set_stylebox("up_background_disabled", "SpinBox", EditorThemeManager::make_empty_stylebox());
		in_theme->set_stylebox("down_background", "SpinBox", EditorThemeManager::make_empty_stylebox());
		in_theme->set_stylebox("down_background_hovered", "SpinBox", in_config.button_style_hover);
		in_theme->set_stylebox("down_background_pressed", "SpinBox", in_config.button_style_pressed);
		in_theme->set_stylebox("down_background_disabled", "SpinBox", EditorThemeManager::make_empty_stylebox());

		in_theme->set_color("up_icon_modulate", "SpinBox", in_config.icon_normal_color);
		in_theme->set_color("up_hover_icon_modulate", "SpinBox", in_config.icon_hover_color);
		in_theme->set_color("up_pressed_icon_modulate", "SpinBox", in_config.icon_pressed_color);
		in_theme->set_color("up_disabled_icon_modulate", "SpinBox", in_config.icon_disabled_color);
		in_theme->set_color("down_icon_modulate", "SpinBox", in_config.icon_normal_color);
		in_theme->set_color("down_hover_icon_modulate", "SpinBox", in_config.icon_hover_color);
		in_theme->set_color("down_pressed_icon_modulate", "SpinBox", in_config.icon_pressed_color);
		in_theme->set_color("down_disabled_icon_modulate", "SpinBox", in_config.icon_disabled_color);

		in_theme->set_stylebox("field_and_buttons_separator", "SpinBox", EditorThemeManager::make_empty_stylebox());
		in_theme->set_stylebox("up_down_buttons_separator", "SpinBox", EditorThemeManager::make_empty_stylebox());

		in_theme->set_constant("buttons_vertical_separation", "SpinBox", 0);
		in_theme->set_constant("field_and_buttons_separation", "SpinBox", 2);
		in_theme->set_constant("buttons_width", "SpinBox", 16);
	}

	// ProgressBar.

	Ref<StyleBoxFlat> progress_bar_style = in_config.base_style->duplicate();
	progress_bar_style->set_bg_color(in_config.surface_lowest_color);
	progress_bar_style->set_expand_margin(SIDE_TOP, EDSCALE_RND(in_config.base_margin * 0.5));
	progress_bar_style->set_expand_margin(SIDE_BOTTOM, EDSCALE_RND(in_config.base_margin * 0.5));
	progress_bar_style->set_content_margin_all(EDSCALE_RND(in_config.base_margin));
	if (in_config.draw_extra_borders) {
		progress_bar_style->set_border_width_all(EDSCALE_RND(1));
		progress_bar_style->set_border_color(in_config.extra_border_color_2);
	}

	Ref<StyleBoxFlat> progress_fill_style = progress_bar_style->duplicate();
	progress_fill_style->set_bg_color(in_config.button_normal_color);
	if (in_config.draw_extra_borders) {
		progress_fill_style->set_border_color(in_config.extra_border_color_1);
	}

	in_theme->set_stylebox("background", "ProgressBar", progress_bar_style);
	in_theme->set_stylebox("fill", "ProgressBar", progress_fill_style);
	in_theme->set_color(SCENE_NAME(font_color), "ProgressBar", in_config.font_color);
	in_theme->set_color("font_outline_color", "ProgressBar", in_config.font_outline_color);
	in_theme->set_constant("outline_size", "ProgressBar", 0);

	// PopupProgressBar

	in_theme->set_type_variation("PopupProgressBar", "ProgressBar");

	Ref<StyleBoxFlat> popup_progress_bar_style = progress_bar_style->duplicate();
	popup_progress_bar_style->set_bg_color(_get_base_color(in_config, 0.4, 0.9));

	Ref<StyleBoxFlat> popup_progress_fill_style = progress_fill_style->duplicate();
	popup_progress_fill_style->set_bg_color(_get_base_color(in_config, -1.6, 0.9));
	if (in_config.draw_extra_borders) {
		popup_progress_fill_style->set_border_color(in_config.extra_border_color_1);
	}

	in_theme->set_stylebox("background", "PopupProgressBar", popup_progress_bar_style);
	in_theme->set_stylebox("fill", "PopupProgressBar", popup_progress_fill_style);

	// GraphEdit and related nodes.
	{
		// GraphEdit.

		Ref<StyleBoxFlat> ge_panel_style = in_config.base_style->duplicate();
		ge_panel_style->set_bg_color(in_config.surface_lowest_color);

		in_theme->set_stylebox(SCENE_NAME(panel), "GraphEdit", ge_panel_style);
		in_theme->set_stylebox("panel_focus", "GraphEdit", in_config.focus_style);
		in_theme->set_stylebox("menu_panel", "GraphEdit", EditorThemeManager::make_flat_stylebox(in_config.surface_low_color * Color(1, 1, 1, 0.5), 4, 2, 4, 2, 3));

		float grid_base_brightness = in_config.dark_theme ? 1.0 : 0.0;
		GraphEdit::GridPattern grid_pattern = (GraphEdit::GridPattern) int(GET_EDITOR_SETTING("editors/visual_editors/grid_pattern"));
		switch (grid_pattern) {
			case GraphEdit::GRID_PATTERN_LINES:
				in_theme->set_color("grid_major", "GraphEdit", Color(grid_base_brightness, grid_base_brightness, grid_base_brightness, 0.10));
				in_theme->set_color("grid_minor", "GraphEdit", Color(grid_base_brightness, grid_base_brightness, grid_base_brightness, 0.05));
				break;
			case GraphEdit::GRID_PATTERN_DOTS:
				in_theme->set_color("grid_major", "GraphEdit", Color(grid_base_brightness, grid_base_brightness, grid_base_brightness, 0.07));
				in_theme->set_color("grid_minor", "GraphEdit", Color(grid_base_brightness, grid_base_brightness, grid_base_brightness, 0.07));
				break;
			default:
				PRINT_WARNING("Unknown grid pattern.");
				break;
		}

		in_theme->set_color("selection_fill", "GraphEdit", in_theme->get_color(CACHED_NAME("box_selection_fill_color"), EditorStringName(Editor)));
		in_theme->set_color("selection_stroke", "GraphEdit", in_theme->get_color(CACHED_NAME("box_selection_stroke_color"), EditorStringName(Editor)));
		in_theme->set_color("activity", "GraphEdit", in_config.mono_color);

		in_theme->set_color("connection_hover_tint_color", "GraphEdit", in_config.dark_color_2);
		in_theme->set_constant("connection_hover_thickness", "GraphEdit", 0);
		in_theme->set_color("connection_valid_target_tint_color", "GraphEdit", in_config.extra_border_color_1);
		in_theme->set_color("connection_rim_color", "GraphEdit", in_config.tree_panel_style->get_bg_color());

		in_theme->set_icon("zoom_out", "GraphEdit", in_theme->get_icon(CACHED_NAME("ZoomLess"), EditorStringName(EditorIcons)));
		in_theme->set_icon("zoom_in", "GraphEdit", in_theme->get_icon(CACHED_NAME("ZoomMore"), EditorStringName(EditorIcons)));
		in_theme->set_icon("zoom_reset", "GraphEdit", in_theme->get_icon(CACHED_NAME("ZoomReset"), EditorStringName(EditorIcons)));
		in_theme->set_icon("grid_toggle", "GraphEdit", in_theme->get_icon(CACHED_NAME("GridToggle"), EditorStringName(EditorIcons)));
		in_theme->set_icon("minimap_toggle", "GraphEdit", in_theme->get_icon(CACHED_NAME("GridMinimap"), EditorStringName(EditorIcons)));
		in_theme->set_icon("snapping_toggle", "GraphEdit", in_theme->get_icon(CACHED_NAME("SnapGrid"), EditorStringName(EditorIcons)));
		in_theme->set_icon("layout", "GraphEdit", in_theme->get_icon(CACHED_NAME("GridLayout"), EditorStringName(EditorIcons)));

		// GraphEditMinimap.
		{
			Ref<StyleBoxFlat> style_minimap_bg = EditorThemeManager::make_flat_stylebox(in_config.surface_low_color * Color(1, 1, 1, 0.3), 0, 0, 0, 0);
			style_minimap_bg->set_border_color(in_config.dark_color_3);
			style_minimap_bg->set_border_width_all(1);
			in_theme->set_stylebox(SCENE_NAME(panel), "GraphEditMinimap", style_minimap_bg);

			Ref<StyleBoxFlat> style_minimap_camera;
			Ref<StyleBoxFlat> style_minimap_node;
			if (in_config.dark_theme) {
				style_minimap_camera = EditorThemeManager::make_flat_stylebox(Color(0.65, 0.65, 0.65, 0.2), 0, 0, 0, 0);
				style_minimap_camera->set_border_color(Color(0.65, 0.65, 0.65, 0.45));
				style_minimap_node = EditorThemeManager::make_flat_stylebox(Color(1, 1, 1), 0, 0, 0, 0);
			} else {
				style_minimap_camera = EditorThemeManager::make_flat_stylebox(Color(0.38, 0.38, 0.38, 0.1), 0, 0, 0, 0);
				style_minimap_camera->set_border_color(Color(0.38, 0.38, 0.38, 0.45));
				style_minimap_node = EditorThemeManager::make_flat_stylebox(Color(0, 0, 0), 0, 0, 0, 0);
			}
			style_minimap_camera->set_border_width_all(1);
			style_minimap_node->set_anti_aliased(false);
			in_theme->set_stylebox("camera", "GraphEditMinimap", style_minimap_camera);
			in_theme->set_stylebox("node", "GraphEditMinimap", style_minimap_node);

			const Color minimap_resizer_color = in_config.dark_theme ? Color(1, 1, 1, 0.65) : Color(0, 0, 0, 0.65);
			in_theme->set_icon("resizer", "GraphEditMinimap", in_theme->get_icon(CACHED_NAME("GuiResizerTopLeft"), EditorStringName(EditorIcons)));
			in_theme->set_color("resizer_color", "GraphEditMinimap", minimap_resizer_color);
		}

		// GraphElement, GraphNode & GraphFrame.
		{
			const int gn_margin_top = 2;
			const int gn_margin_side = 2;
			const int gn_margin_bottom = 2;

			const int gn_corner_radius = 3;

			const Color gn_bg_color = in_config.dark_theme ? in_config.dark_color_3 : in_config.dark_color_1.lerp(in_config.mono_color, 0.09);
			const Color gn_frame_bg = _get_base_color(in_config, 2.4, 0.9);

			const bool high_contrast_borders = in_config.draw_extra_borders && in_config.dark_theme;

			Ref<StyleBoxFlat> gn_panel_style = EditorThemeManager::make_flat_stylebox(gn_frame_bg, gn_margin_side, gn_margin_top, gn_margin_side, gn_margin_bottom, in_config.corner_radius);
			gn_panel_style->set_border_width(SIDE_BOTTOM, EDSCALE_RND(2));
			gn_panel_style->set_border_width(SIDE_LEFT, EDSCALE_RND(2));
			gn_panel_style->set_border_width(SIDE_RIGHT, EDSCALE_RND(2));
			gn_panel_style->set_border_color(high_contrast_borders ? gn_bg_color.lightened(0.2) : gn_bg_color.darkened(0.3));
			gn_panel_style->set_corner_radius_individual(0, 0, EDSCALE_RND(gn_corner_radius), EDSCALE_RND(gn_corner_radius));
			gn_panel_style->set_anti_aliased(true);

			Ref<StyleBoxFlat> gn_panel_selected_style = gn_panel_style->duplicate();
			gn_panel_selected_style->set_bg_color(in_config.dark_theme ? gn_bg_color.lightened(0.15) : gn_bg_color.darkened(0.15));
			gn_panel_selected_style->set_border_width(SIDE_TOP, 0);
			gn_panel_selected_style->set_border_width(SIDE_BOTTOM, EDSCALE_RND(2));
			gn_panel_selected_style->set_border_width(SIDE_LEFT, EDSCALE_RND(2));
			gn_panel_selected_style->set_border_width(SIDE_RIGHT, EDSCALE_RND(2));
			gn_panel_selected_style->set_border_color(in_config.mono_color);

			const int gn_titlebar_margin_top = 8;
			const int gn_titlebar_margin_side = 12;
			const int gn_titlebar_margin_bottom = 8;

			Ref<StyleBoxFlat> gn_titlebar_style = EditorThemeManager::make_flat_stylebox(gn_bg_color, gn_titlebar_margin_side, gn_titlebar_margin_top, gn_titlebar_margin_side, gn_titlebar_margin_bottom, in_config.corner_radius);
			gn_titlebar_style->set_border_width(SIDE_TOP, EDSCALE_RND(2));
			gn_titlebar_style->set_border_width(SIDE_LEFT, EDSCALE_RND(2));
			gn_titlebar_style->set_border_width(SIDE_RIGHT, EDSCALE_RND(2));
			gn_titlebar_style->set_border_color(high_contrast_borders ? gn_bg_color.lightened(0.2) : gn_bg_color.darkened(0.3));
			gn_titlebar_style->set_expand_margin(SIDE_TOP, EDSCALE_RND(2));
			gn_titlebar_style->set_corner_radius_individual(EDSCALE_RND(gn_corner_radius), EDSCALE_RND(gn_corner_radius), 0, 0);
			gn_titlebar_style->set_anti_aliased(true);

			Ref<StyleBoxFlat> gn_titlebar_selected_style = gn_titlebar_style->duplicate();
			gn_titlebar_selected_style->set_border_color(in_config.mono_color);
			gn_titlebar_selected_style->set_border_width(SIDE_TOP, EDSCALE_RND(2));
			gn_titlebar_selected_style->set_border_width(SIDE_LEFT, EDSCALE_RND(2));
			gn_titlebar_selected_style->set_border_width(SIDE_RIGHT, EDSCALE_RND(2));
			gn_titlebar_selected_style->set_expand_margin(SIDE_TOP, EDSCALE_RND(2));

			Color gn_decoration_color = in_config.dark_color_1.inverted();

			// GraphElement.

			in_theme->set_stylebox(SCENE_NAME(panel), "GraphElement", gn_panel_style);
			in_theme->set_stylebox("panel_selected", "GraphElement", gn_panel_selected_style);
			in_theme->set_stylebox("titlebar", "GraphElement", gn_titlebar_style);
			in_theme->set_stylebox("titlebar_selected", "GraphElement", gn_titlebar_selected_style);

			in_theme->set_color("resizer_color", "GraphElement", gn_decoration_color);
			in_theme->set_icon("resizer", "GraphElement", in_theme->get_icon(CACHED_NAME("GuiResizer"), EditorStringName(EditorIcons)));

			// GraphNode.

			Ref<StyleBoxEmpty> gn_slot_style = EditorThemeManager::make_empty_stylebox(12, 0, 12, 0);

			in_theme->set_stylebox(SCENE_NAME(panel), "GraphNode", gn_panel_style);
			in_theme->set_stylebox("panel_selected", "GraphNode", gn_panel_selected_style);
			in_theme->set_stylebox("panel_focus", "GraphNode", in_config.focus_style);
			in_theme->set_stylebox("titlebar", "GraphNode", gn_titlebar_style);
			in_theme->set_stylebox("titlebar_selected", "GraphNode", gn_titlebar_selected_style);
			in_theme->set_stylebox("slot", "GraphNode", gn_slot_style);
			in_theme->set_stylebox("slot_selected", "GraphNode", in_config.focus_style);

			const Color gn_separator_color = gn_frame_bg.lerp(in_config.mono_color, 0.1);
			in_theme->set_stylebox("separator", "GraphNode", EditorThemeManager::make_line_stylebox(gn_separator_color, EDSCALE_RND(2)));

			in_theme->set_color("resizer_color", "GraphNode", gn_decoration_color);

			in_theme->set_constant("port_h_offset", "GraphNode", 1);
			in_theme->set_constant("separation", "GraphNode", EDSCALE_RND(1));

			Ref<DPITexture> port_icon = in_theme->get_icon(CACHED_NAME("GuiGraphNodePort"), EditorStringName(EditorIcons));
			// The true size is 24x24 This is necessary for sharp port icons at high zoom levels in GraphEdit (up to ~200%).
			port_icon->set_size_override(Size2(12, 12));
			in_theme->set_icon("port", "GraphNode", port_icon);

			// GraphNode's title Label.
			in_theme->set_type_variation("GraphNodeTitleLabel", "Label");
			in_theme->set_stylebox(CoreStringName(normal), "GraphNodeTitleLabel", EditorThemeManager::make_empty_stylebox(0, 0, 0, 0));
			in_theme->set_color("font_shadow_color", "GraphNodeTitleLabel", in_config.shadow_color);
			in_theme->set_constant("shadow_outline_size", "GraphNodeTitleLabel", 4);
			in_theme->set_constant("shadow_offset_x", "GraphNodeTitleLabel", 0);
			in_theme->set_constant("shadow_offset_y", "GraphNodeTitleLabel", 1);
			in_theme->set_constant("line_spacing", "GraphNodeTitleLabel", EDSCALE_RND(4));

			// GraphFrame.

			const int gf_corner_width = EDSCALE_RND(7);
			const int gf_border_width = 2 * MAX(1, EDSCALE);

			Ref<StyleBoxFlat> graphframe_sb = EditorThemeManager::make_flat_stylebox(Color(0.0, 0.0, 0.0, 0.2), gn_margin_side, gn_margin_side, gn_margin_side, gn_margin_bottom, gf_corner_width);
			graphframe_sb->set_expand_margin(SIDE_TOP, EDSCALE_RND(38));
			graphframe_sb->set_border_width_all(gf_border_width);
			graphframe_sb->set_border_color(high_contrast_borders ? gn_bg_color.lightened(0.2) : gn_bg_color.darkened(0.3));
			graphframe_sb->set_shadow_size(EDSCALE_RND(8));
			graphframe_sb->set_shadow_color(Color(in_config.shadow_color, in_config.shadow_color.a * 0.25));
			graphframe_sb->set_anti_aliased(true);

			Ref<StyleBoxFlat> graphframe_sb_selected = graphframe_sb->duplicate();
			graphframe_sb_selected->set_border_color(in_config.mono_color);

			in_theme->set_stylebox(SCENE_NAME(panel), "GraphFrame", graphframe_sb);
			in_theme->set_stylebox("panel_selected", "GraphFrame", graphframe_sb_selected);
			in_theme->set_stylebox("titlebar", "GraphFrame", EditorThemeManager::make_empty_stylebox(4, 4, 4, 4));
			in_theme->set_stylebox("titlebar_selected", "GraphFrame", EditorThemeManager::make_empty_stylebox(4, 4, 4, 4));
			in_theme->set_color("resizer_color", "GraphFrame", gn_decoration_color);

			// GraphFrame's title Label.
			in_theme->set_type_variation("GraphFrameTitleLabel", "Label");
			in_theme->set_stylebox(CoreStringName(normal), "GraphFrameTitleLabel", heap_new(StyleBoxEmpty));
			in_theme->set_font_size(SCENE_NAME(font_size), "GraphFrameTitleLabel", EDSCALE_RND(22));
			in_theme->set_color(SCENE_NAME(font_color), "GraphFrameTitleLabel", Color(1, 1, 1));
			in_theme->set_color("font_shadow_color", "GraphFrameTitleLabel", Color(1, 1, 1, 0));
			in_theme->set_color("font_outline_color", "GraphFrameTitleLabel", Color(1, 1, 1));
			in_theme->set_constant("shadow_offset_x", "GraphFrameTitleLabel", EDSCALE_RND(1));
			in_theme->set_constant("shadow_offset_y", "GraphFrameTitleLabel", EDSCALE_RND(1));
			in_theme->set_constant("outline_size", "GraphFrameTitleLabel", 0);
			in_theme->set_constant("shadow_outline_size", "GraphFrameTitleLabel", EDSCALE_RND(1));
			in_theme->set_constant("line_spacing", "GraphFrameTitleLabel", EDSCALE_RND(4));
		}

		// VisualShader reroute node.
		{
			Ref<StyleBox> vs_reroute_panel_style = EditorThemeManager::make_empty_stylebox();
			Ref<StyleBox> vs_reroute_titlebar_style = vs_reroute_panel_style->duplicate();
			vs_reroute_titlebar_style->set_content_margin_all(EDSCALE_RND(16));
			in_theme->set_stylebox(SCENE_NAME(panel), "VSRerouteNode", vs_reroute_panel_style);
			in_theme->set_stylebox("panel_selected", "VSRerouteNode", vs_reroute_panel_style);
			in_theme->set_stylebox("titlebar", "VSRerouteNode", vs_reroute_titlebar_style);
			in_theme->set_stylebox("titlebar_selected", "VSRerouteNode", vs_reroute_titlebar_style);
			in_theme->set_stylebox("slot", "VSRerouteNode", EditorThemeManager::make_empty_stylebox());

			in_theme->set_color("drag_background", "VSRerouteNode", in_config.dark_theme ? Color(0.19, 0.21, 0.24) : Color(0.8, 0.8, 0.8));
			in_theme->set_color("selected_rim_color", "VSRerouteNode", in_config.mono_color);
		}
	}

	// ColorPicker and related nodes.
	{
		// ColorPicker.
		Ref<StyleBoxFlat> circle_style_focus = in_config.base_style->duplicate();
		circle_style_focus->set_border_color(in_config.mono_color * Color(1, 1, 1, 0.3));
		circle_style_focus->set_draw_center(false);
		circle_style_focus->set_corner_radius_all(EDSCALE_RND(256));
		circle_style_focus->set_corner_detail(EDSCALE_RND(32));

		in_theme->set_constant("margin", "ColorPicker", in_config.base_margin);
		in_theme->set_constant("sv_width", "ColorPicker", EDSCALE_RND(256));
		in_theme->set_constant("sv_height", "ColorPicker", EDSCALE_RND(256));
		in_theme->set_constant("h_width", "ColorPicker", EDSCALE_RND(30));
		in_theme->set_constant("label_width", "ColorPicker", EDSCALE_RND(10));
		in_theme->set_constant("center_slider_grabbers", "ColorPicker", 1);

		in_theme->set_stylebox("sample_focus", "ColorPicker", in_config.focus_style);
		in_theme->set_stylebox("picker_focus_rectangle", "ColorPicker", in_config.focus_style);
		in_theme->set_stylebox("picker_focus_circle", "ColorPicker", circle_style_focus);
		in_theme->set_color("focused_not_editing_cursor_color", "ColorPicker", in_config.highlight_color);

		in_theme->set_icon("menu_option", "ColorPicker", in_theme->get_icon(CACHED_NAME("GuiTabMenuHl"), EditorStringName(EditorIcons)));
		in_theme->set_icon("expanded_arrow", "ColorPicker", in_theme->get_icon(CACHED_NAME("GuiTreeArrowDown"), EditorStringName(EditorIcons)));
		in_theme->set_icon("folded_arrow", "ColorPicker", in_theme->get_icon(CACHED_NAME("GuiTreeArrowRight"), EditorStringName(EditorIcons)));
		in_theme->set_icon("screen_picker", "ColorPicker", in_theme->get_icon(CACHED_NAME("ColorPick"), EditorStringName(EditorIcons)));
		in_theme->set_icon("shape_circle", "ColorPicker", in_theme->get_icon(CACHED_NAME("PickerShapeCircle"), EditorStringName(EditorIcons)));
		in_theme->set_icon("shape_rect", "ColorPicker", in_theme->get_icon(CACHED_NAME("PickerShapeRectangle"), EditorStringName(EditorIcons)));
		in_theme->set_icon("shape_rect_wheel", "ColorPicker", in_theme->get_icon(CACHED_NAME("PickerShapeRectangleWheel"), EditorStringName(EditorIcons)));
		in_theme->set_icon("add_preset", "ColorPicker", in_theme->get_icon(CACHED_NAME("Add"), EditorStringName(EditorIcons)));
		in_theme->set_icon("sample_bg", "ColorPicker", in_theme->get_icon(CACHED_NAME("GuiMiniCheckerboard"), EditorStringName(EditorIcons)));
		in_theme->set_icon("sample_revert", "ColorPicker", in_theme->get_icon(CACHED_NAME("Reload"), EditorStringName(EditorIcons)));
		in_theme->set_icon("overbright_indicator", "ColorPicker", in_theme->get_icon(CACHED_NAME("OverbrightIndicator"), EditorStringName(EditorIcons)));
		in_theme->set_icon("bar_arrow", "ColorPicker", in_theme->get_icon(CACHED_NAME("ColorPickerBarArrow"), EditorStringName(EditorIcons)));
		in_theme->set_icon("picker_cursor", "ColorPicker", in_theme->get_icon(CACHED_NAME("PickerCursor"), EditorStringName(EditorIcons)));
		in_theme->set_icon("picker_cursor_bg", "ColorPicker", in_theme->get_icon(CACHED_NAME("PickerCursorBg"), EditorStringName(EditorIcons)));
		in_theme->set_icon("color_script", "ColorPicker", in_theme->get_icon(CACHED_NAME("Script"), EditorStringName(EditorIcons)));
		in_theme->set_icon("color_copy", "ColorPicker", in_theme->get_icon(CACHED_NAME("ActionCopy"), EditorStringName(EditorIcons)));

		// ColorPickerButton.
		in_theme->set_icon("bg", "ColorPickerButton", in_theme->get_icon(CACHED_NAME("GuiMiniCheckerboard"), EditorStringName(EditorIcons)));

		// ColorPresetButton.
		in_theme->set_stylebox("preset_fg", "ColorPresetButton", EditorThemeManager::make_flat_stylebox(Color(1, 1, 1), 2, 2, 2, 2, 2));
		in_theme->set_icon("preset_bg", "ColorPresetButton", in_theme->get_icon(CACHED_NAME("GuiMiniCheckerboard"), EditorStringName(EditorIcons)));
		in_theme->set_icon("overbright_indicator", "ColorPresetButton", in_theme->get_icon(CACHED_NAME("OverbrightIndicator"), EditorStringName(EditorIcons)));
	}
}

void ThemeModern::populate_editor_styles(const Ref<EditorTheme> &in_theme, EditorThemeManager::ThemeConfiguration &in_config) {
	// Project manager.
	{
		Ref<StyleBoxFlat> style_project_list = in_config.base_style->duplicate();
		style_project_list->set_bg_color(in_config.surface_low_color);

		in_theme->set_stylebox("quick_settings_panel", "ProjectManager", style_project_list);
		in_theme->set_icon("browse_folder", "ProjectManager", in_theme->get_icon(CACHED_NAME("FolderBrowse"), EditorStringName(EditorIcons)));
		in_theme->set_icon("browse_file", "ProjectManager", in_theme->get_icon(CACHED_NAME("FileBrowse"), EditorStringName(EditorIcons)));

		// ProjectTag.
		{
			in_theme->set_type_variation("ProjectTagButton", "Button");

			Ref<StyleBoxFlat> tag = in_config.button_style->duplicate();
			tag->set_border_width_all(0);
			tag->set_corner_radius(CORNER_TOP_LEFT, 0);
			tag->set_corner_radius(CORNER_BOTTOM_LEFT, 0);
			tag->set_corner_radius(CORNER_TOP_RIGHT, 4);
			tag->set_corner_radius(CORNER_BOTTOM_RIGHT, 4);
			in_theme->set_stylebox(CoreStringName(normal), "ProjectTagButton", tag);

			tag = in_config.button_style_hover->duplicate();
			tag->set_border_width_all(0);
			tag->set_corner_radius(CORNER_TOP_LEFT, 0);
			tag->set_corner_radius(CORNER_BOTTOM_LEFT, 0);
			tag->set_corner_radius(CORNER_TOP_RIGHT, 4);
			tag->set_corner_radius(CORNER_BOTTOM_RIGHT, 4);
			in_theme->set_stylebox(SCENE_NAME(hover), "ProjectTagButton", tag);

			tag = in_config.button_style_pressed->duplicate();
			tag->set_border_width_all(0);
			tag->set_corner_radius(CORNER_TOP_LEFT, 0);
			tag->set_corner_radius(CORNER_BOTTOM_LEFT, 0);
			tag->set_corner_radius(CORNER_TOP_RIGHT, 4);
			tag->set_corner_radius(CORNER_BOTTOM_RIGHT, 4);
			in_theme->set_stylebox(SCENE_NAME(pressed), "ProjectTagButton", tag);
		}
	}

	// Editor and main screen.
	{
		// Editor background.
		Color background_color = in_config.surface_lowest_color;
		in_theme->set_color("background", EditorStringName(Editor), background_color);
		Ref<StyleBoxFlat> style_bg = in_config.base_style->duplicate();
		style_bg->set_bg_color(background_color);
		style_bg->set_content_margin_all(0);
		style_bg->set_corner_radius_all(0);
		in_theme->set_stylebox("Background", EditorStringName(EditorStyles), style_bg);

		Ref<StyleBoxFlat> editor_panel_foreground = in_config.base_style->duplicate();
		editor_panel_foreground->set_corner_radius_all(0);
		in_theme->set_stylebox("PanelForeground", EditorStringName(EditorStyles), editor_panel_foreground);

		// Editor focus.
		in_theme->set_stylebox("Focus", EditorStringName(EditorStyles), in_config.focus_style);

		Ref<StyleBoxFlat> style_widget_focus_viewport = in_config.base_style->duplicate();
		style_widget_focus_viewport->set_corner_radius_all(0);
		style_widget_focus_viewport->set_border_width_all(2);
		style_widget_focus_viewport->set_border_color(in_config.mono_color * Color(1, 1, 1, 0.07));
		style_widget_focus_viewport->set_draw_center(false);
		in_theme->set_stylebox("FocusViewport", EditorStringName(EditorStyles), style_widget_focus_viewport);

		in_theme->set_stylebox(SCENE_NAME(panel), "ScrollContainer", in_config.base_empty_style);
		in_theme->set_stylebox("focus", "ScrollContainer", in_config.focus_style);

		in_theme->set_constant("scrollbar_margin_left", "ScrollContainer", 0);
		in_theme->set_constant("scrollbar_margin_top", "ScrollContainer", 0);
		in_theme->set_constant("scrollbar_margin_right", "ScrollContainer", 0);
		in_theme->set_constant("scrollbar_margin_bottom", "ScrollContainer", 0);

		// Scroll hints.
		in_theme->set_color("scroll_hint_vertical_color", "ScrollContainer", Color(0, 0, 0, in_config.dark_theme ? 1.0 : 0.5));
		in_theme->set_color("scroll_hint_horizontal_color", "ScrollContainer", Color(0, 0, 0, in_config.dark_theme ? 1.0 : 0.5));

		// This stylebox is used in 3d and 2d viewports (no borders).
		Ref<StyleBoxFlat> style_content_panel_vp = in_config.content_panel_style->duplicate();
		style_content_panel_vp->set_content_margin_individual(in_config.border_width * 2, EDSCALE_RND(in_config.base_margin), in_config.border_width * 2, in_config.border_width * 2);
		in_theme->set_stylebox("Content", EditorStringName(EditorStyles), style_content_panel_vp);

		// Only a palette rounds the main screen.
		in_theme->set_type_variation("IslandRing", "Panel");
		in_theme->set_stylebox(SCENE_NAME(panel), "IslandRing", EditorThemeManager::make_empty_stylebox());

		// 3D/Spatial editor.
		Ref<StyleBoxFlat> style_info_3d_viewport = in_config.base_style->duplicate();
		Color bg_color = style_info_3d_viewport->get_bg_color() * Color(1, 1, 1, 0.5);
		if (!in_config.dark_theme) {
			// Always use a dark background for the 3D viewport, even in light themes.
			// This is displayed as an overlay of the 3D scene, whose appearance doesn't change with the editor theme.
			// On top of that, dark overlays are more readable than light overlays.
			bg_color.invert();
		}
		style_info_3d_viewport->set_bg_color(bg_color);
		style_info_3d_viewport->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin * 2));
		in_theme->set_stylebox("Information3dViewport", EditorStringName(EditorStyles), style_info_3d_viewport);

		// 2D, 3D, and Game toolbar.
		in_theme->set_type_variation("MainToolBarMargin", "MarginContainer");
		in_theme->set_constant("margin_left", "MainToolBarMargin", EDSCALE_RND(4));
		in_theme->set_constant("margin_right", "MainToolBarMargin", EDSCALE_RND(4));
		in_theme->set_constant("margin_top", "MainToolBarMargin", EDSCALE);
		in_theme->set_constant("margin_bottom", "MainToolBarMargin", EDSCALE);

		// 2D and 3D contextual toolbar.
		// Use a custom stylebox to make contextual menu items stand out from the rest.
		// This helps with editor usability as contextual menu items change when selecting nodes,
		// even though it may not be immediately obvious at first.
		Ref<StyleBoxFlat> toolbar_stylebox = in_config.base_style->duplicate();
		toolbar_stylebox->set_bg_color(in_config.surface_higher_color);
		toolbar_stylebox->set_content_margin_all(0);
		in_theme->set_stylebox("ContextualToolbar", EditorStringName(EditorStyles), toolbar_stylebox);

		// Script editor.
		in_theme->set_stylebox("ScriptEditor", EditorStringName(EditorStyles), EditorThemeManager::make_empty_stylebox(0, 0, 0, 0));

		// Game view.
		in_theme->set_type_variation("GamePanel", "Panel");
		Ref<StyleBoxFlat> game_panel = in_theme->get_stylebox(SCENE_NAME(panel), CACHED_NAME("Panel"))->duplicate();
		game_panel->set_corner_radius_all(0);
		in_theme->set_stylebox(SCENE_NAME(panel), "GamePanel", game_panel);

		// Main menu.
		in_theme->set_color("font_selected_color", "MainScreenContainer", in_config.accent_color);
		in_theme->set_color("font_unselected_color", "MainScreenContainer", in_config.font_color);
		in_theme->set_color("icon_selected_color", "MainScreenContainer", in_config.accent_color);
		in_theme->set_color("icon_unselected_color", "MainScreenContainer", in_config.icon_normal_color);
		in_theme->set_constant("h_separation", "MainScreenContainer", 4);
		in_theme->set_stylebox("tab_unselected", "MainScreenContainer", in_config.base_empty_wide_style);
		in_theme->set_stylebox("tab_selected", "MainScreenContainer", in_config.base_empty_wide_style);
		in_theme->set_stylebox("tab_hovered", "MainScreenContainer", in_config.base_empty_wide_style);
		in_theme->set_constant("tab_separation", "MainScreenContainer", 8 * EDSCALE);

		// Main screen buttons.
		const Color mb_font_color = in_config.font_color * Color(1, 1, 1, 0.95);
		const Color mb_font_hover_color = in_config.font_hover_color * Color(1, 1, 1, 0.95);
		const Color mb_font_hover_pressed_color = in_config.accent_color.lerp(in_config.mono_color, 0.2);

		in_theme->set_color(SCENE_NAME(font_color), "MainScreenButton", mb_font_color);
		in_theme->set_color("font_hover_color", "MainScreenButton", mb_font_hover_color);
		in_theme->set_color("font_pressed_color", "MainScreenButton", in_config.accent_color);
		in_theme->set_color("font_hover_pressed_color", "MainScreenButton", mb_font_hover_pressed_color);

		const Color mb_icon_normal_color = in_config.icon_normal_color * Color(1, 1, 1, 0.95);
		const Color mb_icon_hover_color = in_config.icon_hover_color * Color(1, 1, 1, 0.95);

		in_theme->set_color("icon_normal_color", "MainScreenButton", mb_icon_normal_color);
		in_theme->set_color("icon_hover_color", "MainScreenButton", mb_icon_hover_color);

		in_theme->set_type_variation("MainMenuBar", "FlatMenuButton");
		in_theme->set_stylebox(CoreStringName(normal), "MainMenuBar", in_config.flat_button);
		in_theme->set_stylebox(SCENE_NAME(pressed), "MainMenuBar", in_config.flat_button_pressed);
		in_theme->set_stylebox(SCENE_NAME(hover), "MainMenuBar", in_config.flat_button_hover);
		in_theme->set_stylebox("hover_pressed", "MainMenuBar", in_config.flat_button_hover_pressed);

		// Run bar.
		Ref<StyleBoxFlat> run_bar_hover = in_config.base_style->duplicate();
		run_bar_hover->set_bg_color(in_config.mono_color * Color(1, 1, 1, 0.1));
		run_bar_hover->set_content_margin_all(0);

		in_theme->set_type_variation("RunBarButton", "FlatMenuButton");
		in_theme->set_stylebox("disabled", "RunBarButton", in_config.base_empty_wide_style);
		in_theme->set_stylebox(SCENE_NAME(pressed), "RunBarButton", in_config.base_empty_wide_style);
		in_theme->set_stylebox(SCENE_NAME(hover), "RunBarButton", run_bar_hover);

		// Needs to present even if unused.
		in_theme->set_type_variation("RunBarButtonMovieMakerDisabled", "RunBarButton");

		Ref<StyleBoxFlat> movie_maker_button_enabled_hover = run_bar_hover->duplicate();
		movie_maker_button_enabled_hover->set_bg_color(in_config.accent_color.lightened(0.2));

		in_theme->set_type_variation("RunBarButtonMovieMakerEnabled", "RunBarButton");
		in_theme->set_stylebox("hover_pressed", "RunBarButtonMovieMakerEnabled", movie_maker_button_enabled_hover);
		in_theme->set_color("icon_normal_color", "RunBarButtonMovieMakerEnabled", Color(0, 0, 0, 0.7));
		in_theme->set_color("icon_pressed_color", "RunBarButtonMovieMakerEnabled", Color(0, 0, 0, 0.84));
		in_theme->set_color("icon_hover_color", "RunBarButtonMovieMakerEnabled", Color(0, 0, 0, 0.9));
		in_theme->set_color("icon_hover_pressed_color", "RunBarButtonMovieMakerEnabled", Color(0, 0, 0, 0.84));

		// Bottom panel.
		Ref<StyleBoxFlat> style_bottom_panel = in_config.content_panel_style->duplicate();
		style_bottom_panel->set_content_margin_all(in_config.tab_container_style->get_content_margin(SIDE_LEFT));
		style_bottom_panel->set_content_margin(SIDE_BOTTOM, in_config.content_panel_style->get_content_margin(SIDE_BOTTOM));
		style_bottom_panel->set_border_width(SIDE_BOTTOM, 0);
		style_bottom_panel->set_corner_radius_all(EDSCALE_RND(in_config.corner_radius));
		style_bottom_panel->set_corner_radius(CORNER_BOTTOM_LEFT, 0);
		style_bottom_panel->set_corner_radius(CORNER_BOTTOM_RIGHT, 0);

		Ref<StyleBoxFlat> style_bottom_panel_hidden = style_bottom_panel->duplicate();
		style_bottom_panel_hidden->set_content_margin(SIDE_TOP, 0);
		Ref<StyleBoxFlat> style_bottom_panel_tabbar = in_config.content_panel_style->duplicate();
		style_bottom_panel_tabbar->set_content_margin(SIDE_TOP, 0);

		Ref<StyleBoxEmpty> style_bottom_tab = in_config.base_empty_style->duplicate();
		style_bottom_tab->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin));

		Ref<StyleBoxFlat> bottom_panel_button_pressed = in_config.flat_button_pressed->duplicate();
		bottom_panel_button_pressed->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin));

		Ref<StyleBoxFlat> bottom_panel_button_hover = in_config.flat_button_hover->duplicate();
		bottom_panel_button_hover->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin));

		in_theme->set_stylebox("BottomPanel", EditorStringName(EditorStyles), style_bottom_panel);
		in_theme->set_stylebox("DockBleed", EditorStringName(EditorStyles), style_bottom_panel);
		in_theme->set_type_variation("BottomPanel", "TabContainer");
		in_theme->set_stylebox(SCENE_NAME(panel), "BottomPanel", style_bottom_panel_hidden);
		in_theme->set_stylebox("tabbar_background", "BottomPanel", style_bottom_panel_tabbar);
		in_theme->set_stylebox("BottomPanelOpenBar", EditorStringName(EditorStyles), style_bottom_panel_tabbar);
		in_theme->set_stylebox("tab_selected", "BottomPanel", bottom_panel_button_pressed);
		in_theme->set_stylebox("tab_hovered", "BottomPanel", bottom_panel_button_hover);
		in_theme->set_stylebox("tab_unselected", "BottomPanel", style_bottom_tab);
		in_theme->set_color("font_unselected_color", "BottomPanel", in_config.font_color);
		in_theme->set_color("font_hovered_color", "BottomPanel", in_config.font_hover_color);
		in_theme->set_color("font_selected_color", "BottomPanel", in_config.font_hover_color);
		in_theme->set_constant("tab_separation", "BottomPanel", in_config.separation_margin);

		in_theme->set_type_variation("BottomPanelButton", "FlatMenuButton");

		// Use bigger margin for buttons in bottom panel to make them easier to press.
		Ref<StyleBoxEmpty> bottom_panel_button = in_config.base_empty_style->duplicate();
		bottom_panel_button->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin));
		in_theme->set_stylebox(CoreStringName(normal), "BottomPanelButton", bottom_panel_button);

		in_theme->set_stylebox(SCENE_NAME(hover), "BottomPanelButton", bottom_panel_button_hover);
		in_theme->set_stylebox(SCENE_NAME(pressed), "BottomPanelButton", bottom_panel_button_pressed);
		in_theme->set_stylebox("hover_pressed", "BottomPanelButton", bottom_panel_button_pressed);

		// Don't tint the icon even when in "pressed" state.
		in_theme->set_color("icon_pressed_color", "BottomPanelButton", Color(1, 1, 1, 1));
		Color icon_hover_color = in_config.icon_normal_color * (in_config.dark_icon_and_font ? 1.15 : 1.0);
		icon_hover_color.a = 1.0;
		in_theme->set_color("icon_hover_color", "BottomPanel", icon_hover_color);
		in_theme->set_color("icon_hover_pressed_color", "BottomPanel", icon_hover_color);
		in_theme->set_color("icon_hover_color", "BottomPanelButton", icon_hover_color);
		in_theme->set_color("icon_hover_pressed_color", "BottomPanelButton", in_config.accent_color);
		in_theme->set_color("icon_pressed_color", "BottomPanelButton", in_config.accent_color);

		// Audio bus.
		Ref<StyleBoxFlat> audio_bus = in_config.base_style->duplicate();
		audio_bus->set_bg_color(in_config.surface_high_color);
		in_theme->set_stylebox(CoreStringName(normal), "EditorAudioBus", audio_bus);
		in_theme->set_stylebox("focus", "EditorAudioBus", in_config.focus_style);
		Ref<StyleBoxFlat> audio_bus_master = in_config.base_style->duplicate();
		audio_bus_master->set_bg_color(in_config.surface_higher_color);
		in_theme->set_stylebox("master", "EditorAudioBus", audio_bus_master);
	}

	// Editor GUI widgets.
	{
		// EditorSpinSlider.
		in_theme->set_color("label_color", "EditorSpinSlider", in_config.font_color);
		in_theme->set_color("read_only_label_color", "EditorSpinSlider", in_config.font_readonly_color);

		Ref<StyleBoxFlat> editor_spin_label_bg = in_config.base_style->duplicate();
		editor_spin_label_bg->set_bg_color(in_config.surface_lower_color);
		editor_spin_label_bg->set_content_margin_all(EDSCALE_RND(in_config.base_margin));
		in_theme->set_stylebox("label_bg", "EditorSpinSlider", editor_spin_label_bg);

		// TODO: Use separate arrows instead like on SpinBox. Planned for a different PR.
		in_theme->set_icon("updown", "EditorSpinSlider", in_theme->get_icon(CACHED_NAME("GuiSpinboxUpdown"), EditorStringName(EditorIcons)));
		in_theme->set_icon("updown_disabled", "EditorSpinSlider", in_theme->get_icon(CACHED_NAME("GuiSpinboxUpdownDisabled"), EditorStringName(EditorIcons)));

		// EditorSpinSliders with a label have more space on the left, so add an
		// higher margin to match the location where the text begins.
		// The margin values below were determined by empirical testing.
		in_theme->set_constant("line_edit_margin", "EditorSpinSlider", EDSCALE_RND(28));
		in_theme->set_constant("line_edit_margin_empty", "EditorSpinSlider", EDSCALE_RND(20));

		// Launch Pad and Play buttons.
		Ref<StyleBoxFlat> style_launch_pad_movie = in_config.base_style->duplicate();
		style_launch_pad_movie->set_content_margin_all(EDSCALE_RND(in_config.base_margin));
		style_launch_pad_movie->set_bg_color(in_config.accent_color * Color(1, 1, 1, 0.2));
		style_launch_pad_movie->set_border_color(in_config.accent_color * Color(1, 1, 1, 0.8));
		style_launch_pad_movie->set_border_width_all(EDSCALE_RND(2));
		in_theme->set_stylebox("LaunchPadMovieMode", EditorStringName(EditorStyles), style_launch_pad_movie);

		int pad_normal_margin = style_launch_pad_movie->get_minimum_size().width / 2;
		Ref<StyleBoxEmpty> style_launch_pad = heap_new(StyleBoxEmpty);
		style_launch_pad->set_content_margin_all(pad_normal_margin);
		in_theme->set_stylebox("LaunchPadNormal", EditorStringName(EditorStyles), style_launch_pad);

		Ref<StyleBoxFlat> style_launch_pad_recovery_mode = EditorThemeManager::make_flat_stylebox(in_config.dark_color_1, EDSCALE_RND(2), 0, EDSCALE_RND(2), 0, in_config.corner_radius);
		style_launch_pad_recovery_mode->set_bg_color(in_config.accent_color * Color(1, 1, 1, 0.1));
		style_launch_pad_recovery_mode->set_border_color(in_config.warning_color);
		style_launch_pad_recovery_mode->set_border_width_all(EDSCALE_RND(2));
		style_launch_pad_recovery_mode->set_corner_radius_all(EDSCALE_RND(in_config.corner_radius));
		in_theme->set_stylebox("LaunchPadRecoveryMode", EditorStringName(EditorStyles), style_launch_pad_recovery_mode);

		in_theme->set_stylebox("MovieWriterButtonNormal", EditorStringName(EditorStyles), EditorThemeManager::make_empty_stylebox(0, 0, 0, 0));
		Ref<StyleBoxFlat> style_write_movie_button = in_config.base_style->duplicate();
		style_write_movie_button->set_bg_color(in_config.accent_color * Color(1, 1, 1, 0.8));
		style_write_movie_button->set_content_margin_all(0);
		in_theme->set_stylebox("MovieWriterButtonPressed", EditorStringName(EditorStyles), style_write_movie_button);

		// Profiler autostart indicator panel.
		Ref<StyleBoxFlat> style_profiler_autostart = EditorThemeManager::make_flat_stylebox(in_config.dark_color_1, EDSCALE_RND(2), 0, EDSCALE_RND(2), 0, in_config.corner_radius);
		style_profiler_autostart->set_bg_color(Color(1, 0.867, 0.396));
		style_profiler_autostart->set_corner_radius_all(EDSCALE_RND(in_config.corner_radius));
		in_theme->set_type_variation("ProfilerAutostartIndicator", "Button");
		in_theme->set_stylebox(CoreStringName(normal), "ProfilerAutostartIndicator", style_profiler_autostart);
		in_theme->set_stylebox(SCENE_NAME(pressed), "ProfilerAutostartIndicator", style_profiler_autostart);
		in_theme->set_stylebox(SCENE_NAME(hover), "ProfilerAutostartIndicator", style_profiler_autostart);

		// Recovery mode button style
		Ref<StyleBoxFlat> style_recovery_mode_button = in_config.button_style_pressed->duplicate();
		style_recovery_mode_button->set_bg_color(in_config.warning_color);
		style_recovery_mode_button->set_corner_radius_all(EDSCALE_RND(in_config.corner_radius));
		style_recovery_mode_button->set_content_margin_all(0);
		// Recovery mode button is implicitly styled from the panel's background.
		// So, remove any existing borders. (e.g. from draw_extra_borders config)
		style_recovery_mode_button->set_border_width_all(0);
		style_recovery_mode_button->set_expand_margin(SIDE_RIGHT, EDSCALE_RND(2));
		in_theme->set_stylebox("RecoveryModeButton", EditorStringName(EditorStyles), style_recovery_mode_button);
	}

	// Standard GUI variations.
	{
		// Custom theme type for MarginContainer with 4px margins.
		in_theme->set_type_variation("MarginContainer4px", "MarginContainer");
		in_theme->set_constant("margin_left", "MarginContainer4px", EDSCALE_RND(4));
		in_theme->set_constant("margin_top", "MarginContainer4px", EDSCALE_RND(4));
		in_theme->set_constant("margin_right", "MarginContainer4px", EDSCALE_RND(4));
		in_theme->set_constant("margin_bottom", "MarginContainer4px", EDSCALE_RND(4));

		// Header LinkButton variation.
		in_theme->set_type_variation("HeaderSmallLink", "LinkButton");
		in_theme->set_font(SCENE_NAME(font), "HeaderSmallLink", in_theme->get_font(SCENE_NAME(font), CACHED_NAME("HeaderSmall")));
		in_theme->set_font_size(SCENE_NAME(font_size), "HeaderSmallLink", in_theme->get_font_size(SCENE_NAME(font_size), CACHED_NAME("HeaderSmall")));

		// Flat button variations.
		{
			in_theme->set_type_variation(SCENE_NAME(FlatButton), "Button");
			in_theme->set_stylebox(CoreStringName(normal), SCENE_NAME(FlatButton), in_config.base_empty_wide_style);
			in_theme->set_stylebox(SCENE_NAME(hover), SCENE_NAME(FlatButton), in_config.flat_button_hover);
			in_theme->set_stylebox(SCENE_NAME(pressed), SCENE_NAME(FlatButton), in_config.flat_button_pressed);
			in_theme->set_stylebox("hover_pressed", SCENE_NAME(FlatButton), in_config.flat_button_hover_pressed);
			in_theme->set_stylebox("disabled", SCENE_NAME(FlatButton), in_config.base_empty_wide_style);

			in_theme->set_stylebox("normal_mirrored", SCENE_NAME(FlatButton), in_config.base_empty_wide_style);
			in_theme->set_stylebox("hover_mirrored", SCENE_NAME(FlatButton), in_config.flat_button_hover);
			in_theme->set_stylebox("pressed_mirrored", SCENE_NAME(FlatButton), in_config.flat_button_pressed);
			in_theme->set_stylebox("hover_pressed_mirrored", SCENE_NAME(FlatButton), in_config.flat_button_hover_pressed);
			in_theme->set_stylebox("disabled_mirrored", SCENE_NAME(FlatButton), in_config.base_empty_wide_style);

			in_theme->set_stylebox(CoreStringName(normal), "FlatMenuButton", in_config.base_empty_wide_style);
			in_theme->set_stylebox(SCENE_NAME(hover), "FlatMenuButton", in_config.flat_button_hover);
			in_theme->set_stylebox(SCENE_NAME(pressed), "FlatMenuButton", in_config.flat_button_pressed);
			in_theme->set_stylebox("hover_pressed", "FlatMenuButton", in_config.flat_button_hover_pressed);
			in_theme->set_stylebox("disabled", "FlatMenuButton", in_config.base_empty_wide_style);

			in_theme->set_stylebox("normal_mirrored", "FlatMenuButton", in_config.base_empty_wide_style);
			in_theme->set_stylebox("hover_mirrored", "FlatMenuButton", in_config.flat_button_hover);
			in_theme->set_stylebox("pressed_mirrored", "FlatMenuButton", in_config.flat_button_pressed);
			in_theme->set_stylebox("hover_pressed_mirrored", "FlatMenuButton", in_config.flat_button_hover_pressed);
			in_theme->set_stylebox("disabled_mirrored", "FlatMenuButton", in_config.base_empty_wide_style);

			// Variations for buttons that shouldn't tint their icons.

			in_theme->set_type_variation("FlatButtonNoIconTint", "FlatButton");
			in_theme->set_color("icon_pressed_color", "FlatButtonNoIconTint", in_config.icon_normal_color);
			in_theme->set_color("icon_hover_color", "FlatButtonNoIconTint", in_config.dark_icon_and_font ? in_config.mono_color : in_config.mono_color_inv);
			in_theme->set_color("icon_hover_pressed_color", "FlatButtonNoIconTint", in_config.dark_icon_and_font ? in_config.mono_color : in_config.mono_color_inv);

			in_theme->set_type_variation("FlatMenuButtonNoIconTint", "FlatMenuButton");
			in_theme->set_color("icon_pressed_color", "FlatMenuButtonNoIconTint", in_config.icon_normal_color);
			in_theme->set_color("icon_hover_color", "FlatMenuButtonNoIconTint", in_config.dark_icon_and_font ? in_config.mono_color : in_config.mono_color_inv);
			in_theme->set_color("icon_hover_pressed_color", "FlatMenuButtonNoIconTint", in_config.dark_icon_and_font ? in_config.mono_color : in_config.mono_color_inv);

			// Variation for Editor Log filter buttons.

			in_theme->set_type_variation("EditorLogFilterButton", "Button");
			// When pressed, don't tint the icons with the accent color, just leave them normal.
			in_theme->set_color("icon_pressed_color", "EditorLogFilterButton", in_config.icon_normal_color);
			// When unpressed, dim the icons.
			Color icon_normal_color = Color(in_config.icon_normal_color, (in_config.dark_icon_and_font ? 0.4 : 0.8));
			in_theme->set_color("icon_normal_color", "EditorLogFilterButton", icon_normal_color);
			Color icon_hover_color = in_config.icon_normal_color * (in_config.dark_icon_and_font ? 1.15 : 1.0);
			icon_hover_color.a = 1.0;
			in_theme->set_color("icon_hover_color", "EditorLogFilterButton", icon_hover_color);
			in_theme->set_color("icon_hover_pressed_color", "EditorLogFilterButton", icon_hover_color);

			in_theme->set_stylebox(CoreStringName(normal), "EditorLogFilterButton", in_config.base_empty_style);
			in_theme->set_stylebox(SCENE_NAME(hover), "EditorLogFilterButton", in_config.flat_button_hover);
			in_theme->set_stylebox(SCENE_NAME(pressed), "EditorLogFilterButton", in_config.flat_button_pressed);
			in_theme->set_stylebox("hover_pressed", "EditorLogFilterButton", in_config.flat_button_hover_pressed);

			in_theme->set_type_variation("TouchActionsPanelButton", "FlatButtonNoIconTint");
			Ref<StyleBoxFlat> tap_button_hover = in_config.flat_button_hover->duplicate();
			Color hover_color = in_config.flat_button_hover_color;
			hover_color.a = 0.25f;
			tap_button_hover->set_bg_color(hover_color);
			in_theme->set_stylebox(SCENE_NAME(hover), "TouchActionsPanelButton", tap_button_hover);
		}

		// Checkbox.
		{
			in_theme->set_type_variation("CheckBoxNoIconTint", "CheckBox");
			in_theme->set_color("icon_pressed_color", "CheckBoxNoIconTint", in_config.icon_normal_color);
			in_theme->set_color("icon_hover_color", "CheckBoxNoIconTint", in_config.dark_icon_and_font ? in_config.mono_color : in_config.mono_color_inv);
			in_theme->set_color("icon_hover_pressed_color", "CheckBoxNoIconTint", in_config.dark_icon_and_font ? in_config.mono_color : in_config.mono_color_inv);

			in_theme->set_type_variation("CheckBoxNoIconTintNoDim", "CheckBoxNoIconTint");
			if (!in_config.dark_icon_and_font) {
				// Overblown white to offset icon dimming.
				in_theme->set_color("checkbox_unchecked_color", "CheckBoxNoIconTintNoDim", Color(3, 3, 3));
			}
		}

		// Buttons styles that stand out against the panel background.
		{
			in_theme->set_type_variation("PanelBackgroundButton", "Button");

			Ref<StyleBoxFlat> panel_button_style = in_config.button_style->duplicate();
			panel_button_style->set_bg_color(in_config.base_color.lerp(in_config.mono_color, 0.08));

			Ref<StyleBoxFlat> panel_button_style_hover = in_config.button_style_hover->duplicate();
			panel_button_style_hover->set_bg_color(in_config.base_color.lerp(in_config.mono_color, 0.16));

			Ref<StyleBoxFlat> panel_button_style_pressed = in_config.button_style_pressed->duplicate();
			panel_button_style_pressed->set_bg_color(in_config.base_color.lerp(in_config.mono_color, 0.20));

			Ref<StyleBoxFlat> panel_button_style_disabled = in_config.button_style_disabled->duplicate();
			panel_button_style_disabled->set_bg_color(in_config.disabled_bg_color);

			in_theme->set_stylebox(CoreStringName(normal), "PanelBackgroundButton", panel_button_style);
			in_theme->set_stylebox(SCENE_NAME(hover), "PanelBackgroundButton", panel_button_style_hover);
			in_theme->set_stylebox(SCENE_NAME(pressed), "PanelBackgroundButton", panel_button_style_pressed);
			in_theme->set_stylebox("disabled", "PanelBackgroundButton", panel_button_style_disabled);
		}

		// Top bar selectors.
		in_theme->set_type_variation("TopBarOptionButton", "OptionButton");
		in_theme->set_font(SCENE_NAME(font), "TopBarOptionButton", in_theme->get_font(CACHED_NAME("bold"), EditorStringName(EditorFonts)));
		in_theme->set_font_size(SCENE_NAME(font_size), "TopBarOptionButton", in_theme->get_font_size(CACHED_NAME("bold_size"), EditorStringName(EditorFonts)));

		// Complex editor windows.
		in_theme->set_stylebox(SCENE_NAME(panel), "EditorSettingsDialog", in_config.window_complex_style);
		in_theme->set_stylebox(SCENE_NAME(panel), "ProjectSettingsEditor", in_config.window_complex_style);
		in_theme->set_stylebox(SCENE_NAME(panel), "ProjectExportDialog", in_config.window_complex_style);
		in_theme->set_stylebox(SCENE_NAME(panel), "SceneImportSettingsDialog", in_config.window_complex_style);
		in_theme->set_stylebox(SCENE_NAME(panel), "EditorAbout", in_config.window_complex_style);
		in_theme->set_stylebox(SCENE_NAME(panel), "ThemeItemEditorDialog", in_config.window_complex_style);

		// Buttons in material previews.
		{
			const Color dim_light_color = in_config.icon_normal_color.darkened(0.24);
			const Color dim_light_highlighted_color = in_config.icon_normal_color.darkened(0.18);
			Ref<StyleBox> sb_empty_borderless = EditorThemeManager::make_empty_stylebox();

			in_theme->set_type_variation("PreviewLightButton", "Button");
			// When pressed, don't use the accent color tint. When unpressed, dim the icon.
			in_theme->set_color("icon_normal_color", "PreviewLightButton", dim_light_color);
			in_theme->set_color("icon_focus_color", "PreviewLightButton", dim_light_color);
			in_theme->set_color("icon_pressed_color", "PreviewLightButton", in_config.icon_normal_color);
			in_theme->set_color("icon_hover_pressed_color", "PreviewLightButton", in_config.icon_normal_color);
			// Unpressed icon is dim, so use a dim highlight.
			in_theme->set_color("icon_hover_color", "PreviewLightButton", dim_light_highlighted_color);

			in_theme->set_stylebox(CoreStringName(normal), "PreviewLightButton", sb_empty_borderless);
			in_theme->set_stylebox(SCENE_NAME(hover), "PreviewLightButton", sb_empty_borderless);
			in_theme->set_stylebox("focus", "PreviewLightButton", sb_empty_borderless);
			in_theme->set_stylebox(SCENE_NAME(pressed), "PreviewLightButton", sb_empty_borderless);
		}

		// TabContainerOdd variation.
		{
			// Used for tabs against the base color background in the classic theme.
			in_theme->set_type_variation("TabContainerOdd", "TabContainer");

			Ref<StyleBoxFlat> style_tab_selected_odd = in_theme->get_stylebox(CACHED_NAME("tab_selected"), CACHED_NAME("TabContainer"))->duplicate();
			style_tab_selected_odd->set_bg_color(in_config.surface_base_color);
			in_theme->set_stylebox("tab_selected", "TabContainerOdd", style_tab_selected_odd);

			Ref<StyleBoxFlat> style_panel_odd = in_theme->get_stylebox(SCENE_NAME(panel), CACHED_NAME("TabContainer"))->duplicate();
			style_panel_odd->set_bg_color(in_config.surface_base_color);
			in_theme->set_stylebox(SCENE_NAME(panel), "TabContainerOdd", style_panel_odd);

			in_theme->set_stylebox("tabbar_background", "TabContainerOdd", in_theme->get_stylebox(CACHED_NAME("tabbar_background"), CACHED_NAME("TabContainer")));
		}

		// TabContainerInner, TabBarInner, PanelContainerTabbarInner variations.
		{
			// Used for tabs against the base color background in the modern theme.
			in_theme->set_type_variation("TabContainerInner", "TabContainer");
			in_theme->set_type_variation("TabBarInner", "TabBar");
			in_theme->set_type_variation("PanelContainerTabbarInner", "PanelContainer");

			Ref<StyleBoxFlat> style_tab_selected_inner = in_theme->get_stylebox(CACHED_NAME("tab_selected"), CACHED_NAME("TabContainer"))->duplicate();
			style_tab_selected_inner->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 4), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin * 4), EDSCALE_RND(in_config.base_margin * 2));
			style_tab_selected_inner->set_corner_radius_all(EDSCALE_RND(in_config.corner_radius));
			in_theme->set_stylebox("tab_selected", "TabContainerInner", style_tab_selected_inner);
			in_theme->set_stylebox("tab_selected", "TabBarInner", style_tab_selected_inner);

			Color background_color = in_config.surface_lower_color.lerp(in_config.mono_color_inv, 0.15);

			Ref<StyleBoxFlat> style_tab_unselected_inner = style_tab_selected_inner->duplicate();
			style_tab_unselected_inner->set_bg_color(background_color);
			in_theme->set_stylebox("tab_unselected", "TabContainerInner", style_tab_unselected_inner);
			in_theme->set_stylebox("tab_unselected", "TabBarInner", style_tab_unselected_inner);

			Ref<StyleBoxFlat> style_tab_hovered_inner = style_tab_selected_inner->duplicate();
			style_tab_hovered_inner->set_bg_color(background_color.lerp(in_config.mono_color, 0.05));
			in_theme->set_stylebox("tab_hovered", "TabContainerInner", style_tab_hovered_inner);
			in_theme->set_stylebox("tab_hovered", "TabBarInner", style_tab_hovered_inner);

			Ref<StyleBoxFlat> style_tab_disabled_inner = style_tab_selected_inner->duplicate();
			style_tab_disabled_inner->set_bg_color(background_color);
			in_theme->set_stylebox("tab_disabled", "TabContainerInner", style_tab_disabled_inner);
			in_theme->set_stylebox("tab_disabled", "TabBarInner", style_tab_disabled_inner);

			Ref<StyleBoxFlat> style_tabbar_background_inner = in_theme->get_stylebox(CACHED_NAME("tabbar_background"), CACHED_NAME("TabContainer"))->duplicate();
			style_tabbar_background_inner->set_content_margin_all(EDSCALE_RND(in_config.base_margin));
			style_tabbar_background_inner->set_corner_radius_all(in_config.corner_radius > 0 ? EDSCALE_RND(in_config.corner_radius + in_config.base_margin) : 0);
			style_tabbar_background_inner->set_bg_color(background_color);

			in_theme->set_stylebox("tabbar_background", "TabContainerInner", style_tabbar_background_inner);

			in_theme->set_constant("tab_separation", "TabContainerInner", in_config.separation_margin);
			in_theme->set_constant("tab_separation", "TabBarInner", in_config.separation_margin);

			in_theme->set_stylebox(SCENE_NAME(panel), "PanelContainerTabbarInner", style_tabbar_background_inner);
		}

		// PanelContainerButtonGroup.
		{
			in_theme->set_type_variation("PanelContainerButtonGroup", "PanelContainer");

			Ref<StyleBoxFlat> style_button_group = in_theme->get_stylebox(CACHED_NAME("tabbar_background"), CACHED_NAME("TabContainer"))->duplicate();
			style_button_group->set_content_margin_all(in_config.base_margin * EDSCALE);
			style_button_group->set_corner_radius_all(in_config.corner_radius > 0 ? (in_config.corner_radius + in_config.base_margin) * EDSCALE : 0);
			style_button_group->set_bg_color(in_config.surface_lower_color.lerp(in_config.mono_color_inv, 0.15).lightened(0.02));

			in_theme->set_stylebox(SCENE_NAME(panel), "PanelContainerButtonGroup", style_button_group);
		}

		// VSeparatorButtonGroup.
		{
			in_theme->set_type_variation("VSeparatorButtonGroup", "VSeparator");

			Ref<StyleBoxLine> style_v_separator = in_theme->get_stylebox(CACHED_NAME("separator"), CACHED_NAME("VSeparator"))->duplicate();
			style_v_separator->set_color(in_config.base_color);

			in_theme->set_stylebox("separator", "VSeparatorButtonGroup", style_v_separator);
		}

		// TreeLineEdit.
		{
			Ref<StyleBoxFlat> tree_line_edit_style = in_theme->get_stylebox(CoreStringName(normal), CACHED_NAME("LineEdit"))->duplicate();
			tree_line_edit_style->set_corner_radius_all(0);

			Ref<StyleBoxFlat> tree_line_edit_style_focus = in_theme->get_stylebox("focus", CACHED_NAME("LineEdit"))->duplicate();
			tree_line_edit_style_focus->set_corner_radius_all(0);

			in_theme->set_type_variation("TreeLineEdit", "LineEdit");
			in_theme->set_stylebox(CoreStringName(normal), "TreeLineEdit", tree_line_edit_style);
			in_theme->set_stylebox("focus", "TreeLineEdit", tree_line_edit_style_focus);
		}

		// EditorValidationPanel.
		Ref<StyleBoxFlat> editor_validation_panel = in_config.base_style->duplicate();
		editor_validation_panel->set_bg_color(in_config.surface_low_color);
		editor_validation_panel->set_content_margin_individual(EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 0.5), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 0.5));
		in_theme->set_stylebox(SCENE_NAME(panel), "EditorValidationPanel", editor_validation_panel);

		// Sidebars.
		{
			in_theme->set_type_variation("ScrollContainerSecondary", "ScrollContainer");
			in_theme->set_type_variation("TreeSecondary", "Tree");
			in_theme->set_type_variation("ItemListSecondary", "ItemList");
			in_theme->set_type_variation("EditorAudioBusEffectsTree", "Tree");
			in_theme->set_type_variation("EditorAudioBusAddBusPanel", "PanelContainer");

			Ref<StyleBoxFlat> style_sidebar = in_config.base_style->duplicate();
			style_sidebar->set_bg_color(in_config.surface_low_color);
			// A filled panel sits one pad inside an island, so it shares the island's center.
			style_sidebar->set_corner_radius_all(EDSCALE_RND(EditorMetrics::CARD_RADIUS));
			if (in_config.draw_extra_borders) {
				style_sidebar->set_border_width_all(EDSCALE_RND(1));
				style_sidebar->set_border_color(in_config.extra_border_color_2);
			}

			in_theme->set_stylebox(SCENE_NAME(panel), "ScrollContainerSecondary", style_sidebar);
			in_theme->set_stylebox(SCENE_NAME(panel), "TreeSecondary", style_sidebar);
			in_theme->set_stylebox(SCENE_NAME(panel), "ItemListSecondary", style_sidebar);
			in_theme->set_constant("scroll_bar_h_separation", "ItemListSecondary", style_sidebar->get_margin(SIDE_RIGHT));
			// Use it for EditorDebuggerInspector in StackTrace to keep the default 3-column layout,
			// as the debugger inspector is too small to be considered a main area.
			in_theme->set_stylebox(SCENE_NAME(panel), "EditorDebuggerInspector", style_sidebar);

			// TreeSecondary title headers
			Ref<StyleBoxFlat> style_tree_title_secondary = in_config.base_style->duplicate();
			Color secondary_title_color = _get_base_color(in_config, 1.6, 0.9);
			style_tree_title_secondary->set_bg_color(secondary_title_color);
			style_tree_title_secondary->set_border_color(Color(secondary_title_color, 0));
			style_tree_title_secondary->set_border_width(SIDE_LEFT, MAX(1, EDSCALE_RND(1)));
			style_tree_title_secondary->set_border_width(SIDE_RIGHT, MAX(1, EDSCALE_RND(1)));

			in_theme->set_stylebox("title_button_normal", "TreeSecondary", style_tree_title_secondary);
			in_theme->set_stylebox("title_button_hover", "TreeSecondary", style_tree_title_secondary);
			in_theme->set_stylebox("title_button_pressed", "TreeSecondary", style_tree_title_secondary);

			// EditorAudioBusEffectsTree
			Ref<StyleBoxFlat> style_audio_bus_effect_tree = in_config.base_style->duplicate();
			style_audio_bus_effect_tree->set_bg_color(_get_base_color(in_config, 0.3));
			if (in_config.draw_extra_borders) {
				style_audio_bus_effect_tree->set_border_width_all(EDSCALE_RND(1));
				style_audio_bus_effect_tree->set_border_color(in_config.extra_border_color_2);
			}
			in_theme->set_stylebox(SCENE_NAME(panel), "EditorAudioBusEffectsTree", style_audio_bus_effect_tree);
			in_theme->set_constant("h_separation", "EditorAudioBusEffectsTree", 0);

			in_theme->set_stylebox(SCENE_NAME(panel), "EditorAudioBusAddBusPanel", style_audio_bus_effect_tree);
		}

		// ForegroundPanel.
		{
			in_theme->set_type_variation("PanelForeground", "Panel");
			in_theme->set_type_variation("EditorInspectorForeground", "EditorInspector");

			in_theme->set_stylebox(SCENE_NAME(panel), "PanelForeground", in_config.foreground_panel);
			in_theme->set_stylebox(SCENE_NAME(panel), "EditorInspectorForeground", in_config.foreground_panel);
		}

		// TreeTable.
		{
			in_theme->set_type_variation("TreeTable", "Tree");

			in_theme->set_constant("h_separation", "TreeTable", 0);
			in_theme->set_constant("inner_item_margin_top", "TreeTable", EDSCALE_RND(in_config.base_margin));
			in_theme->set_constant("inner_item_margin_bottom", "TreeTable", EDSCALE_RND(in_config.base_margin));
			in_theme->set_constant("inner_item_margin_left", "TreeTable", EDSCALE_RND(in_config.base_margin * 3));
			in_theme->set_constant("inner_item_margin_right", "TreeTable", EDSCALE_RND(in_config.base_margin * 3));
			in_theme->set_constant("item_margin", "TreeTable", EDSCALE_RND(16));
			in_theme->set_constant("button_margin", "TreeTable", 0);

			Ref<StyleBoxEmpty> style_tree_panel = in_config.base_empty_style->duplicate();
			style_tree_panel->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin));
			in_theme->set_stylebox(SCENE_NAME(panel), "TreeTable", style_tree_panel);

			const Ref<StyleBoxFlat> style_tree_title = in_theme->get_stylebox("title_button_normal", "Tree")->duplicate();
			style_tree_title->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 3), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin * 3), EDSCALE_RND(in_config.base_margin * 2));
			in_theme->set_stylebox("title_button_normal", "TreeTable", style_tree_title);
			in_theme->set_stylebox("title_button_hover", "TreeTable", style_tree_title);
			in_theme->set_stylebox("title_button_pressed", "TreeTable", style_tree_title);

			const Ref<StyleBoxFlat> style_tree_selected = in_theme->get_stylebox("selected", "Tree")->duplicate();
			style_tree_selected->set_border_color(Color(style_tree_selected->get_bg_color(), 0));
			style_tree_selected->set_border_width(SIDE_LEFT, MAX(1, EDSCALE_RND(1)));
			style_tree_selected->set_border_width(SIDE_RIGHT, MAX(1, EDSCALE_RND(1)));
			in_theme->set_stylebox("selected", "TreeTable", style_tree_selected);

			const Ref<StyleBoxFlat> style_tree_hover = in_theme->get_stylebox("hovered", "Tree")->duplicate();
			style_tree_hover->set_border_color(Color(style_tree_hover->get_bg_color(), 0));
			style_tree_hover->set_border_width(SIDE_LEFT, MAX(1, EDSCALE_RND(1)));
			style_tree_hover->set_border_width(SIDE_RIGHT, MAX(1, EDSCALE_RND(1)));
			in_theme->set_stylebox("hovered", "TreeTable", style_tree_hover);

			const Ref<StyleBoxFlat> style_tree_hovered_selected = in_theme->get_stylebox("hovered_selected", "Tree")->duplicate();
			style_tree_hovered_selected->set_border_color(Color(style_tree_hovered_selected->get_bg_color(), 0));
			style_tree_hovered_selected->set_border_width(SIDE_LEFT, MAX(1, EDSCALE_RND(1)));
			style_tree_hovered_selected->set_border_width(SIDE_RIGHT, MAX(1, EDSCALE_RND(1)));
			in_theme->set_stylebox("hovered_selected", "TreeTable", style_tree_hovered_selected);

			const Ref<StyleBoxFlat> style_tree_dimmed = in_theme->get_stylebox("hovered_dimmed", "Tree")->duplicate();
			style_tree_dimmed->set_border_color(Color(style_tree_dimmed->get_bg_color(), 0));
			style_tree_dimmed->set_border_width(SIDE_LEFT, MAX(1, EDSCALE_RND(1)));
			style_tree_dimmed->set_border_width(SIDE_RIGHT, MAX(1, EDSCALE_RND(1)));
			in_theme->set_stylebox("hovered_dimmed", "TreeTable", in_theme->get_stylebox("hovered_dimmed", "Tree"));

			const Ref<StyleBoxFlat> style_button_pressed = in_theme->get_stylebox("button_pressed", "Tree")->duplicate();
			style_button_pressed->set_content_margin_individual(EDSCALE_RND(in_config.base_margin), 0, EDSCALE_RND(in_config.base_margin), 0);
			style_button_pressed->set_border_color(Color(style_button_pressed->get_bg_color(), 0));
			style_button_pressed->set_border_width(SIDE_LEFT, MAX(1, EDSCALE_RND(1)));
			style_button_pressed->set_border_width(SIDE_RIGHT, MAX(1, EDSCALE_RND(1)));
			in_theme->set_stylebox("button_pressed", "TreeTable", style_button_pressed);
			in_theme->set_stylebox("custom_button_pressed", "TreeTable", style_button_pressed);

			const Ref<StyleBoxFlat> style_button_hover = in_theme->get_stylebox("button_hover", "Tree")->duplicate();
			style_button_hover->set_content_margin_individual(EDSCALE_RND(in_config.base_margin), 0, EDSCALE_RND(in_config.base_margin), 0);
			style_button_hover->set_border_color(Color(style_button_hover->get_bg_color(), 0));
			style_button_hover->set_border_width(SIDE_LEFT, MAX(1, EDSCALE_RND(1)));
			style_button_hover->set_border_width(SIDE_RIGHT, MAX(1, EDSCALE_RND(1)));
			in_theme->set_stylebox("button_hover", "TreeTable", style_button_hover);
			in_theme->set_stylebox("custom_button_hover", "TreeTable", style_button_hover);

			const Ref<StyleBoxFlat> style_cursor = in_theme->get_stylebox("cursor", "Tree")->duplicate();
			style_cursor->set_border_color(Color(style_cursor->get_bg_color(), 0));
			style_cursor->set_border_width(SIDE_LEFT, MAX(1, EDSCALE_RND(1)));
			style_cursor->set_border_width(SIDE_RIGHT, MAX(1, EDSCALE_RND(1)));
			in_theme->set_stylebox("cursor", "TreeTable", style_cursor);

			const Ref<StyleBoxFlat> style_cursor_unfocused = in_theme->get_stylebox("cursor_unfocused", "Tree")->duplicate();
			style_cursor_unfocused->set_border_color(Color(style_cursor_unfocused->get_bg_color(), 0));
			style_cursor_unfocused->set_border_width(SIDE_LEFT, MAX(1, EDSCALE_RND(1)));
			style_cursor_unfocused->set_border_width(SIDE_RIGHT, MAX(1, EDSCALE_RND(1)));
			in_theme->set_stylebox("cursor_unfocused", "TreeTable", style_cursor_unfocused);
		}
	}

	// Editor inspector.
	{
		// Panel.
		in_theme->set_stylebox(SCENE_NAME(panel), "EditorInspector", in_config.base_empty_style);

		// Vertical separation between inspector areas.
		in_theme->set_type_variation("EditorInspectorContainer", "VBoxContainer");
		in_theme->set_constant("separation", "EditorInspectorContainer", Math::ceil(EDSCALE_RND(in_config.base_margin)));

		// Vertical separation between inspector sections.
		in_theme->set_type_variation("EditorSectionContainer", "VBoxContainer");
		in_theme->set_constant("separation", "EditorSectionContainer", EDSCALE_RND(in_config.base_margin * 0.5));

		// Vertical separation between inspector properties.
		in_theme->set_type_variation("EditorPropertyContainer", "VBoxContainer");
		in_theme->set_constant("separation", "EditorPropertyContainer", EDSCALE_RND(in_config.base_margin * 0.5));

		// EditorProperty.

		Ref<StyleBoxFlat> style_property_bg_selected = in_config.base_style->duplicate();
		style_property_bg_selected->set_bg_color(in_config.mono_color * Color(1, 1, 1, 0.05));

		Ref<StyleBoxFlat> style_property_child_bg = in_config.base_style->duplicate();
		style_property_child_bg->set_bg_color(in_config.surface_lower_color);
		style_property_child_bg->set_content_margin_all(EDSCALE_RND(in_config.base_margin));

		in_theme->set_stylebox("bg", "EditorProperty", in_config.base_empty_style);
		in_theme->set_stylebox("bg_selected", "EditorProperty", style_property_bg_selected);
		in_theme->set_stylebox("child_bg", "EditorProperty", style_property_child_bg);
		in_theme->set_constant("font_offset", "EditorProperty", EDSCALE_RND(12));

		const Color property_color = in_config.font_color.lerp(Color(0.5, 0.5, 0.5), 0.5);
		const Color readonly_color = property_color.lerp(in_config.dark_icon_and_font ? Color(0, 0, 0) : Color(1, 1, 1), 0.25);
		const Color readonly_warning_color = in_config.error_color.lerp(in_config.dark_icon_and_font ? Color(0, 0, 0) : Color(1, 1, 1), 0.25);

		in_theme->set_color("property_color", "EditorProperty", in_config.font_color);
		in_theme->set_color("readonly_color", "EditorProperty", readonly_color);
		in_theme->set_color("warning_color", "EditorProperty", in_config.warning_color);
		in_theme->set_color("readonly_warning_color", "EditorProperty", readonly_warning_color);

		Ref<StyleBoxFlat> style_property_group_note = in_config.base_style->duplicate();
		Color property_group_note_color = in_config.accent_color;
		property_group_note_color.a = 0.1;
		style_property_group_note->set_bg_color(property_group_note_color);
		in_theme->set_stylebox("bg_group_note", "EditorProperty", style_property_group_note);

		// EditorInspectorSection.

		Color inspector_section_color = in_config.font_color.lerp(Color(0.5, 0.5, 0.5), 0.35);
		in_theme->set_color(SCENE_NAME(font_color), "EditorInspectorSection", inspector_section_color);

		Color inspector_indent_color = in_config.accent_color;
		inspector_indent_color.a = 0.2;
		Ref<StyleBoxFlat> inspector_indent_style = EditorThemeManager::make_flat_stylebox(inspector_indent_color, EDSCALE_RND(2.0), 0, EDSCALE_RND(2.0), 0);
		in_theme->set_stylebox("indent_box", "EditorInspectorSection", inspector_indent_style);
		in_theme->set_constant("indent_size", "EditorInspectorSection", EDSCALE_RND(6.0));
		in_theme->set_constant("h_separation", "EditorInspectorSection", EDSCALE_RND(in_config.base_margin));

		Color prop_subsection_stylebox_color = in_config.button_disabled_color.lerp(in_config.base_color, 0.48);
		in_theme->set_color("prop_subsection_stylebox_color", EditorStringName(Editor), prop_subsection_stylebox_color);

		Ref<StyleBoxFlat> prop_subsection_stylebox = in_config.base_style->duplicate();
		prop_subsection_stylebox->set_bg_color(in_theme->get_color("prop_subsection_stylebox_color", EditorStringName(Editor)));
		prop_subsection_stylebox->set_border_color(Color(prop_subsection_stylebox_color, 0));
		prop_subsection_stylebox->set_corner_radius_all(EDSCALE_RND(in_config.corner_radius));
		in_theme->set_stylebox("prop_subsection_stylebox", EditorStringName(Editor), prop_subsection_stylebox);

		Ref<StyleBoxFlat> prop_subsection_stylebox_left = prop_subsection_stylebox->duplicate();
		prop_subsection_stylebox_left->set_corner_radius(CORNER_TOP_RIGHT, 0);
		prop_subsection_stylebox_left->set_corner_radius(CORNER_BOTTOM_RIGHT, 0);
		prop_subsection_stylebox_left->set_border_width(SIDE_LEFT, MAX(1, EDSCALE_RND(1)));
		in_theme->set_stylebox("prop_subsection_stylebox_left", EditorStringName(Editor), prop_subsection_stylebox_left);

		Ref<StyleBoxFlat> prop_subsection_stylebox_right = prop_subsection_stylebox->duplicate();
		prop_subsection_stylebox_right->set_corner_radius(CORNER_TOP_LEFT, 0);
		prop_subsection_stylebox_right->set_corner_radius(CORNER_BOTTOM_LEFT, 0);
		prop_subsection_stylebox_right->set_border_width(SIDE_RIGHT, MAX(1, EDSCALE_RND(1)));
		in_theme->set_stylebox("prop_subsection_stylebox_right", EditorStringName(Editor), prop_subsection_stylebox_right);

		in_theme->set_color("prop_subsection", EditorStringName(Editor), Color(1, 1, 1, 0));

		// EditorInspectorCategory.

		Ref<StyleBoxFlat> category_bg = in_config.base_style->duplicate();
		category_bg->set_bg_color(in_config.surface_high_color);
		category_bg->set_content_margin_individual(EDSCALE_RND(8), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(8), EDSCALE_RND(in_config.base_margin));
		if (in_config.draw_extra_borders) {
			category_bg->set_border_width_all(1);
			category_bg->set_border_color(in_config.extra_border_color_2);
		}
		in_theme->set_stylebox("bg", "EditorInspectorCategory", category_bg);
		EditorThemeManager::set_inspector_styles(in_theme, in_config.font_disabled_color, in_config.accent_color);

		// EditorInspectorArray.
		in_theme->set_color("bg", "EditorInspectorArray", in_config.surface_base_color);

		in_theme->set_constant("inspector_margin", EditorStringName(Editor), EDSCALE_RND(12));

		// Colored EditorProperty and EditorInspectorCategory.
		for (int i = 0; i < 16; i++) {
			Color si_base_color = in_config.accent_color;

			float hue_rotate = (i * 2 % 16) / 16.0;
			si_base_color.set_hsv(Math::fmod(float(si_base_color.get_h() + hue_rotate), float(1.0)), si_base_color.get_s(), si_base_color.get_v());
			si_base_color = in_config.accent_color.lerp(si_base_color, in_config.subresource_hue_tint);

			// Sub-inspector background.
			Ref<StyleBoxFlat> sub_inspector_bg = in_config.base_style->duplicate();
			sub_inspector_bg->set_bg_color(in_config.dark_color_1.lerp(si_base_color, 0.08));
			sub_inspector_bg->set_border_width_all(EDSCALE_RND(2));
			sub_inspector_bg->set_border_color(si_base_color * Color(0.7, 0.7, 0.7, 0.8));
			sub_inspector_bg->set_content_margin_all(EDSCALE_RND(4));
			sub_inspector_bg->set_corner_radius(CORNER_TOP_LEFT, 0);
			sub_inspector_bg->set_corner_radius(CORNER_TOP_RIGHT, 0);

			in_theme->set_stylebox("sub_inspector_bg" + itos(i + 1), EditorStringName(EditorStyles), sub_inspector_bg);

			// EditorProperty background while it has a sub-inspector open.
			Ref<StyleBoxFlat> bg_color = EditorThemeManager::make_flat_stylebox(si_base_color * Color(0.7, 0.7, 0.7, 0.8), 0, 0, 0, 0, in_config.corner_radius);
			bg_color->set_anti_aliased(false);
			bg_color->set_corner_radius(CORNER_BOTTOM_LEFT, 0);
			bg_color->set_corner_radius(CORNER_BOTTOM_RIGHT, 0);

			in_theme->set_stylebox("sub_inspector_property_bg" + itos(i + 1), EditorStringName(EditorStyles), bg_color);

			// EditorInspectorCategory when inside a sub-inspector.
			Ref<StyleBoxFlat> category_bg_sub = category_bg->duplicate();
			category_bg_sub->set_content_margin_individual(EDSCALE_RND(4), 0, EDSCALE_RND(4), 0);

			in_theme->set_stylebox("sub_inspector_category_bg", EditorStringName(EditorStyles), category_bg_sub);

			// The same as above, but colored for nesting.
			Ref<StyleBoxFlat> category_bg_sub_color = category_bg_sub->duplicate();
			category_bg_sub_color->set_bg_color(in_config.dark_color_1.lerp(si_base_color, 0.15));

			in_theme->set_stylebox("sub_inspector_color_category_bg" + itos(i + 1), EditorStringName(EditorStyles), category_bg_sub_color);

			// Dictionary editor add item.
			// Expand to the left and right by 4px to compensate for the dictionary editor margins.

			Color style_dictionary_bg_color = in_config.dark_color_3.lerp(si_base_color, 0.08);
			Ref<StyleBoxFlat> style_dictionary_add_item = EditorThemeManager::make_flat_stylebox(style_dictionary_bg_color, 0, 4, 0, 4, in_config.corner_radius);
			style_dictionary_add_item->set_expand_margin(SIDE_LEFT, EDSCALE_RND(2));
			style_dictionary_add_item->set_expand_margin(SIDE_RIGHT, EDSCALE_RND(2));
			in_theme->set_stylebox("DictionaryAddItem" + itos(i + 1), EditorStringName(EditorStyles), style_dictionary_add_item);
		}
		Color si_base_color = in_config.accent_color;

		// Sub-inspector background.
		Ref<StyleBoxFlat> sub_inspector_bg = in_config.base_style->duplicate();
		sub_inspector_bg->set_bg_color(Color(1, 1, 1, 0));
		sub_inspector_bg->set_border_width_all(EDSCALE_RND(2));
		sub_inspector_bg->set_border_color(in_config.dark_color_1.lerp(si_base_color, 0.15));
		sub_inspector_bg->set_content_margin_all(EDSCALE_RND(4));
		sub_inspector_bg->set_corner_radius(CORNER_TOP_LEFT, 0);
		sub_inspector_bg->set_corner_radius(CORNER_TOP_RIGHT, 0);

		in_theme->set_stylebox("sub_inspector_bg0", EditorStringName(EditorStyles), sub_inspector_bg);

		// Sub-inspector background no border.

		Ref<StyleBoxFlat> sub_inspector_bg_no_border = in_config.base_style->duplicate();
		sub_inspector_bg_no_border->set_content_margin_all(EDSCALE_RND(2));
		sub_inspector_bg_no_border->set_bg_color(in_config.dark_color_2.lerp(in_config.dark_color_3, 0.15));
		in_theme->set_stylebox("sub_inspector_bg_no_border", EditorStringName(EditorStyles), sub_inspector_bg_no_border);

		// EditorProperty background while it has a sub-inspector open.
		Ref<StyleBoxFlat> bg_color = EditorThemeManager::make_flat_stylebox(in_config.dark_color_1.lerp(si_base_color, 0.15), 0, 0, 0, 0, in_config.corner_radius);
		bg_color->set_anti_aliased(false);
		bg_color->set_corner_radius(CORNER_BOTTOM_LEFT, 0);
		bg_color->set_corner_radius(CORNER_BOTTOM_RIGHT, 0);

		in_theme->set_stylebox("sub_inspector_property_bg0", EditorStringName(EditorStyles), bg_color);

		in_theme->set_color("sub_inspector_property_color", EditorStringName(EditorStyles), in_config.dark_icon_and_font ? Color(1, 1, 1, 1) : Color(0, 0, 0, 1));

		// Dictionary editor.
		// Expand to the left and right by 4px to compensate for the dictionary editor margins.
		Ref<StyleBoxEmpty> style_dictionary_add_item = EditorThemeManager::make_empty_stylebox(0, 4, 0, 4);
		in_theme->set_stylebox("DictionaryAddItem0", EditorStringName(EditorStyles), style_dictionary_add_item);

		// Object selector.
		in_theme->set_type_variation("ObjectSelectorMargin", "MarginContainer");
		in_theme->set_constant("margin_left", "ObjectSelectorMargin", EDSCALE_RND(in_config.base_margin * 2));
		in_theme->set_constant("margin_right", "ObjectSelectorMargin", EDSCALE_RND(in_config.base_margin * 3));

		// EditorInspectorButton.

		in_theme->set_type_variation("EditorInspectorButton", "Button");
		Ref<StyleBoxFlat> style_line = in_theme->get_stylebox(CoreStringName(normal), CACHED_NAME("LineEdit"));
		float vertical_margin = style_line->get_content_margin(SIDE_TOP);

		Ref<StyleBoxFlat> style_inspector_button = in_config.button_style->duplicate();
		style_inspector_button->set_content_margin(SIDE_TOP, vertical_margin);
		style_inspector_button->set_content_margin(SIDE_BOTTOM, vertical_margin);

		Ref<StyleBoxFlat> style_inspector_button_hover = in_config.button_style_hover->duplicate();
		style_inspector_button_hover->set_content_margin(SIDE_TOP, vertical_margin);
		style_inspector_button_hover->set_content_margin(SIDE_BOTTOM, vertical_margin);

		Ref<StyleBoxFlat> style_inspector_button_pressed = in_config.button_style_pressed->duplicate();
		style_inspector_button_pressed->set_content_margin(SIDE_TOP, vertical_margin);
		style_inspector_button_pressed->set_content_margin(SIDE_BOTTOM, vertical_margin);

		Ref<StyleBoxFlat> style_inspector_button_disabled = in_config.button_style_disabled->duplicate();
		style_inspector_button_disabled->set_content_margin(SIDE_TOP, vertical_margin);
		style_inspector_button_disabled->set_content_margin(SIDE_BOTTOM, vertical_margin);

		in_theme->set_stylebox(CoreStringName(normal), "EditorInspectorButton", style_inspector_button);
		in_theme->set_stylebox(SCENE_NAME(hover), "EditorInspectorButton", style_inspector_button_hover);
		in_theme->set_stylebox(SCENE_NAME(pressed), "EditorInspectorButton", style_inspector_button_pressed);
		in_theme->set_stylebox("hover_pressed", "EditorInspectorButton", style_inspector_button_pressed);
		in_theme->set_stylebox("disabled", "EditorInspectorButton", style_inspector_button_disabled);

		in_theme->set_stylebox("normal_mirrored", "EditorInspectorButton", style_inspector_button);
		in_theme->set_stylebox("hover_mirrored", "EditorInspectorButton", style_inspector_button_hover);
		in_theme->set_stylebox("pressed_mirrored", "EditorInspectorButton", style_inspector_button_pressed);
		in_theme->set_stylebox("hover_pressed_mirrored", "EditorInspectorButton", style_inspector_button_pressed);
		in_theme->set_stylebox("disabled_mirrored", "EditorInspectorButton", style_inspector_button_disabled);

		// Make the height for properties uniform.
		Ref<StyleBoxFlat> inspector_button_style = in_theme->get_stylebox(CoreStringName(normal), CACHED_NAME("EditorInspectorButton"));
		Ref<Font> font = in_theme->get_font(SCENE_NAME(font), CACHED_NAME("LineEdit"));
		int font_size = in_theme->get_font_size(SCENE_NAME(font_size), CACHED_NAME("LineEdit"));
		in_config.inspector_property_height = inspector_button_style->get_minimum_size().height + font->get_height(font_size);
		in_theme->set_constant("inspector_property_height", EditorStringName(Editor), in_config.inspector_property_height);

		// EditorInspectorFlatButton.

		in_theme->set_type_variation("EditorInspectorFlatButton", "FlatButton");

		Ref<StyleBoxFlat> inspector_flat_button_hover = in_config.flat_button_hover->duplicate();
		inspector_flat_button_hover->set_content_margin(SIDE_TOP, vertical_margin);
		inspector_flat_button_hover->set_content_margin(SIDE_BOTTOM, vertical_margin);

		Ref<StyleBoxFlat> inspector_flat_button_pressed = in_config.flat_button_pressed->duplicate();
		inspector_flat_button_pressed->set_content_margin(SIDE_TOP, vertical_margin);
		inspector_flat_button_pressed->set_content_margin(SIDE_BOTTOM, vertical_margin);

		in_theme->set_stylebox(CoreStringName(normal), "EditorInspectorFlatButton", in_config.base_empty_wide_style);
		in_theme->set_stylebox(SCENE_NAME(hover), "EditorInspectorFlatButton", in_config.flat_button_hover);
		in_theme->set_stylebox(SCENE_NAME(pressed), "EditorInspectorFlatButton", in_config.flat_button_pressed);
		in_theme->set_stylebox("hover_pressed", "EditorInspectorFlatButton", in_config.flat_button_hover_pressed);
		in_theme->set_stylebox("disabled", "EditorInspectorFlatButton", in_config.base_empty_wide_style);

		// InspectorActionButton.
		in_theme->set_type_variation("InspectorActionButton", "Button");
		in_theme->set_constant("h_separation", "InspectorActionButton", EDSCALE_RND(in_config.base_margin * 2));
	}

	// Animation Editor.
	{
		// Timeline general.

		in_theme->set_constant("timeline_v_separation", "AnimationTrackEditor", EDSCALE_RND(in_config.base_margin));
		in_theme->set_constant("track_v_separation", "AnimationTrackEditor", 0);

		int margin = in_theme->get_stylebox(SCENE_NAME(panel), CACHED_NAME("PanelContainer"))->get_content_margin(SIDE_LEFT);

		in_theme->set_type_variation("AnimationTrackPanel", "PanelContainer");
		Ref<StyleBox> panel_sb = in_theme->get_stylebox(SCENE_NAME(panel), CACHED_NAME("Tree"))->duplicate();
		panel_sb->set_content_margin(SIDE_TOP, in_config.base_margin * EDSCALE);
		in_theme->set_stylebox(SCENE_NAME(panel), "AnimationTrackPanel", panel_sb);

		in_theme->set_type_variation("AnimationTrackMargins", "MarginContainer");
		in_theme->set_constant("margin_left", "AnimationTrackMargins", margin);
		in_theme->set_constant("margin_right", "AnimationTrackMargins", margin);

		in_theme->set_type_variation("AnimationBezierMargin", "MarginContainer");
		in_theme->set_constant("margin_left", "AnimationBezierMargin", margin);

		// AnimationTimelineEdit.
		// "primary" is used for integer timeline values, "secondary" for decimals.

		Ref<StyleBoxFlat> style_time_available = in_config.base_style->duplicate();
		style_time_available->set_bg_color(in_config.dark_theme ? in_config.surface_highest_color : in_config.surface_high_color);
		if (in_config.draw_extra_borders) {
			style_time_available->set_border_width_all(EDSCALE_RND(1));
			style_time_available->set_border_color(in_config.extra_border_color_2);
		}

		Ref<StyleBoxFlat> style_time_unavailable = in_config.base_style->duplicate();
		style_time_unavailable->set_bg_color(in_config.dark_theme ? in_config.surface_high_color : in_config.surface_highest_color);

		in_theme->set_stylebox("time_available", "AnimationTimelineEdit", style_time_available);
		in_theme->set_stylebox("time_unavailable", "AnimationTimelineEdit", style_time_unavailable);

		in_theme->set_color("v_line_primary_color", "AnimationTimelineEdit", in_config.mono_color * Color(1, 1, 1, 0.4));
		in_theme->set_color("v_line_secondary_color", "AnimationTimelineEdit", in_config.mono_color * Color(1, 1, 1, 0.08));
		in_theme->set_color("h_line_color", "AnimationTimelineEdit", Color(1, 1, 1, 0));
		in_theme->set_color("font_primary_color", "AnimationTimelineEdit", in_config.font_color);
		in_theme->set_color("font_secondary_color", "AnimationTimelineEdit", in_config.font_disabled_color);

		in_theme->set_constant("v_line_primary_margin", "AnimationTimelineEdit", EDSCALE_RND(in_config.base_margin));
		in_theme->set_constant("v_line_secondary_margin", "AnimationTimelineEdit", EDSCALE_RND(in_config.base_margin * 2));
		in_theme->set_constant("v_line_primary_width", "AnimationTimelineEdit", EDSCALE_RND(2));
		in_theme->set_constant("v_line_secondary_width", "AnimationTimelineEdit", EDSCALE_RND(1));
		in_theme->set_constant("text_primary_margin", "AnimationTimelineEdit", EDSCALE_RND(in_config.base_margin));
		in_theme->set_constant("text_secondary_margin", "AnimationTimelineEdit", EDSCALE_RND(in_config.base_margin * 0.5));

		// AnimationTrackEdit.

		Ref<StyleBoxFlat> style_animation_track_odd = in_config.base_style->duplicate();
		style_animation_track_odd->set_bg_color(in_config.surface_base_color);

		Ref<StyleBoxFlat> style_animation_track_hover = in_config.base_style->duplicate();
		style_animation_track_hover->set_bg_color(in_config.surface_high_color);

		Ref<StyleBoxFlat> style_animation_track_focus = in_config.base_style->duplicate();
		style_animation_track_focus->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin));
		style_animation_track_focus->set_border_width_all(2);
		style_animation_track_focus->set_border_color(in_config.surface_high_color);
		style_animation_track_focus->set_draw_center(false);

		in_theme->set_stylebox("odd", "AnimationTrackEdit", style_animation_track_odd);
		in_theme->set_stylebox(SCENE_NAME(hover), "AnimationTrackEdit", style_animation_track_hover);
		in_theme->set_stylebox("focus", "AnimationTrackEdit", style_animation_track_focus);

		in_theme->set_color("h_line_color", "AnimationTrackEdit", Color(1, 1, 1, 0));

		in_theme->set_constant("h_separation", "AnimationTrackEdit", EDSCALE_RND(in_config.base_margin * 2));
		in_theme->set_constant("outer_margin", "AnimationTrackEdit", EDSCALE_RND(in_config.increased_margin * 6));

		// AnimationTrackEditGroup.

		Ref<StyleBoxFlat> style_animation_track_header = in_config.base_style->duplicate();
		style_animation_track_header->set_bg_color(in_config.surface_low_color);
		style_animation_track_header->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 4), EDSCALE_RND(in_config.base_margin), 0, EDSCALE_RND(in_config.base_margin));

		in_theme->set_stylebox("header", "AnimationTrackEditGroup", style_animation_track_header);

		Ref<StyleBoxFlat> style_animation_track_group_hover = in_config.base_style->duplicate();
		style_animation_track_group_hover->set_bg_color(in_config.surface_high_color);
		in_theme->set_stylebox(SCENE_NAME(hover), "AnimationTrackEditGroup", style_animation_track_group_hover);

		in_theme->set_color("bg_color", "AnimationTrackEditGroup", in_config.surface_base_color);
		in_theme->set_color("h_line_color", "AnimationTrackEditGroup", Color(1, 1, 1, 0));
		in_theme->set_color("v_line_color", "AnimationTrackEditGroup", Color(1, 1, 1, 0));

		in_theme->set_constant("h_separation", "AnimationTrackEditGroup", EDSCALE_RND(in_config.base_margin * 2));
		in_theme->set_constant("v_separation", "AnimationTrackEditGroup", 0);

		// AnimationBezierTrackEdit.

		in_theme->set_color("focus_color", "AnimationBezierTrackEdit", in_config.accent_color * Color(1, 1, 1, 0.8));
		in_theme->set_color("track_focus_color", "AnimationBezierTrackEdit", in_config.mono_color * Color(1, 1, 1, 0.1));
		in_theme->set_color("h_line_color", "AnimationBezierTrackEdit", in_config.mono_color * Color(1, 1, 1, 0.12));
		in_theme->set_color("v_line_color", "AnimationBezierTrackEdit", Color(1, 1, 1, 0));

		in_theme->set_constant("h_separation", "AnimationBezierTrackEdit", EDSCALE_RND(in_config.base_margin * 2));
		in_theme->set_constant("v_separation", "AnimationBezierTrackEdit", EDSCALE_RND(in_config.forced_even_separation));
	}

	// Editor help.
	{
		Ref<StyleBoxFlat> style_editor_help = in_config.base_style->duplicate();
		style_editor_help->set_bg_color(in_config.dark_color_2);
		style_editor_help->set_border_color(in_config.dark_color_3);
		in_theme->set_stylebox("background", "EditorHelp", style_editor_help);

		const Color kbd_color = in_config.font_color.lerp(Color(0.5, 0.5, 0.5), 0.5);

		in_theme->set_color("title_color", "EditorHelp", in_config.accent_color);
		in_theme->set_color("headline_color", "EditorHelp", in_config.mono_color_font);
		in_theme->set_color("text_color", "EditorHelp", in_config.font_color);
		in_theme->set_color("comment_color", "EditorHelp", in_config.font_color * Color(1, 1, 1, 0.6));
		in_theme->set_color("symbol_color", "EditorHelp", in_config.font_color * Color(1, 1, 1, 0.6));
		in_theme->set_color("value_color", "EditorHelp", in_config.font_color * Color(1, 1, 1, 0.6));
		in_theme->set_color("qualifier_color", "EditorHelp", in_config.font_color * Color(1, 1, 1, 0.8));
		in_theme->set_color("type_color", "EditorHelp", in_config.accent_color.lerp(in_config.font_color, 0.5));
		in_theme->set_color("override_color", "EditorHelp", in_config.warning_color);
		in_theme->set_color("selection_color", "EditorHelp", in_config.selection_color);
		in_theme->set_color("link_color", "EditorHelp", in_config.accent_color.lerp(in_config.mono_color_font, 0.8));
		in_theme->set_color("note_color", "EditorHelp", in_config.info_color);
		in_theme->set_color("warning_color", "EditorHelp", in_config.warning_color);
		in_theme->set_color("important_color", "EditorHelp", in_config.warning_color.lerp(in_config.error_color, 0.5));
		in_theme->set_color("tip_color", "EditorHelp", in_config.success_color.lerp(in_config.mono_color, 0.2));
		in_theme->set_color("code_color", "EditorHelp", in_config.accent_color.lerp(in_config.mono_color_font, 0.6));
		in_theme->set_color("kbd_color", "EditorHelp", in_config.accent_color.lerp(kbd_color, 0.6));
		in_theme->set_color("code_bg_color", "EditorHelp", _get_base_color(in_config, 1.6, 0.8));
		in_theme->set_color("kbd_bg_color", "EditorHelp", in_config.dark_color_1);
		in_theme->set_color("param_bg_color", "EditorHelp", in_config.dark_color_1);
		in_theme->set_color("primary_hr_color", "EditorHelp", in_config.base_color.lerp(in_config.mono_color_font, in_config.dark_theme ? 0.14 : 0.24));
		in_theme->set_color("secondary_hr_color", "EditorHelp", in_config.base_color.lerp(in_config.mono_color_font, in_config.dark_theme ? 0.12 : 0.22));
		in_theme->set_constant(SCENE_NAME(line_separation), "EditorHelp", EDSCALE_RND(8));
		in_theme->set_constant(SCENE_NAME(paragraph_separation), "EditorHelp", EDSCALE_RND(12));
		in_theme->set_constant("table_h_separation", "EditorHelp", EDSCALE_RND(16));
		in_theme->set_constant("table_v_separation", "EditorHelp", EDSCALE_RND(8));
		in_theme->set_constant("text_highlight_h_padding", "EditorHelp", EDSCALE_RND(1));
		in_theme->set_constant("text_highlight_v_padding", "EditorHelp", EDSCALE_RND(2));
	}

	// EditorHelpBitTitle.
	{
		Ref<StyleBoxFlat> editor_help_title_style = in_config.base_style->duplicate();
		editor_help_title_style->set_bg_color(_get_base_color(in_config, 1.25, 0.75));
		editor_help_title_style->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin));
		editor_help_title_style->set_corner_radius_individual(EDSCALE_RND(in_config.corner_radius), EDSCALE_RND(in_config.corner_radius), 0, 0);
		if (in_config.draw_extra_borders) {
			editor_help_title_style->set_border_width_all(EDSCALE_RND(1));
			editor_help_title_style->set_border_color(in_config.extra_border_color_2);
		}

		in_theme->set_type_variation("EditorHelpBitTitle", "RichTextLabel");
		in_theme->set_stylebox(CoreStringName(normal), "EditorHelpBitTitle", editor_help_title_style);
	}

	// EditorHelpBitContent.
	{
		Ref<StyleBoxFlat> editor_help_content_style = in_config.base_style->duplicate();
		editor_help_content_style->set_bg_color(in_config.surface_low_color);
		editor_help_content_style->set_content_margin_individual(EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin), EDSCALE_RND(in_config.base_margin * 2), EDSCALE_RND(in_config.base_margin));
		editor_help_content_style->set_corner_radius_individual(0, 0, EDSCALE_RND(in_config.corner_radius), EDSCALE_RND(in_config.corner_radius));
		if (in_config.draw_extra_borders) {
			editor_help_content_style->set_border_width_all(EDSCALE_RND(1));
			editor_help_content_style->set_border_color(in_config.extra_border_color_2);
		}

		in_theme->set_type_variation("EditorHelpBitContent", "RichTextLabel");
		in_theme->set_stylebox(CoreStringName(normal), "EditorHelpBitContent", editor_help_content_style);
	}

	// EditorHelpBitTooltipTitle.
	{
		Ref<StyleBoxFlat> style = in_theme->get_stylebox(CoreStringName(normal), "EditorHelpBitTitle")->duplicate();
		style->set_bg_color(style->get_bg_color().lerp(in_config.mono_color_inv, 0.25));
		if (!in_config.dark_theme) {
			style->set_border_width_all(EDSCALE_RND(2));
			style->set_border_color(in_config.mono_color * Color(1, 1, 1, 0.15));
		}
		style->set_corner_radius_all(0);

		in_theme->set_type_variation("EditorHelpBitTooltipTitle", "EditorHelpBitTitle");
		in_theme->set_stylebox(CoreStringName(normal), "EditorHelpBitTooltipTitle", style);
	}

	// EditorHelpBitTooltipContent.
	{
		Ref<StyleBoxFlat> style = in_theme->get_stylebox(CoreStringName(normal), "EditorHelpBitContent")->duplicate();
		style->set_bg_color(style->get_bg_color().lerp(in_config.mono_color_inv, 0.25));
		if (!in_config.dark_theme) {
			style->set_border_width_all(EDSCALE_RND(2));
			style->set_border_width(SIDE_TOP, 0);
			style->set_border_color(in_config.mono_color * Color(1, 1, 1, 0.15));
		}
		style->set_corner_radius_all(0);

		in_theme->set_type_variation("EditorHelpBitTooltipContent", "EditorHelpBitContent");
		in_theme->set_stylebox(CoreStringName(normal), "EditorHelpBitTooltipContent", style);
	}

	// Debugger.
	Ref<StyleBoxFlat> debugger_panel_style = in_config.content_panel_style->duplicate();
	debugger_panel_style->set_border_width(SIDE_BOTTOM, 0);
	in_theme->set_stylebox("DebuggerPanel", EditorStringName(EditorStyles), debugger_panel_style);

	// ObjectRegistry.
	{
		Ref<StyleBoxFlat> style_content_wrapper = in_config.panel_container_style->duplicate();
		style_content_wrapper->set_draw_center(true);
		style_content_wrapper->set_bg_color(in_config.dark_color_2);
		in_theme->set_stylebox("ObjectRegistryContentWrapper", EditorStringName(EditorStyles), style_content_wrapper);

		Ref<StyleBoxFlat> style_title = style_content_wrapper->duplicate();
		style_title->set_bg_color(in_config.dark_color_3);
		in_theme->set_stylebox("ObjectRegistryTitle", EditorStringName(EditorStyles), style_title);
	}

	// Resource and node editors.
	{
		// TextureRegion editor.
		Ref<StyleBoxFlat> style_texture_region_bg = in_config.tree_panel_style->duplicate();
		style_texture_region_bg->set_content_margin_all(0);
		in_theme->set_stylebox("TextureRegionPreviewBG", EditorStringName(EditorStyles), style_texture_region_bg);
		in_theme->set_stylebox("TextureRegionPreviewFG", EditorStringName(EditorStyles), EditorThemeManager::make_empty_stylebox(0, 0, 0, 0));

		// Theme editor.
		{
			in_theme->set_color("preview_picker_overlay_color", "ThemeEditor", Color(0.1, 0.1, 0.1, 0.25));

			Color theme_preview_picker_bg_color = in_config.accent_color;
			theme_preview_picker_bg_color.a = 0.2;
			Ref<StyleBoxFlat> theme_preview_picker_sb = EditorThemeManager::make_flat_stylebox(theme_preview_picker_bg_color, 0, 0, 0, 0);
			theme_preview_picker_sb->set_border_color(in_config.accent_color);
			theme_preview_picker_sb->set_border_width_all(EDSCALE_RND(1.0));
			in_theme->set_stylebox("preview_picker_overlay", "ThemeEditor", theme_preview_picker_sb);

			Color theme_preview_picker_label_bg_color = in_config.accent_color;
			theme_preview_picker_label_bg_color.set_v(0.5);
			Ref<StyleBoxFlat> theme_preview_picker_label_sb = EditorThemeManager::make_flat_stylebox(theme_preview_picker_label_bg_color, 4.0, 2.0, 4.0, 2.0);
			in_theme->set_stylebox("preview_picker_label", "ThemeEditor", theme_preview_picker_label_sb);

			Ref<StyleBoxFlat> style_theme_preview_tab = in_theme->get_stylebox(CACHED_NAME("tab_selected"), CACHED_NAME("TabContainer"))->duplicate();
			style_theme_preview_tab->set_expand_margin(SIDE_BOTTOM, EDSCALE_RND(5));
			in_theme->set_stylebox("ThemeEditorPreviewFG", EditorStringName(EditorStyles), style_theme_preview_tab);

			Ref<StyleBoxFlat> style_theme_preview_bg_tab = in_theme->get_stylebox(CACHED_NAME("tab_unselected"), CACHED_NAME("TabContainer"))->duplicate();
			style_theme_preview_bg_tab->set_expand_margin(SIDE_BOTTOM, EDSCALE_RND(2));
			in_theme->set_stylebox("ThemeEditorPreviewBG", EditorStringName(EditorStyles), style_theme_preview_bg_tab);
		}

		// VisualShader editor.
		in_theme->set_stylebox("label_style", "VShaderEditor", EditorThemeManager::make_empty_stylebox(4, 8, 4, 8));

		// StateMachine graph.
		{
			in_theme->set_stylebox(SCENE_NAME(panel), "GraphStateMachine", in_config.tree_panel_style);
			in_theme->set_stylebox("error_panel", "GraphStateMachine", in_config.tree_panel_style);
			in_theme->set_color("error_color", "GraphStateMachine", in_config.error_color);

			const int sm_margin_side = EDSCALE_RND(12);
			const int sm_margin_bottom = 2;
			const Color sm_bg_color = in_config.dark_theme ? in_config.dark_color_3 : in_config.dark_color_1.lerp(in_config.mono_color, 0.09);

			Ref<StyleBoxFlat> sm_node_style = EditorThemeManager::make_flat_stylebox(in_config.dark_color_3 * Color(1, 1, 1, 0.7), sm_margin_side, EDSCALE_RND(24), sm_margin_side, sm_margin_bottom, in_config.corner_radius);
			sm_node_style->set_border_width_all(in_config.border_width);
			sm_node_style->set_border_color(sm_bg_color);

			Ref<StyleBoxFlat> sm_node_selected_style = EditorThemeManager::make_flat_stylebox(sm_bg_color * Color(1, 1, 1, 0.9), sm_margin_side, EDSCALE_RND(24), sm_margin_side, sm_margin_bottom, in_config.corner_radius);
			sm_node_selected_style->set_border_width_all(EDSCALE_RND(2) + in_config.border_width);
			sm_node_selected_style->set_border_color(in_config.accent_color * Color(1, 1, 1, 0.9));
			sm_node_selected_style->set_shadow_size(EDSCALE_RND(8));
			sm_node_selected_style->set_shadow_color(in_config.shadow_color);

			Ref<StyleBoxFlat> sm_node_playing_style = sm_node_selected_style->duplicate();
			sm_node_playing_style->set_border_color(in_config.warning_color);
			sm_node_playing_style->set_shadow_color(in_config.warning_color * Color(1, 1, 1, 0.2));
			sm_node_playing_style->set_draw_center(false);

			in_theme->set_stylebox("node_frame", "GraphStateMachine", sm_node_style);
			in_theme->set_stylebox("node_frame_selected", "GraphStateMachine", sm_node_selected_style);
			in_theme->set_stylebox("node_frame_playing", "GraphStateMachine", sm_node_playing_style);

			Ref<StyleBoxFlat> sm_node_start_style = sm_node_style->duplicate();
			sm_node_start_style->set_border_width_all(EDSCALE_RND(1));
			sm_node_start_style->set_border_color(in_config.success_color.lightened(0.24));
			in_theme->set_stylebox("node_frame_start", "GraphStateMachine", sm_node_start_style);

			Ref<StyleBoxFlat> sm_node_end_style = sm_node_style->duplicate();
			sm_node_end_style->set_border_width_all(EDSCALE_RND(1));
			sm_node_end_style->set_border_color(in_config.error_color);
			in_theme->set_stylebox("node_frame_end", "GraphStateMachine", sm_node_end_style);

			in_theme->set_font("node_title_font", "GraphStateMachine", in_theme->get_font(SCENE_NAME(font), CACHED_NAME("Label")));
			in_theme->set_font_size("node_title_font_size", "GraphStateMachine", in_theme->get_font_size(SCENE_NAME(font_size), CACHED_NAME("Label")));
			in_theme->set_color("node_title_font_color", "GraphStateMachine", in_config.font_color);

			in_theme->set_color("transition_color", "GraphStateMachine", in_config.font_color);
			in_theme->set_color("transition_disabled_color", "GraphStateMachine", in_config.font_color * Color(1, 1, 1, 0.2));
			in_theme->set_color("transition_icon_color", "GraphStateMachine", Color(1, 1, 1));
			in_theme->set_color("transition_icon_disabled_color", "GraphStateMachine", Color(1, 1, 1, 0.2));
			in_theme->set_color("highlight_color", "GraphStateMachine", in_config.accent_color);
			in_theme->set_color("highlight_disabled_color", "GraphStateMachine", in_config.accent_color * Color(1, 1, 1, 0.6));
			in_theme->set_color("focus_color", "GraphStateMachine", in_config.accent_color * Color(1, 1, 1, 0.8));
			in_theme->set_color("guideline_color", "GraphStateMachine", in_config.font_color * Color(1, 1, 1, 0.3));

			in_theme->set_color("playback_color", "GraphStateMachine", in_config.font_color);
			in_theme->set_color("playback_background_color", "GraphStateMachine", in_config.font_color * Color(1, 1, 1, 0.3));
		}

		// BlendSpace graph.
		{
			Ref<StyleBox> bs_panel_style = in_config.tree_panel_style->duplicate();
			bs_panel_style->set_content_margin_all(0);
			in_theme->set_stylebox(SCENE_NAME(panel), "GraphBlendSpace", bs_panel_style);
		}
	}

	// TileSet editor.
	// This editor is using Tree panel for the panel container of expanded view, while the theme
	// needs trees to be transparent, so it needs to have its own style.
	Ref<StyleBoxFlat> tile_expand_style = in_config.base_style->duplicate();
	tile_expand_style->set_corner_radius_all(0);
	in_theme->set_stylebox("expand_panel", "TileSetEditor", tile_expand_style);

	// MarginContainers with negative margins, to negate borders. Used with scroll hints.
	{
		int panel_margin = in_theme->get_stylebox(SCENE_NAME(panel), CACHED_NAME("PanelContainer"))->get_content_margin(SIDE_LEFT);
		int margin = -panel_margin;

		in_theme->set_type_variation("NoBorderHorizontal", "MarginContainer");
		in_theme->set_constant("margin_left", "NoBorderHorizontal", margin);
		in_theme->set_constant("margin_right", "NoBorderHorizontal", margin);

		in_theme->set_type_variation("NoBorderHorizontalBottom", "NoBorderHorizontal");
		in_theme->set_constant("margin_bottom", "NoBorderHorizontalBottom", margin);

		int bottom_panel_margin = in_theme->get_stylebox(CACHED_NAME("BottomPanel"), EditorStringName(EditorStyles))->get_content_margin(SIDE_LEFT);

		in_theme->set_type_variation("NoBorderPanel", "MarginContainer");
		in_theme->set_constant("margin_left", "NoBorderPanel", -bottom_panel_margin);
		in_theme->set_constant("margin_right", "NoBorderPanel", -bottom_panel_margin);

		in_theme->set_type_variation("NoBorderBottomPanel", "NoBorderPanel");
		in_theme->set_constant("margin_bottom", "NoBorderBottomPanel", -bottom_panel_margin);

		margin = -in_theme->get_stylebox(SCENE_NAME(panel), CACHED_NAME("AcceptDialog"))->get_content_margin(SIDE_LEFT);

		in_theme->set_type_variation("NoBorderHorizontalWindow", "MarginContainer");
		in_theme->set_constant("margin_left", "NoBorderHorizontalWindow", margin);
		in_theme->set_constant("margin_right", "NoBorderHorizontalWindow", margin);

		margin = 2 * -bottom_panel_margin;

		// Same as above, including the bottom.
		in_theme->set_type_variation("NoBorderBottomWideWindow", "NoBorderHorizontalWindow");
		in_theme->set_constant("margin_bottom", "NoBorderBottomWideWindow", margin);

		// Used in the animation track editor.
		in_theme->set_type_variation("NoBorderAnimation", "MarginContainer");
		in_theme->set_constant("margin_left", "NoBorderAnimation", margin);
		in_theme->set_constant("margin_right", "NoBorderAnimation", margin);
		in_theme->set_constant("margin_bottom", "NoBorderAnimation", -in_theme->get_stylebox(SCENE_NAME(panel), CACHED_NAME("AnimationTrackPanel"))->get_content_margin(SIDE_BOTTOM));

		// Used in the OpenXR action map editor.
		in_theme->set_type_variation("NoBorderOpenXR", "NoBorderAnimation");
		in_theme->set_constant("margin_bottom", "NoBorderOpenXR", -panel_margin);
	}

	if (in_config.palette != nullptr) {
		_shape_islands(in_theme, in_config);
		_shape_island_rows(in_theme, in_config);
		_shape_trees(in_theme, *in_config.palette);
		_hide_scrollbars(in_theme);
		_shape_header(in_theme, *in_config.palette);
		_shape_menu_bar(in_theme, *in_config.palette);
		_shape_switcher(in_theme, *in_config.palette);
		_shape_header_cards(in_theme, *in_config.palette);
		_shape_toolbar_groups(in_theme, *in_config.palette);
		_shape_log_chips(in_theme, *in_config.palette);
		_shape_boards(in_theme, *in_config.palette);
		_shape_buttons(in_theme, *in_config.palette);
		_shape_round_accent_button(in_theme, *in_config.palette);
		_shape_inputs(in_theme, *in_config.palette);
		_shape_dialogs(in_theme, *in_config.palette);
		_shape_menus(in_theme, *in_config.palette);
		_shape_tooltips(in_theme, *in_config.palette);
		_shape_inspector(in_theme, *in_config.palette);
		_shape_inspector_cards(in_theme, *in_config.palette);
		_shape_layers(in_theme, *in_config.palette);
		_shape_files(in_theme, *in_config.palette);
		_shape_file_tiles(in_theme, *in_config.palette);
		_shape_sliders(in_theme, *in_config.palette);
		_shape_progress(in_theme, *in_config.palette);
		for (const char *type : MODERN_CAPSULE_TYPES) {
			_round_to_capsules(in_theme, type);
		}
		_shape_graph_steps(in_theme, *in_config.palette);
		_shape_launcher(in_theme, *in_config.palette);
	}
}
