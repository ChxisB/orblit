/**************************************************************************/
/*  os_unix.cpp                                                           */

#include "os_unix.h"

#ifdef UNIX_ENABLED

#include "backends/unix/dir_access_unix.h"
#include "backends/unix/file_access_unix.h"
#include "backends/unix/file_access_unix_pipe.h"
#include "backends/unix/os_unix_memory.h"
#include "backends/unix/os_unix_paths.h"
#include "backends/unix/os_unix_stdio.h"
#include "backends/unix/os_unix_text.h"
#include "backends/unix/thread_posix.h"
#include "core/debugger/engine_debugger.h"
#include "core/debugger/script_debugger.h"

#ifndef UNIX_SOCKET_UNAVAILABLE
#include "backends/unix/ip_unix.h"
#include "backends/unix/net_socket_unix.h"
#endif

#include <dlfcn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#include <cstdlib>

#ifndef RTLD_DEEPBIND
#define RTLD_DEEPBIND 0
#endif

// DEEPBIND lets a library prefer its own symbols. Sanitizer runtimes do not allow it.
#ifdef ASAN_ENABLED
static constexpr int library_open_mode = RTLD_NOW;
#else
static constexpr int library_open_mode = RTLD_NOW | RTLD_DEEPBIND;
#endif

static struct sigaction previous_interrupt_action;

static void on_interrupt(int in_signal) {
	if (!EngineDebugger::is_active()) {
		return;
	}

	ScriptDebugger *debugger = EngineDebugger::get_script_debugger();
	debugger->set_depth(-1);
	debugger->set_lines_left(1);

	// Pass the signal on to the handler that was installed before ours.
	const auto previous = previous_interrupt_action.sa_handler;
	if (previous && previous != SIG_IGN && previous != SIG_DFL) {
		previous(in_signal);
	}
}

void OS_Unix::initialize_debugging() {
	if (!EngineDebugger::is_active()) {
		return;
	}
	struct sigaction action;
	memset(&action, 0, sizeof(action));
	action.sa_handler = on_interrupt;
	sigaction(SIGINT, &action, &previous_interrupt_action);
}

int OS_Unix::unix_initialize_audio(int in_audio_driver) {
	return 0;
}

void OS_Unix::initialize_core() {
#ifdef THREADS_ENABLED
	init_thread_posix();
#endif

	for (const FileAccess::AccessType type : { FileAccess::ACCESS_RESOURCES, FileAccess::ACCESS_USERDATA, FileAccess::ACCESS_FILESYSTEM }) {
		FileAccess::make_default<FileAccessUnix>(type);
	}
	FileAccess::make_default<FileAccessUnixPipe>(FileAccess::ACCESS_PIPE);
	for (const DirAccess::AccessType type : { DirAccess::ACCESS_RESOURCES, DirAccess::ACCESS_USERDATA, DirAccess::ACCESS_FILESYSTEM }) {
		DirAccess::make_default<DirAccessUnix>(type);
	}

#ifndef UNIX_SOCKET_UNAVAILABLE
	NetSocketUnix::make_default();
	IPUnix::make_default();
#endif

	ticks_clock.start();
}

void OS_Unix::finalize_core() {
#ifndef UNIX_SOCKET_UNAVAILABLE
	NetSocketUnix::cleanup();
#endif
}

Vector<String> OS_Unix::get_video_adapter_driver_info() const {
	return Vector<String>();
}

String OS_Unix::get_stdin_string(int64_t in_buffer_size) {
	Vector<uint8_t> buffer;
	buffer.resize(in_buffer_size);
	char *text = reinterpret_cast<char *>(buffer.ptrw());
	if (fgets(text, buffer.size(), stdin) == nullptr) {
		return String();
	}
	return String::utf8(text).replace("\r\n", "\n").rstrip("\n");
}

PackedByteArray OS_Unix::get_stdin_buffer(int64_t in_buffer_size) {
	Vector<uint8_t> buffer;
	buffer.resize(in_buffer_size);
	const size_t count = fread(buffer.ptrw(), 1, buffer.size(), stdin);
	if (count == 0) {
		return PackedByteArray();
	}
	buffer.resize(count);
	return buffer;
}

OS_Unix::StdHandleType OS_Unix::get_stdin_type() const {
	return unix_std_handle_type(stdin);
}

OS_Unix::StdHandleType OS_Unix::get_stdout_type() const {
	return unix_std_handle_type(stdout);
}

OS_Unix::StdHandleType OS_Unix::get_stderr_type() const {
	return unix_std_handle_type(stderr);
}

String OS_Unix::get_name() const {
	return "Unix";
}

String OS_Unix::get_distribution_name() const {
	return "";
}

String OS_Unix::get_version() const {
	return "";
}

String OS_Unix::get_temp_path() const {
	return "/tmp";
}

double OS_Unix::get_unix_time() const {
	return unix_epoch_seconds();
}

OS::DateTime OS_Unix::get_datetime(bool in_utc) const {
	const time_t now = time(nullptr);
	tm parts;
	if (in_utc) {
		gmtime_r(&now, &parts);
	} else {
		localtime_r(&now, &parts);
	}
	return unix_datetime(parts);
}

OS::TimeZoneInfo OS_Unix::get_time_zone_info() const {
	const time_t now = time(nullptr);
	tm local;
	localtime_r(&now, &local);
	return unix_time_zone(local);
}

void OS_Unix::delay_usec(uint32_t in_usec) const {
	unix_sleep_usec(in_usec);
}

uint64_t OS_Unix::get_ticks_usec() const {
	return ticks_clock.elapsed_usec();
}

Dictionary OS_Unix::get_memory_info() const {
	return unix_memory_info();
}

String OS_Unix::multibyte_to_string(const String &in_encoding, const PackedByteArray &in_array) const {
	RETURN_VALUE_IF_MSG(!converter.is_usable(), String(), "Conversion failed: Unable to load libiconv");

	LocalVector<char> text;
	if (!converter.to_utf8(in_encoding, in_array, text)) {
		return String();
	}
	return String::utf8(text.ptr(), text.size());
}

PackedByteArray OS_Unix::string_to_multibyte(const String &in_encoding, const String &in_string_arg) const {
	RETURN_VALUE_IF_MSG(!converter.is_usable(), PackedByteArray(), "Conversion failed: Unable to load libiconv");

	PackedByteArray bytes;
	if (!converter.from_utf8(in_encoding, in_string_arg, bytes)) {
		return PackedByteArray();
	}
	return bytes;
}

Dictionary OS_Unix::execute_with_pipe(const String &in_path, const List<String> &in_arguments, bool in_blocking) {
#ifdef __EMSCRIPTEN__
	// The code is left out to avoid undefined references. The virtual call goes to OS_Web.
	RETURN_VALUE_AFTER_ERROR(Dictionary());
#else
	UnixStdioPipes pipes;
	if (!pipes.open_all()) {
		RETURN_VALUE_AFTER_ERROR(Dictionary());
	}

	UnixArguments arguments(in_path, in_arguments);
	UnixSpawnOptions options;
	options.new_session = true;
	options.pipes = &pipes;
	const pid_t pid = unix_spawn(arguments, options);
	if (pid < 0) {
		pipes.close_all();
		RETURN_VALUE_AFTER_ERROR(Dictionary());
	}

	// The child has its own copy of these ends.
	::close(pipes.input[0]);
	::close(pipes.output[1]);
	::close(pipes.error[1]);

	Ref<FileAccessUnixPipe> main_pipe;
	main_pipe.instantiate();
	main_pipe->open_existing(pipes.output[0], pipes.input[1], in_blocking);

	Ref<FileAccessUnixPipe> error_pipe;
	error_pipe.instantiate();
	error_pipe->open_existing(pipes.error[0], -1, in_blocking);

	child_table.add(pid);

	Dictionary result;
	result["stdio"] = main_pipe;
	result["stderr"] = error_pipe;
	result["pid"] = pid;
	return result;
#endif
}

Error OS_Unix::execute(const String &in_path, const List<String> &in_arguments, String *out_pipe_arg, int *out_exitcode, bool read_stderr, Mutex *in_pipe_mutex, bool in_open_console) {
#ifdef __EMSCRIPTEN__
	// The code is left out to avoid undefined references. The virtual call goes to OS_Web.
	RETURN_VALUE_AFTER_ERROR(ERR_BUG);
#else
	if (out_pipe_arg) {
		return unix_capture_output(unix_shell_command(in_path, in_arguments, read_stderr), *out_pipe_arg, in_pipe_mutex, out_exitcode);
	}

	UnixArguments arguments(in_path, in_arguments);
	const pid_t pid = unix_spawn(arguments, UnixSpawnOptions());
	RETURN_VALUE_IF(pid < 0, ERR_CANT_FORK);

	int status = 0;
	const int wait_error = unix_wait_for_child(pid, &status, 0);
	if (out_exitcode) {
		*out_exitcode = WIFEXITED(status) ? WEXITSTATUS(status) : status;
	}
	return wait_error ? FAILED : OK;
#endif
}

Error OS_Unix::create_process(const String &in_path, const List<String> &in_arguments, ProcessID *out_child_id, bool in_open_console) {
#ifdef __EMSCRIPTEN__
	// The code is left out to avoid undefined references. The virtual call goes to OS_Web.
	RETURN_VALUE_AFTER_ERROR(ERR_BUG);
#else
	UnixArguments arguments(in_path, in_arguments);
	UnixSpawnOptions options;
	options.new_session = true;
	const pid_t pid = unix_spawn(arguments, options);
	RETURN_VALUE_IF(pid < 0, ERR_CANT_FORK);

	child_table.add(pid);
	if (out_child_id) {
		*out_child_id = pid;
	}
	return OK;
#endif
}

Error OS_Unix::kill(const ProcessID &in_pid) {
	if (::kill(in_pid, SIGKILL) != 0) {
		return ERR_INVALID_PARAMETER;
	}
	// Collecting the status keeps the child from staying a zombie.
	int status;
	unix_wait_for_child(in_pid, &status, 0);
	return OK;
}

int OS_Unix::get_process_id() const {
	return getpid();
}

bool OS_Unix::is_process_running(const ProcessID &in_pid) const {
	return child_table.is_running(in_pid);
}

int OS_Unix::get_process_exit_code(const ProcessID &in_pid) const {
	return child_table.exit_code(in_pid);
}

String OS_Unix::get_locale() const {
	if (!has_environment("LANG")) {
		return "en";
	}
	// The encoding is dropped, so "en_US.UTF-8" becomes "en_US".
	const String language = get_environment("LANG");
	const int dot = language.find_char('.');
	return dot == -1 ? language : language.substr(0, dot);
}

// Tries the path as given, then the executable folder, then the "lib" folder beside it.
static String locate_library(const OS &in_os, const String &in_path) {
	String path = in_path;
	if (FileAccess::exists(path) && path.is_relative_path()) {
		// dlopen reads a name without a slash as a library name and searches the
		// system folders for it, so a relative path needs the leading "./".
		path = "./" + path;
	}
	if (FileAccess::exists(path)) {
		return path;
	}

	const String executable_folder = in_os.get_executable_path().get_base_dir();
	path = executable_folder.path_join(in_path.get_file());
	if (FileAccess::exists(path)) {
		return path;
	}
	return executable_folder.path_join("../lib").path_join(in_path.get_file());
}

Error OS_Unix::open_dynamic_library(const String &in_path, void *&in_library_handle, NativeExtensionData *in_data_arg) {
	const String path = locate_library(*this, in_path);
	RETURN_VALUE_IF_MSG(!FileAccess::exists(path), ERR_FILE_NOT_FOUND, vformat("Can't open dynamic library, file not found: '%s'.", in_path));

	in_library_handle = dlopen(path.utf8().get_data(), library_open_mode);
	RETURN_VALUE_IF_NULL_MSG(in_library_handle, ERR_CANT_OPEN, vformat("Can't open dynamic library: %s. Error: %s.", in_path, dlerror()));

	if (in_data_arg != nullptr && in_data_arg->out_resolved_path != nullptr) {
		*in_data_arg->out_resolved_path = path;
	}
	return OK;
}

Error OS_Unix::close_dynamic_library(void *in_library_handle) {
	return dlclose(in_library_handle) ? FAILED : OK;
}

Error OS_Unix::get_dynamic_library_symbol_handle(void *in_library_handle, const String &in_name_arg, void *&in_symbol_handle, bool in_optional) {
	dlerror(); // An earlier failure would otherwise be read as ours.
	in_symbol_handle = dlsym(in_library_handle, in_name_arg.utf8().get_data());

	const char *error = dlerror();
	if (error == nullptr) {
		return OK;
	}
	RETURN_VALUE_IF_MSG(!in_optional, ERR_CANT_RESOLVE, "Can't resolve symbol " + in_name_arg + ". Error: " + error + ".");
	return ERR_CANT_RESOLVE;
}

Error OS_Unix::set_cwd(const String &in_cwd) {
	return chdir(in_cwd.utf8().get_data()) == 0 ? OK : ERR_CANT_OPEN;
}

String OS_Unix::get_cwd() const {
	String directory;
	RETURN_VALUE_IF(!unix_read_working_directory(directory), ".");
	return directory;
}

bool OS_Unix::has_environment(const String &in_var_arg) const {
	return getenv(in_var_arg.utf8().get_data()) != nullptr;
}

String OS_Unix::get_environment(const String &in_var_arg) const {
	const char *value = getenv(in_var_arg.utf8().get_data());
	return value == nullptr ? String() : unix_text_from_bytes(value);
}

// The environment cannot hold an empty name or one with an equals sign.
static bool is_variable_name_valid(const String &in_name) {
	RETURN_VALUE_IF_MSG(in_name.is_empty() || in_name.contains_char('='), false, vformat("Invalid environment variable name '%s', cannot be empty or include '='.", in_name));
	return true;
}

void OS_Unix::set_environment(const String &in_var_arg, const String &in_value) const {
	if (!is_variable_name_valid(in_var_arg)) {
		return;
	}
	const bool overwrite = true;
	const int error = setenv(in_var_arg.utf8().get_data(), in_value.utf8().get_data(), overwrite);
	RETURN_IF_MSG(error != 0, vformat("Failed setting environment variable '%s', the system is out of memory.", in_var_arg));
}

void OS_Unix::unset_environment(const String &in_var_arg) const {
	if (is_variable_name_valid(in_var_arg)) {
		unsetenv(in_var_arg.utf8().get_data());
	}
}

String OS_Unix::get_user_data_dir(const String &in_user_dir) const {
	return get_data_path().path_join(in_user_dir);
}

String OS_Unix::get_executable_path() const {
	String path;
	return unix_read_executable_path(path) ? path : OS::get_executable_path();
}

String OS_Unix::expand_path(const String &in_path) const {
	return unix_expand_path(*this, in_path);
}

OS_Unix::OS_Unix() {
	Vector<Logger *> loggers;
	loggers.push_back(heap_new(UnixTerminalLogger));
	_set_logger(heap_new(CompositeLogger(loggers)));
}

#endif // UNIX_ENABLED
