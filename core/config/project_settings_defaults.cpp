/**************************************************************************/
/*  project_settings_defaults.cpp                                         */

#include "core/config/project_settings.h"

#ifdef TOOLS_ENABLED
#include "core/config/engine.h"
#endif // TOOLS_ENABLED
#include "core/input/input_map.h"
#include "core/io/compression.h"
#include "core/os/os.h"

Variant _GLOBAL_DEF(const String &in_var_arg, const Variant &in_default, bool in_restart_if_changed, bool in_ignore_value_in_docs, bool in_basic, bool in_internal) {
	ProjectSettings *settings = ProjectSettings::get_singleton();
	if (!settings->has_setting(in_var_arg)) {
		settings->set(in_var_arg, in_default);
	}
	Variant value = GET_PROJECT_SETTING(in_var_arg);

	settings->set_initial_value(in_var_arg, in_default);
	settings->set_builtin_order(in_var_arg);
	settings->set_as_basic(in_var_arg, in_basic);
	settings->set_restart_if_changed(in_var_arg, in_restart_if_changed);
	settings->set_ignore_value_in_docs(in_var_arg, in_ignore_value_in_docs);
	settings->set_as_internal(in_var_arg, in_internal);
	return value;
}

Variant _GLOBAL_DEF(const PropertyInfo &in_info, const Variant &in_default, bool in_restart_if_changed, bool in_ignore_value_in_docs, bool in_basic, bool in_internal) {
	Variant value = _GLOBAL_DEF(in_info.name, in_default, in_restart_if_changed, in_ignore_value_in_docs, in_basic, in_internal);
	ProjectSettings::get_singleton()->set_custom_property_info(in_info);
	return value;
}

// Every built-in action is a setting, so that a project can rebind it.
void ProjectSettings::_add_builtin_input_map() {
	InputMap *map = InputMap::get_singleton();
	if (!map) {
		return;
	}
	for (const KeyValue<String, List<Ref<InputEvent>>> &builtin : map->get_builtins()) {
		Array events;
		for (const Ref<InputEvent> &event : builtin.value) {
			events.push_back(event);
		}
		Dictionary action;
		action["deadzone"] = Variant(InputMap::DEFAULT_TOGGLE_DEADZONE);
		action["events"] = events;

		const String name = "input/" + builtin.key;
		DEFINE_PROJECT_SETTING(name, action);
		input_presets.push_back(name);
	}
}

#ifdef TOOLS_ENABLED
// A running game takes extra features from the environment. They are read before any
// setting is defined, so that overrides for them apply from the start.
static void _read_editor_features(HashSet<String> &out_features) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const String listed = OS::get_singleton()->get_environment("ORBLIT_EDITOR_CUSTOM_FEATURES");
	if (listed.is_empty()) {
		return;
	}
	for (const String &feature : listed.split(",")) {
		out_features.insert(feature);
	}
}
#endif // TOOLS_ENABLED

// The hint of a setting that the display or the renderer defines later.
static void _preset_enum_hint(HashMap<StringName, PropertyInfo> &out_hints, const String &in_name, const String &in_choices) {
	out_hints[in_name] = PropertyInfo(Variant::INT, in_name, PROPERTY_HINT_ENUM, in_choices);
}

static void _define_application_settings() {
	DEFINE_PROJECT_SETTING_BASIC("application/config/name", "");
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::DICTIONARY, "application/config/name_localized", PROPERTY_HINT_LOCALIZABLE_STRING), Dictionary());
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "application/config/description", PROPERTY_HINT_MULTILINE_TEXT), "");
	DEFINE_PROJECT_SETTING_BASIC("application/config/version", "");
	DEFINE_PROJECT_SETTING_INTERNAL(PropertyInfo(Variant::STRING, "application/config/tags"), PackedStringArray());
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "application/run/main_scene", PROPERTY_HINT_FILE, "*.oscn,*.oscnb,*.oresb"), "");
	DEFINE_PROJECT_SETTING("application/run/disable_stdout", false);
	DEFINE_PROJECT_SETTING("application/run/disable_stderr", false);
	DEFINE_PROJECT_SETTING("application/run/print_header", true);
	DEFINE_PROJECT_SETTING("application/run/enable_alt_space_menu", false);
	DEFINE_PROJECT_SETTING("application/run/use_game_mode", true);
	DEFINE_PROJECT_SETTING_RESTART("application/config/use_hidden_project_data_directory", true);
	DEFINE_PROJECT_SETTING("application/config/use_custom_user_dir", false);
	DEFINE_PROJECT_SETTING("application/config/custom_user_dir_name", "");
	DEFINE_PROJECT_SETTING("application/config/project_settings_override", "");
	DEFINE_PROJECT_SETTING("application/config/disable_project_settings_override", false);

	DEFINE_PROJECT_SETTING("application/run/main_loop_type", "Stage");
	DEFINE_PROJECT_SETTING("application/config/auto_accept_quit", true);
	DEFINE_PROJECT_SETTING("application/config/quit_on_go_back", true);
}

static void _define_accessibility_settings() {
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "accessibility/general/accessibility_support", PROPERTY_HINT_ENUM, "Auto (When Screen Reader is Running),Always Active,Disabled"), 0);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "accessibility/general/updates_per_second", PROPERTY_HINT_RANGE, "1,100,1"), 60);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::STRING, "accessibility/general/accessibility_driver", PROPERTY_HINT_ENUM, "accesskit,dummy"), "accesskit");
}

static void _define_window_settings() {
	// 1152x648 is 16:9, divides by 8 for video capture, and fits a window on a
	// 1366x768 screen.
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "display/window/size/viewport_width", PROPERTY_HINT_RANGE, "1,7680,1,or_greater"), 1152); // 8K resolution
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "display/window/size/viewport_height", PROPERTY_HINT_RANGE, "1,4320,1,or_greater"), 648); // 8K resolution

	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "display/window/size/mode", PROPERTY_HINT_ENUM, "Windowed,Minimized,Maximized,Fullscreen,Exclusive Fullscreen"), 0);

	// Keep the enum values in sync with the `Window::WINDOW_INITIAL_POSITION_` enum.
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "display/window/size/initial_position_type", PROPERTY_HINT_ENUM, "Absolute:0,Center of Primary Screen:1,Center of Other Screen:3,Center of Screen With Mouse Pointer:4,Center of Screen With Keyboard Focus:5"), 1);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::VECTOR2I, "display/window/size/initial_position"), Vector2i());
	// Keep the enum values in sync with the `DisplaySystem::SCREEN_` enum.
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "display/window/size/initial_screen", PROPERTY_HINT_RANGE, "0,64,1,or_greater"), 0);

	DEFINE_PROJECT_SETTING_BASIC("display/window/size/resizable", true);
	DEFINE_PROJECT_SETTING_BASIC("display/window/size/borderless", false);
	DEFINE_PROJECT_SETTING("display/window/size/always_on_top", false);
	DEFINE_PROJECT_SETTING("display/window/size/transparent", false);
	DEFINE_PROJECT_SETTING("display/window/size/extend_to_title", false);
	DEFINE_PROJECT_SETTING("display/window/size/no_focus", false);
	DEFINE_PROJECT_SETTING("display/window/size/sharp_corners", false);
	DEFINE_PROJECT_SETTING("display/window/size/minimize_disabled", false);
	DEFINE_PROJECT_SETTING("display/window/size/maximize_disabled", false);
	DEFINE_PROJECT_SETTING("display/window/size/enable_toggle_fullscreen_shortcut", true);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "display/window/size/window_width_override", PROPERTY_HINT_RANGE, "0,7680,1,or_greater"), 0); // 8K resolution
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "display/window/size/window_height_override", PROPERTY_HINT_RANGE, "0,4320,1,or_greater"), 0); // 8K resolution

	DEFINE_PROJECT_SETTING_BASIC("display/window/hdr/request_hdr_output", false);

	DEFINE_PROJECT_SETTING("display/window/energy_saving/keep_screen_on", true);
}

static void _define_animation_settings() {
	DEFINE_PROJECT_SETTING("animation/warnings/check_invalid_skeleton_modifier_node_paths", true);
	DEFINE_PROJECT_SETTING("animation/warnings/check_invalid_track_paths", true);
	DEFINE_PROJECT_SETTING("animation/warnings/check_angle_interpolation_type_conflicting", true);
}

static void _define_audio_settings() {
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "audio/buses/default_bus_layout", PROPERTY_HINT_FILE, "*.ores"), "res://default_bus_layout.ores");
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING_NAME, "audio/buses/gui_theme_bus", PROPERTY_HINT_AUDIO_BUS, ""), StringName("Master"));
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "audio/general/default_playback_type", PROPERTY_HINT_ENUM, "Stream,Sample"), 0);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "audio/general/default_playback_type.web", PROPERTY_HINT_ENUM, "Stream,Sample"), 1);
	DEFINE_PROJECT_SETTING_RESTART("audio/general/text_to_speech", false);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::FLOAT, "audio/general/planar_panning_strength", PROPERTY_HINT_RANGE, "0,2,0.01"), 0.5f);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::FLOAT, "audio/general/spatial_panning_strength", PROPERTY_HINT_RANGE, "0,2,0.01"), 0.5f);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "audio/general/ios/session_category", PROPERTY_HINT_ENUM, "Ambient,Multi Route,Play and Record,Playback,Record,Solo Ambient"), 0);
	DEFINE_PROJECT_SETTING("audio/general/ios/mix_with_others", false);
}

static void _define_display_driver_settings(HashMap<StringName, PropertyInfo> &out_hints) {
	// Keep the choices in sync with `DisplaySystemEnums::ScreenOrientation`.
	_preset_enum_hint(out_hints, "display/window/handheld/orientation", "Landscape,Portrait,Reverse Landscape,Reverse Portrait,Sensor Landscape,Sensor Portrait,Sensor");
	DEFINE_PROJECT_SETTING("display/window/subwindows/embed_subwindows", true);
	// Keep the choices in sync with `DisplaySystemEnums::VSyncMode`.
	_preset_enum_hint(out_hints, "display/window/vsync/vsync_mode", "Disabled,Enabled,Adaptive,Mailbox");

	DEFINE_PROJECT_SETTING("display/window/frame_pacing/android/enable_frame_pacing", true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "display/window/frame_pacing/android/swappy_mode", PROPERTY_HINT_ENUM, "pipeline_forced_on,auto_fps_pipeline_forced_on,auto_fps_auto_pipeline"), 2);

	_preset_enum_hint(out_hints, "rendering/driver/threads/thread_model", "Safe:1,Separate");

#ifndef PHYSICS_PLANAR_DISABLED
	DEFINE_PROJECT_SETTING("physics/planar/run_on_separate_thread", false);
#endif // PHYSICS_PLANAR_DISABLED
#ifndef PHYSICS_SPATIAL_DISABLED
	DEFINE_PROJECT_SETTING("physics/spatial/run_on_separate_thread", false);
#endif // PHYSICS_SPATIAL_DISABLED
}

static void _define_stretch_settings() {
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "display/window/stretch/mode", PROPERTY_HINT_ENUM, "disabled,canvas_items,viewport"), "disabled");
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "display/window/stretch/aspect", PROPERTY_HINT_ENUM, "ignore,keep,keep_width,keep_height,expand"), "keep");
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::FLOAT, "display/window/stretch/scale", PROPERTY_HINT_RANGE, "0.5,8.0,0.01"), 1.0);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::STRING, "display/window/stretch/scale_mode", PROPERTY_HINT_ENUM, "fractional,integer"), "fractional");
}

static void _define_profiler_and_compression_settings() {
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "debug/settings/profiler/max_functions", PROPERTY_HINT_RANGE, "128,65535,1"), 16384);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "debug/settings/profiler/max_timestamp_query_elements", PROPERTY_HINT_RANGE, "256,65535,1"), 256);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::BOOL, "compression/formats/zstd/long_distance_matching"), Compression::zstd_long_distance_matching);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "compression/formats/zstd/compression_level", PROPERTY_HINT_RANGE, "1,22,1"), Compression::zstd_level);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "compression/formats/zstd/window_log_size", PROPERTY_HINT_RANGE, "10,30,1"), Compression::zstd_window_log_size);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "compression/formats/zlib/compression_level", PROPERTY_HINT_RANGE, "-1,9,1"), Compression::zlib_level);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "compression/formats/gzip/compression_level", PROPERTY_HINT_RANGE, "-1,9,1"), Compression::gzip_level);
}

static void _define_crash_and_culling_settings() {
	DEFINE_PROJECT_SETTING("debug/settings/crash_handler/message",
			String("Please include this when reporting the bug to the project developer."));
	DEFINE_PROJECT_SETTING("debug/settings/crash_handler/message.editor",
			String("Please include this when reporting the bug on: https://github.com/ChxisB/orblit/issues"));
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/occlusion_culling/bvh_build_quality", PROPERTY_HINT_ENUM, "Low,Medium,High"), 2);
	DEFINE_PROJECT_SETTING_RESTART("rendering/occlusion_culling/jitter_projection", true);
}

static void _define_interface_settings() {
	DEFINE_PROJECT_SETTING_RESTART("internationalization/rendering/force_right_to_left_layout_direction", false);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "internationalization/rendering/root_node_layout_direction", PROPERTY_HINT_ENUM, "Based on Application Locale,Left-to-Right,Right-to-Left,Based on System Locale"), 0);
	DEFINE_PROJECT_SETTING_BASIC("internationalization/rendering/root_node_auto_translate", true);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "gui/timers/incremental_search_max_interval_msec", PROPERTY_HINT_RANGE, "0,10000,1,or_greater"), 2000);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "gui/timers/tooltip_delay_sec", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater"), 0.5);
#ifdef TOOLS_ENABLED
	DEFINE_PROJECT_SETTING("gui/timers/tooltip_delay_sec.editor_hint", 0.5);
#endif

	DEFINE_PROJECT_SETTING("gui/common/drag_threshold", 10);
	DEFINE_PROJECT_SETTING_BASIC("gui/common/snap_controls_to_pixels", true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "gui/common/show_focus_state_on_pointer_event", PROPERTY_HINT_ENUM, "Never,Text Input Controls,Always"), 1);
	DEFINE_PROJECT_SETTING_BASIC("gui/fonts/dynamic_fonts/use_oversampling", true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "gui/common/auto_focus_strategy", PROPERTY_HINT_ENUM, "Legacy,Balloon"), 0);
}

static void _define_rendering_settings([[maybe_unused]] HashMap<StringName, PropertyInfo> &custom_prop_info) {
#ifdef RD_ENABLED
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/rendering_device/vsync/frame_queue_size", PROPERTY_HINT_RANGE, "2,3,1"), 2);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/rendering_device/vsync/swapchain_image_count", PROPERTY_HINT_RANGE, "2,4,1"), 3);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/rendering_device/staging_buffer/block_size_kb", PROPERTY_HINT_RANGE, "4,2048,1,or_greater"), 256);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/rendering_device/staging_buffer/max_size_mb", PROPERTY_HINT_RANGE, "1,1024,1,or_greater"), 128);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/rendering_device/staging_buffer/texture_upload_region_size_px", PROPERTY_HINT_RANGE, "1,256,1,or_greater"), 64);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/rendering_device/staging_buffer/texture_download_region_size_px", PROPERTY_HINT_RANGE, "1,256,1,or_greater"), 64);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::BOOL, "rendering/rendering_device/pipeline_cache/enable"), true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "rendering/rendering_device/pipeline_cache/save_chunk_size_mb", PROPERTY_HINT_RANGE, "0.000001,64.0,0.001,or_greater"), 3.0);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/rendering_device/vulkan/max_descriptors_per_pool", PROPERTY_HINT_RANGE, "1,256,1,or_greater"), 64);

	DEFINE_PROJECT_SETTING_RESTART("rendering/rendering_device/d3d12/max_resource_descriptors", 65536);
	custom_prop_info["rendering/rendering_device/d3d12/max_resource_descriptors"] = PropertyInfo(Variant::INT, "rendering/rendering_device/d3d12/max_resource_descriptors", PROPERTY_HINT_RANGE, "512,1000000");
	DEFINE_PROJECT_SETTING_RESTART("rendering/rendering_device/d3d12/max_sampler_descriptors", 1024);
	custom_prop_info["rendering/rendering_device/d3d12/max_sampler_descriptors"] = PropertyInfo(Variant::INT, "rendering/rendering_device/d3d12/max_sampler_descriptors", PROPERTY_HINT_RANGE, "256,2048");

	// The default value must match the minor part of the Agility SDK version
	// installed by the scripts provided in the repository
	// (check `dist/scripts/install_d3d12_sdk_windows.py`).
	// For example, if the script installs 1.618.5, the default value must be 618.
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "rendering/rendering_device/d3d12/agility_sdk_version", PROPERTY_HINT_RANGE, "0,10000,1,or_greater,hide_control"), 618);
#endif // RD_ENABLED

	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "rendering/textures/canvas_textures/default_texture_filter", PROPERTY_HINT_ENUM, "Nearest,Linear,Linear Mipmap,Nearest Mipmap"), 1);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "rendering/textures/canvas_textures/default_texture_repeat", PROPERTY_HINT_ENUM, "Disable,Enable,Mirror"), 0);

	DEFINE_PROJECT_SETTING("collada/use_ambient", false);
}

static void _define_input_device_settings() {
	DEFINE_PROJECT_SETTING_BASIC("input_devices/pointing/android/enable_long_press_as_right_click", false);
	DEFINE_PROJECT_SETTING_BASIC("input_devices/pointing/android/enable_pan_and_scale_gestures", false);
	DEFINE_PROJECT_SETTING_BASIC(PropertyInfo(Variant::INT, "input_devices/pointing/android/rotary_input_scroll_axis", PROPERTY_HINT_ENUM, "Horizontal,Vertical"), 1);
	DEFINE_PROJECT_SETTING("input_devices/pointing/android/override_volume_buttons", false);
	DEFINE_PROJECT_SETTING_BASIC("input_devices/pointing/android/disable_scroll_deadzone", false);
}

// Listed nowhere in the settings dialog. Use add_hidden_prefix() for whole groups.
static void _define_internal_settings() {
	DEFINE_PROJECT_SETTING_INTERNAL("application/config/features", PackedStringArray());
	DEFINE_PROJECT_SETTING_INTERNAL("internationalization/locale/translation_remaps", PackedStringArray());
	DEFINE_PROJECT_SETTING_INTERNAL("internationalization/locale/translations", PackedStringArray());
	DEFINE_PROJECT_SETTING_INTERNAL("internationalization/locale/translations_pot_files", PackedStringArray());
	DEFINE_PROJECT_SETTING_INTERNAL("internationalization/locale/translation_add_builtin_strings_to_pot", false);
	DEFINE_PROJECT_SETTING_INTERNAL("internationalization/locale/translation_add_project_title_to_translation_template", false);
}

static void _define_navigation_settings() {
#if !defined(NAVIGATION_PLANAR_DISABLED) || !defined(NAVIGATION_SPATIAL_DISABLED)
	DEFINE_PROJECT_SETTING("navigation/world/map_use_async_iterations", true);
	DEFINE_PROJECT_SETTING("navigation/world/region_use_async_iterations", true);

	DEFINE_PROJECT_SETTING("navigation/avoidance/thread_model/avoidance_use_multiple_threads", true);
	DEFINE_PROJECT_SETTING("navigation/avoidance/thread_model/avoidance_use_high_priority_threads", true);

	DEFINE_PROJECT_SETTING("navigation/pathfinding/max_threads", 4);

	DEFINE_PROJECT_SETTING("navigation/baking/use_crash_prevention_checks", true);
	DEFINE_PROJECT_SETTING("navigation/baking/thread_model/baking_use_multiple_threads", true);
	DEFINE_PROJECT_SETTING("navigation/baking/thread_model/baking_use_high_priority_threads", true);
#endif // !defined(NAVIGATION_PLANAR_DISABLED) || !defined(NAVIGATION_SPATIAL_DISABLED)
#ifndef NAVIGATION_PLANAR_DISABLED
	DEFINE_PROJECT_SETTING("navigation/planar/warnings/navmesh_edge_merge_errors", true);
	DEFINE_PROJECT_SETTING("navigation/planar/warnings/navmesh_cell_size_mismatch", true);
#endif // NAVIGATION_PLANAR_DISABLED
#ifndef NAVIGATION_SPATIAL_DISABLED
	DEFINE_PROJECT_SETTING("navigation/spatial/warnings/navmesh_edge_merge_errors", true);
	DEFINE_PROJECT_SETTING("navigation/spatial/warnings/navmesh_cell_size_mismatch", true);
#endif // NAVIGATION_SPATIAL_DISABLED
}

// Only the defaults are set here. setup() loads the project over them.
ProjectSettings::ProjectSettings() {
	CRASH_IF_MSG(singleton != nullptr, "Instantiating a new ProjectSettings singleton is not supported.");
	singleton = this;

#ifdef TOOLS_ENABLED
	_read_editor_features(custom_features);
#endif // TOOLS_ENABLED

	// Settings are listed in the order they are defined.
	_define_application_settings();
	_define_accessibility_settings();
	_define_window_settings();
	_define_animation_settings();
	_define_audio_settings();
	_add_builtin_input_map();
	_define_display_driver_settings(custom_prop_info);
	_define_stretch_settings();
	_define_profiler_and_compression_settings();
	_define_crash_and_culling_settings();
	_define_interface_settings();
	_define_rendering_settings(custom_prop_info);
	_define_input_device_settings();
	_define_internal_settings();
	_define_navigation_settings();

	add_hidden_prefix("input/");
}

ProjectSettings::~ProjectSettings() {
	// A copy loaded from a path never owned it.
	if (singleton == this) {
		singleton = nullptr;
	}
}
