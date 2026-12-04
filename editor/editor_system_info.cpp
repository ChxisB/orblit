/**************************************************************************/
/*  editor_system_info.cpp                                                */

#include "editor/editor_system_info.h"

#include "core/variant/variant.h"

namespace {
struct NamePair {
	const char *raw;
	const char *shown;
};

constexpr NamePair RENDERING_METHODS[] = {
	{ "forward_plus", "Forward+" },
	{ "mobile", "Mobile" },
	{ "gl_compatibility", "Compatibility" },
};

constexpr NamePair RENDERING_DRIVERS[] = {
	{ "vulkan", "Vulkan" },
	{ "d3d12", "Direct3D 12" },
	{ "opengl3_angle", "OpenGL ES 3/ANGLE" },
	{ "opengl3_es", "OpenGL ES 3" },
	{ "metal", "Metal" },
};

template <size_t N>
String shown_name(const NamePair (&in_table)[N], const String &in_raw) {
	for (const NamePair &pair : in_table) {
		if (in_raw == pair.raw) {
			return pair.shown;
		}
	}
	return in_raw;
}

String driver_name(const String &in_raw, bool in_gles_over_gl) {
	// The plain OpenGL 3 driver is real desktop OpenGL only when GLES runs over GL.
	if (in_raw == "opengl3") {
		return in_gles_over_gl ? "OpenGL 3" : "OpenGL ES 3";
	}
	return shown_name(RENDERING_DRIVERS, in_raw);
}
} // namespace

namespace EditorSystemInfo {

String engine_label(const String &in_version, const String &in_build, const String &in_hash) {
	const String label = "Orblit v" + in_version;
	if (in_build == "official") {
		return label;
	}
	return label + " " + (in_hash.is_empty() ? String("unknown") : vformat("(%s)", in_hash.left(9)));
}

String platform_label(const String &in_distribution, const String &in_version, const String &in_session_type) {
	String label = in_distribution;
	if (!in_version.is_empty()) {
		label += " " + in_version;
	}
	if (!in_session_type.is_empty()) {
		label += " on " + in_session_type;
	}
	return label;
}

String display_label(const String &in_driver, bool in_single_window, const Vector<ScreenFacts> &in_screens) {
	const int screen_total = in_screens.size();

	Vector<String> modes;
	for (const ScreenFacts &screen : in_screens) {
		modes.push_back(vformat("%dx%d @ %.2f Hz", screen.size.x, screen.size.y, screen.refresh_rate));
	}

	const String windowing = in_single_window ? "Single-window" : "Multi-window";
	const String monitors = itos(screen_total) + (screen_total == 1 ? " monitor" : " monitors");
	const String prefix = in_driver.is_empty() ? String() : in_driver + ", ";
	return prefix + windowing + ", " + monitors + " (" + String(", ").join(modes) + ")";
}

String rendering_label(const String &in_driver, const String &in_method, bool in_gles_over_gl) {
	return vformat("%s (%s)", driver_name(in_driver.to_lower(), in_gles_over_gl), shown_name(RENDERING_METHODS, in_method.to_lower()));
}

String graphics_label(const String &in_device_type, const String &in_adapter, const Vector<String> &in_driver_info) {
	String label = in_device_type.is_empty() ? in_adapter : in_device_type + " " + in_adapter;
	if (in_driver_info.size() != 2) {
		return label;
	}
	const String &driver = in_driver_info[0];
	const String &version = in_driver_info[1]; // Linux and BSD can leave the version empty.
	if (!version.is_empty()) {
		label += vformat(" (%s; %s)", driver, version);
	} else if (!driver.is_empty()) {
		label += vformat(" (%s)", driver);
	}
	return label;
}

String processor_label(const String &in_name, int in_threads) {
	return vformat("%s (%d threads)", in_name, in_threads);
}

String memory_label(int64_t in_bytes) {
	return in_bytes > 0 ? vformat("%s memory", String::humanize_size(in_bytes)) : String();
}

String audio_label(const String &in_driver, int in_mix_rate, const String &in_speakers) {
	return vformat("%s (%d Hz, %s)", in_driver, in_mix_rate, in_speakers);
}

String join_parts(const Vector<String> &in_parts) {
	return String(" - ").join(in_parts);
}

} // namespace EditorSystemInfo
