/**************************************************************************/
/*  main_cli.cpp                                                          */

#include "startup/main_cli.h"

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/string/print_string.h"
#include "core/string/string_name.h"
#include "startup/main.h"
#include "systems/audio/audio_driver.h"
#include "systems/audio/audio_system.h"
#include "systems/display/display_system.h"

#ifndef XR_DISABLED
#include "systems/xr/xr_system.h"
#endif

#ifdef TOOLS_ENABLED
#include "editor/ai/ai_mcp_attach.h"
#include "editor/debugger/debug_adapter/debug_adapter_server.h"
#endif

String describe_valid_choices(const Vector<String> &in_names) {
	String text;
	const int count = in_names.size();
	for (int i = 0; i < count; i++) {
		if (i == count - 1) {
			text += " and ";
		} else if (i != 0) {
			text += ", ";
		}
		text += "'" + in_names[i] + "'";
	}
	return text;
}

#ifdef TOOLS_ENABLED
static HashMap<Main::CLIScope, Vector<String>> forwardable_scopes;

const Vector<String> &Main::get_forwardable_cli_arguments(Main::CLIScope in_scope) {
	return forwardable_scopes[in_scope];
}
#endif

namespace {

enum class ArgStatus {
	UNKNOWN,
	HANDLED,
	FAILED,
	// Leave start-up and let main() exit with success.
	EXIT_OK,
};

// Walks the argument list. An option takes its value from the entry after it.
class ArgCursor {
	List<String>::Element *position;

public:
	explicit ArgCursor(List<String> &in_args) :
			position(in_args.front()) {}

	bool done() const { return position == nullptr; }
	const String &name() const { return position->get(); }
	void step() { position = position->next(); }

	const String *peek() const {
		return position->next() ? &position->next()->get() : nullptr;
	}

	bool take_value(String &out_value) {
		if (position->next() == nullptr) {
			return false;
		}
		step();
		out_value = position->get();
		return true;
	}
};

ArgStatus reject(const String &in_message) {
	OS::get_singleton()->print("%s", in_message.utf8().get_data());
	return ArgStatus::FAILED;
}

bool reject_value(const String &in_message) {
	reject(in_message);
	return false;
}

[[maybe_unused]] const char *const NEEDS_DEBUG_BUILD = "To be able to use it, use the `target=template_debug` SCons option when compiling Orblit.\n";
[[maybe_unused]] const char *const NEEDS_PATH_OVERRIDES = "To be able to use it, use the `disable_path_overrides=no` SCons option when compiling Orblit.\n";

// An option that this build left out.
[[maybe_unused]] void report_unsupported(const String &in_subject, const char *in_missing_feature, const char *in_hint) {
	PRINT_ERROR(in_subject + " was specified on the command line, but this Orblit binary was compiled without " + in_missing_feature + ". Aborting.\n" + in_hint);
}

void collect_arguments(int in_argc, char *in_argv[], List<String> &out_args) {
	for (int i = 0; i < in_argc; i++) {
		out_args.push_back(String::utf8(in_argv[i]));
	}
	// macOS passes URL schemes and file associations as platform arguments.
	for (const String &platform_arg : OS::get_singleton()->get_cmdline_platform_args()) {
		out_args.push_back(platform_arg);
	}
	for (String &arg : out_args) {
		arg = arg.strip_edges().replace("%20", " ");
	}
}

#ifdef TOOLS_ENABLED
bool is_one_of(const String &in_arg, std::initializer_list<const char *> in_names) {
	for (const char *candidate : in_names) {
		if (in_arg == candidate) {
			return true;
		}
	}
	return false;
}

// A project the editor starts inherits some of the editor's own options.
void record_forwardable_arguments(const String &in_arg, const String *in_value) {
	Vector<String> &tool_scope = forwardable_scopes[Main::CLI_SCOPE_TOOL];
	Vector<String> &project_scope = forwardable_scopes[Main::CLI_SCOPE_PROJECT];
	if (is_one_of(in_arg, { "--debug", "--verbose", "--disable-crash-handler" })) {
		tool_scope.push_back(in_arg);
		project_scope.push_back(in_arg);
	}
	if (is_one_of(in_arg, { "--single-window", "--editor-pseudolocalization" })) {
		tool_scope.push_back(in_arg);
	}
	if (in_value == nullptr) {
		return;
	}
	if (is_one_of(in_arg, { "--audio-driver", "--display-driver", "--rendering-method", "--rendering-driver", "--xr-mode", "-l", "--language" })) {
		tool_scope.push_back(in_arg);
		tool_scope.push_back(*in_value);
	}
	if (in_arg == "--gpu-index") {
		for (Vector<String> *scope : { &tool_scope, &project_scope }) {
			scope->push_back(in_arg);
			scope->push_back(*in_value);
		}
	}
}
#endif // TOOLS_ENABLED

// Options without a value.

#ifdef TOOLS_ENABLED
// Tools that run to completion without a project need the editor's low-end fallbacks.
void begin_command_line_tool(StartupOptions &out_options) {
	out_options.editor = true;
	out_options.cmdline_tool = true;
}
#endif

struct FlagOption {
	const char *name;
	const char *alias;
	void (*apply)(StartupOptions &out_options);
};

const FlagOption FLAG_OPTIONS[] = {
	{ "--verbose", "-v", [](StartupOptions &o) { o.verbose_stdout = true; } },
	{ "--quiet", "-q", [](StartupOptions &o) { o.quiet_stdout = true; } },
	{ "--no-header", nullptr, [](StartupOptions &o) { o.hide_header = true; } },
	{ "--fullscreen", "-f", [](StartupOptions &o) {
		 o.init_fullscreen = true;
		 o.window_mode = DisplaySystemEnums::WINDOW_MODE_FULLSCREEN;
	 } },
	{ "--maximized", "-m", [](StartupOptions &o) {
		 o.init_maximized = true;
		 o.window_mode = DisplaySystemEnums::WINDOW_MODE_MAXIMIZED;
	 } },
	{ "--windowed", "-w", [](StartupOptions &o) { o.init_windowed = true; } },
	{ "--always-on-top", "-t", [](StartupOptions &o) { o.init_always_on_top = true; } },
	{ "--single-window", nullptr, [](StartupOptions &o) { o.single_window = true; } },
	{ "--gpu-validation", nullptr, [](StartupOptions &o) { o.gpu_validation = true; } },
	{ "--generate-spirv-debug-info", nullptr, [](StartupOptions &o) { o.generate_spirv_debug_info = true; } },
	{ "--clear-shader-cache", nullptr, [](StartupOptions &o) { o.clear_shader_cache = true; } },
	{ "--gpu-profile", nullptr, [](StartupOptions &o) { o.profile_gpu = true; } },
	{ "--headless", nullptr, [](StartupOptions &o) {
		 o.audio_driver = NULL_AUDIO_DRIVER;
		 o.display_driver = NULL_DISPLAY_DRIVER;
	 } },
	{ "--disable-render-loop", nullptr, [](StartupOptions &o) { o.disable_render_loop = true; } },
	{ "--disable-vsync", nullptr, [](StartupOptions &o) { o.disable_vsync = true; } },
	{ "--print-fps", nullptr, [](StartupOptions &o) { o.print_fps = true; } },
	{ "--disable-crash-handler", nullptr, [](StartupOptions &) { OS::get_singleton()->disable_crash_handler(); } },
	{ "--benchmark", nullptr, [](StartupOptions &) { OS::get_singleton()->set_use_benchmark(true); } },
	{ "--quit", nullptr, [](StartupOptions &o) {
		 o.quit_after = 1;
#ifdef TOOLS_ENABLED
		 o.wait_for_import = true;
#endif
	 } },
	{ "--", "++", [](StartupOptions &o) { o.adding_user_args = true; } },
#ifdef DEBUG_ENABLED
	{ "--gpu-abort", nullptr, [](StartupOptions &o) { o.gpu_abort = true; } },
	{ "--debug-collisions", nullptr, [](StartupOptions &o) { o.debug_collisions = true; } },
	{ "--debug-paths", nullptr, [](StartupOptions &o) { o.debug_paths = true; } },
	{ "--debug-navigation", nullptr, [](StartupOptions &o) { o.debug_navigation = true; } },
	{ "--debug-avoidance", nullptr, [](StartupOptions &o) { o.debug_avoidance = true; } },
	{ "--debug-canvas-item-redraw", nullptr, [](StartupOptions &o) { o.debug_canvas_item_redraw = true; } },
	{ "--debug-stringnames", nullptr, [](StartupOptions &) { StringName::set_debug_stringnames(true); } },
	{ "--debug-mute-audio", nullptr, [](StartupOptions &o) { o.debug_mute_audio = true; } },
#endif
#if defined(DEBUG_ENABLED) || defined(DEV_ENABLED)
	{ "--extra-gpu-memory-tracking", nullptr, [](StartupOptions &o) { o.gpu_memory_tracking = true; } },
	{ "--accurate-breadcrumbs", nullptr, [](StartupOptions &o) { o.gpu_accurate_breadcrumbs = true; } },
#endif
#if defined(DEBUG_ENABLED) || defined(TOOLS_ENABLED)
	{ "--skip-breakpoints", nullptr, [](StartupOptions &o) { o.skip_breakpoints = true; } },
	{ "--ignore-error-breaks", nullptr, [](StartupOptions &o) { o.ignore_error_breaks = true; } },
#endif
#ifdef TOOLS_ENABLED
	{ "--editor", "-e", [](StartupOptions &o) { o.editor = true; } },
	{ "--project-manager", "-p", [](StartupOptions &o) { o.project_manager = true; } },
	{ "--recovery-mode", nullptr, [](StartupOptions &o) { o.recovery_mode = true; } },
	{ "--single-threaded-scene", nullptr, [](StartupOptions &o) { o.single_threaded_scene = true; } },
	{ "--import", nullptr, [](StartupOptions &o) {
		 begin_command_line_tool(o);
		 o.wait_for_import = true;
		 o.quit_after = 1;
	 } },
#endif
#if defined(TOOLS_ENABLED) && (defined(WINDOWS_ENABLED) || defined(LINUXBSD_ENABLED))
	{ "--test-rd-support", nullptr, [](StartupOptions &o) { o.test_rd_support = true; } },
	{ "--test-rd-creation", nullptr, [](StartupOptions &o) { o.test_rd_creation = true; } },
#endif
};

ArgStatus apply_flag_option(const String &in_arg, StartupOptions &out_options) {
	for (const FlagOption &option : FLAG_OPTIONS) {
		if (in_arg == option.name || (option.alias && in_arg == option.alias)) {
			option.apply(out_options);
			return ArgStatus::HANDLED;
		}
	}
	return ArgStatus::UNKNOWN;
}

// Options with a value. A value function prints its own complaint and returns false to stop.

struct ValueOption {
	const char *name;
	const char *alias;
	const char *missing_message;
	bool (*apply)(const String &in_value, StartupOptions &out_options);
};

bool set_audio_driver(const String &in_value, StartupOptions &out_options) {
	out_options.audio_driver = in_value;
	Vector<String> names;
	for (int i = 0; i < AudioDriverManager::get_driver_count(); i++) {
		names.push_back(AudioDriverManager::get_driver(i)->get_name());
	}
	if (names.has(in_value)) {
		return true;
	}
	return reject_value("Unknown audio driver '" + in_value + "', aborting.\nValid options are " + describe_valid_choices(names) + ".\n");
}

bool set_display_driver(const String &in_value, StartupOptions &out_options) {
	out_options.display_driver = in_value;
	Vector<String> names;
	for (int i = 0; i < DisplaySystem::get_create_function_count(); i++) {
		names.push_back(DisplaySystem::get_create_function_name(i));
	}
	if (names.has(in_value)) {
		return true;
	}
	return reject_value("Unknown display driver '" + in_value + "', aborting.\nValid options are " + describe_valid_choices(names) + ".\n");
}

bool set_rendering_driver(const String &in_value, StartupOptions &out_options) {
	out_options.rendering_driver = in_value;
	out_options.rendering_driver_source = OS::RenderingSource::RENDERING_SOURCE_COMMANDLINE;
	return true;
}

bool set_delta_smoothing(const String &in_value, StartupOptions &out_options) {
	if (in_value != "enable" && in_value != "disable") {
		return reject_value("Delta-smoothing argument not recognized, aborting.\n");
	}
	const bool enabled = in_value == "enable";
	OS::get_singleton()->set_delta_smoothing(enabled);
	out_options.delta_smoothing_override = enabled;
	return true;
}

bool set_accessibility_mode(const String &in_value, StartupOptions &out_options) {
	using Mode = AccessibilitySystemEnums::AccessibilityMode;
	if (in_value == "auto") {
		out_options.accessibility_mode = Mode::ACCESSIBILITY_AUTO;
	} else if (in_value == "always") {
		out_options.accessibility_mode = Mode::ACCESSIBILITY_ALWAYS;
	} else if (in_value == "disabled") {
		out_options.accessibility_mode = Mode::ACCESSIBILITY_DISABLED;
	} else {
		return reject_value("Accessibility mode argument not recognized, aborting.\n");
	}
	out_options.accessibility_mode_set = true;
	return true;
}

bool set_resolution(const String &in_value, StartupOptions &out_options) {
	if (!in_value.contains_char('x')) {
		return reject_value("Invalid resolution '" + in_value + "', it should be e.g. '1280x720'.\n");
	}
	const int width = in_value.get_slicec('x', 0).to_int();
	const int height = in_value.get_slicec('x', 1).to_int();
	if (width <= 0 || height <= 0) {
		return reject_value("Invalid resolution '" + in_value + "', width and height must be above 0.\n");
	}
	out_options.window_size.width = width;
	out_options.window_size.height = height;
	out_options.force_res = true;
	return true;
}

bool set_screen(const String &in_value, StartupOptions &out_options) {
	out_options.init_screen = in_value.to_int();
	out_options.init_use_custom_screen = true;
	return true;
}

bool set_position(const String &in_value, StartupOptions &out_options) {
	if (!in_value.contains_char(',')) {
		return reject_value("Invalid position '" + in_value + "', it should be e.g. '80,128'.\n");
	}
	out_options.init_custom_pos = Point2(in_value.get_slicec(',', 0).to_int(), in_value.get_slicec(',', 1).to_int());
	out_options.init_use_custom_pos = true;
	return true;
}

bool set_render_thread_mode(const String &in_value, StartupOptions &out_options) {
	if (in_value != "safe" && in_value != "separate") {
		return reject_value("Unknown render thread mode, aborting.\nValid options are 'safe' and 'separate'.\n");
	}
	out_options.separate_thread_render = in_value == "separate" ? 1 : 0;
	return true;
}

bool set_write_movie(const String &in_value, StartupOptions &out_options) {
	Engine::get_singleton()->set_write_movie_path(in_value);
	if (out_options.fixed_fps == -1) {
		out_options.fixed_fps = 60;
	}
	out_options.writing_movie = true;
	return true;
}

bool set_embed_parent_window(const String &in_value, StartupOptions &out_options) {
	out_options.init_embed_parent_window_id = in_value.to_int();
	if (out_options.init_embed_parent_window_id == 0) {
		return reject_value("<window_id> argument for --wid <window_id> must be different then 0.\n");
	}
	out_options.embedded_in_editor = true;
	return true;
}

#ifndef XR_DISABLED
bool set_xr_mode(const String &in_value, StartupOptions &) {
	const String mode = in_value.to_lower();
	if (mode == "default") {
		XRSystem::set_xr_mode(XRSystem::XRMODE_DEFAULT);
	} else if (mode == "off") {
		XRSystem::set_xr_mode(XRSystem::XRMODE_OFF);
	} else if (mode == "on") {
		XRSystem::set_xr_mode(XRSystem::XRMODE_ON);
	} else {
		return reject_value("Unknown --xr-mode argument \"" + String::utf8(mode.ascii().get_data()) + "\", aborting.\n");
	}
	return true;
}
#endif

#if defined(OVERRIDE_PATH_ENABLED)
bool set_project_directory(const String &in_value, StartupOptions &) {
	if (OS::get_singleton()->set_cwd(in_value) != OK) {
		return reject_value("Invalid project path specified: \"" + in_value + "\", aborting.\n");
	}
	return true;
}
#endif

#if defined(OVERRIDE_PATH_ENABLED) || defined(WEB_ENABLED) || defined(ANDROID_ENABLED)
bool set_main_pack(const String &in_value, StartupOptions &out_options) {
	out_options.main_pack = in_value;
#if defined(ANDROID_ENABLED) && !defined(OVERRIDE_PATH_ENABLED)
	// Without path overrides the pack has to sit inside the executable's assets. FileAccess reads
	// the assets through its resource access only, which it picks for these two prefixes.
	Ref<FileAccess> pack_file = FileAccess::create_for_path(in_value);
	if (pack_file.is_null()) {
		PRINT_ERROR("Invalid path to main pack file, aborting.\n");
		return false;
	}
	if (!in_value.begins_with("res://") && !in_value.begins_with("uid://")) {
		PRINT_ERROR(
				"--main-pack is attempting to load from outside of the executable, but this Orblit binary was compiled without support for path overrides. Aborting.\n"
				"To be able to use it, use the `disable_path_overrides=no` SCons option when compiling Orblit.\n");
		return false;
	}
#endif
	return true;
}
#endif

#if defined(DEBUG_ENABLED) || defined(TOOLS_ENABLED)
bool set_remote_debug_uri(const String &in_value, StartupOptions &out_options) {
	out_options.debug_uri = in_value;
	if (!in_value.contains("://")) {
		return reject_value("Invalid debug host address, it should be of the form <protocol>://<host/IP>:<port>.\n");
	}
	return true;
}
#endif

#ifdef TOOLS_ENABLED
bool set_debug_server_uri(const String &in_value, StartupOptions &out_options) {
	out_options.debug_server_uri = in_value;
	if (!in_value.contains("://")) {
		return reject_value("Invalid debug server uri. It should be of the form <protocol>://<bind_address>:<port>.\n");
	}
	return true;
}

bool set_dap_port(const String &in_value, StartupOptions &) {
	const int port = in_value.to_int();
	if (port < 0 || port > 65535) {
		return reject_value("<port> argument for --dap-port <port> must be between 0 and 65535.\n");
	}
	DebugAdapterServer::port_override = port;
	return true;
}

bool set_export_patches(const String &in_value, StartupOptions &out_options) {
	out_options.main_args.push_back("--patches");
	out_options.main_args.push_back(in_value);
	return true;
}
#endif

const ValueOption VALUE_OPTIONS[] = {
	{ "--audio-driver", nullptr, "Missing audio driver argument, aborting.\n", set_audio_driver },
	{ "--audio-output-latency", nullptr, "Missing audio output latency argument, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.audio_output_latency = v.to_int();
		 return true;
	 } },
	{ "--text-driver", nullptr, "Missing text driver argument, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.text_driver = v;
		 return true;
	 } },
	{ "--display-driver", nullptr, "Missing display driver argument, aborting.\n", set_display_driver },
	{ "--rendering-method", nullptr, "Missing renderer name argument, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.rendering_method = v;
		 return true;
	 } },
	{ "--rendering-driver", nullptr, "Missing rendering driver argument, aborting.\n", set_rendering_driver },
	{ "--gpu-index", nullptr, "Missing GPU index argument, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.gpu_index = v.to_int();
		 return true;
	 } },
	{ "--tablet-driver", nullptr, "Missing tablet driver argument, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.tablet_driver = v;
		 return true;
	 } },
	{ "--delta-smoothing", nullptr, "Missing delta-smoothing argument, aborting.\n", set_delta_smoothing },
	{ "--accessibility", nullptr, "Missing accessibility mode argument, aborting.\n", set_accessibility_mode },
	{ "--accessibility-driver", nullptr, "Missing accessibility driver argument, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.accessibility_driver_name = v;
		 return true;
	 } },
	{ "--resolution", nullptr, "Missing resolution argument, aborting.\n", set_resolution },
	{ "--screen", nullptr, "Missing screen argument, aborting.\n", set_screen },
	{ "--position", nullptr, "Missing position argument, aborting.\n", set_position },
	{ "--log-file", nullptr, "Missing log file path argument, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.log_file = v;
		 return true;
	 } },
	{ "--language", "-l", "Missing language argument, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.locale = v;
		 return true;
	 } },
	{ "--render-thread", nullptr, "Missing render thread mode argument, aborting.\n", set_render_thread_mode },
	{ "--quit-after", nullptr, "Missing number of iterations, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.quit_after = v.to_int();
		 return true;
	 } },
	{ "--max-fps", nullptr, "Missing maximum FPS argument, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.max_fps = v.to_int();
		 return true;
	 } },
	{ "--frame-delay", nullptr, "Missing frame delay argument, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.frame_delay = v.to_int();
		 return true;
	 } },
	{ "--time-scale", nullptr, "Missing time scale argument, aborting.\n", [](const String &v, StartupOptions &) {
		 Engine::get_singleton()->set_time_scale(v.to_float());
		 return true;
	 } },
	{ "--fixed-fps", nullptr, "Missing fixed-fps argument, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.fixed_fps = v.to_int();
		 return true;
	 } },
	{ "--write-movie", nullptr, "Missing write-movie argument, aborting.\n", set_write_movie },
	{ "--benchmark-file", nullptr, "Missing <path> argument for --benchmark-file <path>.\n", [](const String &v, StartupOptions &) {
		 OS::get_singleton()->set_use_benchmark(true);
		 OS::get_singleton()->set_benchmark_file(v);
		 return true;
	 } },
	{ "--wid", nullptr, "Missing <window_id> argument for --wid <window_id>.\n", set_embed_parent_window },
#ifndef XR_DISABLED
	{ "--xr-mode", nullptr, "Missing --xr-mode argument, aborting.\n", set_xr_mode },
#endif
#if defined(OVERRIDE_PATH_ENABLED)
	{ "--path", nullptr, "Missing relative or absolute path, aborting.\n", set_project_directory },
#endif
#if defined(OVERRIDE_PATH_ENABLED) || defined(WEB_ENABLED) || defined(ANDROID_ENABLED)
	{ "--main-pack", nullptr, "Missing path to main pack file, aborting.\n", set_main_pack },
#endif
#if defined(DEBUG_ENABLED) || defined(TOOLS_ENABLED)
	{ "--breakpoints", "-b", "Missing list of breakpoints, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.breakpoints = v.split(",");
		 return true;
	 } },
	{ "--remote-fs", nullptr, "Missing remote filesystem address, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.remotefs = v;
		 return true;
	 } },
	{ "--remote-fs-password", nullptr, "Missing remote filesystem password, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.remotefs_pass = v;
		 return true;
	 } },
	{ "--remote-debug", nullptr, "Missing remote debug host address, aborting.\n", set_remote_debug_uri },
#endif
#ifdef TOOLS_ENABLED
	{ "--editor-pid", nullptr, "Missing editor PID argument, aborting.\n", [](const String &v, StartupOptions &o) {
		 o.editor_pid = v.to_int();
		 return true;
	 } },
	{ "--debug-server", nullptr, "Missing remote debug server uri, aborting.\n", set_debug_server_uri },
	{ "--dap-port", nullptr, "Missing <port> argument for --dap-port <port>.\n", set_dap_port },
	{ "--patches", nullptr, "Missing comma-separated list of patches after --patches, aborting.\n", set_export_patches },
#endif
};

ArgStatus apply_value_option(const String &in_arg, ArgCursor &io_cursor, StartupOptions &out_options) {
	for (const ValueOption &option : VALUE_OPTIONS) {
		if (in_arg != option.name && !(option.alias && in_arg == option.alias)) {
			continue;
		}
		String value;
		if (!io_cursor.take_value(value)) {
			return reject(option.missing_message);
		}
		return option.apply(value, out_options) ? ArgStatus::HANDLED : ArgStatus::FAILED;
	}
	return ArgStatus::UNKNOWN;
}

// Options that do more than store one value.

#ifdef TOOLS_ENABLED
// The tools that write a file and quit. start() runs them.
struct DumpTool {
	const char *name;
	const char *announcement;
	void (*configure)(StartupOptions &out_options);
};

const DumpTool DUMP_TOOLS[] = {
	{ "--dump-native-extension-interface", "Dumping NativeExtension interface header file", [](StartupOptions &o) { o.dump_native_extension_interface_header = true; } },
	{ "--dump-native-extension-interface-json", "Dumping NativeExtension interface json file", [](StartupOptions &o) { o.dump_native_extension_interface = true; } },
	{ "--dump-extension-api", "Dumping Extension API", [](StartupOptions &o) { o.dump_extension_api = true; } },
	{ "--dump-extension-api-with-docs", "Dumping Extension API including documentation", [](StartupOptions &o) {
		 o.dump_extension_api = true;
		 o.include_docs_in_extension_api_dump = true;
	 } },
};

bool apply_dump_tool(const String &in_arg, StartupOptions &out_options) {
	for (const DumpTool &tool : DUMP_TOOLS) {
		if (in_arg != tool.name) {
			continue;
		}
		begin_command_line_tool(out_options);
		tool.configure(out_options);
		print_line(tool.announcement);
		out_options.main_args.push_back(in_arg);
		return true;
	}
	return false;
}

bool is_export_option(const String &in_arg) {
	return is_one_of(in_arg, { "--export-release", "--export-debug", "--export-pack", "--export-patch" });
}

ArgStatus apply_validate_extension_api(ArgCursor &io_cursor, StartupOptions &out_options) {
	begin_command_line_tool(out_options);
	out_options.validate_extension_api = true;
	// start() looks at main_args to see that a command line tool was asked for.
	out_options.main_args.push_back("--validate-extension-api");
	if (!io_cursor.take_value(out_options.validate_extension_api_file)) {
		return reject("Missing file to load argument after --validate-extension-api, aborting.");
	}
	return ArgStatus::HANDLED;
}

ArgStatus apply_tools_option(const String &in_arg, ArgCursor &io_cursor, StartupOptions &out_options) {
	if (apply_dump_tool(in_arg, out_options)) {
		return ArgStatus::HANDLED;
	}
	if (is_export_option(in_arg)) {
		// start() does the export.
		begin_command_line_tool(out_options);
		out_options.wait_for_import = true;
		out_options.main_args.push_back(in_arg);
		return ArgStatus::HANDLED;
	}
	if (in_arg == "--doctool") {
		// start() writes the class reference. It needs no window.
		out_options.cmdline_tool = true;
		out_options.audio_driver = NULL_AUDIO_DRIVER;
		out_options.display_driver = NULL_DISPLAY_DRIVER;
		out_options.main_args.push_back(in_arg);
		return ArgStatus::HANDLED;
	}
	if (in_arg == "--editor-pseudolocalization") {
		out_options.editor_pseudolocalization = true;
		out_options.main_args.push_back(in_arg);
		return ArgStatus::HANDLED;
	}
	if (in_arg == "--validate-extension-api") {
		return apply_validate_extension_api(io_cursor, out_options);
	}
	if (in_arg == "--mcp") {
		// An assistant starts this program and talks on standard input, so nothing else may print first.
		return AiMcpAttach::run_from_arguments(out_options.args) == 0 ? ArgStatus::EXIT_OK : ArgStatus::FAILED;
	}
	return ArgStatus::UNKNOWN;
}
#endif // TOOLS_ENABLED

ArgStatus apply_debug_gated_option(const String &in_arg, [[maybe_unused]] StartupOptions &out_options) {
	if (in_arg == "--debug" || in_arg == "-d") {
#if defined(DEBUG_ENABLED) || defined(TOOLS_ENABLED)
		out_options.debug_uri = "local://";
		out_options.debug_stdout = true;
		return ArgStatus::HANDLED;
#else
		report_unsupported(in_arg, "debug", NEEDS_DEBUG_BUILD);
		return ArgStatus::FAILED;
#endif
	}
	if (in_arg == "--profiling") {
#ifdef DEBUG_ENABLED
		out_options.use_debug_profiler = true;
#else
		report_unsupported("`--profiling`", "debug", NEEDS_DEBUG_BUILD);
#endif
		return ArgStatus::HANDLED;
	}
#if !defined(DEBUG_ENABLED) && !defined(TOOLS_ENABLED)
	if (in_arg == "--remote-fs") {
		report_unsupported("`--remote-fs`", "debug", NEEDS_DEBUG_BUILD);
		return ArgStatus::HANDLED;
	}
	if (in_arg == "--remote-fs-password" || in_arg == "--remote-debug") {
		report_unsupported("`" + in_arg + "`", "debug", NEEDS_DEBUG_BUILD);
		return ArgStatus::FAILED;
	}
#endif
	return ArgStatus::UNKNOWN;
}

ArgStatus apply_path_gated_option([[maybe_unused]] const String &in_arg) {
#if !defined(OVERRIDE_PATH_ENABLED)
	if (in_arg == "--path") {
		report_unsupported("`--path`", "support for path overrides", NEEDS_PATH_OVERRIDES);
		return ArgStatus::FAILED;
	}
#endif
#if !defined(OVERRIDE_PATH_ENABLED) && !defined(WEB_ENABLED) && !defined(ANDROID_ENABLED)
	if (in_arg == "--main-pack") {
		report_unsupported("`--main-pack`", "support for path overrides", NEEDS_PATH_OVERRIDES);
		return ArgStatus::FAILED;
	}
#endif
	return ArgStatus::UNKNOWN;
}

ArgStatus apply_build_gated_option(const String &in_arg, StartupOptions &out_options) {
	if (in_arg == "--embedded") {
#ifdef MACOS_ENABLED
		out_options.display_driver = EMBEDDED_DISPLAY_DRIVER;
		return ArgStatus::HANDLED;
#else
		return reject("--embedded is only supported on macOS, aborting.\n");
#endif
	}
	const ArgStatus debug_status = apply_debug_gated_option(in_arg, out_options);
	return debug_status != ArgStatus::UNKNOWN ? debug_status : apply_path_gated_option(in_arg);
}

ArgStatus apply_project_file_option(const String &in_arg, StartupOptions &out_options) {
#if defined(OVERRIDE_PATH_ENABLED)
	const int separator = MAX(in_arg.rfind_char('/'), in_arg.rfind_char('\\'));
	const String directory = separator == -1 ? String(".") : in_arg.substr(0, separator);
	// A --path given earlier wins over the folder of the project file.
	if (OS::get_singleton()->set_cwd(directory) != OK) {
		out_options.project_path = directory;
	}
#ifdef TOOLS_ENABLED
	out_options.editor = true;
#endif
	return ArgStatus::HANDLED;
#else
	report_unsupported("`project.orblit` path", "support for path overrides", NEEDS_PATH_OVERRIDES);
	return ArgStatus::FAILED;
#endif
}

ArgStatus apply_special_option(const String &in_arg, ArgCursor &io_cursor, StartupOptions &out_options) {
	if (in_arg == "-h" || in_arg == "--help" || in_arg == "/?") {
		out_options.show_help = true;
		return ArgStatus::EXIT_OK;
	}
	if (in_arg == "--version") {
		print_line(full_version_string());
		return ArgStatus::EXIT_OK;
	}
#ifdef TOOLS_ENABLED
	const ArgStatus tools_status = apply_tools_option(in_arg, io_cursor, out_options);
	if (tools_status != ArgStatus::UNKNOWN) {
		return tools_status;
	}
#endif
	const ArgStatus gated_status = apply_build_gated_option(in_arg, out_options);
	if (gated_status != ArgStatus::UNKNOWN) {
		return gated_status;
	}
	if (in_arg.ends_with("project.orblit")) {
		return apply_project_file_option(in_arg, out_options);
	}
	return ArgStatus::UNKNOWN;
}

ArgStatus consume_argument(const String &in_arg, ArgCursor &io_cursor, StartupOptions &out_options) {
#ifdef MACOS_ENABLED
	// Gatekeeper adds a process serial number. Orblit would take it for a project to open.
	if (in_arg.begins_with("-psn_")) {
		return ArgStatus::HANDLED;
	}
#endif
#ifdef TOOLS_ENABLED
	record_forwardable_arguments(in_arg, io_cursor.peek());
#endif
	if (out_options.adding_user_args) {
		out_options.user_args.push_back(in_arg);
		return ArgStatus::HANDLED;
	}
	ArgStatus status = apply_flag_option(in_arg, out_options);
	if (status == ArgStatus::UNKNOWN) {
		status = apply_value_option(in_arg, io_cursor, out_options);
	}
	if (status == ArgStatus::UNKNOWN) {
		status = apply_special_option(in_arg, io_cursor, out_options);
	}
	if (status == ArgStatus::UNKNOWN) {
		out_options.main_args.push_back(in_arg);
		status = ArgStatus::HANDLED;
	}
	return status;
}

} // namespace

Error parse_command_line(int in_argc, char *in_argv[], StartupOptions &out_options) {
	collect_arguments(in_argc, in_argv, out_options.args);

	for (ArgCursor cursor(out_options.args); !cursor.done(); cursor.step()) {
		const String arg = cursor.name();
		switch (consume_argument(arg, cursor, out_options)) {
			case ArgStatus::FAILED:
				return ERR_INVALID_PARAMETER;
			case ArgStatus::EXIT_OK:
				// main() reads ERR_HELP as an early exit with success.
				return ERR_HELP;
			default:
				break;
		}
	}
	return OK;
}
