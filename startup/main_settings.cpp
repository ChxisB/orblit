/**************************************************************************/
/*  main_settings.cpp                                                     */

#include "startup/main_settings.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/os/os.h"
#include "core/variant/dictionary.h"

#include <iterator>

namespace {

// How a setting is declared. The restart flag asks for a restart when the value changes.
// A basic setting shows even when the editor hides advanced settings.
enum class Flavor {
	PLAIN,
	RESTART,
	BASIC,
	RESTART_BASIC,
};

void declare(const String &in_name, const Variant &in_default, Flavor in_flavor) {
	const bool restart = in_flavor == Flavor::RESTART || in_flavor == Flavor::RESTART_BASIC;
	const bool basic = in_flavor == Flavor::BASIC || in_flavor == Flavor::RESTART_BASIC;
	_GLOBAL_DEF(in_name, in_default, restart, false, basic);
}

void declare(const PropertyInfo &in_info, const Variant &in_default, Flavor in_flavor) {
	const bool restart = in_flavor == Flavor::RESTART || in_flavor == Flavor::RESTART_BASIC;
	const bool basic = in_flavor == Flavor::BASIC || in_flavor == Flavor::RESTART_BASIC;
	_GLOBAL_DEF(in_info, in_default, restart, false, basic);
}

// A string setting whose value is one of a comma separated list.
void declare_choice(const String &in_name, const char *in_choices, const Variant &in_default, Flavor in_flavor) {
	declare(PropertyInfo(Variant::STRING, in_name, PROPERTY_HINT_ENUM, in_choices), in_default, in_flavor);
}

// An integer setting whose hint lists its values or flags.
[[maybe_unused]] void declare_int(const String &in_name, PropertyHint in_hint, const char *in_hint_string, const Variant &in_default) {
	declare(PropertyInfo(Variant::INT, in_name, in_hint, in_hint_string), in_default, Flavor::BASIC);
}

struct PlatformChoice {
	const char *platform;
	const char *choices;
	const char *fallback;
};

// The settings carry a feature tag per platform. A build for one platform shows only its own.
void declare_per_platform(const String &in_name, const PlatformChoice *in_platforms, int in_count) {
	for (int i = 0; i < in_count; i++) {
		declare_choice(in_name + "." + in_platforms[i].platform, in_platforms[i].choices, in_platforms[i].fallback, Flavor::RESTART);
	}
}

const PlatformChoice RENDERING_DEVICE_DRIVERS[] = {
	{ "windows", "vulkan,d3d12", "vulkan" },
	{ "linuxbsd", "vulkan", "vulkan" },
	{ "android", "vulkan", "vulkan" },
	{ "ios", "metal,vulkan", "metal" },
	{ "visionos", "metal", "metal" },
	{ "macos", "metal,vulkan", "metal" },
	{ "web", "webgpu", "webgpu" },
};

const PlatformChoice GL_COMPATIBILITY_DRIVERS[] = {
	{ "windows", "opengl3,opengl3_angle", "opengl3" },
	{ "linuxbsd", "opengl3,opengl3_es", "opengl3" },
	{ "web", "opengl3", "opengl3" },
	{ "android", "opengl3", "opengl3" },
	{ "ios", "opengl3", "opengl3" },
	{ "macos", "opengl3,opengl3_angle", "opengl3" },
};

const PlatformChoice DISPLAY_DRIVERS[] = {
	{ "windows", "default,windows,headless", "default" },
	{ "linuxbsd", "default,x11,wayland,headless", "default" },
	{ "android", "default,android,headless", "default" },
	{ "ios", "default,iOS,headless", "default" },
	{ "visionos", "default,visionOS,headless", "default" },
	{ "macos", "default,macos,headless", "default" },
};

// Old GPUs whose native OpenGL driver is too weak. Each entry matches a vendor and the start of a device name.
struct AngleDevice {
	const char *vendor;
	const char *name;
};

const AngleDevice FORCE_ANGLE_DEVICES[] = {
	{ "ATI", "Radeon 9" },
	{ "ATI", "Radeon X" },
	{ "ATI", "Radeon HD 2" },
	{ "ATI", "Radeon HD 3" },
	{ "ATI", "Radeon HD 4" },
	{ "ATI", "Radeon HD 5" },
	{ "ATI", "Radeon HD 6" },
	{ "ATI", "Radeon HD 7" },
	{ "ATI", "Radeon HD 8" },
	{ "ATI", "Radeon(TM) R2 Graphics" },
	{ "ATI", "Radeon(TM) R3 Graphics" },
	{ "ATI", "Radeon(TM) R4 Graphics" },
	{ "ATI", "Radeon(TM) R5 Graphics" },
	{ "ATI", "Radeon(TM) R6 Graphics" },
	{ "ATI", "Radeon(TM) R7 Graphics" },
	{ "AMD", "Radeon(TM) R7 Graphics" },
	{ "AMD", "Radeon(TM) R8 Graphics" },
	{ "ATI", "Radeon R5 Graphics" },
	{ "ATI", "Radeon R6 Graphics" },
	{ "ATI", "Radeon R7 Graphics" },
	{ "AMD", "Radeon R7 Graphics" },
	{ "AMD", "Radeon R8 Graphics" },
	{ "ATI", "Radeon R5 2" },
	{ "ATI", "Radeon R7 2" },
	{ "ATI", "Radeon R9 2" },
	{ "ATI", "Radeon R5 M2" },
	{ "ATI", "Radeon R7 M2" },
	{ "ATI", "Radeon R9 M2" },
	{ "ATI", "Radeon (TM) R9 Fury" },
	{ "ATI", "Radeon (TM) R5 3" },
	{ "AMD", "Radeon (TM) R5 3" },
	{ "ATI", "Radeon (TM) R7 3" },
	{ "AMD", "Radeon (TM) R7 3" },
	{ "ATI", "Radeon (TM) R9 3" },
	{ "AMD", "Radeon (TM) R9 3" },
	{ "ATI", "Radeon (TM) R5 M3" },
	{ "AMD", "Radeon (TM) R5 M3" },
	{ "ATI", "Radeon (TM) R7 M3" },
	{ "AMD", "Radeon (TM) R7 M3" },
	{ "ATI", "Radeon (TM) R9 M3" },
	{ "AMD", "Radeon (TM) R9 M3" },
	{ "Intel", "Intel(R) HD Graphics" },
	{ "Intel", "Intel HD Graphics" },
	{ "Intel", "Intel(R) Vallyview Graphics" },
	{ "Intel", "Intel(R) Iris(TM) Graphics 5100" },
	{ "Intel", "Intel(R) Iris(TM) Pro Graphics 5200" },
	{ "Intel", "Intel(R) Iris(TM) Graphics 6100" },
	{ "Intel", "Intel(R) Iris(TM) Pro Graphics 6200" },
	{ "Intel", "Intel(R) Iris(TM) Pro Graphics P6300" },
	{ "Intel", "Intel(R) Iris Graphics 540" },
	{ "Intel", "Intel(R) Iris Plus Graphics 640" },
	{ "Intel", "Intel(R) Iris Plus Graphics 650" },
	{ "Intel", "Intel(R) Iris Pro Graphics 580" },
	{ "Intel", "Intel(R) Iris Pro Graphics P580" },
};

Array force_angle_device_list() {
	Array devices;
	for (const AngleDevice &entry : FORCE_ANGLE_DEVICES) {
		Dictionary device;
		device["vendor"] = entry.vendor;
		device["name"] = entry.name;
		devices.push_back(device);
	}
	return devices;
}

} // namespace

void define_renderer_driver_settings() {
	// Every supported driver is listed, whatever the host. A Linux user can still choose D3D12 for a Windows export.
	declare("rendering/rendering_device/driver", "vulkan", Flavor::RESTART);
	declare_per_platform("rendering/rendering_device/driver", RENDERING_DEVICE_DRIVERS, std::size(RENDERING_DEVICE_DRIVERS));
	declare("rendering/rendering_device/fallback_to_vulkan", true, Flavor::RESTART);
	declare("rendering/rendering_device/fallback_to_d3d12", true, Flavor::RESTART);
	declare("rendering/rendering_device/fallback_to_opengl3", true, Flavor::RESTART);

	declare("rendering/gl_compatibility/driver", "opengl3", Flavor::RESTART);
	declare_per_platform("rendering/gl_compatibility/driver", GL_COMPATIBILITY_DRIVERS, std::size(GL_COMPATIBILITY_DRIVERS));
	declare("rendering/gl_compatibility/nvidia_disable_threaded_optimization", true, Flavor::RESTART);
	declare("rendering/gl_compatibility/fallback_to_angle", true, Flavor::RESTART);
	declare("rendering/gl_compatibility/fallback_to_native", true, Flavor::RESTART);
	declare("rendering/gl_compatibility/fallback_to_gles", true, Flavor::RESTART);

	const PropertyInfo device_list_info(Variant::ARRAY, "rendering/gl_compatibility/force_angle_on_devices", PROPERTY_HINT_ARRAY_TYPE, vformat("%s/%s:%s", Variant::DICTIONARY, PROPERTY_HINT_NONE, String()));
	DEFINE_PROJECT_SETTING_RESTART_NO_VALUE(device_list_info, force_angle_device_list());
}

void define_display_driver_settings() {
	DEFINE_PROJECT_SETTING_NO_VALUE("display/display_system/driver", "default");
	for (const PlatformChoice &entry : DISPLAY_DRIVERS) {
		const String name = String("display/display_system/driver.") + entry.platform;
		DEFINE_PROJECT_SETTING_NO_VALUE(PropertyInfo(Variant::STRING, name, PROPERTY_HINT_ENUM, entry.choices), entry.fallback);
	}
}

void define_xr_settings() {
#ifndef SPATIAL_DISABLED
	const char *aruco_dictionaries = "4x4 50 IDs,4x4 100 IDs,4x4 250 IDs,4x4 1000 IDs,5x5 50 IDs,5x5 100 IDs,5x5 250 IDs,5x5 1000 IDs,6x6 50 IDs,6x6 100 IDs,6x6 250 IDs,6x6 1000 IDs,7x7 50 IDs,7x7 100 IDs,7x7 250 IDs,7x7 1000 IDs";

	declare("xr/openxr/enabled", false, Flavor::RESTART_BASIC);
	declare(PropertyInfo(Variant::STRING, "xr/openxr/target_api_version"), "", Flavor::PLAIN);
	declare(PropertyInfo(Variant::STRING, "xr/openxr/default_action_map", PROPERTY_HINT_FILE, "*.ores"), "res://openxr_action_map.ores", Flavor::BASIC);
	declare_int("xr/openxr/form_factor", PROPERTY_HINT_ENUM, "Head Mounted,Handheld", "0");
	declare_int("xr/openxr/view_configuration", PROPERTY_HINT_ENUM, "Mono,Stereo,Stereo with Foveated Inset", "1");
	declare_int("xr/openxr/reference_space", PROPERTY_HINT_ENUM, "Local,Stage,Local Floor", "1");
	declare_int("xr/openxr/environment_blend_mode", PROPERTY_HINT_ENUM, "Opaque,Additive,Alpha", "0");
	declare_int("xr/openxr/foveation_level", PROPERTY_HINT_ENUM, "Off,Low,Medium,High", "0");
	declare("xr/openxr/foveation_dynamic", false, Flavor::BASIC);
	declare("xr/openxr/foveation_eye_tracked", true, Flavor::BASIC);
	declare("xr/openxr/foveation_with_subsampled_images", true, Flavor::BASIC);
	declare("xr/openxr/create_default_foveated_inset_viewport", true, Flavor::BASIC);
	declare("xr/openxr/submit_depth_buffer", false, Flavor::BASIC);
	declare("xr/openxr/startup_alert", true, Flavor::BASIC);

	declare_int("xr/openxr/extensions/debug_utils", PROPERTY_HINT_ENUM, "Disabled,Error,Warning,Info,Verbose", "0");
	declare_int("xr/openxr/extensions/debug_message_types", PROPERTY_HINT_FLAGS, "General,Validation,Performance,Conformance", "15");
	declare("xr/openxr/extensions/frame_synthesis", false, Flavor::BASIC);
	declare("xr/openxr/extensions/frame_synthesis/flip_y", false, Flavor::BASIC);
	declare("xr/openxr/extensions/hand_tracking", false, Flavor::BASIC);
	declare("xr/openxr/extensions/hand_tracking_unobstructed_data_source", false, Flavor::BASIC);
	declare("xr/openxr/extensions/hand_tracking_controller_data_source", false, Flavor::BASIC);
	declare("xr/openxr/extensions/hand_interaction_profile", false, Flavor::RESTART_BASIC);
	declare("xr/openxr/extensions/spatial_container/enabled", false, Flavor::BASIC);
	declare_int("xr/openxr/extensions/spatial_container/bounds_mode", PROPERTY_HINT_ENUM, "Bounded,Immersive", "0");
	declare(PropertyInfo(Variant::VECTOR3, "xr/openxr/extensions/spatial_container/bounds", PROPERTY_HINT_NONE, ""), Vector3(0.5f, 0.5f, 0.5f), Flavor::BASIC);
	declare("xr/openxr/extensions/spatial_entity/enabled", false, Flavor::BASIC);
	declare("xr/openxr/extensions/spatial_entity/enable_spatial_anchors", false, Flavor::BASIC);
	declare("xr/openxr/extensions/spatial_entity/enable_persistent_anchors", false, Flavor::BASIC);
	declare("xr/openxr/extensions/spatial_entity/enable_builtin_anchor_detection", false, Flavor::BASIC);
	declare("xr/openxr/extensions/spatial_entity/enable_plane_tracking", false, Flavor::BASIC);
	declare("xr/openxr/extensions/spatial_entity/enable_builtin_plane_detection", false, Flavor::BASIC);
	declare("xr/openxr/extensions/spatial_entity/marker_tracking/enable", false, Flavor::BASIC);
	declare_int("xr/openxr/extensions/spatial_entity/marker_tracking/enable_builtin_for_types", PROPERTY_HINT_FLAGS, "QR codes,Micro QR codes,ArUco markers,April tags", 0);
	declare_int("xr/openxr/extensions/spatial_entity/marker_tracking/aruco_dict", PROPERTY_HINT_ENUM, aruco_dictionaries, "15");
	declare_int("xr/openxr/extensions/spatial_entity/marker_tracking/april_tag_dict", PROPERTY_HINT_ENUM, "4x4H5,5x5H9,6x6H10,6x6H11", "3");
	declare("xr/openxr/extensions/eye_gaze_interaction", false, Flavor::RESTART_BASIC);
	declare("xr/openxr/extensions/render_model", false, Flavor::BASIC);
	declare("xr/openxr/extensions/user_presence", false, Flavor::BASIC);

	declare("xr/openxr/binding_modifiers/analog_threshold", false, Flavor::BASIC);
	declare("xr/openxr/binding_modifiers/dpad_binding", false, Flavor::RESTART_BASIC);

	declare("xr/visionos/enable_hand_tracking", false, Flavor::BASIC);
	declare("xr/visionos/enable_controller_tracking", false, Flavor::BASIC);
	declare("xr/visionos/dynamic_render_quality/enable", false, Flavor::BASIC);
	// 0.38 is the quality Apple's compositor services pick by default. A higher value than the one
	// used at run time makes the app reserve more memory than it needs.
	declare(PropertyInfo(Variant::FLOAT, "xr/visionos/dynamic_render_quality/maximum_quality", PROPERTY_HINT_RANGE, "0,1,0.01"), 0.38, Flavor::BASIC);
	declare_int("xr/visionos/upper_limb_visibility", PROPERTY_HINT_ENUM, "Automatic,Visible,Hidden", 0);
	declare_int("xr/visionos/persistent_system_overlays", PROPERTY_HINT_ENUM, "Automatic,Visible,Hidden", 0);
#endif // SPATIAL_DISABLED
}

void define_frame_settings(int in_max_fps_override) {
	Engine *engine = Engine::get_singleton();
	engine->set_physics_ticks_per_second(DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "physics/common/physics_ticks_per_second", PROPERTY_HINT_RANGE, "1,1000,1"), 60));
	engine->set_max_physics_steps_per_frame(DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "physics/common/max_physics_steps_per_frame", PROPERTY_HINT_RANGE, "1,100,1"), 8));
	engine->set_physics_jitter_fix(DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/common/physics_jitter_fix", PROPERTY_HINT_RANGE, "0,2,0.001,or_greater"), 0.5));
	engine->set_max_fps(DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "application/run/max_fps", PROPERTY_HINT_RANGE, "0,1000,1"), 0));
	if (in_max_fps_override >= 0) {
		engine->set_max_fps(in_max_fps_override);
	}
}

void define_power_settings() {
	OS *os = OS::get_singleton();
	os->set_low_processor_usage_mode(DEFINE_PROJECT_SETTING("application/run/low_processor_mode", false));
	// The default sleep is roughly 144 frames per second.
	os->set_low_processor_usage_mode_sleep_usec(DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "application/run/low_processor_mode_sleep_usec", PROPERTY_HINT_RANGE, "0,33200,1,or_greater"), 6900));
}

void define_debugger_limit_settings() {
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "network/limits/debugger/max_chars_per_second", PROPERTY_HINT_RANGE, "256,4096,1,or_greater"), 32768);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "network/limits/debugger/max_queued_messages", PROPERTY_HINT_RANGE, "128,8192,1,or_greater"), 2048);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "network/limits/debugger/max_errors_per_second", PROPERTY_HINT_RANGE, "1,200,1,or_greater"), 400);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "network/limits/debugger/max_warnings_per_second", PROPERTY_HINT_RANGE, "1,200,1,or_greater"), 400);
}

void define_ios_window_settings() {
	DEFINE_PROJECT_SETTING("display/window/ios/allow_high_refresh_rate", true);
	DEFINE_PROJECT_SETTING("display/window/ios/hide_home_indicator", true);
	DEFINE_PROJECT_SETTING("display/window/ios/hide_status_bar", true);
	DEFINE_PROJECT_SETTING("display/window/ios/suppress_ui_gesture", true);
}
