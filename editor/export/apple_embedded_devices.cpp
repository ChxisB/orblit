/**************************************************************************/
/*  apple_embedded_devices.cpp                                            */

#include "apple_embedded_devices.h"

#include "core/io/json.h"

namespace {

String apple_link_name(bool in_wifi) {
	return in_wifi ? "network" : "wired";
}

// Only a paired device in developer mode accepts an install.
bool apple_is_ready_for_run(const Dictionary &in_connection, const Dictionary &in_properties) {
	if (!in_properties.has("developerModeStatus") || !in_connection.has("pairingState") || !in_connection.has("transportType")) {
		return false;
	}
	return in_connection["pairingState"] == "paired" && in_properties["developerModeStatus"] == "enabled";
}

String apple_joined_breakpoints(const List<String> &in_breakpoints) {
	Vector<String> escaped;
	for (const String &breakpoint : in_breakpoints) {
		escaped.push_back(breakpoint.replace(" ", "%20"));
	}
	return String(",").join(escaped);
}

} // namespace

Vector<AppleDevice> apple_devices_from_ios_deploy(const String &in_output) {
	Vector<AppleDevice> found;
	Ref<JSON> json;
	json.instantiate();
	// ios-deploy prints one object after another with nothing between them.
	if (json->parse("{ \"devices\":[" + in_output.replace("}{", "},{") + "]}") != OK) {
		return found;
	}
	const Dictionary data = json->get_data();
	const Array events = data["devices"];
	for (int i = 0; i < events.size(); i++) {
		const Dictionary event = events[i];
		if (!(event["Event"] == "DeviceDetected")) {
			continue;
		}
		const Dictionary info = event["Device"];
		AppleDevice device;
		device.id = info["DeviceIdentifier"];
		device.wifi = event["Interface"] == "WIFI";
		device.name = info["DeviceName"].operator String() + " (ios_deploy, " + apple_link_name(device.wifi) + ")";
		device.use_ios_deploy = true;
		found.push_back(device);
	}
	return found;
}

Vector<AppleDevice> apple_devices_from_devicectl(const String &in_output) {
	Vector<AppleDevice> found;
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(in_output) != OK) {
		return found;
	}
	const Dictionary data = json->get_data();
	const Dictionary result = data["result"];
	const Array listed = result["devices"];
	for (int i = 0; i < listed.size(); i++) {
		const Dictionary info = listed[i];
		const Dictionary connection = info["connectionProperties"];
		const Dictionary properties = info["deviceProperties"];
		if (!apple_is_ready_for_run(connection, properties)) {
			continue;
		}
		AppleDevice device;
		device.id = info["identifier"];
		device.wifi = connection["transportType"] == "localNetwork";
		device.name = properties["name"].operator String() + " (devicectl, " + apple_link_name(device.wifi) + ")";
		found.push_back(device);
	}
	return found;
}

bool apple_same_device_ids(const Vector<AppleDevice> &in_left, const Vector<AppleDevice> &in_right) {
	if (in_left.size() != in_right.size()) {
		return false;
	}
	for (int i = 0; i < in_left.size(); i++) {
		if (in_left[i].id != in_right[i].id) {
			return false;
		}
	}
	return true;
}

Vector<String> apple_run_arguments(BitField<EditorExportPlatform::DebugFlags> in_flags, const AppleRemoteSettings &in_settings) {
	const String host = in_flags.has_flag(EditorExportPlatform::DEBUG_FLAG_REMOTE_DEBUG_LOCALHOST) ? String("localhost") : in_settings.host;
	Vector<String> arguments;
	if (in_flags.has_flag(EditorExportPlatform::DEBUG_FLAG_DUMB_CLIENT)) {
		arguments.push_back("--remote-fs");
		arguments.push_back(host + ":" + itos(in_settings.file_server_port));
		if (!in_settings.file_server_password.is_empty()) {
			arguments.push_back("--remote-fs-password");
			arguments.push_back(in_settings.file_server_password);
		}
	}
	if (in_flags.has_flag(EditorExportPlatform::DEBUG_FLAG_REMOTE_DEBUG)) {
		arguments.push_back("--remote-debug");
		arguments.push_back(in_settings.debug_protocol + host + ":" + String::num_int64(in_settings.debug_port));
		if (!in_settings.breakpoints.is_empty()) {
			arguments.push_back("--breakpoints");
			arguments.push_back(apple_joined_breakpoints(in_settings.breakpoints));
		}
	}
	if (in_flags.has_flag(EditorExportPlatform::DEBUG_FLAG_VIEW_COLLISIONS)) {
		arguments.push_back("--debug-collisions");
	}
	if (in_flags.has_flag(EditorExportPlatform::DEBUG_FLAG_VIEW_NAVIGATION)) {
		arguments.push_back("--debug-navigation");
	}
	return arguments;
}
