/**************************************************************************/
/*  main_cli.h                                                            */

#pragma once

#include "core/containers/list.h"
#include "core/math/vector2.h"
#include "core/os/os.h"
#include "core/os/process_id.h"
#include "core/string/ustring.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/display_system_enums.h"

inline const String NULL_DISPLAY_DRIVER("headless");
inline const String EMBEDDED_DISPLAY_DRIVER("embedded");
inline const String NULL_AUDIO_DRIVER("Dummy");

// Everything the command line can set. Plain data: parse_command_line() fills it and the
// start-up phases in main.cpp read it.
struct StartupOptions {
	List<String> args;
	// What OS::get_cmdline_args() reports, and what start() parses again.
	List<String> main_args;
	List<String> user_args;

	String project_path = ".";
	String main_pack;
	String locale;
	String log_file;

	String display_driver;
	String tablet_driver;
	String text_driver;
	String audio_driver;
	String rendering_driver;
	String rendering_method;
	OS::RenderingSource rendering_driver_source = OS::RenderingSource::RENDERING_SOURCE_DEFAULT;
	OS::RenderingSource rendering_method_source = OS::RenderingSource::RENDERING_SOURCE_DEFAULT;
	String accessibility_driver_name;
	AccessibilitySystemEnums::AccessibilityMode accessibility_mode = AccessibilitySystemEnums::AccessibilityMode::ACCESSIBILITY_AUTO;
	bool accessibility_mode_set = false;

	bool show_help = false;
	bool quiet_stdout = false;
	bool single_window = false;
	bool single_threaded_scene = false;
	bool editor = false;
	bool project_manager = false;
	bool cmdline_tool = false;
	bool clear_shader_cache = false;
	bool delta_smoothing_override = false;
	bool adding_user_args = false;
	// Tri-state: -1 when not set, otherwise 0 or 1.
	int separate_thread_render = -1;
	uint64_t quit_after = 0;

	DisplaySystemEnums::WindowMode window_mode = DisplaySystemEnums::WINDOW_MODE_WINDOWED;
	Size2i window_size = Size2i(1152, 648);
	bool force_res = false;
	int init_screen = DisplaySystemEnums::SCREEN_PRIMARY;
	bool init_fullscreen = false;
	bool init_maximized = false;
	bool init_windowed = false;
	bool init_always_on_top = false;
	bool init_use_custom_pos = false;
	bool init_use_custom_screen = false;
	Vector2 init_custom_pos;
	int64_t init_embed_parent_window_id = 0;

	// Flags only Main may write into the engine and the OS. Main::setup() copies them over.
	bool verbose_stdout = false;
	bool debug_stdout = false;
	bool writing_movie = false;
	bool embedded_in_editor = false;
	bool hide_header = false;
	bool gpu_validation = false;
	bool gpu_abort = false;
	bool gpu_memory_tracking = false;
	bool gpu_accurate_breadcrumbs = false;
	bool generate_spirv_debug_info = false;
	int32_t gpu_index = -1;

	int max_fps = -1;
	int frame_delay = 0;
	int audio_output_latency = 0;
	int fixed_fps = -1;
	bool disable_render_loop = false;
	bool disable_vsync = false;
	bool print_fps = false;
	bool profile_gpu = false;

#if defined(DEBUG_ENABLED) || defined(TOOLS_ENABLED)
	String debug_uri;
	String remotefs;
	String remotefs_pass;
	bool skip_breakpoints = false;
	bool ignore_error_breaks = false;
	Vector<String> breakpoints;
#endif

#ifdef DEBUG_ENABLED
	bool use_debug_profiler = false;
	bool debug_collisions = false;
	bool debug_paths = false;
	bool debug_navigation = false;
	bool debug_avoidance = false;
	bool debug_canvas_item_redraw = false;
	bool debug_mute_audio = false;
#endif

#ifdef TOOLS_ENABLED
	ProcessID editor_pid = 0;
	bool recovery_mode = false;
	bool wait_for_import = false;
	bool editor_pseudolocalization = false;
	String debug_server_uri;
	bool dump_native_extension_interface = false;
	bool dump_native_extension_interface_header = false;
	bool dump_extension_api = false;
	bool include_docs_in_extension_api_dump = false;
	bool validate_extension_api = false;
	String validate_extension_api_file;
#endif

#if defined(TOOLS_ENABLED) && (defined(WINDOWS_ENABLED) || defined(LINUXBSD_ENABLED))
	bool test_rd_creation = false;
	bool test_rd_support = false;
#endif
};

// Reads the process arguments and the platform's own arguments into out_options.
// Returns OK to carry on, ERR_HELP when the process should exit with success
// (help, version or the assistant relay), and another error for a bad argument.
[[nodiscard]] Error parse_command_line(int in_argc, char *in_argv[], StartupOptions &out_options);

// The version text the engine prints for --version and in its header.
[[nodiscard]] String full_version_string();

// Words a list of valid choices for an error message: "'a', 'b' and 'c'".
[[nodiscard]] String describe_valid_choices(const Vector<String> &in_names);
