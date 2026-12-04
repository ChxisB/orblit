/**************************************************************************/
/*  macos_entitlements.h                                                  */

#pragma once

#include "core/string/ustring.h"
#include "core/variant/variant.h"

// The entitlements files that the signing tools read. Each is a property list of
// the rights the signed app asks for.

struct MacOSEntitlements {
	// Preset values, keyed by what follows "codesign/entitlements/".
	Dictionary values;
	// Both stay empty unless an App Store export has a profile and a team.
	String team_id;
	String bundle_identifier;
};

// The names below follow "codesign/entitlements/", in the order the preset
// lists them. The first two groups are on or off. Folders have three settings.
[[nodiscard]] Vector<String> macos_app_right_options();
[[nodiscard]] Vector<String> macos_sandbox_right_options();
[[nodiscard]] Vector<String> macos_sandbox_folder_options();

// Every key that `values` is read for.
[[nodiscard]] Vector<String> macos_entitlement_option_names();

[[nodiscard]] String macos_entitlements_xml(const MacOSEntitlements &in_entitlements);

// For the helpers and libraries of a sandboxed app, which inherit its sandbox.
[[nodiscard]] String macos_helper_entitlements_xml();
