/**************************************************************************/
/*  android_device_info.cpp                                               */

#include "android_device_info.h"

#ifndef ANDROID_ENABLED

namespace {

struct DescriptionKey {
	const char *key;
	const char *label;
};

// Properties that are shown as one line of the device tooltip, in the order they are met.
const DescriptionKey DESCRIPTION_KEYS[] = {
	{ "ro.build.display.id=", "Build: " },
	{ "ro.build.version.release=", "Release: " },
	{ "ro.product.manufacturer=", "Manufacturer: " },
	{ "ro.board.platform=", "Chipset: " },
};

String value_of(const String &in_line) {
	return in_line.get_slicec('=', 1).strip_edges();
}

String opengl_version_text(uint32_t in_packed) {
	return itos(in_packed >> 16) + "." + itos((in_packed >> 8) & 0xFF) + "." + itos(in_packed & 0xFF);
}

struct PropsReader {
	AndroidDeviceProps props;
	String vendor;
	String model;

	void read_line(const String &in_raw);
};

void PropsReader::read_line(const String &in_raw) {
	// getprop prints "[key]: [value]". Turn that into "key=value".
	const String line = in_raw.replace("]: ", "=").remove_chars("[]");
	if (line.begins_with("ro.product.model=")) {
		model = value_of(line);
	} else if (line.begins_with("ro.product.brand=")) {
		vendor = value_of(line).capitalize();
	} else if (line.begins_with("ro.build.version.sdk=")) {
		props.api_level = line.get_slicec('=', 1).to_int();
	} else if (line.begins_with("ro.product.cpu.abi=")) {
		props.architecture = value_of(line);
		props.description += "CPU: " + props.architecture + "\n";
	} else if (line.begins_with("ro.opengles.version=")) {
		const uint32_t packed = line.get_slicec('=', 1).to_int();
		props.description += "OpenGL: " + opengl_version_text(packed) + "\n";
	} else {
		for (const DescriptionKey &entry : DESCRIPTION_KEYS) {
			if (line.begins_with(entry.key)) {
				props.description += String(entry.label) + value_of(line) + "\n";
			}
		}
	}
}

} // namespace

Vector<String> android_parse_adb_devices(const String &in_output) {
	Vector<String> serials;
	const Vector<String> lines = in_output.split("\n");
	// The first line is the "List of devices attached" header.
	for (int i = 1; i < lines.size(); i++) {
		const int state_at = lines[i].find("device");
		if (state_at != -1) {
			serials.push_back(lines[i].substr(0, state_at).strip_edges());
		}
	}
	return serials;
}

AndroidDeviceProps android_parse_device_props(const String &in_serial, const String &in_getprop_output) {
	PropsReader reader;
	reader.props.description = "Device ID: " + in_serial + "\n";
	for (const String &line : in_getprop_output.split("\n")) {
		reader.read_line(line);
	}
	reader.props.name = reader.vendor + " " + reader.model;
	reader.props.has_model = !reader.model.is_empty();
	return reader.props;
}

bool android_same_serials(const Vector<String> &in_first, const Vector<String> &in_second) {
	if (in_first.size() != in_second.size()) {
		return false;
	}
	for (int i = 0; i < in_first.size(); i++) {
		if (in_first[i] != in_second[i]) {
			return false;
		}
	}
	return true;
}

#endif // ANDROID_ENABLED
