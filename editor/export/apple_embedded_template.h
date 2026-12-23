/**************************************************************************/
/*  apple_embedded_template.h                                             */

#pragma once

#include "editor/export/apple_embedded_signing.h"
#include "editor/export/apple_embedded_types.h"
#include "systems/display/display_system_enums.h"

// Fills the $placeholders of the template's project files, one line at a time.

// Everything a placeholder can draw its value from.
struct AppleTemplateContext {
	const Ref<EditorExportPreset> &preset;
	const AppleProjectConfig &config;
	const AppleCodeSigning &signing;
	bool debug = false;
	String sdk_name;
	Vector<String> capabilities{}; // Only set for the placeholder that needs them.
};

struct ApplePlaceholder {
	enum Output {
		LINE, // The value replaces the token and the line is ended.
		INLINE, // The value replaces the token and brings its own line breaks.
		WHOLE_LINE, // The value replaces the line.
	};

	const char *token;
	String (*value)(const AppleTemplateContext &in_context);
	Output output = LINE;
	bool needs_capabilities = false;
};

// A line is expanded for one placeholder only: the first in priority order.
[[nodiscard]] const ApplePlaceholder *apple_find_placeholder(const String &in_line);
[[nodiscard]] String apple_expand_placeholder(const ApplePlaceholder &in_placeholder, const String &in_line, const AppleTemplateContext &in_context);

// The characters Apple allows in a bundle identifier.
[[nodiscard]] bool apple_is_identifier_char(char32_t in_char);
// The Info.plist of a framework that the export makes from a bare library.
[[nodiscard]] String apple_framework_info_plist(const String &in_bundle_id, const String &in_name, const String &in_sdk, const String &in_min_version);

// One image of an asset catalog's Contents.json. The appearance is null for the
// normal look, or "dark" or "tinted".
[[nodiscard]] String apple_icon_catalog_entry(const AppleIcon &in_icon, const char *in_appearance, const String &in_platform, const String &in_file_name);

[[nodiscard]] String apple_orientation_xml(DisplaySystemEnums::ScreenOrientation in_orientation, bool in_ipad);
[[nodiscard]] String apple_entitlements_xml(const Ref<EditorExportPreset> &in_preset);
[[nodiscard]] String apple_locale_file_references(const Vector<String> &in_languages);
[[nodiscard]] String apple_locale_build_references(const Vector<String> &in_languages);
