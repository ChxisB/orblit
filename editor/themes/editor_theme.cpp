/**************************************************************************/
/*  editor_theme.cpp                                                      */

#include "editor_theme.h"

#include "editor/editor_string_names.h"
#include "scene/theme/theme_db.h"

Vector<StringName> EditorTheme::editor_theme_types;

// TODO: Refactor these and corresponding Theme methods to use the bool get_xxx(out_value_arg) pattern internally.

// Keep in sync with Theme::get_color.
Color EditorTheme::get_color(const StringName &in_name_arg, const StringName &in_theme_type) const {
	if (color_map.has(in_theme_type) && color_map[in_theme_type].has(in_name_arg)) {
		return color_map[in_theme_type][in_name_arg];
	} else {
		if (editor_theme_types.has(in_theme_type)) {
			PRINT_WARNING(vformat("Trying to access a non-existing editor theme color '%s' in '%s'.", in_name_arg, in_theme_type));
		}
		return Color();
	}
}

// Keep in sync with Theme::get_constant.
int EditorTheme::get_constant(const StringName &in_name_arg, const StringName &in_theme_type) const {
	if (constant_map.has(in_theme_type) && constant_map[in_theme_type].has(in_name_arg)) {
		return constant_map[in_theme_type][in_name_arg];
	} else {
		if (editor_theme_types.has(in_theme_type)) {
			PRINT_WARNING(vformat("Trying to access a non-existing editor theme constant '%s' in '%s'.", in_name_arg, in_theme_type));
		}
		return 0;
	}
}

// Keep in sync with Theme::get_font.
Ref<Font> EditorTheme::get_font(const StringName &in_name_arg, const StringName &in_theme_type) const {
	if (font_map.has(in_theme_type) && font_map[in_theme_type].has(in_name_arg) && font_map[in_theme_type][in_name_arg].is_valid()) {
		return font_map[in_theme_type][in_name_arg];
	} else if (has_default_font()) {
		if (editor_theme_types.has(in_theme_type)) {
			PRINT_WARNING(vformat("Trying to access a non-existing editor theme font '%s' in '%s'.", in_name_arg, in_theme_type));
		}
		return default_font;
	} else {
		if (editor_theme_types.has(in_theme_type)) {
			PRINT_WARNING(vformat("Trying to access a non-existing editor theme font '%s' in '%s'.", in_name_arg, in_theme_type));
		}
		return ThemeDB::get_singleton()->get_fallback_font();
	}
}

// Keep in sync with Theme::get_font_size.
int EditorTheme::get_font_size(const StringName &in_name_arg, const StringName &in_theme_type) const {
	if (font_size_map.has(in_theme_type) && font_size_map[in_theme_type].has(in_name_arg) && (font_size_map[in_theme_type][in_name_arg] > 0)) {
		return font_size_map[in_theme_type][in_name_arg];
	} else if (has_default_font_size()) {
		if (editor_theme_types.has(in_theme_type)) {
			PRINT_WARNING(vformat("Trying to access a non-existing editor theme font size '%s' in '%s'.", in_name_arg, in_theme_type));
		}
		return default_font_size;
	} else {
		if (editor_theme_types.has(in_theme_type)) {
			PRINT_WARNING(vformat("Trying to access a non-existing editor theme font size '%s' in '%s'.", in_name_arg, in_theme_type));
		}
		return ThemeDB::get_singleton()->get_fallback_font_size();
	}
}

// Keep in sync with Theme::get_icon.
Ref<Texture2D> EditorTheme::get_icon(const StringName &in_name_arg, const StringName &in_theme_type) const {
	if (icon_map.has(in_theme_type) && icon_map[in_theme_type].has(in_name_arg) && icon_map[in_theme_type][in_name_arg].is_valid()) {
		return icon_map[in_theme_type][in_name_arg];
	} else {
		if (editor_theme_types.has(in_theme_type)) {
			PRINT_WARNING(vformat("Trying to access a non-existing editor theme icon '%s' in '%s'.", in_name_arg, in_theme_type));
		}
		return ThemeDB::get_singleton()->get_fallback_icon();
	}
}

// Keep in sync with Theme::get_stylebox.
Ref<StyleBox> EditorTheme::get_stylebox(const StringName &in_name_arg, const StringName &in_theme_type) const {
	if (style_map.has(in_theme_type) && style_map[in_theme_type].has(in_name_arg) && style_map[in_theme_type][in_name_arg].is_valid()) {
		return style_map[in_theme_type][in_name_arg];
	} else {
		if (editor_theme_types.has(in_theme_type)) {
			PRINT_WARNING(vformat("Trying to access a non-existing editor theme stylebox '%s' in '%s'.", in_name_arg, in_theme_type));
		}
		return ThemeDB::get_singleton()->get_fallback_stylebox();
	}
}

void EditorTheme::initialize() {
	editor_theme_types.append(EditorStringName(Editor));
	editor_theme_types.append(EditorStringName(EditorFonts));
	editor_theme_types.append(EditorStringName(EditorIcons));
	editor_theme_types.append(EditorStringName(EditorStyles));
}

void EditorTheme::finalize() {
	editor_theme_types.clear();
}
