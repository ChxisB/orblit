/**************************************************************************/
/*  macos_tool_args.h                                                     */

#pragma once

#include "core/containers/list.h"
#include "core/string/ustring.h"

// The command lines for the signing and notarization tools. Nothing here runs
// them.

struct MacOSSignRequest {
	String path;
	// Empty when the file is signed without entitlements.
	String entitlements_path;
	// Signs under the bundle identifier and not under the file's own name.
	bool override_identifier = false;
	String bundle_identifier;
};

// The certificate is used only when both its file and password are given.
[[nodiscard]] List<String> macos_rcodesign_sign_args(const MacOSSignRequest &in_request, const String &in_certificate_file, const String &in_certificate_password);

// An empty identity or "-" signs ad hoc, with no timestamp or hardened runtime.
[[nodiscard]] bool macos_is_ad_hoc_identity(const String &in_identity);

[[nodiscard]] List<String> macos_codesign_args(const MacOSSignRequest &in_request, const String &in_identity, const Vector<String> &in_custom_options);

struct MacOSNotaryCredentials {
	String apple_id;
	String apple_password;
	String issuer_uuid;
	String key_file;
	String key_id;
	String team_id;
};

// A notarization command line, or why there is none.
struct MacOSNotaryCommand {
	List<String> args;
	// Translated. Empty when `args` can be run.
	String error;
};

[[nodiscard]] MacOSNotaryCommand macos_rcodesign_notary_command(const MacOSNotaryCredentials &in_credentials, const String &in_path);
[[nodiscard]] MacOSNotaryCommand macos_notarytool_command(const MacOSNotaryCredentials &in_credentials, const String &in_path);

// Reads the request ID that follows `in_marker` and one space, up to the end of
// that line. False when the output has no marker.
[[nodiscard]] bool macos_find_notary_request_id(const String &in_output, const String &in_marker, String *r_id);
