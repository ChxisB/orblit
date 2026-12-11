/**************************************************************************/
/*  main.h                                                                */

#pragma once

#include "core/os/thread.h"
#include "core/typedefs.h"

template <typename T>
class Vector;

struct FrameStep;

class Main {
	// The parts of setup(). Only Main may write into the engine and the OS, so they are members.
	static void apply_command_line_flags();
	static Error load_project();
	static void define_run_settings();
	static void configure_input_and_output();
	static void configure_platform_options();
	static void configure_audio_and_pacing();
	static Error open_project();
	static Error start_core_services(const char *in_execpath);
	static Error choose_drivers();
	static Error configure_engine(const char *in_execpath, bool in_second_phase);
	static void abort_setup(const char *in_execpath);
	static void prepare_window(bool in_show_boot_logo);
	static Error create_systems();
	static void delete_systems();

	static void print_header(bool in_rich);
	static void print_help(const char *in_binary);

	static FrameStep begin_frame();
	static bool run_physics_step(double in_step, double in_time_scale, uint64_t &io_largest_ticks);
	static void draw_frame(double in_scaled_step);
	static void update_frame_statistics();

	static uint64_t last_ticks;
	static uint32_t hide_print_fps_attempts;
	static uint32_t frames;
	static uint32_t frame;
	static bool force_redraw_requested;
	static int iterating;

public:
	static bool is_cmdline_tool();
#ifdef TOOLS_ENABLED
	enum CLIScope {
		CLI_SCOPE_TOOL, // Editor and project manager.
		CLI_SCOPE_PROJECT,
	};
	static const Vector<String> &get_forwardable_cli_arguments(CLIScope in_scope);
#endif

	static int test_entrypoint(int argc, char *argv[], bool &tests_need_run);
	static Error setup(const char *execpath, int argc, char *argv[], bool in_second_phase = true);
	static Error setup2(bool in_show_boot_logo = true); // The thread calling setup2() will effectively become the main thread.
	static void setup_boot_logo();
	static Error test_setup();
	static void test_cleanup();
	static int start();

	static bool iteration();
	static void force_redraw();

	static bool is_iterating();

	static void cleanup(bool in_force = false);
};

// Test main override is for the testing behavior.
#define TEST_MAIN_OVERRIDE \
	bool run_test = false; \
	int return_code = Main::test_entrypoint(argc, argv, run_test); \
	if (run_test) { \
		cleanup_profiler(); \
		return return_code; \
	}

#define TEST_MAIN_PARAM_OVERRIDE(argc, argv) \
	bool run_test = false; \
	int return_code = Main::test_entrypoint(argc, argv, run_test); \
	if (run_test) { \
		cleanup_profiler(); \
		return return_code; \
	}
