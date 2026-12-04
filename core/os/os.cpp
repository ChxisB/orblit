/**************************************************************************/
/*  os.cpp                                                                */

#include "os.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/os/midi_driver.h"
#include "core/version_generated.gen.h"

#include <cstdarg>
#include <cstdio>

#ifdef MINGW_ENABLED
#define MINGW_STDTHREAD_REDUNDANCY_WARNING
#include <plugins/mingw-std-threads/mingw.thread.h>
#define THREADING_NAMESPACE mingw_stdthread
#else
#include <thread>
#define THREADING_NAMESPACE std
#endif

OS *OS::singleton = nullptr;
uint64_t OS::target_ticks = 0;

OS *OS::get_singleton() {
	return singleton;
}

bool OS::prefer_meta_over_ctrl() {
#if defined(MACOS_ENABLED) || defined(APPLE_EMBEDDED_ENABLED)
	return true;
#elif defined(WEB_ENABLED)
	return singleton->has_feature("web_macos") || singleton->has_feature("web_ios");
#else
	return false;
#endif
}

uint64_t OS::get_ticks_msec() const {
	return get_ticks_usec() / 1000ULL;
}

double OS::get_unix_time() const {
	return 0;
}

void OS::_set_logger(CompositeLogger *in_logger) {
	heap_delete(_logger);
	_logger = in_logger;
}

void OS::add_logger(Logger *in_logger) {
	if (!_logger) {
		Vector<Logger *> loggers;
		loggers.push_back(in_logger);
		_logger = heap_new(CompositeLogger(loggers));
	} else {
		_logger->add_logger(in_logger);
	}
}

String OS::get_identifier() const {
	return get_name().to_lower();
}

void OS::print_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify, Logger::ErrorType in_type_arg, const Vector<Ref<ScriptBacktrace>> &in_script_backtraces) {
	if (!_stderr_enabled) {
		return;
	}

	if (_logger) {
		_logger->log_error(in_function, in_file, in_line, in_code_arg, in_rationale, in_editor_notify, in_type_arg, in_script_backtraces);
	}
}

void OS::print(const char *in_format_arg, ...) {
	if (!_stdout_enabled) {
		return;
	}

	va_list argp;
	va_start(argp, in_format_arg);

	if (_logger) {
		_logger->logv(in_format_arg, argp, false);
	}

	va_end(argp);
}

void OS::print_rich(const char *in_format_arg, ...) {
	if (!_stdout_enabled) {
		return;
	}

	va_list argp;
	va_start(argp, in_format_arg);

	if (_logger) {
		_logger->logv(in_format_arg, argp, false);
	}

	va_end(argp);
}

void OS::printerr(const char *in_format_arg, ...) {
	if (!_stderr_enabled) {
		return;
	}

	va_list argp;
	va_start(argp, in_format_arg);

	if (_logger) {
		_logger->logv(in_format_arg, argp, true);
	}

	va_end(argp);
}

void OS::alert(const String &in_alert, const String &in_title) {
	fprintf(stderr, "%s: %s\n", in_title.utf8().get_data(), in_alert.utf8().get_data());
}

void OS::set_low_processor_usage_mode(bool in_enabled) {
	low_processor_usage_mode = in_enabled;
}

bool OS::is_in_low_processor_usage_mode() const {
	return low_processor_usage_mode;
}

void OS::set_low_processor_usage_mode_sleep_usec(int in_usec) {
	low_processor_usage_mode_sleep_usec = in_usec;
}

int OS::get_low_processor_usage_mode_sleep_usec() const {
	return low_processor_usage_mode_sleep_usec;
}

void OS::set_delta_smoothing(bool in_enabled) {
	_delta_smoothing_enabled = in_enabled;
}

bool OS::is_delta_smoothing_enabled() const {
	return _delta_smoothing_enabled;
}

String OS::get_executable_path() const {
	return _execpath;
}

int OS::get_process_id() const {
	return -1;
}

bool OS::is_stdout_verbose() const {
	return _verbose_stdout;
}

bool OS::is_stdout_debug_enabled() const {
	return _debug_stdout;
}

bool OS::is_stdout_enabled() const {
	return _stdout_enabled;
}

bool OS::is_stderr_enabled() const {
	return _stderr_enabled;
}

void OS::set_stdout_enabled(bool in_enabled) {
	_stdout_enabled = in_enabled;
}

void OS::set_stderr_enabled(bool in_enabled) {
	_stderr_enabled = in_enabled;
}

String OS::multibyte_to_string(const String &in_encoding, const PackedByteArray &in_array) const {
	return String();
}

PackedByteArray OS::string_to_multibyte(const String &in_encoding, const String &in_string_arg) const {
	return PackedByteArray();
}

int OS::get_exit_code() const {
	return _exit_code;
}

void OS::set_exit_code(int in_code_arg) {
	_exit_code = in_code_arg;
}

String OS::get_locale() const {
	return "en";
}

// Non-virtual helper to extract the 2 or 3-letter language code from
// `get_locale()` in a way that's consistent for all platforms.
String OS::get_locale_language() const {
	return get_locale().left(3).remove_char('_');
}

// Embedded PCK offset.
uint64_t OS::get_embedded_pck_offset() const {
	return 0;
}

// Default boot screen rect scale mode is "Keep Aspect Centered"
Rect2 OS::calculate_boot_screen_rect(const Size2 &in_window_size, const Size2 &in_imgrect_size) const {
	Rect2 screenrect;
	if (in_window_size.width > in_window_size.height) {
		// Scale horizontally.
		screenrect.size.y = in_window_size.height;
		screenrect.size.x = in_imgrect_size.x * in_window_size.height / in_imgrect_size.y;
		screenrect.position.x = (in_window_size.width - screenrect.size.x) / 2;
	} else {
		// Scale vertically.
		screenrect.size.x = in_window_size.width;
		screenrect.size.y = in_imgrect_size.y * in_window_size.width / in_imgrect_size.x;
		screenrect.position.y = (in_window_size.height - screenrect.size.y) / 2;
	}
	return screenrect;
}

// Helper function to ensure that a dir name/path will be valid on the OS
String OS::get_safe_dir_name(const String &in_dir_name, bool in_allow_paths) const {
	String safe_dir_name = in_dir_name;
	Vector<String> invalid_chars = String(": * ? \" < > |").split(" ");
	if (in_allow_paths) {
		// Dir separators are allowed, but disallow ".." to avoid going up the filesystem
		invalid_chars.push_back("..");
		safe_dir_name = safe_dir_name.replace_char('\\', '/').replace("//", "/").strip_edges();
	} else {
		invalid_chars.push_back("/");
		invalid_chars.push_back("\\");
		safe_dir_name = safe_dir_name.strip_edges();

		// These directory names are invalid.
		if (safe_dir_name == ".") {
			safe_dir_name = "dot";
		} else if (safe_dir_name == "..") {
			safe_dir_name = "twodots";
		}
	}

	for (int i = 0; i < invalid_chars.size(); i++) {
		safe_dir_name = safe_dir_name.replace(invalid_chars[i], "-");
	}

	// Trim trailing periods from the returned value as it's not valid for folder names on Windows.
	// This check is still applied on non-Windows platforms so the returned value is consistent across platforms.
	return safe_dir_name.rstrip(".");
}

// Path to data, config, cache, etc. OS-specific folders

// Get properly capitalized engine name for system paths
String OS::get_orblit_dir_name() const {
	// Default to lowercase, so only override when different case is needed
	return String(ORBLIT_VERSION_SHORT_NAME).to_lower();
}

// OS equivalent of XDG_DATA_HOME
String OS::get_data_path() const {
	return ".";
}

// OS equivalent of XDG_CONFIG_HOME
String OS::get_config_path() const {
	return ".";
}

// OS equivalent of XDG_CACHE_HOME
String OS::get_cache_path() const {
	return ".";
}

String OS::get_temp_path() const {
	return ".";
}

// Path to macOS .app bundle resources
String OS::get_bundle_resource_dir() const {
	return ".";
}

// Path to macOS .app bundle embedded icon (.icns file).
String OS::get_bundle_icon_path() const {
	return String();
}

// Name of macOS .app bundle embedded icon (Liquid Glass asset name).
String OS::get_bundle_icon_name() const {
	return String();
}

// OS specific path for user://
String OS::get_user_data_dir(const String &in_user_dir) const {
	return ".";
}

String OS::get_user_data_dir() const {
	String appname = get_safe_dir_name(GET_PROJECT_SETTING("application/config/name"));
	if (!appname.is_empty()) {
		bool use_custom_dir = GET_PROJECT_SETTING("application/config/use_custom_user_dir");
		if (use_custom_dir) {
			String custom_dir = get_safe_dir_name(GET_PROJECT_SETTING("application/config/custom_user_dir_name"), true);
			if (custom_dir.is_empty()) {
				custom_dir = appname;
			}
			return get_user_data_dir(custom_dir);
		} else {
			return get_user_data_dir(get_orblit_dir_name().path_join("app_userdata").path_join(appname));
		}
	} else {
		return get_user_data_dir(get_orblit_dir_name().path_join("app_userdata").path_join("[unnamed project]"));
	}
}

// Absolute path to res://
String OS::get_resource_dir() const {
	return ProjectSettings::get_singleton()->get_resource_path();
}

// Access system-specific dirs like Documents, Downloads, etc.
String OS::get_system_dir(SystemDir in_dir_arg, bool in_shared_storage) const {
	return ".";
}

String OS::expand_path(const String &in_path) const {
	return in_path;
}

void OS::create_lock_file() {
	if (Engine::get_singleton()->is_recovery_mode_hint()) {
		return;
	}

	String lock_file_path = get_user_data_dir().path_join(".recovery_mode_lock");
	Ref<FileAccess> lock_file = FileAccess::open(lock_file_path, FileAccess::WRITE);
	if (lock_file.is_valid()) {
		lock_file->close();
	}
}

void OS::remove_lock_file() {
	String lock_file_path = get_user_data_dir().path_join(".recovery_mode_lock");
	DirAccess::remove_absolute(lock_file_path);
}

Error OS::shell_open(const String &in_uri) {
	return ERR_UNAVAILABLE;
}

Error OS::shell_show_in_file_manager(String in_path, bool in_open_folder) {
	in_path = in_path.trim_prefix("file://");

	if (!DirAccess::dir_exists_absolute(in_path)) {
		in_path = in_path.get_base_dir();
	}

	in_path = String("file://") + in_path;

	return shell_open(in_path);
}
// implement these with the canvas?

uint64_t OS::get_static_memory_usage() const {
	return Memory::get_mem_usage();
}

uint64_t OS::get_static_memory_peak_usage() const {
	return Memory::get_mem_max_usage();
}

Error OS::set_cwd(const String &in_cwd) {
	return ERR_CANT_OPEN;
}

String OS::get_cwd() const {
	return ".";
}

Dictionary OS::get_memory_info() const {
	Dictionary meminfo;

	meminfo["physical"] = -1;
	meminfo["free"] = -1;
	meminfo["available"] = -1;
	meminfo["stack"] = -1;

	return meminfo;
}

void OS::yield() {
}

void OS::ensure_user_data_dir() {
	String dd = get_user_data_dir();
	if (DirAccess::exists(dd)) {
		return;
	}

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	Error err = da->make_dir_recursive(dd);
	RETURN_IF_MSG(err != OK, vformat("Error attempting to create data dir: %s.", dd));
}

String OS::get_model_name() const {
	return "GenericDevice";
}

void OS::set_cmdline(const char *in_execpath, const List<String> &in_args, const List<String> &in_user_args) {
	_execpath = String::utf8(in_execpath);
	_cmdline = in_args;
	_user_args = in_user_args;
}

String OS::get_unique_id() const {
	return "";
}

int OS::get_processor_count() const {
	return THREADING_NAMESPACE::thread::hardware_concurrency();
}

String OS::get_processor_name() const {
	return "";
}

void OS::set_has_server_feature_callback(HasServerFeatureCallback in_callback) {
	has_server_feature_callback = in_callback;
}

bool OS::has_feature(const String &in_feature) {
	// Feature tags are always lowercase for consistency.
	if (in_feature == get_identifier()) {
		return true;
	}

	if (in_feature == "movie") {
		return _writing_movie;
	}

#ifdef DEBUG_ENABLED
	if (in_feature == "debug") {
		return true;
	}
#endif // DEBUG_ENABLED

#ifdef TOOLS_ENABLED
	if (in_feature == "editor") {
		return true;
	}
	if (in_feature == "editor_hint") {
		return _in_editor;
	} else if (in_feature == "editor_runtime") {
		return !_in_editor;
	} else if (in_feature == "embedded_in_editor") {
		return _embedded_in_editor;
	}
#else
	if (in_feature == "template") {
		return true;
	}
#ifdef DEBUG_ENABLED
	if (in_feature == "template_debug") {
		return true;
	}
#else
	if (in_feature == "template_release" || in_feature == "release") {
		return true;
	}
#endif // DEBUG_ENABLED
#endif // TOOLS_ENABLED

#ifdef REAL_T_IS_DOUBLE
	if (in_feature == "double") {
		return true;
	}
#else
	if (in_feature == "single") {
		return true;
	}
#endif // REAL_T_IS_DOUBLE

	if (sizeof(void *) == 8 && in_feature == "64") {
		return true;
	}
	if (sizeof(void *) == 4 && in_feature == "32") {
		return true;
	}
#if defined(__x86_64) || defined(__x86_64__) || defined(__amd64__) || defined(__i386) || defined(__i386__) || defined(_M_IX86) || defined(_M_X64)
#if defined(__x86_64) || defined(__x86_64__) || defined(__amd64__) || defined(_M_X64)
#if defined(MACOS_ENABLED)
	if (in_feature == "universal") {
		return true;
	}
#endif
	if (in_feature == "x86_64") {
		return true;
	}
#elif defined(__i386) || defined(__i386__) || defined(_M_IX86)
	if (in_feature == "x86_32") {
		return true;
	}
#endif
	if (in_feature == "x86") {
		return true;
	}
#elif defined(__arm__) || defined(__aarch64__) || defined(_M_ARM) || defined(_M_ARM64)
#if defined(__aarch64__) || defined(_M_ARM64)
#if defined(MACOS_ENABLED)
	if (in_feature == "universal") {
		return true;
	}
#endif
	if (in_feature == "arm64") {
		return true;
	}
#elif defined(__arm__) || defined(_M_ARM)
	if (in_feature == "arm32") {
		return true;
	}
#endif
#if defined(__ARM_ARCH_7A__)
	if (in_feature == "armv7a" || in_feature == "armv7") {
		return true;
	}
#endif
#if defined(__ARM_ARCH_7S__)
	if (in_feature == "armv7s" || in_feature == "armv7") {
		return true;
	}
#endif
	if (in_feature == "arm") {
		return true;
	}
#elif defined(__riscv)
#if __riscv_xlen == 8
	if (in_feature == "rv64") {
		return true;
	}
#endif
	if (in_feature == "riscv") {
		return true;
	}
#elif defined(__powerpc__)
#if defined(__powerpc64__)
	if (in_feature == "ppc64") {
		return true;
	}
#endif
	if (in_feature == "ppc") {
		return true;
	}
#elif defined(__wasm__)
#if defined(__wasm64__)
	if (in_feature == "wasm64") {
		return true;
	}
#elif defined(__wasm32__)
	if (in_feature == "wasm32") {
		return true;
	}
#endif
	if (in_feature == "wasm") {
		return true;
	}
#elif defined(__loongarch64)
	if (in_feature == "loongarch64") {
		return true;
	}
#endif

#if defined(IOS_SIMULATOR) || defined(VISIONOS_SIMULATOR)
	if (in_feature == "simulator") {
		return true;
	}
#endif

	if (in_feature == "threads") {
#ifdef THREADS_ENABLED
		return true;
#else
		return false;
#endif
	}
	if (in_feature == "nothreads") {
#ifdef THREADS_ENABLED
		return false;
#else
		return true;
#endif
	}

	if (_check_internal_feature_support(in_feature)) {
		return true;
	}

	if (has_server_feature_callback && has_server_feature_callback(in_feature)) {
		return true;
	}

	if (ProjectSettings::get_singleton()->has_custom_feature(in_feature)) {
		return true;
	}

	return false;
}

bool OS::is_sandboxed() const {
	return false;
}

void OS::set_restart_on_exit(bool in_restart, const List<String> &in_restart_arguments) {
	restart_on_exit = in_restart;
	restart_commandline = in_restart_arguments;
}

bool OS::is_restart_on_exit_set() const {
	return restart_on_exit;
}

List<String> OS::get_restart_on_exit_arguments() const {
	return List<String>(restart_commandline);
}

PackedStringArray OS::get_connected_midi_inputs() {
	if (MIDIDriver::get_singleton()) {
		return MIDIDriver::get_singleton()->get_connected_inputs();
	}

	PackedStringArray list;
	RETURN_VALUE_AFTER_ERROR_MSG(list, vformat("MIDI input isn't supported on %s.", OS::get_singleton()->get_name()));
}

void OS::open_midi_inputs() {
	if (MIDIDriver::get_singleton()) {
		MIDIDriver::get_singleton()->open();
	} else {
		PRINT_ERROR(vformat("MIDI input isn't supported on %s.", OS::get_singleton()->get_name()));
	}
}

void OS::close_midi_inputs() {
	if (MIDIDriver::get_singleton()) {
		MIDIDriver::get_singleton()->close();
	} else {
		PRINT_ERROR(vformat("MIDI input isn't supported on %s.", OS::get_singleton()->get_name()));
	}
}

uint64_t OS::get_frame_delay(bool in_can_draw) const {
	const uint32_t frame_delay = Engine::get_singleton()->get_frame_delay();

	// Add a dynamic frame delay to decrease CPU/GPU usage. This takes the
	// previous frame time into account for a smoother result.
	uint64_t dynamic_delay = 0;
	if (is_in_low_processor_usage_mode() || !in_can_draw) {
		dynamic_delay = get_low_processor_usage_mode_sleep_usec();
	}
	const int max_fps = Engine::get_singleton()->get_max_fps();
	if (max_fps > 0 && !Engine::get_singleton()->is_editor_hint()) {
		// Override the low processor usage mode sleep delay if the target FPS is lower.
		dynamic_delay = MAX(dynamic_delay, (uint64_t)(1000000 / max_fps));
	}

	return frame_delay + dynamic_delay;
}

void OS::add_frame_delay(bool in_can_draw, bool in_wake_for_events) {
	const uint32_t frame_delay = Engine::get_singleton()->get_frame_delay();
	if (frame_delay) {
		// Add fixed frame delay to decrease CPU/GPU usage. This doesn't take
		// the actual frame time into account.
		// Due to the high fluctuation of the actual sleep duration, it's not recommended
		// to use this as a FPS limiter.
		delay_usec(frame_delay * 1000);
	}

	// Add a dynamic frame delay to decrease CPU/GPU usage. This takes the
	// previous frame time into account for a smoother result.
	uint64_t dynamic_delay = 0;
	if (is_in_low_processor_usage_mode() || !in_can_draw) {
		dynamic_delay = get_low_processor_usage_mode_sleep_usec();
	}
	const int max_fps = Engine::get_singleton()->get_max_fps();
	if (max_fps > 0 && !Engine::get_singleton()->is_editor_hint()) {
		// Override the low processor usage mode sleep delay if the target FPS is lower.
		dynamic_delay = MAX(dynamic_delay, (uint64_t)(1000000 / max_fps));
	}

	if (dynamic_delay > 0) {
		target_ticks += dynamic_delay;
		uint64_t current_ticks = get_ticks_usec();

		if (current_ticks < target_ticks) {
			delay_usec(target_ticks - current_ticks);
		}

		current_ticks = get_ticks_usec();
		target_ticks = MIN(MAX(target_ticks, current_ticks - dynamic_delay), current_ticks + dynamic_delay);
	}
}

Error OS::setup_remote_filesystem(const String &in_server_host, int in_port_arg, const String &in_password, String &out_project_path) {
	return default_rfs.synchronize_with_server(in_server_host, in_port_arg, in_password, out_project_path);
}

OS::PreferredTextureFormat OS::get_preferred_texture_format() const {
#if defined(__arm__) || defined(__aarch64__) || defined(_M_ARM) || defined(_M_ARM64)
	return PREFERRED_TEXTURE_FORMAT_ETC2_ASTC; // By rule, ARM hardware uses ETC texture compression.
#elif defined(__x86_64__) || defined(_M_X64) || defined(i386) || defined(__i386__) || defined(__i386) || defined(_M_IX86)
	return PREFERRED_TEXTURE_FORMAT_S3TC_BPTC; // By rule, X86 hardware prefers S3TC and derivatives.
#else
	return PREFERRED_TEXTURE_FORMAT_S3TC_BPTC; // Override in platform if needed.
#endif
}

void OS::set_use_benchmark(bool in_use_benchmark) {
	use_benchmark = in_use_benchmark;
}

bool OS::is_use_benchmark_set() {
	return use_benchmark;
}

void OS::set_benchmark_file(const String &in_benchmark_file) {
	benchmark_file = in_benchmark_file;
}

String OS::get_benchmark_file() {
	return benchmark_file;
}

void OS::benchmark_begin_measure(const String &in_context_arg, const String &in_what) {
#ifdef TOOLS_ENABLED
	Pair<String, String> mark_key(in_context_arg, in_what);
	RETURN_IF_MSG(benchmark_marks_from.has(mark_key), vformat("Benchmark key '%s:%s' already exists.", in_context_arg, in_what));

	benchmark_marks_from[mark_key] = OS::get_singleton()->get_ticks_usec();
#endif
}
void OS::benchmark_end_measure(const String &in_context_arg, const String &in_what) {
#ifdef TOOLS_ENABLED
	Pair<String, String> mark_key(in_context_arg, in_what);
	RETURN_IF_MSG(!benchmark_marks_from.has(mark_key), vformat("Benchmark key '%s:%s' doesn't exist.", in_context_arg, in_what));

	uint64_t total = OS::get_singleton()->get_ticks_usec() - benchmark_marks_from[mark_key];
	double total_f = double(total) / double(1000000);
	benchmark_marks_final[mark_key] = total_f;
#endif
}

void OS::benchmark_dump() {
#ifdef TOOLS_ENABLED
	if (!use_benchmark) {
		return;
	}

	if (!benchmark_file.is_empty()) {
		Ref<FileAccess> f = FileAccess::open(benchmark_file, FileAccess::WRITE);
		if (f.is_valid()) {
			Dictionary benchmark_marks;
			for (const KeyValue<Pair<String, String>, double> &E : benchmark_marks_final) {
				const String mark_key = vformat("[%s] %s", E.key.first, E.key.second);
				benchmark_marks[mark_key] = E.value;
			}

			Ref<JSON> json;
			json.instantiate();
			f->store_string(json->stringify(benchmark_marks, "\t", false, true));
		}
	} else {
		HashMap<String, String> results;
		for (const KeyValue<Pair<String, String>, double> &E : benchmark_marks_final) {
			if (E.key.first == "Startup" && !results.has(E.key.first)) {
				results.insert(E.key.first, "", true); // Hack to make sure "Startup" always comes first.
			}

			results[E.key.first] += vformat("\t\t- %s: %.3f msec.\n", E.key.second, (E.value * 1000));
		}

		print_line("BENCHMARK:");
		for (const KeyValue<String, String> &E : results) {
			print_line(vformat("\t[%s]\n%s", E.key, E.value));
		}
	}
#endif
}

OS::OS() {
	singleton = this;

	Vector<Logger *> loggers;
	loggers.push_back(heap_new(StdLogger));
	_set_logger(heap_new(CompositeLogger(loggers)));
}

OS::~OS() {
	heap_delete(_logger);
	_logger = nullptr;
	OS::target_ticks = 0;
	singleton = nullptr;
}
