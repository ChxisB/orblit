/**************************************************************************/
/*  android_theme_xml.cpp                                                 */

#include "android_theme_xml.h"

#include "core/error/error_macros.h"

namespace {

// Splash attributes that other export options own.
const char *const RESERVED_SPLASH_KEYS[] = { "postSplashScreenTheme", "android:windowIsTranslucent" };

bool is_reserved_splash_key(const String &in_key) {
	for (const char *reserved : RESERVED_SPLASH_KEYS) {
		if (in_key == reserved) {
			return true;
		}
	}
	return false;
}

void warn_skipped(const String &in_key) {
	PRINT_WARNING(vformat("Skipped custom_theme_attribute '%s'; this is a reserved attribute configured via other export options or project settings.", in_key));
}

void append_items(PackedStringArray &io_lines, const Dictionary &in_attributes) {
	for (const Variant &name : in_attributes.keys()) {
		const String value = in_attributes[name];
		io_lines.append(vformat("\t\t<item name=\"%s\">%s</item>", name, value));
	}
}

} // namespace

void android_add_custom_theme_attributes(const Dictionary &in_custom, AndroidThemeAttributes &io_attributes) {
	for (const Variant &name : in_custom.keys()) {
		const String key = name;
		const String value = in_custom[name];
		if (!key.begins_with("[splash]")) {
			if (io_attributes.main_theme.has(key)) {
				warn_skipped(key);
			} else {
				io_attributes.main_theme[key] = value;
			}
			continue;
		}
		const String splash_key = key.trim_prefix("[splash]");
		if (is_reserved_splash_key(splash_key)) {
			warn_skipped(splash_key);
		} else {
			io_attributes.splash_theme[splash_key] = value;
		}
	}
}

PackedStringArray android_inject_theme_items(const PackedStringArray &in_lines, const AndroidThemeAttributes &in_attributes) {
	PackedStringArray result;
	bool in_main = false;
	bool in_splash = false;
	for (const String &line : in_lines) {
		const bool closes = line.contains("</style>");
		if (line.contains("<style name=\"OrblitAppMainTheme\"")) {
			in_main = true;
			result.append(line);
		} else if (line.contains("<style name=\"OrblitAppSplashTheme\"")) {
			in_splash = true;
			result.append(line);
		} else if (in_main && closes) {
			// The old items of the block were dropped, so the new ones go in before its end.
			append_items(result, in_attributes.main_theme);
			result.append(line);
			in_main = false;
		} else if (in_splash && closes) {
			append_items(result, in_attributes.splash_theme);
			result.append(line);
			in_splash = false;
		} else if (!in_main && !in_splash) {
			result.append(line);
		}
	}
	return result;
}
