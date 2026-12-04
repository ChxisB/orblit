/**************************************************************************/
/*  apple_embedded_pbx.h                                                  */

#pragma once

#include "editor/export/apple_embedded_types.h"

// Writing the entries that project.pbxproj needs for files added by an export.

// A 24 hex digit object id. Each block of ids starts from its own constant, far
// from the ids the template already uses.
struct ApplePbxId {
	uint32_t high_bits = 0;
	uint32_t mid_bits = 0;
	uint32_t low_bits = 0;

	[[nodiscard]] String str() const;
	ApplePbxId &operator++();
};

// Collects the assets of one export, then writes them into the project.
class ApplePbxAssetList final {
	ApplePbxId last_id = { 0x58938401, 0, 0 };

	String files;
	String frameworks_build;
	String frameworks_refs;
	String resources_build;
	String resources_refs;
	String embedded_frameworks;

public:
	// An embedded asset is also copied into the app bundle and signed there.
	void add(const AppleExportedAsset &in_asset, bool in_embed);
	// The project with every list placeholder filled.
	[[nodiscard]] String fill(const String &in_project) const;
};
