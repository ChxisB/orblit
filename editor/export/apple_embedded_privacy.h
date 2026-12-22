/**************************************************************************/
/*  apple_embedded_privacy.h                                              */

#pragma once

#include "editor/export/editor_export_platform.h"

// The privacy manifest: what the preset declares, and the XML that states it in
// PrivacyInfo.xcprivacy.

// A required reason API category and the reasons that can be picked for it.
struct AppleAccessedAPI {
	String category;
	Vector<String> reason_codes;
	int picked = 0; // One bit per reason code.
};

struct AppleCollectedData {
	String type;
	bool linked_to_user = false;
	bool used_for_tracking = false;
	int purposes = 0; // One bit per purpose.
};

void apple_privacy_add_options(List<EditorExportPlatform::ExportOption> *out_options);
// The tracking and collected data part alone, for desktop exports.
void apple_privacy_add_collection_options(List<EditorExportPlatform::ExportOption> *out_options);

Vector<AppleAccessedAPI> apple_privacy_accessed_apis(const Ref<EditorExportPreset> &in_preset);
// Only the types the preset marks as collected.
Vector<AppleCollectedData> apple_privacy_collected_data(const Ref<EditorExportPreset> &in_preset);

[[nodiscard]] String apple_privacy_api_xml(const Vector<AppleAccessedAPI> &in_apis);
[[nodiscard]] String apple_privacy_collected_xml(const Vector<AppleCollectedData> &in_types);
[[nodiscard]] String apple_privacy_tracking_xml(bool in_tracking, const Vector<String> &in_domains);
