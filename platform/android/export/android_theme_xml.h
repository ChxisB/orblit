/**************************************************************************/
/*  android_theme_xml.h                                                   */

#pragma once

#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

struct AndroidThemeAttributes {
	// Both dictionaries map an attribute name to its value and keep insertion order.
	Dictionary main_theme;
	Dictionary splash_theme;
};

// Adds the attributes of the preset's "custom_theme_attributes" dictionary. Keys that
// start with "[splash]" go to the splash theme. A key that the export sets itself is skipped.
void android_add_custom_theme_attributes(const Dictionary &in_custom, AndroidThemeAttributes &io_attributes);

// Copies a themes.xml. The items of OrblitAppMainTheme and OrblitAppSplashTheme are
// replaced by the given attributes and everything else stays as it is.
PackedStringArray android_inject_theme_items(const PackedStringArray &in_lines, const AndroidThemeAttributes &in_attributes);
