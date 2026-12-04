/**************************************************************************/
/*  windows_codesign.h                                                    */

#pragma once

#include "core/containers/list.h"
#include "core/string/ustring.h"
#include "core/variant/variant.h"

// What decides the arguments of the signing tool.
struct WindowsSignOptions {
	// True for the Windows "signtool" syntax, false for "osslsigncode".
	bool signtool_syntax = false;
	// 0 picks a certificate on its own, 1 is a PKCS12 file, 2 is a certificate store hash.
	int identity_type = 1;
	String identity;
	String password;
	bool timestamp = false;
	String timestamp_url;
	// 0 is SHA1, anything else SHA256.
	int digest_algorithm = 1;
	String description;
	PackedStringArray custom_options;
	String path;
};

enum class WindowsSignProblem {
	NONE,
	NO_IDENTITY,
	INVALID_IDENTITY_TYPE,
};

struct WindowsSignArguments {
	List<String> arguments;
	WindowsSignProblem problem = WindowsSignProblem::NONE;
};

// The arguments of one signing run. When a problem is set, the arguments are not usable.
[[nodiscard]] WindowsSignArguments windows_sign_arguments(const WindowsSignOptions &in_options);

// Where the tool writes the signed copy when it cannot sign in place.
[[nodiscard]] String windows_signed_copy_path(const String &in_path);
