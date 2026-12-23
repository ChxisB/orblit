/**************************************************************************/
/*  editor_theme_code_styles.cpp                                          */

#include "core/error/error_macros.h"
#include "core/io/config_file.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/style_box_flat.h"
#include "scene/scene_string_names.h"

static const char *HIGHLIGHT_PREFIX = "text_editor/theme/highlighting/";

// Colors a theme file in the user's folder sets. Keys it leaves out keep their current value.
static void _load_text_editor_theme() {
	EditorSettings *settings = EditorSettings::get_singleton();
	const String theme_name = settings->get_setting("text_editor/theme/color_theme");

	RETURN_IF(EditorSettings::is_default_text_editor_theme(theme_name.get_file().to_lower()));

	const String theme_path = EditorPaths::get_singleton()->get_text_editor_themes_dir().path_join(theme_name + ".tet");

	Ref<ConfigFile> file;
	file.instantiate();
	Error err = file->load(theme_path);
	RETURN_IF_MSG(err != OK, vformat("Failed to load text editor theme file '%s': %s", theme_name, error_names[err]));

	for (const String &key : file->get_section_keys("color_theme")) {
		const String setting = HIGHLIGHT_PREFIX + key;
		if (!settings->has_setting(setting) || !key.contains("color")) {
			continue;
		}
		const String value = file->get_value("color_theme", key);
		if (value.is_valid_html_color()) {
			// set_manually avoids a flood of settings_changed signals.
			settings->set_initial_value(setting, Color::html(value));
			settings->set_manually(setting, Color::html(value));
		}
	}
}

// The adaptive colors used by the "Default" and "Custom" code themes.
static HashMap<StringName, Color> _adaptive_code_colors(const EditorThemeManager::ThemeConfiguration &in_config) {
	const bool dark = in_config.dark_icon_and_font;
	const Color mono = in_config.mono_color;
	const Color text = in_config.font_color;
	const Color error = in_config.error_color;
	const Color warning = in_config.warning_color;
	const Color dim = Color(text, 0.5); // For comments and other things that matter less.
	const auto faded_mono = [&mono](float p_alpha) { return Color(mono.r, mono.r, mono.r, p_alpha); };
	// The base color darkened on a dark theme. Light themes use negative contrast, which brightens it.
	const auto shade = [&in_config](double p_amount) { return in_config.base_color.lerp(Color(0, 0, 0), in_config.contrast * p_amount).clamp(); };
	const Color faint = faded_mono(0.07);

	const struct {
		const char *key;
		Color color;
	} colors[] = {
		{ "symbol_color", dark ? Color(0.67, 0.79, 1) : Color(0, 0, 0.61) },
		{ "keyword_color", dark ? Color(1.0, 0.44, 0.52) : Color(0.9, 0.135, 0.51) },
		{ "control_flow_keyword_color", dark ? Color(1.0, 0.55, 0.8) : Color(0.743, 0.12, 0.8) },
		{ "base_type_color", dark ? Color(0.26, 1.0, 0.76) : Color(0, 0.6, 0.2) },
		{ "engine_type_color", dark ? Color(0.56, 1, 0.86) : Color(0.11, 0.55, 0.4) },
		{ "user_type_color", dark ? Color(0.78, 1, 0.93) : Color(0.18, 0.45, 0.4) },
		{ "comment_color", dark ? dim : Color(0.08, 0.08, 0.08, 0.5) },
		{ "doc_comment_color", dark ? Color(0.6, 0.7, 0.8, 0.8) : Color(0.15, 0.15, 0.4, 0.7) },
		{ "string_color", dark ? Color(1, 0.93, 0.63) : Color(0.6, 0.42, 0) },
		{ "string_placeholder_color", dark ? Color(1, 0.75, 0.4) : Color(0.93, 0.6, 0.33) },
		{ "number_color", dark ? Color(0.63, 1, 0.88) : Color(0, 0.55, 0.28, 1) },
		{ "function_color", dark ? Color(0.34, 0.7, 1.0) : Color(0, 0.225, 0.9, 1) },
		{ "member_variable_color", dark ? Color(0.34, 0.7, 1.0).lerp(mono, 0.6) : Color(0, 0.4, 0.68, 1) },

		{ "text_color", text },
		{ "line_number_color", dim },
		{ "safe_line_number_color", dark ? (dim * Color(1, 1.2, 1, 1.5)) : Color(0, 0.4, 0, 0.75) },
		{ "caret_color", mono },
		{ "caret_background_color", mono.inverted() },
		{ "text_selected_color", Color(0, 0, 0, 0) },
		{ "selection_color", in_config.selection_color },

		{ "background_color", shade(dark ? 1.2 : 1.8) },
		{ "current_line_color", faint },
		// A negative weight draws lighter lines than the base on dark themes and darker ones on light themes.
		{ "line_length_guideline_color", shade(-1.25) },
		{ "word_highlighted_color", faint },
		{ "search_result_color", faint },
		{ "search_result_border_color", dark ? Color(0.41, 0.61, 0.91, 0.38) : Color(0, 0.4, 1, 0.38) },

		{ "completion_background_color", shade(0.3) },
		{ "completion_selected_color", faint },
		{ "completion_existing_color", faded_mono(0.14) },
		// The same opacity as the scroll grabber icon.
		{ "completion_scroll_color", faded_mono(0.29) },
		{ "completion_scroll_hovered_color", faded_mono(0.4) },
		{ "completion_font_color", text },

		{ "brace_mismatch_color", dark ? error : Color(1, 0.08, 0, 1) },
		{ "breakpoint_color", dark ? error : Color(1, 0.27, 0.2, 1) },
		{ "mark_color", Color(error.r, error.g, error.b, 0.3) },
		{ "warning_color", Color(warning.r, warning.g, warning.b, 0.15) },
		{ "bookmark_color", Color(0.08, 0.49, 0.98) },
		{ "executing_line_color", Color(0.98, 0.89, 0.27) },
		{ "code_folding_color", faded_mono(0.27) },
		{ "folded_code_region_color", Color(0.68, 0.46, 0.77, 0.2) },
		{ "warning_underline_color", Color(0.89, 0.7, 0.2) },
		{ "error_underline_color", Color(1.0, 0.0, 0.0) },
	};

	HashMap<StringName, Color> result;
	for (const auto &entry : colors) {
		result[HIGHLIGHT_PREFIX + String(entry.key)] = entry.color;
	}
	return result;
}

// Writes the chosen code theme into the highlighting settings.
static void _apply_code_color_theme(const EditorThemeManager::ThemeConfiguration &in_config) {
	const String name = GET_EDITOR_SETTING("text_editor/theme/color_theme");
	HashMap<StringName, Color> colors;
	if (name == "Default" || name == "Custom") {
		colors = _adaptive_code_colors(in_config);
	} else if (name == "Orblit 2") {
		colors = EditorSettings::get_orblit2_text_editor_theme();
	} else {
		_load_text_editor_theme();
		return;
	}

	EditorSettings *settings = EditorSettings::get_singleton();
	for (const KeyValue<StringName, Color> &color : colors) {
		settings->set_initial_value(color.key, color.value);
		// "Custom" keeps the user's colors and only changes what reset goes back to.
		if (name != "Custom") {
			settings->set_manually(color.key, color.value);
		}
	}
}

static void _set_code_edit_icons(const Ref<EditorTheme> &in_theme) {
	static const struct {
		const char *item;
		const char *icon;
	} icons[] = {
		{ "tab", "GuiTab" },
		{ "space", "GuiSpace" },
		{ "folded", "CodeFoldedRightArrow" },
		{ "can_fold", "CodeFoldDownArrow" },
		{ "folded_code_region", "CodeRegionFoldedRightArrow" },
		{ "can_fold_code_region", "CodeRegionFoldDownArrow" },
		{ "executing_line", "TextEditorPlay" },
		{ "breakpoint", "Breakpoint" },
	};
	const StringName editor_icons = EditorStringName(EditorIcons);
	for (const auto &entry : icons) {
		in_theme->set_icon(entry.item, "CodeEdit", in_theme->get_icon(entry.icon, editor_icons));
	}
}

// Copies the highlighting settings into the CodeEdit theme colors.
static void _set_code_edit_colors(const Ref<EditorTheme> &in_theme) {
	// Items that share their name with the setting.
	static const char *same_named[] = {
		"completion_background_color",
		"completion_selected_color",
		"completion_existing_color",
		"completion_scroll_color",
		"completion_scroll_hovered_color",
		"line_number_color",
		"caret_color",
		"selection_color",
		"brace_mismatch_color",
		"current_line_color",
		"line_length_guideline_color",
		"word_highlighted_color",
		"bookmark_color",
		"breakpoint_color",
		"executing_line_color",
		"code_folding_color",
		"folded_code_region_color",
		"search_result_color",
		"search_result_border_color",
	};
	const auto highlight = [](const char *p_key) -> Color { return GET_EDITOR_SETTING(HIGHLIGHT_PREFIX + String(p_key)); };
	for (const char *item : same_named) {
		in_theme->set_color(item, "CodeEdit", highlight(item));
	}
	in_theme->set_color(SCENE_NAME(font_color), "CodeEdit", highlight("text_color"));
	in_theme->set_color("font_selected_color", "CodeEdit", highlight("text_selected_color"));
}

void EditorThemeManager::_populate_text_editor_styles(const Ref<EditorTheme> &in_theme, const ThemeConfiguration &in_config) {
	// The settings must hold the chosen theme before CodeEdit reads them.
	_apply_code_color_theme(in_config);

	const StringName fonts = EditorStringName(EditorFonts);
	in_theme->set_font(SCENE_NAME(font), "CodeEdit", in_theme->get_font(CACHED_NAME("source"), fonts));
	in_theme->set_font_size(SCENE_NAME(font_size), "CodeEdit", in_theme->get_font_size(CACHED_NAME("source_size"), fonts));
	in_theme->set_constant("line_spacing", "CodeEdit", GET_EDITOR_SETTING("text_editor/appearance/whitespace/line_spacing"));
	_set_code_edit_icons(in_theme);
	_set_code_edit_colors(in_theme);

	const Vector2 margin = in_config.widget_margin;
	const Color background = GET_EDITOR_SETTING("text_editor/theme/highlighting/background_color");
	const Ref<StyleBoxFlat> box = make_flat_stylebox(background, 0, margin.y, margin.x, margin.y, in_config.corner_radius);
	in_theme->set_stylebox(CoreStringName(normal), "CodeEdit", box);
	in_theme->set_stylebox("read_only", "CodeEdit", box);
	in_theme->set_stylebox("focus", "CodeEdit", heap_new(StyleBoxEmpty));
}

// The graph editors' port and node header colors. The "Custom" theme leaves them alone.
void EditorThemeManager::_populate_visual_shader_styles(const Ref<EditorTheme> &in_theme) {
	EditorSettings *settings = EditorSettings::get_singleton();
	const String color_theme = settings->get("editors/visual_editors/color_theme");
	const bool legacy = color_theme == "Legacy";
	if (!legacy && color_theme != "Default") {
		return;
	}

	static const struct {
		const char *key;
		Color standard;
		Color legacy;
	} connections[] = {
		{ "scalar_color", Color(0.55, 0.55, 0.55), Color(0.38, 0.85, 0.96) },
		{ "vector2_color", Color(0.44, 0.43, 0.64), Color(0.74, 0.57, 0.95) },
		{ "vector3_color", Color(0.337, 0.314, 0.71), Color(0.84, 0.49, 0.93) },
		{ "vector4_color", Color(0.7, 0.65, 0.147), Color(1.0, 0.125, 0.95) },
		{ "boolean_color", Color(0.243, 0.612, 0.349), Color(0.55, 0.65, 0.94) },
		{ "transform_color", Color(0.71, 0.357, 0.64), Color(0.96, 0.66, 0.43) },
		{ "sampler_color", Color(0.659, 0.4, 0.137), Color(1.0, 1.0, 0.0) },
	};
	for (const auto &entry : connections) {
		settings->set_initial_value("editors/visual_editors/connection_colors/" + String(entry.key), legacy ? entry.legacy : entry.standard, true);
	}

	static const struct {
		const char *key;
		Color standard;
	} categories[] = {
		{ "output_color", Color(0.26, 0.10, 0.15) },
		{ "color_color", Color(0.5, 0.5, 0.1) },
		{ "conditional_color", Color(0.208, 0.522, 0.298) },
		{ "input_color", Color(0.502, 0.2, 0.204) },
		{ "scalar_color", Color(0.1, 0.5, 0.6) },
		{ "textures_color", Color(0.5, 0.3, 0.1) },
		{ "transform_color", Color(0.5, 0.3, 0.5) },
		{ "utility_color", Color(0.2, 0.2, 0.2) },
		{ "vector_color", Color(0.2, 0.2, 0.5) },
		{ "special_color", Color(0.098, 0.361, 0.294) },
		{ "particle_color", Color(0.12, 0.358, 0.8) },
	};
	// Legacy headers are all the color of a plain graph node.
	Color node_color;
	if (legacy) {
		const Ref<StyleBoxFlat> node_panel = in_theme->get_stylebox(SCENE_NAME(panel), "GraphNode");
		node_color = node_panel->get_bg_color();
	}
	for (const auto &entry : categories) {
		settings->set_initial_value("editors/visual_editors/category_colors/" + String(entry.key), legacy ? node_color : entry.standard, true);
	}
}
