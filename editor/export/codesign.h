/**************************************************************************/
/*  codesign.h                                                            */

#pragma once

#include "core/error/error_list.h"
#include "core/string/ustring.h"

// The built in signer for macOS and iOS exports, for hosts without Apple's codesign.
// It writes ad hoc signatures only, at code directory version 11.3.0.
// It signs app, framework and flat iOS bundles, and single executables.
// It cannot read binary property lists, so a bundle needs a text Info.plist.
class CodeSign {
public:
	// Signs a bundle folder or one Mach-O file in place. out_error_msg says why it failed.
	// The five parameters are the export preset's choices. The hardened runtime choice has
	// no effect, because an ad hoc signature always sets that flag.
	static Error codesign(bool in_use_hardened_runtime, bool in_force, const String &in_path, const String &in_ent_path, String &out_error_msg);
};
