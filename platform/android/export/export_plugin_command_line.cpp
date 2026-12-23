/**************************************************************************/
/*  export_plugin_command_line.cpp                                        */

#include "android_command_line.h"
#include "android_launcher_icons.h"
#include "export_plugin.h"

void EditorExportPlatformAndroid::get_command_line_flags(const Ref<EditorExportPreset> &in_preset, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, Vector<uint8_t> &out_command_line_flags) {
	Vector<String> arguments = android_split_extra_args(in_preset->get("command_line/extra_args"));
	arguments.append_array(gen_export_flags(in_flags_arg));

#ifndef XR_DISABLED
	if (int(in_preset->get("xr_features/xr_mode")) == XR_MODE_OPENXR) {
		arguments.push_back("--xr_mode_openxr");
	} else {
		// Regular mode is the default. It also turns the 'xr/openxr/enabled' project setting off.
		// A project that supports XR and non-XR devices enables OpenXR for development and makes one
		// preset for each kind of device. This keeps OpenXR off in the non-XR presets.
		arguments.push_back("--xr_mode_regular");
		arguments.push_back("--xr-mode");
		arguments.push_back("off");
	}
#endif // XR_DISABLED

	if (in_preset->get("screen/immersive_mode")) {
		arguments.push_back("--fullscreen");
	}
	if (in_preset->get("screen/edge_to_edge")) {
		arguments.push_back("--edge_to_edge");
	}

	// The Gradle build makes the window transparent in _fix_themes_xml, and the system bars
	// use this color as a fallback, so it has to be transparent as well.
	const bool transparent = _is_transparency_allowed(in_preset) && in_preset->get("gradle_build/use_gradle_build");
	const Color background = in_preset->get("screen/background_color");
	arguments.push_back("--background_color");
	arguments.push_back(transparent ? String("#00000000") : "#" + background.to_html(false));

	if (in_preset->get(ANDROID_OPTION_DISABLE_ENGINE_SPLASH)) {
		arguments.push_back("--disable_orblit_splash");
	}
	if (in_preset->get("graphics/opengl_debug")) {
		arguments.push_back("--debug_opengl");
	}

	out_command_line_flags = android_encode_command_line(arguments);
}
