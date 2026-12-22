/**************************************************************************/
/*  macos_entitlements.cpp                                                */

#include "macos_entitlements.h"

namespace {

struct MacOSRight {
	const char *option;
	// What follows "com.apple.security." in the file.
	const char *right;
};

constexpr MacOSRight MACOS_APP_RIGHTS[] = {
	{ "allow_jit_code_execution", "cs.allow-jit" },
	{ "allow_unsigned_executable_memory", "cs.allow-unsigned-executable-memory" },
	{ "allow_dyld_environment_variables", "cs.allow-dyld-environment-variables" },
	{ "disable_library_validation", "cs.disable-library-validation" },
	{ "audio_input", "device.audio-input" },
	{ "camera", "device.camera" },
	{ "location", "personal-information.location" },
	{ "address_book", "personal-information.addressbook" },
	{ "calendars", "personal-information.calendars" },
	{ "photos_library", "personal-information.photos-library" },
	{ "apple_events", "automation.apple-events" },
	{ "debugging", "get-task-allow" },
};

constexpr MacOSRight MACOS_SANDBOX_RIGHTS[] = {
	{ "app_sandbox/network_server", "network.server" },
	{ "app_sandbox/network_client", "network.client" },
	{ "app_sandbox/device_usb", "device.usb" },
	{ "app_sandbox/device_bluetooth", "device.bluetooth" },
};

// Each folder is off, read only or read and write.
constexpr MacOSRight MACOS_SANDBOX_FOLDERS[] = {
	{ "app_sandbox/files_downloads", "files.downloads" },
	{ "app_sandbox/files_pictures", "files.pictures" },
	{ "app_sandbox/files_music", "files.music" },
	{ "app_sandbox/files_movies", "files.movies" },
	{ "app_sandbox/files_user_selected", "files.user-selected" },
};

String macos_granted(const String &in_right) {
	return "<key>com.apple.security." + in_right + "</key>\n<true/>\n";
}

String macos_identity_entries(const String &in_team_id, const String &in_bundle_identifier) {
	return "<key>com.apple.developer.team-identifier</key>\n<string>" + in_team_id +
			"</string>\n<key>com.apple.application-identifier</key>\n<string>" + in_team_id + "." + in_bundle_identifier + "</string>\n";
}

String macos_sandbox_entries(const Dictionary &in_values) {
	String xml = macos_granted("app-sandbox");
	for (const MacOSRight &entry : MACOS_SANDBOX_RIGHTS) {
		if (bool(in_values.get(entry.option, false))) {
			xml += macos_granted(entry.right);
		}
	}
	for (const MacOSRight &folder : MACOS_SANDBOX_FOLDERS) {
		const int access = in_values.get(folder.option, 0);
		if (access == 1) {
			xml += macos_granted(String(folder.right) + ".read-only");
		} else if (access == 2) {
			xml += macos_granted(String(folder.right) + ".read-write");
		}
	}
	return xml;
}

template <size_t N>
Vector<String> macos_option_names(const MacOSRight (&in_rights)[N]) {
	Vector<String> names;
	for (const MacOSRight &entry : in_rights) {
		names.push_back(entry.option);
	}
	return names;
}

String macos_property_list(const String &in_entries) {
	return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		   "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
		   "<plist version=\"1.0\">\n<dict>\n" +
			in_entries + "</dict>\n</plist>\n";
}

} // namespace

Vector<String> macos_app_right_options() {
	return macos_option_names(MACOS_APP_RIGHTS);
}

Vector<String> macos_sandbox_right_options() {
	return macos_option_names(MACOS_SANDBOX_RIGHTS);
}

Vector<String> macos_sandbox_folder_options() {
	return macos_option_names(MACOS_SANDBOX_FOLDERS);
}

Vector<String> macos_entitlement_option_names() {
	Vector<String> names = { "app_sandbox/enabled", "additional" };
	names.append_array(macos_app_right_options());
	names.append_array(macos_sandbox_right_options());
	names.append_array(macos_sandbox_folder_options());
	return names;
}

String macos_entitlements_xml(const MacOSEntitlements &in_entitlements) {
	String xml;
	for (const MacOSRight &entry : MACOS_APP_RIGHTS) {
		if (bool(in_entitlements.values.get(entry.option, false))) {
			xml += macos_granted(entry.right);
		}
	}
	if (!in_entitlements.team_id.is_empty()) {
		xml += macos_identity_entries(in_entitlements.team_id, in_entitlements.bundle_identifier);
	}
	if (bool(in_entitlements.values.get("app_sandbox/enabled", false))) {
		xml += macos_sandbox_entries(in_entitlements.values);
	}
	const String additional = in_entitlements.values.get("additional", String());
	if (!additional.is_empty()) {
		xml += additional + "\n";
	}
	return macos_property_list(xml);
}

String macos_helper_entitlements_xml() {
	return macos_property_list(macos_granted("app-sandbox") + macos_granted("inherit"));
}
