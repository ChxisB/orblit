/**************************************************************************/
/*  apple_embedded_signing.h                                              */

#pragma once

#include "core/io/dir_access.h"
#include "editor/export/editor_export_preset.h"

// How Xcode signs one build configuration.
struct AppleSigningSetup {
	String identity;
	String profile_uuid;
	String profile_specifier;

	// Xcode may manage signing only while nothing was picked by hand.
	[[nodiscard]] bool is_manual() const;
};

struct AppleCodeSigning {
	AppleSigningSetup debug;
	AppleSigningSetup release;

	explicit AppleCodeSigning(const Ref<EditorExportPreset> &in_preset);

	[[nodiscard]] const AppleSigningSetup &for_build(bool in_debug) const { return in_debug ? debug : release; }
};

// The identity named in the preset, or Apple's generic one for the build type.
String apple_signing_identity(const Ref<EditorExportPreset> &in_preset, bool in_debug);

// Signs every .dylib below the directory. Stops at the first failure.
Error apple_codesign_dylibs(Ref<DirAccess> &in_dir, const Ref<EditorExportPreset> &in_preset, bool in_debug);
