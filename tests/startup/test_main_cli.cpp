/**************************************************************************/
/*  test_main_cli.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_main_cli)

#include "startup/main_cli.h"

namespace TestMainCli {

// Parses the arguments as the process would get them, with the program name first.
static Error parse(std::initializer_list<const char *> in_args, StartupOptions &out_options) {
	Vector<CharString> storage;
	storage.push_back(CharString("orblit"));
	for (const char *arg : in_args) {
		storage.push_back(CharString(arg));
	}
	Vector<char *> argv;
	for (CharString &arg : storage) {
		argv.push_back(arg.ptrw());
	}
	return parse_command_line(argv.size(), argv.ptrw(), out_options);
}

TEST_CASE("[MainCli] Valid choices are worded for an error message") {
	CHECK(describe_valid_choices(Vector<String>()) == "");
	CHECK(describe_valid_choices(Vector<String>({ "a", "b" })) == "'a' and 'b'");
	CHECK(describe_valid_choices(Vector<String>({ "a", "b", "c" })) == "'a', 'b' and 'c'");
}

TEST_CASE("[MainCli] No arguments leave the defaults") {
	StartupOptions options;
	CHECK(parse({}, options) == OK);
	CHECK(options.project_path == ".");
	CHECK(options.window_size == Size2i(1152, 648));
	CHECK(options.max_fps == -1);
	CHECK(options.fixed_fps == -1);
	CHECK(options.quit_after == 0);
	CHECK_FALSE(options.force_res);
	CHECK_FALSE(options.show_help);
	// The program name stays in the arguments for the main loop.
	CHECK(options.main_args.size() == 1);
}

TEST_CASE("[MainCli] Options without a value set their flags") {
	StartupOptions options;
	CHECK(parse({ "--fullscreen", "--always-on-top", "--gpu-validation", "--disable-vsync", "--print-fps", "--no-header" }, options) == OK);
	CHECK(options.init_fullscreen);
	CHECK(options.window_mode == DisplaySystemEnums::WINDOW_MODE_FULLSCREEN);
	CHECK(options.init_always_on_top);
	CHECK(options.gpu_validation);
	CHECK(options.disable_vsync);
	CHECK(options.print_fps);
	CHECK(options.hide_header);
}

TEST_CASE("[MainCli] An alias means the same as the option") {
	StartupOptions long_form;
	StartupOptions short_form;
	CHECK(parse({ "--maximized", "--windowed", "--always-on-top" }, long_form) == OK);
	CHECK(parse({ "-m", "-w", "-t" }, short_form) == OK);
	CHECK(short_form.init_maximized == long_form.init_maximized);
	CHECK(short_form.init_windowed == long_form.init_windowed);
	CHECK(short_form.init_always_on_top == long_form.init_always_on_top);
	CHECK(long_form.init_always_on_top);
	CHECK(short_form.window_mode == DisplaySystemEnums::WINDOW_MODE_MAXIMIZED);
}

TEST_CASE("[MainCli] Headless picks the dummy audio and the headless display") {
	StartupOptions options;
	CHECK(parse({ "--headless" }, options) == OK);
	CHECK(options.display_driver == NULL_DISPLAY_DRIVER);
	CHECK(options.audio_driver == NULL_AUDIO_DRIVER);
}

TEST_CASE("[MainCli] Options with a value take the next argument") {
	StartupOptions options;
	CHECK(parse({ "--quit-after", "7", "--max-fps", "30", "--frame-delay", "4", "--log-file", "run.log" }, options) == OK);
	CHECK(options.quit_after == 7);
	CHECK(options.max_fps == 30);
	CHECK(options.frame_delay == 4);
	CHECK(options.log_file == "run.log");
}

TEST_CASE("[MainCli] A resolution sets the size and forces it") {
	StartupOptions options;
	CHECK(parse({ "--resolution", "640x480" }, options) == OK);
	CHECK(options.window_size == Size2i(640, 480));
	CHECK(options.force_res);
}

TEST_CASE("[MainCli] A position and a screen are kept") {
	StartupOptions options;
	CHECK(parse({ "--position", "80,128", "--screen", "2" }, options) == OK);
	CHECK(options.init_use_custom_pos);
	CHECK(options.init_custom_pos == Vector2(80, 128));
	CHECK(options.init_use_custom_screen);
	CHECK(options.init_screen == 2);
}

TEST_CASE("[MainCli] The render thread mode is safe or separate") {
	StartupOptions safe;
	StartupOptions separate;
	CHECK(parse({ "--render-thread", "safe" }, safe) == OK);
	CHECK(parse({ "--render-thread", "separate" }, separate) == OK);
	CHECK(safe.separate_thread_render == 0);
	CHECK(separate.separate_thread_render == 1);
}

TEST_CASE("[MainCli] A rendering driver from the command line is marked as such") {
	StartupOptions options;
	CHECK(options.rendering_driver_source == OS::RenderingSource::RENDERING_SOURCE_DEFAULT);
	CHECK(parse({ "--rendering-driver", "metal" }, options) == OK);
	CHECK(options.rendering_driver == "metal");
	CHECK(options.rendering_driver_source == OS::RenderingSource::RENDERING_SOURCE_COMMANDLINE);
}

TEST_CASE("[MainCli] Arguments after a lone double dash belong to the user") {
	StartupOptions options;
	CHECK(parse({ "--fullscreen", "--", "--fullscreen", "level2" }, options) == OK);
	CHECK(options.init_fullscreen);
	CHECK(options.user_args.size() == 2);
	CHECK(options.user_args.front()->get() == "--fullscreen");
	CHECK(options.user_args.back()->get() == "level2");
}

TEST_CASE("[MainCli] Unknown arguments stay for the main loop") {
	StartupOptions options;
	CHECK(parse({ "--not-an-option", "scene.oscn" }, options) == OK);
	CHECK(options.main_args.size() == 3);
	CHECK(options.main_args.front()->next()->get() == "--not-an-option");
	CHECK(options.main_args.back()->get() == "scene.oscn");
}

TEST_CASE("[MainCli] Help ends start-up with success") {
	StartupOptions options;
	CHECK(parse({ "--help" }, options) == ERR_HELP);
	CHECK(options.show_help);
}

// Each parse gets fresh options, because a parse that stops leaves the arguments it read behind.
static Error parse_alone(std::initializer_list<const char *> in_args) {
	StartupOptions options;
	return parse(in_args, options);
}

TEST_CASE("[MainCli] A bad value stops the parse") {
	CHECK(parse_alone({ "--resolution", "640" }) == ERR_INVALID_PARAMETER);
	CHECK(parse_alone({ "--resolution", "0x480" }) == ERR_INVALID_PARAMETER);
	CHECK(parse_alone({ "--position", "80" }) == ERR_INVALID_PARAMETER);
	CHECK(parse_alone({ "--render-thread", "fast" }) == ERR_INVALID_PARAMETER);
	CHECK(parse_alone({ "--audio-driver", "no-such-driver" }) == ERR_INVALID_PARAMETER);
}

TEST_CASE("[MainCli] An option that needs a value fails without one") {
	CHECK(parse_alone({ "--quit-after" }) == ERR_INVALID_PARAMETER);
	CHECK(parse_alone({ "--resolution" }) == ERR_INVALID_PARAMETER);
	CHECK(parse_alone({ "--max-fps" }) == ERR_INVALID_PARAMETER);
}

} // namespace TestMainCli
