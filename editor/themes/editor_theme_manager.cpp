/**************************************************************************/
/*  editor_theme_manager.cpp                                              */

#include "editor_theme_manager.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_color_map.h"
#include "editor/themes/editor_fonts.h"
#include "editor/themes/editor_icons.h"
#include "editor/themes/editor_metrics.h"
#include "editor/themes/editor_palette.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/theme_classic.h"
#include "editor/themes/theme_modern.h"
#include "scene/scene_string_names.h"
#include "scene/resources/style_box_flat.h"
#include "scene/resources/style_box_line.h"
#include "scene/resources/style_box_texture.h"
#include "scene/resources/texture.h"

namespace {

// Times one step of theme generation for the --benchmark report.
struct ThemeBenchmark {
	const String context;
	const char *step;

	ThemeBenchmark(const String &p_context, const char *p_step) :
			context(p_context), step(p_step) {
		OS::get_singleton()->benchmark_begin_measure(context, step);
	}
	~ThemeBenchmark() { OS::get_singleton()->benchmark_end_measure(context, step); }
};

} // namespace

static void _set_scaled_content_margins(StyleBox *r_style, float in_left, float in_top, float in_right, float in_bottom) {
	r_style->set_content_margin_individual(in_left * EDSCALE, in_top * EDSCALE, in_right * EDSCALE, in_bottom * EDSCALE);
}

Ref<StyleBoxTexture> EditorThemeManager::make_stylebox(Ref<Texture2D> in_texture, float in_left_arg, float in_top, float in_right_arg, float in_bottom, float in_margin_left, float in_margin_top, float in_margin_right, float in_margin_bottom, bool in_draw_center) {
	Ref<StyleBoxTexture> style(heap_new(StyleBoxTexture));
	style->set_texture(in_texture);
	style->set_draw_center(in_draw_center);
	style->set_texture_margin_individual(in_left_arg * EDSCALE, in_top * EDSCALE, in_right_arg * EDSCALE, in_bottom * EDSCALE);
	// The content margins are measured from inside the texture margins.
	_set_scaled_content_margins(style.ptr(), in_left_arg + in_margin_left, in_top + in_margin_top, in_right_arg + in_margin_right, in_bottom + in_margin_bottom);
	return style;
}

Ref<StyleBoxEmpty> EditorThemeManager::make_empty_stylebox(float in_margin_left, float in_margin_top, float in_margin_right, float in_margin_bottom) {
	Ref<StyleBoxEmpty> style(heap_new(StyleBoxEmpty));
	_set_scaled_content_margins(style.ptr(), in_margin_left, in_margin_top, in_margin_right, in_margin_bottom);
	return style;
}

Ref<StyleBoxFlat> EditorThemeManager::make_flat_stylebox(Color in_color, float in_margin_left, float in_margin_top, float in_margin_right, float in_margin_bottom, int in_corner_width) {
	Ref<StyleBoxFlat> style(heap_new(StyleBoxFlat));
	style->set_bg_color(in_color);
	_set_scaled_content_margins(style.ptr(), in_margin_left, in_margin_top, in_margin_right, in_margin_bottom);
	// Bigger corners get more segments.
	style->set_corner_radius_all(in_corner_width * EDSCALE);
	style->set_corner_detail(Math::ceil(0.8 * in_corner_width * EDSCALE));
	return style;
}

Ref<StyleBoxLine> EditorThemeManager::make_line_stylebox(Color in_color, int in_thickness, float in_grow_begin, float in_grow_end, bool in_vertical) {
	Ref<StyleBoxLine> style(heap_new(StyleBoxLine));
	style->set_color(in_color);
	style->set_thickness(in_thickness);
	style->set_vertical(in_vertical);
	style->set_grow_begin(in_grow_begin);
	style->set_grow_end(in_grow_end);
	return style;
}

String EditorThemeManager::get_benchmark_key() {
	return benchmark_run == 0 ? String("EditorTheme (Startup)") : vformat("EditorTheme (Run %d)", benchmark_run);
}

// Copies the old theme's icons when nothing that affects them changed, as drawing them is slow.
static void _add_theme_icons(const Ref<EditorTheme> &in_theme, const EditorThemeManager::ThemeConfiguration &in_config, const Ref<EditorTheme> &in_old_theme) {
	editor_configure_icons(in_config.dark_icon_and_font);
	if (in_old_theme.is_valid() && in_old_theme->get_generated_icons_hash() == in_theme->get_generated_icons_hash()) {
		print_verbose("EditorTheme: Can keep old icons, copying.");
		editor_copy_icons(in_theme, in_old_theme);
		return;
	}
	print_verbose("EditorTheme: Generating new icons.");
	editor_register_icons(in_theme, in_config.dark_icon_and_font, in_config.icon_saturation, in_config.thumb_size, in_config.gizmo_handle_scale);
}

Ref<EditorTheme> EditorThemeManager::_create_base_theme(const Ref<EditorTheme> &in_old_theme) {
	const ThemeBenchmark benchmark(get_benchmark_key(), "Create Base Theme");

	Ref<EditorTheme> theme = heap_new(EditorTheme);
	ThemeConfiguration config;
	config.load();
	theme->set_generated_hash(config.hash());
	theme->set_generated_icons_hash(config.hash_icons());
	print_verbose(vformat("EditorTheme: Generating new theme for the config '%d'.", theme->get_generated_hash()));

	const bool modern = config.style == "Modern";
	// Fills in the colors and style boxes of the configuration, which all later steps read.
	if (modern) {
		ThemeModern::populate_shared_styles(theme, config);
	} else {
		ThemeClassic::populate_shared_styles(theme, config);
	}
	{
		const ThemeBenchmark icons(get_benchmark_key(), "Register Icons");
		_add_theme_icons(theme, config, in_old_theme);
	}
	{
		const ThemeBenchmark fonts(get_benchmark_key(), "Register Fonts");
		print_verbose("EditorTheme: Generating new fonts.");
		editor_register_fonts(theme);
	}

	print_verbose("EditorTheme: Generating new styles.");
	if (modern) {
		ThemeModern::populate_standard_styles(theme, config);
		ThemeModern::populate_editor_styles(theme, config);
	} else {
		ThemeClassic::populate_standard_styles(theme, config);
		ThemeClassic::populate_editor_styles(theme, config);
	}
	_populate_text_editor_styles(theme, config);
	_populate_visual_shader_styles(theme);
	_populate_dock_styles(theme, config);
	return theme;
}

static Ref<StyleBoxFlat> _dock_box(const Color &in_fill, const Color &in_edge, int in_radius, int in_pad) {
	Ref<StyleBoxFlat> box;
	box.instantiate();
	box->set_bg_color(in_fill);
	box->set_content_margin_all(EDSCALE_RND(in_pad));
	box->set_corner_radius_all(EDSCALE_RND(in_radius));
	box->set_border_color(in_edge);
	box->set_border_width_all(in_edge.a > 0 ? 1 : 0);
	return box;
}

// The cards and main buttons of the History and Audio panels. Both theme styles share them.
// A preset with no palette of its own gets the same shapes in the configured colors.
void EditorThemeManager::_populate_dock_styles(const Ref<EditorTheme> &in_theme, const ThemeConfiguration &in_config) {
	const EditorPalette *palette = in_config.palette;
	const Color accent = in_config.accent_color;
	const Color card_fill = palette ? palette->field : in_config.dark_color_1;
	const Color card_edge = palette ? palette->line : in_config.separator_color;
	const Color tint_fill = palette ? palette->accent_tint_fill : Color(accent, 0.15);
	const Color on_accent = palette ? palette->window : (accent.get_luminance() > 0.5 ? Color(0, 0, 0) : Color(1, 1, 1));

	in_theme->set_type_variation("DockCard", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "DockCard", _dock_box(card_fill, card_edge, EditorMetrics::CARD_RADIUS, 8));
	in_theme->set_color("dock_tint_color", EditorStringName(Editor), tint_fill);

	in_theme->set_type_variation("DockNote", "Label");
	in_theme->set_color(SCENE_NAME(font_color), "DockNote", palette ? palette->text_dim : in_config.font_placeholder_color);

	// A tree inside a card draws no panel of its own.
	in_theme->set_type_variation("DockCardTree", "Tree");
	in_theme->set_stylebox(SCENE_NAME(panel), "DockCardTree", make_empty_stylebox(0, 0, 0, 0));

	const Ref<StyleBoxFlat> primary = _dock_box(accent, Color(0, 0, 0, 0), EditorMetrics::PILL_RADIUS, 12);
	const Ref<StyleBoxFlat> primary_hover = _dock_box(accent.lightened(0.12), Color(0, 0, 0, 0), EditorMetrics::PILL_RADIUS, 12);
	in_theme->set_type_variation("DockPrimaryButton", "Button");
	in_theme->set_stylebox("normal", "DockPrimaryButton", primary);
	for (const char *state : { "hover", "pressed", "hover_pressed" }) {
		in_theme->set_stylebox(state, "DockPrimaryButton", primary_hover);
	}
	for (const char *name : { "font_color", "font_hover_color", "font_pressed_color", "font_hover_pressed_color", "font_focus_color", "icon_normal_color", "icon_hover_color", "icon_pressed_color", "icon_hover_pressed_color", "icon_focus_color" }) {
		in_theme->set_color(name, "DockPrimaryButton", on_accent);
	}
}

static void _merge_custom_theme(const Ref<EditorTheme> &in_theme) {
	const String path = GET_EDITOR_SETTING("interface/theme/custom_theme");
	if (path.is_empty()) {
		return;
	}
	const Ref<Theme> custom = ResourceLoader::load(path);
	if (custom.is_valid()) {
		in_theme->merge_with(custom);
	}
}

Ref<EditorTheme> EditorThemeManager::generate_theme(const Ref<EditorTheme> &in_old_theme) {
	Ref<EditorTheme> theme;
	{
		const ThemeBenchmark benchmark(get_benchmark_key(), "Generate Theme");
		theme = _create_base_theme(in_old_theme);
		const ThemeBenchmark merge(get_benchmark_key(), "Merge Custom Theme");
		_merge_custom_theme(theme);
	}
	benchmark_run++;
	return theme;
}

// Whether a setting that the files in editor/themes read has changed. The editor scale is left out,
// as changing it needs a restart.
static bool _theme_settings_changed() {
	static const char *groups[] = {
		"interface/theme",
		"interface/editor/fonts",
		"interface/editor/appearance/max_sticky_tree_items",
		"interface/touchscreen/enable_touch_optimizations",
		"editors/visual_editors",
		"text_editor/theme",
		"text_editor/help/help",
		"docks/property_editor/subresource_hue_tint",
		"filesystem/file_dialog/thumbnail_size",
		"run/output/font_size",
	};
	for (const char *group : groups) {
		if (EditorSettings::get_singleton()->check_changed_settings_in_group(group)) {
			return true;
		}
	}
	return false;
}

void EditorThemeManager::set_inspector_styles(const Ref<EditorTheme> &in_theme, const Color &in_class_color, const Color &in_changed_color) {
	for (const char *card : { "EditorInspectorCard", "EditorInspectorSubCard" }) {
		in_theme->set_type_variation(card, "PanelContainer");
		in_theme->set_stylebox(SCENE_NAME(panel), card, make_empty_stylebox(0, 0, 0, 0));
	}
	in_theme->set_type_variation("ObjectSelectorChip", "PanelContainer");
	in_theme->set_stylebox(SCENE_NAME(panel), "ObjectSelectorChip", make_empty_stylebox(0, 0, 0, 0));
	in_theme->set_color("icon_color", "ObjectSelectorChip", Color(1, 1, 1));
	in_theme->set_stylebox("icon_chip", "EditorInspectorCategory", make_empty_stylebox(0, 0, 0, 0));
	in_theme->set_stylebox("changed_pill", "EditorInspectorCategory", make_empty_stylebox(0, 0, 0, 0));
	in_theme->set_color("class_color", "EditorInspectorCategory", in_class_color);
	in_theme->set_color("changed_color", "EditorInspectorCategory", in_changed_color);

	in_theme->set_type_variation("LayerChip", "Button");
	in_theme->set_type_variation("EditorLayerNote", "Label");
	in_theme->set_color("on_fill", "EditorLayerDisc", in_changed_color);
	in_theme->set_color("on_text", "EditorLayerDisc", Color(0, 0, 0));
	in_theme->set_color("off_fill", "EditorLayerDisc", Color(0.5, 0.5, 0.5, 0.25));
	in_theme->set_color("off_text", "EditorLayerDisc", in_class_color);
}

void EditorThemeManager::_reset_dirty_flag() {
	outdated_cache_dirty = true;
}

// The answer is cached until the end of the frame, as many editors ask after one settings change.
bool EditorThemeManager::is_generated_theme_outdated() {
	if (outdated_cache_dirty) {
		outdated_cache = _theme_settings_changed();
		static_callable(&EditorThemeManager::_reset_dirty_flag).call_deferred();
		outdated_cache_dirty = false;
	}
	return outdated_cache;
}

void EditorThemeManager::set_theme_outdated() {
	outdated_cache = true;
	outdated_cache_dirty = false;
	static_callable(&EditorThemeManager::_reset_dirty_flag).call_deferred();
}

bool EditorThemeManager::is_dark_theme() {
	const Color base_color = GET_EDITOR_SETTING("interface/theme/base_color");
	return base_color.get_luminance() < 0.5;
}

bool EditorThemeManager::is_dark_icon_and_font() {
	const int mode = GET_EDITOR_SETTING("interface/theme/icon_and_font_color");
	return mode == AUTO_COLOR ? is_dark_theme() : mode == LIGHT_COLOR;
}

void EditorThemeManager::initialize() {
	EditorColorMap::create();
	EditorTheme::initialize();
}

void EditorThemeManager::finalize() {
	EditorColorMap::finish();
	EditorTheme::finalize();
}
