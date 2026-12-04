/**************************************************************************/
/*  android_device_info.h                                                 */

#pragma once

#ifndef ANDROID_ENABLED

#include "core/containers/vector.h"
#include "core/string/ustring.h"

struct AndroidDeviceProps {
	String name;
	String description;
	String architecture;
	int api_level = 0;
	// Devices that report no model are left out of the run menu.
	bool has_model = false;
};

// Returns the serial of every device in the output of "adb devices".
Vector<String> android_parse_adb_devices(const String &in_output);

// Reads the output of "adb shell getprop" for one device.
AndroidDeviceProps android_parse_device_props(const String &in_serial, const String &in_getprop_output);

bool android_same_serials(const Vector<String> &in_first, const Vector<String> &in_second);

#endif // ANDROID_ENABLED
