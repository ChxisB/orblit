/**************************************************************************/
/*  main_help.cpp                                                         */

#include "core/config/engine.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "core/version.h"
#include "startup/main.h"
#include "startup/main_cli.h"
#include "systems/audio/audio_driver.h"
#include "systems/audio/audio_system.h"
#include "systems/display/display_system.h"

String full_version_string() {
	const String commit = String(ORBLIT_VERSION_HASH);
	return String(ORBLIT_VERSION_FULL_BUILD) + (commit.is_empty() ? String() : "." + commit.left(9));
}

void Main::print_header(bool in_rich) {
	const String name = ORBLIT_VERSION_NAME;
	const String website = ORBLIT_VERSION_WEBSITE;
	String line = in_rich ? "\u001b[38;5;39m" + name + "\u001b[0m" : name;
	line += " v" + full_version_string();
	if (ORBLIT_VERSION_TIMESTAMP > 0) {
		line += " (" + Time::get_singleton()->get_datetime_string_from_unix_time(ORBLIT_VERSION_TIMESTAMP, true) + " UTC)";
	}
	line += String(" - ") + (in_rich ? "\u001b[4m" : "") + website;

	if (in_rich) {
		Engine::get_singleton()->print_header_rich(line);
	} else {
		Engine::get_singleton()->print_header(line);
	}
}

namespace {

// The widest option column in the help, such as `--export-release <preset> <path>`.
constexpr int OPTION_COLUMN_WIDTH = 32;

// The build types an option works in. A release template accepts what a debug template does,
// and a debug template accepts what the editor does.
enum class Availability {
	EDITOR,
	DEBUG,
	UNSAFE,
	RELEASE,
};

enum class EntryKind {
	TITLE,
	ROW,
	CONTINUATION,
	AUDIO_DRIVERS,
	DISPLAY_DRIVERS,
};

struct HelpEntry {
	EntryKind kind;
	const char *option;
	const char *text;
	Availability availability;
};

constexpr HelpEntry title(const char *in_text) {
	return { EntryKind::TITLE, "", in_text, Availability::RELEASE };
}

constexpr HelpEntry row(const char *in_option, const char *in_description) {
	return { EntryKind::ROW, in_option, in_description, Availability::RELEASE };
}

[[maybe_unused]] constexpr HelpEntry row_for(Availability in_availability, const char *in_option, const char *in_description) {
	return { EntryKind::ROW, in_option, in_description, in_availability };
}

// A second line of the description above it. It has no option and no badge.
constexpr HelpEntry continuation(const char *in_description) {
	return { EntryKind::CONTINUATION, "", in_description, Availability::RELEASE };
}

constexpr HelpEntry audio_driver_row() {
	return { EntryKind::AUDIO_DRIVERS, "--audio-driver <driver>", "Audio driver [", Availability::RELEASE };
}

constexpr HelpEntry display_driver_row() {
	return { EntryKind::DISPLAY_DRIVERS, "--display-driver <driver>", "Display driver (and rendering driver) [", Availability::RELEASE };
}

const HelpEntry HELP_ENTRIES[] = {
	title("General options"),
	row("-h, --help", "Display this help message.\n"),
	row("--version", "Display the version string.\n"),
	row("-v, --verbose", "Use verbose stdout mode.\n"),
	row("--quiet", "Quiet mode, silences stdout messages. Errors are still displayed.\n"),
	row("--no-header", "Do not print engine version and rendering driver/method header on startup.\n"),
	title("Run options"),
	row("--, ++", "Separator for user-provided arguments. Following arguments are not used by the engine, but can be read from `OS.get_cmdline_user_args()`.\n"),
#ifdef TOOLS_ENABLED
	row_for(Availability::EDITOR, "-e, --editor", "Start the editor instead of running the scene.\n"),
	row_for(Availability::EDITOR, "-p, --project-manager", "Start the project manager, even if a project is auto-detected.\n"),
	row_for(Availability::EDITOR, "--recovery-mode", "Start the editor in recovery mode, which disables features that can typically cause startup crashes, such as tool scripts, editor plugins, NativeExtension addons, and others.\n"),
	row_for(Availability::EDITOR, "--debug-server <uri>", "Start the editor debug server (<protocol>://<host/IP>[:port], e.g. tcp://127.0.0.1:6007)\n"),
	row_for(Availability::EDITOR, "--dap-port <port>", "Use the specified port for the Debug Adapter Protocol. Recommended port range [1024, 49151].\n"),
#endif
	row("--quit", "Quit after the first iteration.\n"),
	row("--quit-after <int>", "Quit after the given number of iterations. Set to 0 to disable.\n"),
	row("-l, --language <locale>", "Use a specific locale (<locale> being a two-letter code).\n"),
#if defined(OVERRIDE_PATH_ENABLED)
	row_for(Availability::UNSAFE, "--path <directory>", "Path to a project (<directory> must contain a \"project.orblit\" file).\n"),
	row_for(Availability::UNSAFE, "--scene <path>", "Path or UID of a scene in the project that should be started.\n"),
#endif // defined(OVERRIDE_PATH_ENABLED)
#if defined(OVERRIDE_PATH_ENABLED) || defined(ANDROID_ENABLED) || defined(WEB_ENABLED)
	row_for(Availability::UNSAFE, "--main-pack <file>", "Path to a pack (.opack) file to load.\n"),
#endif // defined(OVERRIDE_PATH_ENABLED) || defined(ANDROID_ENABLED) || defined(WEB_ENABLED)
	row("--render-thread <mode>", "Render thread mode (\"safe\", \"separate\").\n"),
#if defined(DEBUG_ENABLED) || defined(TOOLS_ENABLED)
	row_for(Availability::DEBUG, "--remote-fs <address>", "Remote filesystem (<host/IP>[:<port>] address).\n"),
	row_for(Availability::DEBUG, "--remote-fs-password <password>", "Password for remote filesystem.\n"),
#endif // defined(DEBUG_ENABLED) || defined (TOOLS_ENABLED)
	audio_driver_row(),
	display_driver_row(),
	row("--audio-output-latency <ms>", "Override audio output latency in milliseconds (default is 15 ms).\n"),
	continuation("Lower values make sound playback more reactive but increase CPU usage, and may result in audio cracking if the CPU can't keep up.\n"),
	row("--rendering-method <renderer>", "Renderer name. Requires driver support.\n"),
	row("--rendering-driver <driver>", "Rendering driver (depends on display driver).\n"),
	row("--gpu-index <device_index>", "Use a specific GPU (only available on the Forward+/Mobile renderers; run with --verbose to get a list of available devices).\n"),
	row("--text-driver <driver>", "Text driver (used for font rendering, bidirectional support and shaping).\n"),
	row("--tablet-driver <driver>", "Pen tablet input driver.\n"),
	row("--headless", "Enable headless mode (--display-driver headless --audio-driver Dummy). Useful for servers and with --script.\n"),
	row("--log-file <file>", "Write output/error log to the specified path instead of the default location defined by the project.\n"),
	continuation("<file> path should be absolute or relative to the project directory.\n"),
	row("--write-movie <file>", "Write a video to the specified path (usually with .avi or .png extension).\n"),
	continuation("--fixed-fps is forced when enabled, but it can be used to change movie FPS.\n"),
	continuation("--disable-vsync can speed up movie writing but makes interaction more difficult.\n"),
	continuation("--quit-after can be used to specify the number of frames to write.\n"),
	title("Display options"),
	row("-f, --fullscreen", "Request fullscreen mode.\n"),
	row("-m, --maximized", "Request a maximized window.\n"),
	row("-w, --windowed", "Request windowed mode.\n"),
	row("-t, --always-on-top", "Request an always-on-top window.\n"),
	row("--resolution <W>x<H>", "Request window resolution.\n"),
	row("--position <X>,<Y>", "Request window position.\n"),
	row("--screen <N>", "Request window screen.\n"),
	row("--single-window", "Use a single window (no separate subwindows).\n"),
#ifndef SPATIAL_DISABLED
	row("--xr-mode <mode>", "Select XR (Extended Reality) mode [\"default\", \"off\", \"on\"].\n"),
#endif
	row("--wid <window_id>", "Request parented to window.\n"),
	row("--accessibility <mode>", "Select accessibility mode ['auto' (when screen reader is running, default), 'always', 'disabled'].\n"),
	row("--accessibility-driver <driver>", "Select accessibility driver ['accesskit', 'dummy'].\n"),
	title("Debug options"),
#ifdef DEBUG_ENABLED
	row("-d, --debug", "Debug (local stdout debugger).\n"),
	row("-b, --breakpoints", "Breakpoint list as source:line comma-separated pairs, no spaces (use %%20 instead).\n"),
	row("--ignore-error-breaks", "If debugger is connected, prevents sending error breakpoints.\n"),
	row("--profiling", "Enable profiling in the script debugger.\n"),
#endif
	row("--gpu-profile", "Show a GPU profile of the tasks that took the most time during frame rendering.\n"),
	row("--gpu-validation", "Enable graphics API validation layers for debugging.\n"),
#ifdef DEBUG_ENABLED
	row_for(Availability::DEBUG, "--gpu-abort", "Abort on graphics API usage errors (usually validation layer errors). May help see the problem if your system freezes.\n"),
#endif
	row("--generate-spirv-debug-info", "Generate SPIR-V debug information (Vulkan only). This allows source-level shader debugging with RenderDoc.\n"),
	row("--clear-shader-cache", "Clear the shader_cache directory at launch, so it's re-generated.\n"),
#if defined(DEBUG_ENABLED) || defined(DEV_ENABLED)
	row("--extra-gpu-memory-tracking", "Enables additional memory tracking (see class reference for `RenderingDevice.get_driver_and_device_memory_report()` and linked methods). Currently only implemented for Vulkan. Enabling this feature may cause crashes on some systems due to buggy drivers or bugs in the Vulkan Loader.\n"),
	row("--accurate-breadcrumbs", "Force barriers between breadcrumbs. Useful for narrowing down a command causing GPU resets. Currently only implemented for Vulkan.\n"),
#endif
#if defined(DEBUG_ENABLED) || defined(TOOLS_ENABLED)
	row("--remote-debug <uri>", "Remote debug (<protocol>://<host/IP>[:<port>], e.g. tcp://127.0.0.1:6007).\n"),
#endif
	row("--single-threaded-scene", "Force scene tree to run in single-threaded mode. Sub-thread groups are disabled and run on the main thread.\n"),
#ifdef DEBUG_ENABLED
	row_for(Availability::DEBUG, "--debug-collisions", "Show collision shapes when running the scene.\n"),
	row_for(Availability::DEBUG, "--debug-paths", "Show path lines when running the scene.\n"),
	row_for(Availability::DEBUG, "--debug-navigation", "Show navigation polygons when running the scene.\n"),
	row_for(Availability::DEBUG, "--debug-avoidance", "Show navigation avoidance debug visuals when running the scene.\n"),
	row_for(Availability::DEBUG, "--debug-stringnames", "Print all StringName allocations to stdout when the engine quits.\n"),
	row_for(Availability::DEBUG, "--debug-canvas-item-redraw", "Display a rectangle each time a canvas item requests a redraw (useful to troubleshoot low processor mode).\n"),
#endif
	row("--max-fps <fps>", "Set a maximum number of frames per second rendered (can be used to limit power usage). A value of 0 results in unlimited framerate.\n"),
	row("--frame-delay <ms>", "Simulate high CPU load (delay each frame by <ms> milliseconds). Do not use as a FPS limiter; use --max-fps instead.\n"),
	row("--time-scale <scale>", "Force time scale (higher values are faster, 1.0 is normal speed).\n"),
	row("--disable-vsync", "Forces disabling of vertical synchronization, even if enabled in the project settings. Does not override driver-level V-Sync enforcement.\n"),
	row("--disable-render-loop", "Disable render loop so rendering only occurs when called explicitly from script.\n"),
	row("--disable-crash-handler", "Disable crash handler when supported by the platform code.\n"),
	row("--fixed-fps <fps>", "Force a fixed number of frames per second. This setting disables real-time synchronization.\n"),
	row("--delta-smoothing <enable>", "Enable or disable frame delta smoothing [\"enable\", \"disable\"].\n"),
	row("--print-fps", "Print the frames per second to the stdout.\n"),
#ifdef TOOLS_ENABLED
	row_for(Availability::EDITOR, "--editor-pseudolocalization", "Enable pseudolocalization for the editor and the project manager.\n"),
	row_for(Availability::EDITOR, "--mcp --attach --project <folder>", "Relay an assistant's standard input and output to the open editor's live link.\n"),
#endif
#if defined(OVERRIDE_PATH_ENABLED) || defined(TESTS_ENABLED)
	title("Standalone tools"),
#endif // defined(OVERRIDE_PATH_ENABLED) || defined(TESTS_ENABLED)
#if defined(OVERRIDE_PATH_ENABLED)
	row_for(Availability::UNSAFE, "-s, --script <script>", "Run a script.\n"),
	row_for(Availability::UNSAFE, "--main-loop <main_loop_name>", "Run a MainLoop specified by its global class name.\n"),
	row_for(Availability::UNSAFE, "--check-only", "Only parse for errors and quit (use with --script).\n"),
#endif // defined(OVERRIDE_PATH_ENABLED)
#ifdef TOOLS_ENABLED
	row_for(Availability::EDITOR, "--import", "Starts the editor, waits for any resources to be imported, and then quits.\n"),
	row_for(Availability::EDITOR, "--export-release <preset> <path>", "Export the project in release mode using the given preset and output path. The preset name should match one defined in \"export_presets.cfg\".\n"),
	continuation("<path> should be absolute or relative to the project directory, and include the filename for the binary (e.g. \"builds/game.exe\").\n"),
	continuation("The target directory must exist.\n"),
	row_for(Availability::EDITOR, "--export-debug <preset> <path>", "Export the project in debug mode using the given preset and output path. See --export-release description for other considerations.\n"),
	row_for(Availability::EDITOR, "--export-pack <preset> <path>", "Export the project data only using the given preset and output path. The <path> extension determines whether it will be in PCK or ZIP format.\n"),
	row_for(Availability::EDITOR, "--export-patch <preset> <path>", "Export pack with changed files only. See --export-pack description for other considerations.\n"),
	row_for(Availability::EDITOR, "--patches <paths>", "List of patches to use with --export-patch. The list is comma-separated.\n"),
	row_for(Availability::EDITOR, "--install-android-build-template", "Install the Android build template. Used in conjunction with --export-release or --export-debug.\n"),
	row_for(Availability::EDITOR, "--doctool [path]", "Dump the engine API reference to the given <path> (defaults to current directory) in XML format, merging if existing files are found.\n"),
	row_for(Availability::EDITOR, "--no-docbase", "Disallow dumping the base types (used with --doctool).\n"),
	row_for(Availability::EDITOR, "--native-extension-docs", "Rather than dumping the engine API, generate API reference from all the NativeExtensions loaded in the current project (used with --doctool).\n"),
	row_for(Availability::EDITOR, "--dump-native-extension-interface", "Generate a NativeExtension header file \"native_extension_interface.h\" in the current folder. This file is the base file required to implement a NativeExtension.\n"),
	row_for(Availability::EDITOR, "--dump-native-extension-interface-json", "Generate a JSON dump of the NativeExtension interface named \"native_extension_interface.json\" in the current folder.\n"),
	row_for(Availability::EDITOR, "--dump-extension-api", "Generate a JSON dump of the Orblit API for NativeExtension bindings named \"extension_api.json\" in the current folder.\n"),
	row_for(Availability::EDITOR, "--dump-extension-api-with-docs", "Generate JSON dump of the Orblit API like the previous option, but including documentation.\n"),
	row_for(Availability::EDITOR, "--validate-extension-api <path>", "Validate an extension API file dumped (with one of the two previous options) from a previous version of the engine to ensure API compatibility.\n"),
	continuation("If incompatibilities or errors are detected, the exit code will be non-zero.\n"),
	row_for(Availability::EDITOR, "--benchmark", "Benchmark the run time and print it to console.\n"),
	row_for(Availability::EDITOR, "--benchmark-file <path>", "Benchmark the run time and save it to a given file in JSON format. The path should be absolute.\n"),
#endif // TOOLS_ENABLED
#ifdef TESTS_ENABLED
	row("--test [--help]", "Run unit tests. Use --test --help for more information.\n"),
#endif // TESTS_ENABLED
};

const char *badge_for(Availability in_availability) {
	switch (in_availability) {
		case Availability::EDITOR:
			return "\u001b[1;91mE";
		case Availability::DEBUG:
			return "\u001b[1;94mD";
		case Availability::UNSAFE:
			return "\u001b[1;93mX";
		case Availability::RELEASE:
			return "\u001b[1;92mR";
	}
	return " ";
}

// Pads the option first, because the padding would count the colour codes.
String color_option(const char *in_option) {
	return String(in_option).rpad(OPTION_COLUMN_WIDTH).replace("[", "\u001b[96m[").replace("]", "]\u001b[0m").replace("<", "\u001b[95m<").replace(">", ">\u001b[0m");
}

void print_row(const char *in_option, const char *in_description, Availability in_availability) {
	OS *os = OS::get_singleton();
	const CharString option = color_option(in_option).utf8();
	if (in_option[0] != '\0') {
		os->print("  \u001b[92m%s  %s\u001b[0m  %s", option.ptr(), badge_for(in_availability), in_description);
	} else {
		os->print("  \u001b[92m%s   \u001b[0m  \u001b[90m%s", option.ptr(), in_description);
	}
}

void print_title(const char *in_text) {
	OS::get_singleton()->print("\n\u001b[1;93m%s:\u001b[0m\n", in_text);
}

String quoted_audio_drivers() {
	String list;
	for (int i = 0; i < AudioDriverManager::get_driver_count(); i++) {
		list += String(i > 0 ? ", " : "") + "\"" + String(AudioDriverManager::get_driver(i)->get_name()) + "\"";
	}
	return list;
}

// Each display system with the rendering drivers it offers.
String quoted_display_systems() {
	String list;
	for (int i = 0; i < DisplaySystem::get_create_function_count(); i++) {
		list += String(i > 0 ? ", " : "") + "\"" + String(DisplaySystem::get_create_function_name(i)) + "\" (";
		const Vector<String> rendering_drivers = DisplaySystem::get_create_function_rendering_drivers(i);
		for (int j = 0; j < rendering_drivers.size(); j++) {
			list += String(j > 0 ? ", " : "") + "\"" + rendering_drivers[j] + "\"";
		}
		list += ")";
	}
	return list;
}

void print_driver_row(const HelpEntry &in_entry, const String &in_choices) {
	print_row(in_entry.option, in_entry.text, in_entry.availability);
	OS::get_singleton()->print("%s].\n", in_choices.utf8().get_data());
}

void print_entry(const HelpEntry &in_entry) {
	switch (in_entry.kind) {
		case EntryKind::TITLE:
			print_title(in_entry.text);
			break;
		case EntryKind::ROW:
			print_row(in_entry.option, in_entry.text, in_entry.availability);
			break;
		case EntryKind::CONTINUATION:
			print_row("", in_entry.text, in_entry.availability);
			break;
		case EntryKind::AUDIO_DRIVERS:
			print_driver_row(in_entry, quoted_audio_drivers());
			break;
		case EntryKind::DISPLAY_DRIVERS:
			print_driver_row(in_entry, quoted_display_systems());
			break;
	}
}

void print_option_legend() {
	OS *os = OS::get_singleton();
#if defined(TOOLS_ENABLED)
	print_title("Option legend (this build = editor)");
#elif defined(DEBUG_ENABLED)
	print_title("Option legend (this build = debug export template)");
#else
	print_title("Option legend (this build = release export template)");
#endif
	os->print("  \u001b[1;92mR\u001b[0m  Available in editor builds, debug export templates and release export templates.\n");
#ifdef DEBUG_ENABLED
	os->print("  \u001b[1;94mD\u001b[0m  Available in editor builds and debug export templates only.\n");
#endif
#if defined(OVERRIDE_PATH_ENABLED)
	os->print("  \u001b[1;93mX\u001b[0m  Only available in editor builds, and export templates compiled with `disable_path_overrides=false`.\n");
#endif
#ifdef TOOLS_ENABLED
	os->print("  \u001b[1;91mE\u001b[0m  Only available in editor builds.\n");
#endif
}

} // namespace

void Main::print_help(const char *in_binary) {
	OS *os = OS::get_singleton();
	print_header(true);
	os->print("\u001b[90m%s\u001b[0m\n", "Free and open source software under the terms of the MIT license.");
	os->print("\u001b[90m%s\u001b[0m\n", "(c) 2026-present Orblit Engine contributors.");

	print_title("Usage");
	os->print("  %s \u001b[96m[options] [path to \"project.orblit\" file]\u001b[0m\n", in_binary);

	print_option_legend();
	for (const HelpEntry &entry : HELP_ENTRIES) {
		print_entry(entry);
	}
	os->print("\n");
}
