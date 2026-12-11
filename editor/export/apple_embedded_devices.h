/**************************************************************************/
/*  apple_embedded_devices.h                                              */

#pragma once

#include "editor/export/editor_export_platform.h"

struct AppleDevice {
	String id;
	String name;
	bool wifi = false;
	bool use_ios_deploy = false;
};

// What a launched game needs to reach back to the editor.
struct AppleRemoteSettings {
	String host;
	int debug_port = 0;
	int file_server_port = 0;
	String file_server_password;
	String debug_protocol;
	List<String> breakpoints;
};

Vector<AppleDevice> apple_devices_from_ios_deploy(const String &in_output);
Vector<AppleDevice> apple_devices_from_devicectl(const String &in_output);
[[nodiscard]] bool apple_same_device_ids(const Vector<AppleDevice> &in_left, const Vector<AppleDevice> &in_right);
Vector<String> apple_run_arguments(BitField<EditorExportPlatform::DebugFlags> in_flags, const AppleRemoteSettings &in_settings);
