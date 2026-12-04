/**************************************************************************/
/*  macos_bundle_plist.h                                                  */

#pragma once

#include "core/containers/pair.h"
#include "core/containers/vector.h"
#include "core/string/ustring.h"

// The property lists and localized strings written into an exported app.
// Everything here takes plain text, so it can be checked without a preset.

// One privacy permission the preset can explain to the user.
struct MacOSPrivacyUse {
	const char *option; // Between "privacy/" and "_usage_description".
	const char *plist_key;
	const char *subject; // What the option placeholder says is used.
	const char *entitlement; // Null for folders and volumes, which need none.
	const char *warning; // Shown when the entitlement is on and the text is empty.
};

inline constexpr MacOSPrivacyUse MACOS_PRIVACY_USES[] = {
	{ "microphone", "NSMicrophoneUsageDescription", "the microphone", "audio_input", TTRC("Microphone access is enabled, but usage description is not specified.") },
	{ "camera", "NSCameraUsageDescription", "the camera", "camera", TTRC("Camera access is enabled, but usage description is not specified.") },
	{ "location", "NSLocationUsageDescription", "the location information", "location", TTRC("Location information access is enabled, but usage description is not specified.") },
	{ "address_book", "NSContactsUsageDescription", "the address book", "address_book", TTRC("Address book access is enabled, but usage description is not specified.") },
	{ "calendar", "NSCalendarsUsageDescription", "the calendar", "calendars", TTRC("Calendar access is enabled, but usage description is not specified.") },
	{ "photos_library", "NSPhotoLibraryUsageDescription", "the photo library", "photos_library", TTRC("Photo library access is enabled, but usage description is not specified.") },
	{ "desktop_folder", "NSDesktopFolderUsageDescription", "Desktop folder", nullptr, nullptr },
	{ "documents_folder", "NSDocumentsFolderUsageDescription", "Documents folder", nullptr, nullptr },
	{ "downloads_folder", "NSDownloadsFolderUsageDescription", "Downloads folder", nullptr, nullptr },
	{ "network_volumes", "NSNetworkVolumesUsageDescription", "network volumes", nullptr, nullptr },
	{ "removable_volumes", "NSRemovableVolumesUsageDescription", "removable volumes", nullptr, nullptr },
};

// The values that replace the placeholders of the template's Info.plist.
struct MacOSInfoPlist {
	String architecture;
	String executable;
	String project_name;
	String bundle_identifier;
	String short_version;
	String version;
	String signature;
	String app_category;
	String copyright;
	bool high_res = false;
	String min_version_arm64;
	String min_version_x86_64;
	String additional_content;
	String platform_build;
	String sdk_version;
	String sdk_name;
	String sdk_build;
	String xcode_version;
	String xcode_build;
	bool liquid_glass_exported = false;
	String liquid_glass_icon;
	Vector<Pair<String, String>> usage_descriptions; // Plist key and text.
};

struct MacOSFrameworkPlist {
	String name;
	String bundle_identifier; // Of the app that carries the framework.
	String architecture;
	String min_version_arm64;
	String min_version_x86_64;
};

[[nodiscard]] String macos_fill_info_plist(const String &in_template, const MacOSInfoPlist &in_info);

// The two lines of PrivacyInfo.xcprivacy that hold placeholders are replaced
// whole.
[[nodiscard]] String macos_fill_privacy_manifest(const String &in_template, const String &in_collected_xml, const String &in_tracking_xml);

// The content of an InfoPlist.strings file.
[[nodiscard]] String macos_info_plist_strings(const Vector<Pair<String, String>> &in_entries);

// For a framework that came without a usable Info.plist.
[[nodiscard]] String macos_framework_info_plist(const MacOSFrameworkPlist &in_framework);
