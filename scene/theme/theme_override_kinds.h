/**************************************************************************/
/*  theme_override_kinds.h                                                */

#pragma once

#include "scene/resources/theme.h"

// Control and Window share this, so both save an override under the same property path.
struct ThemeOverrideKind {
	Theme::DataType type;
	const char *folder; // The property path is `<folder>/<item>`.
	const char *method_stem; // As in `add_theme_<stem>_override`.
	Variant::Type value_type;
	PropertyHint hint;
	const char *hint_string;
};

inline const ThemeOverrideKind THEME_OVERRIDE_KINDS[] = {
	{ Theme::DATA_TYPE_COLOR, PNAME("theme_override_colors"), "color", Variant::COLOR, PROPERTY_HINT_NONE, "" },
	{ Theme::DATA_TYPE_CONSTANT, PNAME("theme_override_constants"), "constant", Variant::INT, PROPERTY_HINT_RANGE, "-16384,16384" },
	{ Theme::DATA_TYPE_FONT, PNAME("theme_override_fonts"), "font", Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE, "Font" },
	{ Theme::DATA_TYPE_FONT_SIZE, PNAME("theme_override_font_sizes"), "font_size", Variant::INT, PROPERTY_HINT_RANGE, "1,256,1,or_greater,suffix:px" },
	{ Theme::DATA_TYPE_ICON, PNAME("theme_override_icons"), "icon", Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE, "Texture2D" },
	{ Theme::DATA_TYPE_STYLEBOX, PNAME("theme_override_styles"), "stylebox", Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE, "StyleBox" },
	{ Theme::DATA_TYPE_SOUND, PNAME("theme_override_sounds"), "sound", Variant::OBJECT, PROPERTY_HINT_RESOURCE_TYPE, "AudioStream" },
};

// A missing value or a null object clears an override.
inline bool clears_theme_override(const Variant &value) {
	return value.get_type() == Variant::NIL || (value.get_type() == Variant::OBJECT && (Object *)value == nullptr);
}

inline const ThemeOverrideKind *theme_override_kind_of_property(const String &property) {
	for (const ThemeOverrideKind &kind : THEME_OVERRIDE_KINDS) {
		if (property.begins_with(String(kind.folder) + "/")) {
			return &kind;
		}
	}
	return nullptr;
}

inline const ThemeOverrideKind *theme_override_kind_of_type(Theme::DataType type) {
	for (const ThemeOverrideKind &kind : THEME_OVERRIDE_KINDS) {
		if (kind.type == type) {
			return &kind;
		}
	}
	return nullptr;
}

template <typename Owner>
void add_theme_override_of_type(Owner &owner, Theme::DataType type, const StringName &item, const Variant &value) {
	switch (type) {
		case Theme::DATA_TYPE_ICON:
			owner.add_theme_icon_override(item, value);
			break;
		case Theme::DATA_TYPE_STYLEBOX:
			owner.add_theme_style_override(item, value);
			break;
		case Theme::DATA_TYPE_FONT:
			owner.add_theme_font_override(item, value);
			break;
		case Theme::DATA_TYPE_FONT_SIZE:
			owner.add_theme_font_size_override(item, value);
			break;
		case Theme::DATA_TYPE_COLOR:
			owner.add_theme_color_override(item, value);
			break;
		case Theme::DATA_TYPE_CONSTANT:
			owner.add_theme_constant_override(item, value);
			break;
		case Theme::DATA_TYPE_SOUND:
			owner.add_theme_sound_override(item, value);
			break;
		default:
			break;
	}
}

template <typename Owner>
void remove_theme_override_of_type(Owner &owner, Theme::DataType type, const StringName &item) {
	switch (type) {
		case Theme::DATA_TYPE_ICON:
			owner.remove_theme_icon_override(item);
			break;
		case Theme::DATA_TYPE_STYLEBOX:
			owner.remove_theme_style_override(item);
			break;
		case Theme::DATA_TYPE_FONT:
			owner.remove_theme_font_override(item);
			break;
		case Theme::DATA_TYPE_FONT_SIZE:
			owner.remove_theme_font_size_override(item);
			break;
		case Theme::DATA_TYPE_COLOR:
			owner.remove_theme_color_override(item);
			break;
		case Theme::DATA_TYPE_CONSTANT:
			owner.remove_theme_constant_override(item);
			break;
		case Theme::DATA_TYPE_SOUND:
			owner.remove_theme_sound_override(item);
			break;
		default:
			break;
	}
}

template <typename Map>
Variant theme_override_or_nil(const Map &overrides, const StringName &item) {
	const auto *value = overrides.getptr(item);
	return value ? Variant(*value) : Variant();
}
