/**************************************************************************/
/*  editor_settings_text_theme.cpp                                        */

#include "core/io/dir_access.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_rules.h"

namespace {

struct HighlightColor {
	const char *name;
	float r;
	float g;
	float b;
	float a;
};

// The order is the order of the settings in the inspector, so new colors go at the end.
const HighlightColor ORBLIT2_COLORS[] = {
	{ "symbol_color", 0.73, 0.87, 1.0, 1.0 },
	{ "keyword_color", 1.0, 1.0, 0.7, 1.0 },
	{ "control_flow_keyword_color", 1.0, 0.85, 0.7, 1.0 },
	{ "base_type_color", 0.64, 1.0, 0.83, 1.0 },
	{ "engine_type_color", 0.51, 0.83, 1.0, 1.0 },
	{ "user_type_color", 0.42, 0.67, 0.93, 1.0 },
	{ "comment_color", 0.4, 0.4, 0.4, 1.0 },
	{ "doc_comment_color", 0.5, 0.6, 0.7, 1.0 },
	{ "string_color", 0.94, 0.43, 0.75, 1.0 },
	{ "string_placeholder_color", 1, 0.75, 0.4, 1.0 },
	{ "background_color", 0.13, 0.12, 0.15, 1.0 },
	{ "completion_background_color", 0.17, 0.16, 0.2, 1.0 },
	{ "completion_selected_color", 0.26, 0.26, 0.27, 1.0 },
	{ "completion_existing_color", 0.87, 0.87, 0.87, 0.13 },
	{ "completion_scroll_color", 1, 1, 1, 0.29 },
	{ "completion_scroll_hovered_color", 1, 1, 1, 0.4 },
	{ "completion_font_color", 0.67, 0.67, 0.67, 1.0 },
	{ "text_color", 0.67, 0.67, 0.67, 1.0 },
	{ "line_number_color", 0.67, 0.67, 0.67, 0.4 },
	{ "safe_line_number_color", 0.67, 0.78, 0.67, 0.6 },
	{ "caret_color", 0.67, 0.67, 0.67, 1.0 },
	{ "caret_background_color", 0, 0, 0, 1.0 },
	{ "text_selected_color", 0, 0, 0, 0 },
	{ "selection_color", 0.41, 0.61, 0.91, 0.35 },
	{ "brace_mismatch_color", 1, 0.2, 0.2, 1.0 },
	{ "current_line_color", 0.3, 0.5, 0.8, 0.15 },
	{ "line_length_guideline_color", 0.3, 0.5, 0.8, 0.1 },
	{ "word_highlighted_color", 0.8, 0.9, 0.9, 0.15 },
	{ "number_color", 0.92, 0.58, 0.2, 1.0 },
	{ "function_color", 0.4, 0.64, 0.81, 1.0 },
	{ "member_variable_color", 0.9, 0.31, 0.35, 1.0 },
	{ "mark_color", 1.0, 0.4, 0.4, 0.4 },
	{ "warning_color", 1.0, 0.8, 0.4, 0.1 },
	{ "bookmark_color", 0.08, 0.49, 0.98, 1.0 },
	{ "breakpoint_color", 0.9, 0.29, 0.3, 1.0 },
	{ "executing_line_color", 0.98, 0.89, 0.27, 1.0 },
	{ "code_folding_color", 0.8, 0.8, 0.8, 0.8 },
	{ "folded_code_region_color", 0.68, 0.46, 0.77, 0.2 },
	{ "search_result_color", 0.05, 0.25, 0.05, 1 },
	{ "search_result_border_color", 0.41, 0.61, 0.91, 0.38 },
	{ "warning_underline_color", 0.89, 0.7, 0.2, 1.0 },
	{ "error_underline_color", 1.0, 0.0, 0.0, 1.0 },
};

} //namespace

HashMap<StringName, Color> EditorSettings::get_orblit2_text_editor_theme() {
	// Orblit 2 only has a dark variant.
	const String group = "text_editor/theme/highlighting/";
	HashMap<StringName, Color> colors;
	for (const HighlightColor &entry : ORBLIT2_COLORS) {
		colors[group + entry.name] = Color(entry.r, entry.g, entry.b, entry.a);
	}
	return colors;
}

bool EditorSettings::is_default_text_editor_theme(const String &in_theme_name) {
	return EditorSettingsRules::is_default_theme_name(in_theme_name);
}

void EditorSettings::update_text_editor_themes_list() {
	Ref<DirAccess> dir = DirAccess::open(EditorPaths::get_singleton()->get_text_editor_themes_dir());
	if (dir.is_null()) {
		return;
	}

	Vector<String> files;
	dir->list_dir_begin();
	for (String file = dir->get_next(); !file.is_empty(); file = dir->get_next()) {
		files.push_back(file);
	}
	dir->list_dir_end();

	add_property_hint(PropertyInfo(Variant::STRING, "text_editor/theme/color_theme", PROPERTY_HINT_ENUM, EditorSettingsRules::get_theme_choices(files)));
}
