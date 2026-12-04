/**************************************************************************/
/*  android_axml.h                                                        */

#pragma once

#include "gradle_export_util.h"

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// The flag of a string pool that stores UTF-8, in a manifest and in a resource table.
constexpr uint32_t ANDROID_POOL_UTF8_FLAG = 0x100;

struct AndroidManifestFeature {
	String name;
	bool required = false;
	String version;
};

// Everything the export writes into the binary manifest of a prebuilt template.
struct AndroidManifestPatch {
	String package_name;
	String version_name;
	int version_code = 0;
	int screen_orientation = 0;
	int app_category_value = 0;
	bool is_game = false;
	bool allow_backup = false;
	bool retain_data_on_uninstall = false;
	bool exclude_from_recents = false;
	bool resizeable = false;
	bool legacy_external_storage = false;
	bool support_small = true;
	bool support_normal = true;
	bool support_large = true;
	bool support_xlarge = true;
	Vector<String> permissions;
	Vector<AndroidManifestFeature> features;
	Vector<MetadataInfo> metadata;
};

enum class AndroidAxmlStatus {
	OK,
	TRUNCATED,
	UTF8_POOL,
	NO_NAME_ATTRIBUTE,
};

// Rewrites the compiled manifest in place. On a failure status the buffer may hold
// attribute edits that were made before the problem was found.
[[nodiscard]] AndroidAxmlStatus android_patch_manifest(Vector<uint8_t> &io_manifest, const AndroidManifestPatch &in_patch);

// Encodes strings as the UTF-16 entries of a string pool. The offsets table holds
// positions relative to the start of the data block.
void android_encode_utf16_pool(const Vector<String> &in_strings, Vector<uint8_t> &out_offsets, Vector<uint8_t> &out_data);
