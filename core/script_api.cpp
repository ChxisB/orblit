/**************************************************************************/
/*  script_api.cpp                                                        */

#include "script_api.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/crypto/crypto_core.h"
#include "core/debugger/engine_debugger.h"
#include "core/debugger/script_debugger.h"
#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "core/math/geometry_planar.h"
#include "core/math/geometry_spatial.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/os/main_loop.h"
#include "core/os/os.h"
#include "core/os/process_id.h"
#include "core/os/thread_safe.h"
#include "core/variant/typed_array.h"

namespace ScriptApi {

////// ResourceLoader //////

Error ResourceLoader::load_threaded_request(const String &in_path, const String &in_type_hint, bool in_use_sub_threads, CacheMode in_cache_mode) {
	return ::ResourceLoader::load_threaded_request(in_path, in_type_hint, in_use_sub_threads, ResourceFormatLoader::CacheMode(in_cache_mode));
}

ResourceLoader::ThreadLoadStatus ResourceLoader::load_threaded_get_status(const String &in_path, Array out_progress) {
	// Progress being the default array indicates the user hasn't requested for it to be computed.
	// Default array should never be modified, it causes the hash of the method to change.
	const bool return_progress = !ClassRegistry::is_default_array_arg(out_progress);
	float progress = 0;
	::ResourceLoader::ThreadLoadStatus tls = ::ResourceLoader::load_threaded_get_status(in_path, return_progress ? &progress : nullptr);
	if (return_progress) {
		out_progress.resize(1);
		out_progress[0] = progress;
	}
	return (ThreadLoadStatus)tls;
}

Ref<Resource> ResourceLoader::load_threaded_get(const String &in_path) {
	Error error;
	Ref<Resource> res = ::ResourceLoader::load_threaded_get(in_path, &error);
	return res;
}

Ref<Resource> ResourceLoader::load(const String &in_path, const String &in_type_hint, CacheMode in_cache_mode) {
	Error err = OK;
	Ref<Resource> ret = ::ResourceLoader::load(in_path, in_type_hint, ResourceFormatLoader::CacheMode(in_cache_mode), &err);

	RETURN_VALUE_IF_MSG(err != OK, ret, vformat("Error loading resource: '%s'.", in_path));
	return ret;
}

Vector<String> ResourceLoader::get_recognized_extensions_for_type(const String &in_type_arg) {
	List<String> exts;
	::ResourceLoader::get_recognized_extensions_for_type(in_type_arg, &exts);
	Vector<String> ret;
	for (const String &E : exts) {
		ret.push_back(E);
	}

	return ret;
}

void ResourceLoader::add_resource_format_loader(RequiredParam<ResourceFormatLoader> in_format_loader, bool in_at_front) {
	EXTRACT_PARAM_OR_FAIL(format_loader, in_format_loader);
	::ResourceLoader::add_resource_format_loader(format_loader, in_at_front);
}

void ResourceLoader::remove_resource_format_loader(RequiredParam<ResourceFormatLoader> in_format_loader) {
	EXTRACT_PARAM_OR_FAIL(format_loader, in_format_loader);
	::ResourceLoader::remove_resource_format_loader(format_loader);
}

void ResourceLoader::set_abort_on_missing_resources(bool in_abort) {
	::ResourceLoader::set_abort_on_missing_resources(in_abort);
}

PackedStringArray ResourceLoader::get_dependencies(const String &in_path) {
	List<String> deps;
	::ResourceLoader::get_dependencies(in_path, &deps);

	PackedStringArray ret;
	for (const String &E : deps) {
		ret.push_back(E);
	}

	return ret;
}

bool ResourceLoader::has_cached(const String &in_path) {
	String local_path = ::ResourceLoader::_validate_local_path(in_path);
	return ResourceCache::has(local_path);
}

Ref<Resource> ResourceLoader::get_cached_ref(const String &in_path) {
	String local_path = ::ResourceLoader::_validate_local_path(in_path);
	return ResourceCache::get_ref(local_path);
}

bool ResourceLoader::exists(const String &in_path, const String &in_type_hint) {
	return ::ResourceLoader::exists(in_path, in_type_hint);
}

ResourceUID::ID ResourceLoader::get_resource_uid(const String &in_path) {
	return ::ResourceLoader::get_resource_uid(in_path);
}

String ResourceLoader::get_resource_type(const String &in_path) {
	return ::ResourceLoader::get_resource_type(in_path);
}

Vector<String> ResourceLoader::list_directory(const String &in_directory) {
	return ::ResourceLoader::list_directory(in_directory);
}

void ResourceLoader::register_members() {
	ClassRegistry::bind_method(D_METHOD("load_threaded_request", "path", "type_hint", "use_sub_threads", "cache_mode"), &ResourceLoader::load_threaded_request, DEFVAL(""), DEFVAL(false), DEFVAL(CACHE_MODE_REUSE));
	ClassRegistry::bind_method(D_METHOD("load_threaded_get_status", "path", "progress"), &ResourceLoader::load_threaded_get_status, DEFVAL_ARRAY);
	ClassRegistry::bind_method(D_METHOD("load_threaded_get", "path"), &ResourceLoader::load_threaded_get);

	ClassRegistry::bind_method(D_METHOD("load", "path", "type_hint", "cache_mode"), &ResourceLoader::load, DEFVAL(""), DEFVAL(CACHE_MODE_REUSE));
	ClassRegistry::bind_method(D_METHOD("get_recognized_extensions_for_type", "type"), &ResourceLoader::get_recognized_extensions_for_type);
	ClassRegistry::bind_method(D_METHOD("add_resource_format_loader", "format_loader", "at_front"), &ResourceLoader::add_resource_format_loader, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("remove_resource_format_loader", "format_loader"), &ResourceLoader::remove_resource_format_loader);
	ClassRegistry::bind_method(D_METHOD("set_abort_on_missing_resources", "abort"), &ResourceLoader::set_abort_on_missing_resources);
	ClassRegistry::bind_method(D_METHOD("get_dependencies", "path"), &ResourceLoader::get_dependencies);
	ClassRegistry::bind_method(D_METHOD("has_cached", "path"), &ResourceLoader::has_cached);
	ClassRegistry::bind_method(D_METHOD("get_cached_ref", "path"), &ResourceLoader::get_cached_ref);
	ClassRegistry::bind_method(D_METHOD("exists", "path", "type_hint"), &ResourceLoader::exists, DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("get_resource_uid", "path"), &ResourceLoader::get_resource_uid);
	ClassRegistry::bind_method(D_METHOD("get_resource_type", "path"), &ResourceLoader::get_resource_type);
	ClassRegistry::bind_method(D_METHOD("list_directory", "directory_path"), &ResourceLoader::list_directory);

	BIND_ENUM_VALUE(THREAD_LOAD_INVALID_RESOURCE);
	BIND_ENUM_VALUE(THREAD_LOAD_IN_PROGRESS);
	BIND_ENUM_VALUE(THREAD_LOAD_FAILED);
	BIND_ENUM_VALUE(THREAD_LOAD_LOADED);

	BIND_ENUM_VALUE(CACHE_MODE_IGNORE);
	BIND_ENUM_VALUE(CACHE_MODE_REUSE);
	BIND_ENUM_VALUE(CACHE_MODE_REPLACE);
	BIND_ENUM_VALUE(CACHE_MODE_IGNORE_DEEP);
	BIND_ENUM_VALUE(CACHE_MODE_REPLACE_DEEP);
}

////// ResourceSaver //////

Error ResourceSaver::save(RequiredParam<Resource> in_resource, const String &in_path, BitField<SaverFlags> in_flags_arg) {
	return ::ResourceSaver::save(in_resource, in_path, in_flags_arg);
}

Error ResourceSaver::set_uid(const String &in_path, ResourceUID::ID in_uid) {
	return ::ResourceSaver::set_uid(in_path, in_uid);
}

Vector<String> ResourceSaver::get_recognized_extensions(RequiredParam<Resource> in_resource) {
	EXTRACT_PARAM_OR_FAIL_V(resource, in_resource, Vector<String>());
	List<String> exts;
	::ResourceSaver::get_recognized_extensions(resource, &exts);
	Vector<String> ret;
	for (const String &E : exts) {
		ret.push_back(E);
	}
	return ret;
}

void ResourceSaver::add_resource_format_saver(RequiredParam<ResourceFormatSaver> in_format_saver, bool in_at_front) {
	EXTRACT_PARAM_OR_FAIL(format_saver, in_format_saver);
	::ResourceSaver::add_resource_format_saver(format_saver, in_at_front);
}

void ResourceSaver::remove_resource_format_saver(RequiredParam<ResourceFormatSaver> in_format_saver) {
	EXTRACT_PARAM_OR_FAIL(format_saver, in_format_saver);
	::ResourceSaver::remove_resource_format_saver(format_saver);
}

ResourceUID::ID ResourceSaver::get_resource_id_for_path(const String &in_path, bool in_generate) {
	return ::ResourceSaver::get_resource_id_for_path(in_path, in_generate);
}

void ResourceSaver::register_members() {
	ClassRegistry::bind_method(D_METHOD("save", "resource", "path", "flags"), &ResourceSaver::save, DEFVAL(""), DEFVAL((uint32_t)FLAG_NONE));
	ClassRegistry::bind_method(D_METHOD("set_uid", "resource", "uid"), &ResourceSaver::set_uid);
	ClassRegistry::bind_method(D_METHOD("get_recognized_extensions", "type"), &ResourceSaver::get_recognized_extensions);
	ClassRegistry::bind_method(D_METHOD("add_resource_format_saver", "format_saver", "at_front"), &ResourceSaver::add_resource_format_saver, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("remove_resource_format_saver", "format_saver"), &ResourceSaver::remove_resource_format_saver);
	ClassRegistry::bind_method(D_METHOD("get_resource_id_for_path", "path", "generate"), &ResourceSaver::get_resource_id_for_path, DEFVAL(false));

	BIND_FLAG_VALUE(FLAG_NONE);
	BIND_FLAG_VALUE(FLAG_RELATIVE_PATHS);
	BIND_FLAG_VALUE(FLAG_BUNDLE_RESOURCES);
	BIND_FLAG_VALUE(FLAG_CHANGE_PATH);
	BIND_FLAG_VALUE(FLAG_OMIT_EDITOR_PROPERTIES);
	BIND_FLAG_VALUE(FLAG_SAVE_BIG_ENDIAN);
	BIND_FLAG_VALUE(FLAG_COMPRESS);
	BIND_FLAG_VALUE(FLAG_REPLACE_SUBRESOURCE_PATHS);
}

////// Logger ///////

void Logger::register_members() {
	ORBLIT_VIRTUAL_BIND(_log_error, "function", "file", "line", "code", "rationale", "editor_notify", "error_type", "script_backtraces");
	ORBLIT_VIRTUAL_BIND(_log_message, "message", "error");
	BIND_ENUM_VALUE(ERROR_TYPE_ERROR);
	BIND_ENUM_VALUE(ERROR_TYPE_WARNING);
	BIND_ENUM_VALUE(ERROR_TYPE_SCRIPT);
	BIND_ENUM_VALUE(ERROR_TYPE_SHADER);
}

void Logger::log_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify, ErrorType in_type_arg, const TypedArray<ScriptBacktrace> &in_script_backtraces) {
	ORBLIT_VIRTUAL_CALL(_log_error, String::utf8(in_function), String::utf8(in_file), in_line, String::utf8(in_code_arg), String::utf8(in_rationale), in_editor_notify, in_type_arg, in_script_backtraces);
}

void Logger::log_message(const String &in_text, bool in_error_arg) {
	ORBLIT_VIRTUAL_CALL(_log_message, in_text, in_error_arg);
}

////// OS //////

void OS::LoggerBind::logv(const char *in_format_arg, va_list in_list_arg, bool in_err) {
	if (!should_log(in_err)) {
		return;
	}

	constexpr int static_buf_size = 1024;
	char static_buf[static_buf_size] = { '\0' };
	char *buf = static_buf;
	va_list list_copy;
	va_copy(list_copy, in_list_arg);
	int len = vsnprintf(buf, static_buf_size, in_format_arg, in_list_arg);
	if (len >= static_buf_size) {
		buf = (char *)Memory::alloc_static(len + 1);
		vsnprintf(buf, len + 1, in_format_arg, list_copy);
	}
	va_end(list_copy);

	String str;
	str.append_utf8(buf, len);
	for (Ref<ScriptApi::Logger> &logger : loggers) {
		logger->log_message(str, in_err);
	}

	if (len >= static_buf_size) {
		Memory::free_static(buf);
	}
}

void OS::LoggerBind::log_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify, ErrorType in_type_arg, const Vector<Ref<ScriptBacktrace>> &in_script_backtraces) {
	if (!should_log(true)) {
		return;
	}

	TypedArray<ScriptBacktrace> backtraces;
	backtraces.resize(in_script_backtraces.size());
	for (int i = 0; i < in_script_backtraces.size(); i++) {
		backtraces[i] = in_script_backtraces[i];
	}

	for (Ref<ScriptApi::Logger> &logger : loggers) {
		logger->log_error(in_function, in_file, in_line, in_code_arg, in_rationale, in_editor_notify, ScriptApi::Logger::ErrorType(in_type_arg), backtraces);
	}
}

PackedByteArray OS::get_entropy(int in_bytes_arg) {
	PackedByteArray pba;
	pba.resize(in_bytes_arg);
	Error err = ::OS::get_singleton()->get_entropy(pba.ptrw(), in_bytes_arg);
	RETURN_VALUE_IF(err != OK, PackedByteArray());
	return pba;
}

String OS::get_system_ca_certificates() {
	return ::OS::get_singleton()->get_system_ca_certificates();
}

PackedStringArray OS::get_connected_midi_inputs() {
	return ::OS::get_singleton()->get_connected_midi_inputs();
}

void OS::open_midi_inputs() {
	::OS::get_singleton()->open_midi_inputs();
}

void OS::close_midi_inputs() {
	::OS::get_singleton()->close_midi_inputs();
}

void OS::set_use_file_access_save_and_swap(bool in_enable) {
	FileAccess::set_backup_save(in_enable);
}

void OS::set_low_processor_usage_mode(bool in_enabled) {
	::OS::get_singleton()->set_low_processor_usage_mode(in_enabled);
}

bool OS::is_in_low_processor_usage_mode() const {
	return ::OS::get_singleton()->is_in_low_processor_usage_mode();
}

void OS::set_low_processor_usage_mode_sleep_usec(int in_usec) {
	::OS::get_singleton()->set_low_processor_usage_mode_sleep_usec(in_usec);
}

int OS::get_low_processor_usage_mode_sleep_usec() const {
	return ::OS::get_singleton()->get_low_processor_usage_mode_sleep_usec();
}

void OS::set_delta_smoothing(bool in_enabled) {
	::OS::get_singleton()->set_delta_smoothing(in_enabled);
}

bool OS::is_delta_smoothing_enabled() const {
	return ::OS::get_singleton()->is_delta_smoothing_enabled();
}

void OS::alert(const String &in_alert, const String &in_title) {
	::OS::get_singleton()->alert(in_alert, in_title);
}

void OS::crash(const String &in_message) {
	CRASH_ALWAYS_MSG(in_message);
}

Vector<String> OS::get_system_fonts() const {
	return ::OS::get_singleton()->get_system_fonts();
}

String OS::get_system_font_path(const String &in_font_name, int in_weight, int in_stretch, bool in_italic) const {
	return ::OS::get_singleton()->get_system_font_path(in_font_name, in_weight, in_stretch, in_italic);
}

Vector<String> OS::get_system_font_path_for_text(const String &in_font_name, const String &in_text, const String &in_locale, const String &in_script, int in_weight, int in_stretch, bool in_italic) const {
	return ::OS::get_singleton()->get_system_font_path_for_text(in_font_name, in_text, in_locale, in_script, in_weight, in_stretch, in_italic);
}

String OS::get_executable_path() const {
	return ::OS::get_singleton()->get_executable_path();
}

Error OS::shell_open(const String &in_uri) {
	if (in_uri.begins_with("res://")) {
		PRINT_WARNING("Attempting to open an URL with the \"res://\" protocol. Use `ProjectSettings.globalize_path()` to convert a Orblit-specific path to a system path before opening it with `OS.shell_open()`.");
	} else if (in_uri.begins_with("user://")) {
		PRINT_WARNING("Attempting to open an URL with the \"user://\" protocol. Use `ProjectSettings.globalize_path()` to convert a Orblit-specific path to a system path before opening it with `OS.shell_open()`.");
	}
	return ::OS::get_singleton()->shell_open(in_uri);
}

Error OS::shell_show_in_file_manager(const String &in_path, bool in_open_folder) {
	if (in_path.begins_with("res://")) {
		PRINT_WARNING("Attempting to explore file path with the \"res://\" protocol. Use `ProjectSettings.globalize_path()` to convert a Orblit-specific path to a system path before opening it with `OS.shell_show_in_file_manager()`.");
	} else if (in_path.begins_with("user://")) {
		PRINT_WARNING("Attempting to explore file path with the \"user://\" protocol. Use `ProjectSettings.globalize_path()` to convert a Orblit-specific path to a system path before opening it with `OS.shell_show_in_file_manager()`.");
	}
	return ::OS::get_singleton()->shell_show_in_file_manager(in_path, in_open_folder);
}

String OS::read_string_from_stdin(int64_t in_buffer_size) {
	return ::OS::get_singleton()->get_stdin_string(in_buffer_size);
}

PackedByteArray OS::read_buffer_from_stdin(int64_t in_buffer_size) {
	return ::OS::get_singleton()->get_stdin_buffer(in_buffer_size);
}

OS::StdHandleType OS::get_stdin_type() const {
	return (OS::StdHandleType)::OS::get_singleton()->get_stdin_type();
}

OS::StdHandleType OS::get_stdout_type() const {
	return (OS::StdHandleType)::OS::get_singleton()->get_stdout_type();
}

OS::StdHandleType OS::get_stderr_type() const {
	return (OS::StdHandleType)::OS::get_singleton()->get_stderr_type();
}

int OS::execute(const String &in_path, const Vector<String> &in_arguments, Array out_output, bool in_read_stderr, bool in_open_console) {
	List<String> args;
	for (const String &arg : in_arguments) {
		args.push_back(arg);
	}
	String pipe;
	int exitcode = 0;
	Error err = ::OS::get_singleton()->execute(in_path, args, &pipe, &exitcode, in_read_stderr, nullptr, in_open_console);
	// Default array should never be modified, it causes the hash of the method to change.
	if (!ClassRegistry::is_default_array_arg(out_output)) {
		out_output.push_back(pipe);
	}
	if (err != OK) {
		return -1;
	}
	return exitcode;
}

Dictionary OS::execute_with_pipe(const String &in_path, const Vector<String> &in_arguments, bool in_blocking) {
	List<String> args;
	for (const String &arg : in_arguments) {
		args.push_back(arg);
	}
	return ::OS::get_singleton()->execute_with_pipe(in_path, args, in_blocking);
}

int OS::create_instance(const Vector<String> &in_arguments) {
	List<String> args;
	for (const String &arg : in_arguments) {
		args.push_back(arg);
	}
	ProcessID pid = 0;
	Error err = ::OS::get_singleton()->create_instance(args, &pid);
	if (err != OK) {
		return -1;
	}
	return pid;
}

Error OS::open_with_program(const String &in_program_path, const Vector<String> &in_paths) {
	List<String> paths;
	for (const String &path : in_paths) {
		paths.push_back(path);
	}
	return ::OS::get_singleton()->open_with_program(in_program_path, paths);
}

int OS::create_process(const String &in_path, const Vector<String> &in_arguments, bool in_open_console) {
	List<String> args;
	for (const String &arg : in_arguments) {
		args.push_back(arg);
	}
	ProcessID pid = 0;
	Error err = ::OS::get_singleton()->create_process(in_path, args, &pid, in_open_console);
	if (err != OK) {
		return -1;
	}
	return pid;
}

Error OS::kill(int in_pid) {
	return ::OS::get_singleton()->kill(in_pid);
}

bool OS::is_process_running(int in_pid) const {
	return ::OS::get_singleton()->is_process_running(in_pid);
}

int OS::get_process_exit_code(int in_pid) const {
	return ::OS::get_singleton()->get_process_exit_code(in_pid);
}

int OS::get_process_id() const {
	return ::OS::get_singleton()->get_process_id();
}

bool OS::has_environment(const String &in_var_arg) const {
	return ::OS::get_singleton()->has_environment(in_var_arg);
}

String OS::get_environment(const String &in_var_arg) const {
	return ::OS::get_singleton()->get_environment(in_var_arg);
}

void OS::set_environment(const String &in_var_arg, const String &in_value) const {
	::OS::get_singleton()->set_environment(in_var_arg, in_value);
}

void OS::unset_environment(const String &in_var_arg) const {
	::OS::get_singleton()->unset_environment(in_var_arg);
}

String OS::get_name() const {
	return ::OS::get_singleton()->get_name();
}

String OS::get_distribution_name() const {
	return ::OS::get_singleton()->get_distribution_name();
}

String OS::get_version() const {
	return ::OS::get_singleton()->get_version();
}

String OS::get_version_alias() const {
	return ::OS::get_singleton()->get_version_alias();
}

Vector<String> OS::get_video_adapter_driver_info() const {
	return ::OS::get_singleton()->get_video_adapter_driver_info();
}

Vector<String> OS::get_cmdline_args() {
	List<String> cmdline = ::OS::get_singleton()->get_cmdline_args();
	Vector<String> cmdlinev;
	for (const String &E : cmdline) {
		cmdlinev.push_back(E);
	}

	return cmdlinev;
}

Vector<String> OS::get_cmdline_user_args() {
	List<String> cmdline = ::OS::get_singleton()->get_cmdline_user_args();
	Vector<String> cmdlinev;
	for (const String &E : cmdline) {
		cmdlinev.push_back(E);
	}

	return cmdlinev;
}

void OS::set_restart_on_exit(bool in_restart, const Vector<String> &in_restart_arguments) {
	List<String> args_list;
	for (const String &restart_argument : in_restart_arguments) {
		args_list.push_back(restart_argument);
	}

	::OS::get_singleton()->set_restart_on_exit(in_restart, args_list);
}

bool OS::is_restart_on_exit_set() const {
	return ::OS::get_singleton()->is_restart_on_exit_set();
}

Vector<String> OS::get_restart_on_exit_arguments() const {
	List<String> args = ::OS::get_singleton()->get_restart_on_exit_arguments();
	Vector<String> args_vector;
	for (const String &arg : args) {
		args_vector.push_back(arg);
	}

	return args_vector;
}

String OS::get_locale() const {
	return ::OS::get_singleton()->get_locale();
}

Vector<String> OS::get_preferred_locales() const {
	return ::OS::get_singleton()->get_preferred_locales();
}

String OS::get_locale_language() const {
	return ::OS::get_singleton()->get_locale_language();
}

String OS::get_model_name() const {
	return ::OS::get_singleton()->get_model_name();
}

Error OS::set_thread_name(const String &in_name_arg) {
	return ::Thread::set_name(in_name_arg);
}

::Thread::ID OS::get_thread_caller_id() const {
	return ::Thread::get_caller_id();
}

::Thread::ID OS::get_main_thread_id() const {
	return ::Thread::get_main_id();
}

bool OS::has_feature(const String &in_feature) const {
	const bool *value_ptr = feature_cache.getptr(in_feature);
	if (value_ptr) {
		return *value_ptr;
	} else {
		const bool has = ::OS::get_singleton()->has_feature(in_feature);
		feature_cache[in_feature] = has;
		return has;
	}
}

bool OS::is_sandboxed() const {
	return ::OS::get_singleton()->is_sandboxed();
}

uint64_t OS::get_static_memory_usage() const {
	return ::OS::get_singleton()->get_static_memory_usage();
}

uint64_t OS::get_static_memory_peak_usage() const {
	return ::OS::get_singleton()->get_static_memory_peak_usage();
}

Dictionary OS::get_memory_info() const {
	return ::OS::get_singleton()->get_memory_info();
}

/** This method uses a signed argument for better error reporting as it's used from the scripting API. */
void OS::delay_usec(int in_usec) const {
	RETURN_IF_MSG(
			in_usec < 0,
			vformat("Can't sleep for %d microseconds. The delay provided must be greater than or equal to 0 microseconds.", in_usec));
	::OS::get_singleton()->delay_usec(in_usec);
}

/** This method uses a signed argument for better error reporting as it's used from the scripting API. */
void OS::delay_msec(int in_msec) const {
	RETURN_IF_MSG(
			in_msec < 0,
			vformat("Can't sleep for %d milliseconds. The delay provided must be greater than or equal to 0 milliseconds.", in_msec));
	::OS::get_singleton()->delay_usec(int64_t(in_msec) * 1000);
}

bool OS::is_userfs_persistent() const {
	return ::OS::get_singleton()->is_userfs_persistent();
}

int OS::get_processor_count() const {
	return ::OS::get_singleton()->get_processor_count();
}

String OS::get_processor_name() const {
	return ::OS::get_singleton()->get_processor_name();
}

bool OS::is_stdout_verbose() const {
	return ::OS::get_singleton()->is_stdout_verbose();
}

Error OS::move_to_trash(const String &in_path) const {
	return ::OS::get_singleton()->move_to_trash(in_path);
}

String OS::get_user_data_dir() const {
	return ::OS::get_singleton()->get_user_data_dir();
}

String OS::get_config_dir() const {
	// Exposed as `get_config_dir()` instead of `get_config_path()` for consistency with other exposed OS methods.
	return ::OS::get_singleton()->get_config_path();
}

String OS::get_data_dir() const {
	// Exposed as `get_data_dir()` instead of `get_data_path()` for consistency with other exposed OS methods.
	return ::OS::get_singleton()->get_data_path();
}

String OS::get_cache_dir() const {
	// Exposed as `get_cache_dir()` instead of `get_cache_path()` for consistency with other exposed OS methods.
	return ::OS::get_singleton()->get_cache_path();
}

String OS::get_temp_dir() const {
	// Exposed as `get_temp_dir()` instead of `get_temp_path()` for consistency with other exposed OS methods.
	return ::OS::get_singleton()->get_temp_path();
}

bool OS::is_debug_build() const {
#ifdef DEBUG_ENABLED
	return true;
#else
	return false;
#endif // DEBUG_ENABLED
}

String OS::get_system_dir(SystemDir in_dir_arg, bool in_shared_storage) const {
	return ::OS::get_singleton()->get_system_dir(::OS::SystemDir(in_dir_arg), in_shared_storage);
}

String OS::get_keycode_string(Key in_code_arg) const {
	return ::keycode_get_string(in_code_arg);
}

bool OS::is_keycode_unicode(char32_t in_unicode) const {
	return ::keycode_has_unicode((Key)in_unicode);
}

Key OS::find_keycode_from_string(const String &in_code_arg) const {
	return find_keycode(in_code_arg);
}

bool OS::request_permission(const String &in_name_arg) {
	return ::OS::get_singleton()->request_permission(in_name_arg);
}

bool OS::request_permissions() {
	return ::OS::get_singleton()->request_permissions();
}

Vector<String> OS::get_granted_permissions() const {
	return ::OS::get_singleton()->get_granted_permissions();
}

void OS::revoke_granted_permissions() {
	::OS::get_singleton()->revoke_granted_permissions();
}

String OS::get_unique_id() const {
	return ::OS::get_singleton()->get_unique_id();
}

void OS::add_logger(RequiredParam<Logger> in_logger) {
	EXTRACT_PARAM_OR_FAIL(logger, in_logger);

	if (!logger_bind) {
		logger_bind = heap_new(LoggerBind);
		::OS::get_singleton()->add_logger(logger_bind);
	}

	RETURN_IF_MSG(logger_bind->loggers.find(logger) != -1, "Could not add logger, as it has already been added.");
	logger_bind->loggers.push_back(logger);
}

void OS::remove_logger(RequiredParam<Logger> in_logger) {
	EXTRACT_PARAM_OR_FAIL(logger, in_logger);
	RETURN_IF_MSG(!logger_bind || logger_bind->loggers.find(logger) == -1, "Could not remove logger, as it hasn't been added.");
	logger_bind->loggers.erase(logger);
}

void OS::remove_script_loggers(const ScriptLanguage *in_script) {
	if (logger_bind) {
		LocalVector<Ref<ScriptApi::Logger>> to_remove;
		for (const Ref<ScriptApi::Logger> &logger : logger_bind->loggers) {
			if (logger.is_null()) {
				continue;
			}
			ScriptInstance *si = logger->get_script_instance();
			if (!si) {
				continue;
			}
			if (si->get_language() == in_script) {
				to_remove.push_back(logger);
			}
		}
		for (const Ref<ScriptApi::Logger> &logger : to_remove) {
			logger_bind->loggers.erase(logger);
		}
	}
}

void OS::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_entropy", "size"), &OS::get_entropy);
	ClassRegistry::bind_method(D_METHOD("get_system_ca_certificates"), &OS::get_system_ca_certificates);
	ClassRegistry::bind_method(D_METHOD("get_connected_midi_inputs"), &OS::get_connected_midi_inputs);
	ClassRegistry::bind_method(D_METHOD("open_midi_inputs"), &OS::open_midi_inputs);
	ClassRegistry::bind_method(D_METHOD("close_midi_inputs"), &OS::close_midi_inputs);

	ClassRegistry::bind_method(D_METHOD("alert", "text", "title"), &OS::alert, DEFVAL("Alert!"));
	ClassRegistry::bind_method(D_METHOD("crash", "message"), &OS::crash);

	ClassRegistry::bind_method(D_METHOD("set_low_processor_usage_mode", "enable"), &OS::set_low_processor_usage_mode);
	ClassRegistry::bind_method(D_METHOD("is_in_low_processor_usage_mode"), &OS::is_in_low_processor_usage_mode);

	ClassRegistry::bind_method(D_METHOD("set_low_processor_usage_mode_sleep_usec", "usec"), &OS::set_low_processor_usage_mode_sleep_usec);
	ClassRegistry::bind_method(D_METHOD("get_low_processor_usage_mode_sleep_usec"), &OS::get_low_processor_usage_mode_sleep_usec);

	ClassRegistry::bind_method(D_METHOD("set_delta_smoothing", "delta_smoothing_enabled"), &OS::set_delta_smoothing);
	ClassRegistry::bind_method(D_METHOD("is_delta_smoothing_enabled"), &OS::is_delta_smoothing_enabled);

	ClassRegistry::bind_method(D_METHOD("get_processor_count"), &OS::get_processor_count);
	ClassRegistry::bind_method(D_METHOD("get_processor_name"), &OS::get_processor_name);

	ClassRegistry::bind_method(D_METHOD("get_system_fonts"), &OS::get_system_fonts);
	ClassRegistry::bind_method(D_METHOD("get_system_font_path", "font_name", "weight", "stretch", "italic"), &OS::get_system_font_path, DEFVAL(400), DEFVAL(100), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_system_font_path_for_text", "font_name", "text", "locale", "script", "weight", "stretch", "italic"), &OS::get_system_font_path_for_text, DEFVAL(String()), DEFVAL(String()), DEFVAL(400), DEFVAL(100), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_executable_path"), &OS::get_executable_path);

	ClassRegistry::bind_method(D_METHOD("read_string_from_stdin", "buffer_size"), &OS::read_string_from_stdin, DEFVAL(1024));
	ClassRegistry::bind_method(D_METHOD("read_buffer_from_stdin", "buffer_size"), &OS::read_buffer_from_stdin, DEFVAL(1024));
	ClassRegistry::bind_method(D_METHOD("get_stdin_type"), &OS::get_stdin_type);
	ClassRegistry::bind_method(D_METHOD("get_stdout_type"), &OS::get_stdout_type);
	ClassRegistry::bind_method(D_METHOD("get_stderr_type"), &OS::get_stderr_type);

	ClassRegistry::bind_method(D_METHOD("execute", "path", "arguments", "output", "read_stderr", "open_console"), &OS::execute, DEFVAL_ARRAY, DEFVAL(false), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("execute_with_pipe", "path", "arguments", "blocking"), &OS::execute_with_pipe, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("create_process", "path", "arguments", "open_console"), &OS::create_process, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("create_instance", "arguments"), &OS::create_instance);
	ClassRegistry::bind_method(D_METHOD("open_with_program", "program_path", "paths"), &OS::open_with_program);
	ClassRegistry::bind_method(D_METHOD("kill", "pid"), &OS::kill);
	ClassRegistry::bind_method(D_METHOD("shell_open", "uri"), &OS::shell_open);
	ClassRegistry::bind_method(D_METHOD("shell_show_in_file_manager", "file_or_dir_path", "open_folder"), &OS::shell_show_in_file_manager, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("is_process_running", "pid"), &OS::is_process_running);
	ClassRegistry::bind_method(D_METHOD("get_process_exit_code", "pid"), &OS::get_process_exit_code);
	ClassRegistry::bind_method(D_METHOD("get_process_id"), &OS::get_process_id);

	ClassRegistry::bind_method(D_METHOD("has_environment", "variable"), &OS::has_environment);
	ClassRegistry::bind_method(D_METHOD("get_environment", "variable"), &OS::get_environment);
	ClassRegistry::bind_method(D_METHOD("set_environment", "variable", "value"), &OS::set_environment);
	ClassRegistry::bind_method(D_METHOD("unset_environment", "variable"), &OS::unset_environment);

	ClassRegistry::bind_method(D_METHOD("get_name"), &OS::get_name);
	ClassRegistry::bind_method(D_METHOD("get_distribution_name"), &OS::get_distribution_name);
	ClassRegistry::bind_method(D_METHOD("get_version"), &OS::get_version);
	ClassRegistry::bind_method(D_METHOD("get_version_alias"), &OS::get_version_alias);
	ClassRegistry::bind_method(D_METHOD("get_cmdline_args"), &OS::get_cmdline_args);
	ClassRegistry::bind_method(D_METHOD("get_cmdline_user_args"), &OS::get_cmdline_user_args);

	ClassRegistry::bind_method(D_METHOD("get_video_adapter_driver_info"), &OS::get_video_adapter_driver_info);

	ClassRegistry::bind_method(D_METHOD("set_restart_on_exit", "restart", "arguments"), &OS::set_restart_on_exit, DEFVAL(Vector<String>()));
	ClassRegistry::bind_method(D_METHOD("is_restart_on_exit_set"), &OS::is_restart_on_exit_set);
	ClassRegistry::bind_method(D_METHOD("get_restart_on_exit_arguments"), &OS::get_restart_on_exit_arguments);

	ClassRegistry::bind_method(D_METHOD("delay_usec", "usec"), &OS::delay_usec);
	ClassRegistry::bind_method(D_METHOD("delay_msec", "msec"), &OS::delay_msec);
	ClassRegistry::bind_method(D_METHOD("get_locale"), &OS::get_locale);
	ClassRegistry::bind_method(D_METHOD("get_preferred_locales"), &OS::get_preferred_locales);
	ClassRegistry::bind_method(D_METHOD("get_locale_language"), &OS::get_locale_language);
	ClassRegistry::bind_method(D_METHOD("get_model_name"), &OS::get_model_name);

	ClassRegistry::bind_method(D_METHOD("is_userfs_persistent"), &OS::is_userfs_persistent);
	ClassRegistry::bind_method(D_METHOD("is_stdout_verbose"), &OS::is_stdout_verbose);

	ClassRegistry::bind_method(D_METHOD("is_debug_build"), &OS::is_debug_build);

	ClassRegistry::bind_method(D_METHOD("get_static_memory_usage"), &OS::get_static_memory_usage);
	ClassRegistry::bind_method(D_METHOD("get_static_memory_peak_usage"), &OS::get_static_memory_peak_usage);
	ClassRegistry::bind_method(D_METHOD("get_memory_info"), &OS::get_memory_info);

	ClassRegistry::bind_method(D_METHOD("move_to_trash", "path"), &OS::move_to_trash);
	ClassRegistry::bind_method(D_METHOD("get_user_data_dir"), &OS::get_user_data_dir);
	ClassRegistry::bind_method(D_METHOD("get_system_dir", "dir", "shared_storage"), &OS::get_system_dir, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("get_config_dir"), &OS::get_config_dir);
	ClassRegistry::bind_method(D_METHOD("get_data_dir"), &OS::get_data_dir);
	ClassRegistry::bind_method(D_METHOD("get_cache_dir"), &OS::get_cache_dir);
	ClassRegistry::bind_method(D_METHOD("get_temp_dir"), &OS::get_temp_dir);
	ClassRegistry::bind_method(D_METHOD("get_unique_id"), &OS::get_unique_id);

	ClassRegistry::bind_method(D_METHOD("get_keycode_string", "code"), &OS::get_keycode_string);
	ClassRegistry::bind_method(D_METHOD("is_keycode_unicode", "code"), &OS::is_keycode_unicode);
	ClassRegistry::bind_method(D_METHOD("find_keycode_from_string", "string"), &OS::find_keycode_from_string);

	ClassRegistry::bind_method(D_METHOD("set_use_file_access_save_and_swap", "enabled"), &OS::set_use_file_access_save_and_swap);

	ClassRegistry::bind_method(D_METHOD("set_thread_name", "name"), &OS::set_thread_name);
	ClassRegistry::bind_method(D_METHOD("get_thread_caller_id"), &OS::get_thread_caller_id);
	ClassRegistry::bind_method(D_METHOD("get_main_thread_id"), &OS::get_main_thread_id);

	ClassRegistry::bind_method(D_METHOD("has_feature", "tag_name"), &OS::has_feature);
	ClassRegistry::bind_method(D_METHOD("is_sandboxed"), &OS::is_sandboxed);

	ClassRegistry::bind_method(D_METHOD("request_permission", "name"), &OS::request_permission);
	ClassRegistry::bind_method(D_METHOD("request_permissions"), &OS::request_permissions);
	ClassRegistry::bind_method(D_METHOD("get_granted_permissions"), &OS::get_granted_permissions);
	ClassRegistry::bind_method(D_METHOD("revoke_granted_permissions"), &OS::revoke_granted_permissions);

	ClassRegistry::bind_method(D_METHOD("add_logger", "logger"), &OS::add_logger);
	ClassRegistry::bind_method(D_METHOD("remove_logger", "logger"), &OS::remove_logger);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "low_processor_usage_mode"), "set_low_processor_usage_mode", "is_in_low_processor_usage_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "low_processor_usage_mode_sleep_usec"), "set_low_processor_usage_mode_sleep_usec", "get_low_processor_usage_mode_sleep_usec");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "delta_smoothing"), "set_delta_smoothing", "is_delta_smoothing_enabled");

	// Those default values need to be specified for the docs generator,
	// to avoid using values from the documentation writer's own OS instance.
	ADD_PROPERTY_DEFAULT("low_processor_usage_mode", false);
	ADD_PROPERTY_DEFAULT("low_processor_usage_mode_sleep_usec", 6900);

	BIND_ENUM_VALUE(SYSTEM_DIR_DESKTOP);
	BIND_ENUM_VALUE(SYSTEM_DIR_DCIM);
	BIND_ENUM_VALUE(SYSTEM_DIR_DOCUMENTS);
	BIND_ENUM_VALUE(SYSTEM_DIR_DOWNLOADS);
	BIND_ENUM_VALUE(SYSTEM_DIR_MOVIES);
	BIND_ENUM_VALUE(SYSTEM_DIR_MUSIC);
	BIND_ENUM_VALUE(SYSTEM_DIR_PICTURES);
	BIND_ENUM_VALUE(SYSTEM_DIR_RINGTONES);

	BIND_ENUM_VALUE(STD_HANDLE_INVALID);
	BIND_ENUM_VALUE(STD_HANDLE_CONSOLE);
	BIND_ENUM_VALUE(STD_HANDLE_FILE);
	BIND_ENUM_VALUE(STD_HANDLE_PIPE);
	BIND_ENUM_VALUE(STD_HANDLE_UNKNOWN);
}

OS::OS() {
	singleton = this;
}

OS::~OS() {
	if (singleton == this) {
		singleton = nullptr;
	}

	if (logger_bind) {
		logger_bind->clear();
	}
}

////// Geometry2D //////

Geometry2D *Geometry2D::get_singleton() {
	return singleton;
}

bool Geometry2D::is_point_in_circle(const Vector2 &in_point, const Vector2 &in_circle_pos, real_t in_circle_radius) {
	return ::Geometry2D::is_point_in_circle(in_point, in_circle_pos, in_circle_radius);
}

real_t Geometry2D::segment_intersects_circle(const Vector2 &in_from, const Vector2 &in_to, const Vector2 &in_circle_pos, real_t in_circle_radius) {
	return ::Geometry2D::segment_intersects_circle(in_from, in_to, in_circle_pos, in_circle_radius);
}

Variant Geometry2D::segment_intersects_segment(const Vector2 &in_from_a, const Vector2 &in_to_a, const Vector2 &in_from_b, const Vector2 &in_to_b) {
	Vector2 result;
	if (::Geometry2D::segment_intersects_segment(in_from_a, in_to_a, in_from_b, in_to_b, &result)) {
		return result;
	} else {
		return Variant();
	}
}

Variant Geometry2D::line_intersects_line(const Vector2 &in_from_a, const Vector2 &in_dir_a, const Vector2 &in_from_b, const Vector2 &in_dir_b) {
	Vector2 result;
	if (::Geometry2D::line_intersects_line(in_from_a, in_dir_a, in_from_b, in_dir_b, result)) {
		return result;
	} else {
		return Variant();
	}
}

Vector<Vector2> Geometry2D::get_closest_points_between_segments(const Vector2 &in_p1, const Vector2 &in_q1, const Vector2 &in_p2, const Vector2 &in_q2) {
	Vector2 r1, r2;
	::Geometry2D::get_closest_points_between_segments(in_p1, in_q1, in_p2, in_q2, r1, r2);
	Vector<Vector2> r = { r1, r2 };
	return r;
}

Vector2 Geometry2D::get_closest_point_to_segment(const Vector2 &in_point, const Vector2 &in_a_arg, const Vector2 &in_b_arg) {
	return ::Geometry2D::get_closest_point_to_segment(in_point, in_a_arg, in_b_arg);
}

Vector2 Geometry2D::get_closest_point_to_segment_uncapped(const Vector2 &in_point, const Vector2 &in_a_arg, const Vector2 &in_b_arg) {
	return ::Geometry2D::get_closest_point_to_segment_uncapped(in_point, in_a_arg, in_b_arg);
}

bool Geometry2D::point_is_inside_triangle(const Vector2 &in_s, const Vector2 &in_a_arg, const Vector2 &in_b_arg, const Vector2 &in_c) const {
	return ::Geometry2D::is_point_in_triangle(in_s, in_a_arg, in_b_arg, in_c);
}

bool Geometry2D::is_polygon_clockwise(const Vector<Vector2> &in_polygon) {
	return ::Geometry2D::is_polygon_clockwise(in_polygon);
}

bool Geometry2D::is_point_in_polygon(const Point2 &in_point, const Vector<Vector2> &in_polygon) {
	return ::Geometry2D::is_point_in_polygon(in_point, in_polygon);
}

Vector<int> Geometry2D::triangulate_polygon(const Vector<Vector2> &in_polygon) {
	return ::Geometry2D::triangulate_polygon(in_polygon);
}

Vector<int> Geometry2D::triangulate_delaunay(const Vector<Vector2> &in_points_arg) {
	return ::Geometry2D::triangulate_delaunay(in_points_arg);
}

Vector<Point2> Geometry2D::convex_hull(const Vector<Point2> &in_points_arg) {
	return ::Geometry2D::convex_hull(in_points_arg);
}

TypedArray<PackedVector2Array> Geometry2D::decompose_polygon_in_convex(const Vector<Vector2> &in_polygon) {
	Vector<Vector<Point2>> decomp = ::Geometry2D::decompose_polygon_in_convex(in_polygon);

	TypedArray<PackedVector2Array> ret;

	for (int i = 0; i < decomp.size(); ++i) {
		ret.push_back(decomp[i]);
	}
	return ret;
}

TypedArray<PackedVector2Array> Geometry2D::merge_polygons(const Vector<Vector2> &in_polygon_a, const Vector<Vector2> &in_polygon_b) {
	Vector<Vector<Point2>> polys = ::Geometry2D::merge_polygons(in_polygon_a, in_polygon_b);

	TypedArray<PackedVector2Array> ret;

	for (int i = 0; i < polys.size(); ++i) {
		ret.push_back(polys[i]);
	}
	return ret;
}

TypedArray<PackedVector2Array> Geometry2D::clip_polygons(const Vector<Vector2> &in_polygon_a, const Vector<Vector2> &in_polygon_b) {
	Vector<Vector<Point2>> polys = ::Geometry2D::clip_polygons(in_polygon_a, in_polygon_b);

	TypedArray<PackedVector2Array> ret;

	for (int i = 0; i < polys.size(); ++i) {
		ret.push_back(polys[i]);
	}
	return ret;
}

TypedArray<PackedVector2Array> Geometry2D::intersect_polygons(const Vector<Vector2> &in_polygon_a, const Vector<Vector2> &in_polygon_b) {
	Vector<Vector<Point2>> polys = ::Geometry2D::intersect_polygons(in_polygon_a, in_polygon_b);

	TypedArray<PackedVector2Array> ret;

	for (int i = 0; i < polys.size(); ++i) {
		ret.push_back(polys[i]);
	}
	return ret;
}

TypedArray<PackedVector2Array> Geometry2D::exclude_polygons(const Vector<Vector2> &in_polygon_a, const Vector<Vector2> &in_polygon_b) {
	Vector<Vector<Point2>> polys = ::Geometry2D::exclude_polygons(in_polygon_a, in_polygon_b);

	TypedArray<PackedVector2Array> ret;

	for (int i = 0; i < polys.size(); ++i) {
		ret.push_back(polys[i]);
	}
	return ret;
}

TypedArray<PackedVector2Array> Geometry2D::clip_polyline_with_polygon(const Vector<Vector2> &in_polyline, const Vector<Vector2> &in_polygon) {
	Vector<Vector<Point2>> polys = ::Geometry2D::clip_polyline_with_polygon(in_polyline, in_polygon);

	TypedArray<PackedVector2Array> ret;

	for (int i = 0; i < polys.size(); ++i) {
		ret.push_back(polys[i]);
	}
	return ret;
}

TypedArray<PackedVector2Array> Geometry2D::intersect_polyline_with_polygon(const Vector<Vector2> &in_polyline, const Vector<Vector2> &in_polygon) {
	Vector<Vector<Point2>> polys = ::Geometry2D::intersect_polyline_with_polygon(in_polyline, in_polygon);

	TypedArray<PackedVector2Array> ret;

	for (int i = 0; i < polys.size(); ++i) {
		ret.push_back(polys[i]);
	}
	return ret;
}

TypedArray<PackedVector2Array> Geometry2D::offset_polygon(const Vector<Vector2> &in_polygon, real_t in_delta_arg, PolyJoinType in_join_type) {
	Vector<Vector<Point2>> polys = ::Geometry2D::offset_polygon(in_polygon, in_delta_arg, ::Geometry2D::PolyJoinType(in_join_type));

	TypedArray<PackedVector2Array> ret;

	for (int i = 0; i < polys.size(); ++i) {
		ret.push_back(polys[i]);
	}
	return ret;
}

TypedArray<PackedVector2Array> Geometry2D::offset_polyline(const Vector<Vector2> &in_polygon, real_t in_delta_arg, PolyJoinType in_join_type, PolyEndType in_end_type) {
	Vector<Vector<Point2>> polys = ::Geometry2D::offset_polyline(in_polygon, in_delta_arg, ::Geometry2D::PolyJoinType(in_join_type), ::Geometry2D::PolyEndType(in_end_type));

	TypedArray<PackedVector2Array> ret;

	for (int i = 0; i < polys.size(); ++i) {
		ret.push_back(polys[i]);
	}
	return ret;
}

Dictionary Geometry2D::make_atlas(const Vector<Size2> &in_rects) {
	Dictionary ret;

	Vector<Size2i> rects;
	for (int i = 0; i < in_rects.size(); i++) {
		rects.push_back(in_rects[i]);
	}

	Vector<Point2i> result;
	Size2i size;

	::Geometry2D::make_atlas(rects, result, size);

	Vector<Point2> out_result;
	for (int i = 0; i < result.size(); i++) {
		out_result.push_back(result[i]);
	}

	ret["points"] = out_result;
	ret["size"] = size;

	return ret;
}

TypedArray<Point2i> Geometry2D::bresenham_line(const Point2i &in_from, const Point2i &in_to) {
	Vector<Point2i> points = ::Geometry2D::bresenham_line(in_from, in_to);

	TypedArray<Point2i> result;
	result.resize(points.size());

	for (int i = 0; i < points.size(); i++) {
		result[i] = points[i];
	}

	return result;
}

void Geometry2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("is_point_in_circle", "point", "circle_position", "circle_radius"), &Geometry2D::is_point_in_circle);
	ClassRegistry::bind_method(D_METHOD("segment_intersects_circle", "segment_from", "segment_to", "circle_position", "circle_radius"), &Geometry2D::segment_intersects_circle);
	ClassRegistry::bind_method(D_METHOD("segment_intersects_segment", "from_a", "to_a", "from_b", "to_b"), &Geometry2D::segment_intersects_segment);
	ClassRegistry::bind_method(D_METHOD("line_intersects_line", "from_a", "dir_a", "from_b", "dir_b"), &Geometry2D::line_intersects_line);

	ClassRegistry::bind_method(D_METHOD("get_closest_points_between_segments", "p1", "q1", "p2", "q2"), &Geometry2D::get_closest_points_between_segments);

	ClassRegistry::bind_method(D_METHOD("get_closest_point_to_segment", "point", "s1", "s2"), &Geometry2D::get_closest_point_to_segment);

	ClassRegistry::bind_method(D_METHOD("get_closest_point_to_segment_uncapped", "point", "s1", "s2"), &Geometry2D::get_closest_point_to_segment_uncapped);

	ClassRegistry::bind_method(D_METHOD("point_is_inside_triangle", "point", "a", "b", "c"), &Geometry2D::point_is_inside_triangle);

	ClassRegistry::bind_method(D_METHOD("is_polygon_clockwise", "polygon"), &Geometry2D::is_polygon_clockwise);
	ClassRegistry::bind_method(D_METHOD("is_point_in_polygon", "point", "polygon"), &Geometry2D::is_point_in_polygon);
	ClassRegistry::bind_method(D_METHOD("triangulate_polygon", "polygon"), &Geometry2D::triangulate_polygon);
	ClassRegistry::bind_method(D_METHOD("triangulate_delaunay", "points"), &Geometry2D::triangulate_delaunay);
	ClassRegistry::bind_method(D_METHOD("convex_hull", "points"), &Geometry2D::convex_hull);
	ClassRegistry::bind_method(D_METHOD("decompose_polygon_in_convex", "polygon"), &Geometry2D::decompose_polygon_in_convex);

	ClassRegistry::bind_method(D_METHOD("merge_polygons", "polygon_a", "polygon_b"), &Geometry2D::merge_polygons);
	ClassRegistry::bind_method(D_METHOD("clip_polygons", "polygon_a", "polygon_b"), &Geometry2D::clip_polygons);
	ClassRegistry::bind_method(D_METHOD("intersect_polygons", "polygon_a", "polygon_b"), &Geometry2D::intersect_polygons);
	ClassRegistry::bind_method(D_METHOD("exclude_polygons", "polygon_a", "polygon_b"), &Geometry2D::exclude_polygons);

	ClassRegistry::bind_method(D_METHOD("clip_polyline_with_polygon", "polyline", "polygon"), &Geometry2D::clip_polyline_with_polygon);
	ClassRegistry::bind_method(D_METHOD("intersect_polyline_with_polygon", "polyline", "polygon"), &Geometry2D::intersect_polyline_with_polygon);

	ClassRegistry::bind_method(D_METHOD("offset_polygon", "polygon", "delta", "join_type"), &Geometry2D::offset_polygon, DEFVAL(JOIN_SQUARE));
	ClassRegistry::bind_method(D_METHOD("offset_polyline", "polyline", "delta", "join_type", "end_type"), &Geometry2D::offset_polyline, DEFVAL(JOIN_SQUARE), DEFVAL(END_SQUARE));

	ClassRegistry::bind_method(D_METHOD("make_atlas", "sizes"), &Geometry2D::make_atlas);

	ClassRegistry::bind_method(D_METHOD("bresenham_line", "from", "to"), &Geometry2D::bresenham_line);

	BIND_ENUM_VALUE(OPERATION_UNION);
	BIND_ENUM_VALUE(OPERATION_DIFFERENCE);
	BIND_ENUM_VALUE(OPERATION_INTERSECTION);
	BIND_ENUM_VALUE(OPERATION_XOR);

	BIND_ENUM_VALUE(JOIN_SQUARE);
	BIND_ENUM_VALUE(JOIN_ROUND);
	BIND_ENUM_VALUE(JOIN_MITER);

	BIND_ENUM_VALUE(END_POLYGON);
	BIND_ENUM_VALUE(END_JOINED);
	BIND_ENUM_VALUE(END_BUTT);
	BIND_ENUM_VALUE(END_SQUARE);
	BIND_ENUM_VALUE(END_ROUND);
}

////// Geometry3D //////

Geometry3D *Geometry3D::get_singleton() {
	return singleton;
}

Vector<Vector3> Geometry3D::compute_convex_mesh_points(const TypedArray<Plane> &in_planes) {
	Vector<Plane> planes_vec;
	int size = in_planes.size();
	planes_vec.resize(size);
	for (int i = 0; i < size; ++i) {
		planes_vec.set(i, in_planes[i]);
	}
	Variant ret = ::Geometry3D::compute_convex_mesh_points(planes_vec.ptr(), size);
	return ret;
}

TypedArray<Plane> Geometry3D::build_box_planes(const Vector3 &in_extents) {
	Variant ret = ::Geometry3D::build_box_planes(in_extents);
	return ret;
}

TypedArray<Plane> Geometry3D::build_cylinder_planes(float in_radius, float in_height_arg, int in_sides, Vector3::Axis in_axis) {
	Variant ret = ::Geometry3D::build_cylinder_planes(in_radius, in_height_arg, in_sides, in_axis);
	return ret;
}

TypedArray<Plane> Geometry3D::build_capsule_planes(float in_radius, float in_height_arg, int in_sides, int in_lats, Vector3::Axis in_axis) {
	Variant ret = ::Geometry3D::build_capsule_planes(in_radius, in_height_arg, in_sides, in_lats, in_axis);
	return ret;
}

Vector<Vector3> Geometry3D::get_closest_points_between_segments(const Vector3 &in_p1, const Vector3 &in_p2, const Vector3 &in_q1, const Vector3 &in_q2) {
	Vector3 r1, r2;
	::Geometry3D::get_closest_points_between_segments(in_p1, in_p2, in_q1, in_q2, r1, r2);
	Vector<Vector3> r = { r1, r2 };
	return r;
}

Vector3 Geometry3D::get_closest_point_to_segment(const Vector3 &in_point, const Vector3 &in_a_arg, const Vector3 &in_b_arg) {
	return ::Geometry3D::get_closest_point_to_segment(in_point, in_a_arg, in_b_arg);
}

Vector3 Geometry3D::get_closest_point_to_segment_uncapped(const Vector3 &in_point, const Vector3 &in_a_arg, const Vector3 &in_b_arg) {
	return ::Geometry3D::get_closest_point_to_segment_uncapped(in_point, in_a_arg, in_b_arg);
}

Vector3 Geometry3D::get_triangle_barycentric_coords(const Vector3 &in_point, const Vector3 &in_v0, const Vector3 &in_v1, const Vector3 &in_v2) {
	Vector3 res = ::Geometry3D::triangle_get_barycentric_coords(in_v0, in_v1, in_v2, in_point);
	return res;
}

Variant Geometry3D::ray_intersects_triangle(const Vector3 &in_from, const Vector3 &in_dir_arg, const Vector3 &in_v0, const Vector3 &in_v1, const Vector3 &in_v2) {
	Vector3 res;
	if (::Geometry3D::ray_intersects_triangle(in_from, in_dir_arg, in_v0, in_v1, in_v2, &res)) {
		return res;
	} else {
		return Variant();
	}
}

Variant Geometry3D::segment_intersects_triangle(const Vector3 &in_from, const Vector3 &in_to, const Vector3 &in_v0, const Vector3 &in_v1, const Vector3 &in_v2) {
	Vector3 res;
	if (::Geometry3D::segment_intersects_triangle(in_from, in_to, in_v0, in_v1, in_v2, &res)) {
		return res;
	} else {
		return Variant();
	}
}

Vector<Vector3> Geometry3D::segment_intersects_sphere(const Vector3 &in_from, const Vector3 &in_to, const Vector3 &in_sphere_pos, real_t in_sphere_radius) {
	Vector<Vector3> r;
	Vector3 res, norm;
	if (!::Geometry3D::segment_intersects_sphere(in_from, in_to, in_sphere_pos, in_sphere_radius, &res, &norm)) {
		return r;
	}

	r.resize(2);
	r.set(0, res);
	r.set(1, norm);
	return r;
}

Vector<Vector3> Geometry3D::segment_intersects_cylinder(const Vector3 &in_from, const Vector3 &in_to, float in_height_arg, float in_radius) {
	Vector<Vector3> r;
	Vector3 res, norm;
	if (!::Geometry3D::segment_intersects_cylinder(in_from, in_to, in_height_arg, in_radius, &res, &norm)) {
		return r;
	}

	r.resize(2);
	r.set(0, res);
	r.set(1, norm);
	return r;
}

Vector<Vector3> Geometry3D::segment_intersects_convex(const Vector3 &in_from, const Vector3 &in_to, const TypedArray<Plane> &in_planes) {
	Vector<Vector3> r;
	Vector3 res, norm;
	Vector<Plane> planes = Variant(in_planes);
	if (!::Geometry3D::segment_intersects_convex(in_from, in_to, planes.ptr(), planes.size(), &res, &norm)) {
		return r;
	}

	r.resize(2);
	r.set(0, res);
	r.set(1, norm);
	return r;
}

Vector<Vector3> Geometry3D::clip_polygon(const Vector<Vector3> &in_points_arg, const Plane &in_plane) {
	return ::Geometry3D::clip_polygon(in_points_arg, in_plane);
}

Vector<int32_t> Geometry3D::tetrahedralize_delaunay(const Vector<Vector3> &in_points_arg) {
	return ::Geometry3D::tetrahedralize_delaunay(in_points_arg);
}

void Geometry3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("compute_convex_mesh_points", "planes"), &Geometry3D::compute_convex_mesh_points);
	ClassRegistry::bind_method(D_METHOD("build_box_planes", "extents"), &Geometry3D::build_box_planes);
	ClassRegistry::bind_method(D_METHOD("build_cylinder_planes", "radius", "height", "sides", "axis"), &Geometry3D::build_cylinder_planes, DEFVAL(Vector3::AXIS_Z));
	ClassRegistry::bind_method(D_METHOD("build_capsule_planes", "radius", "height", "sides", "lats", "axis"), &Geometry3D::build_capsule_planes, DEFVAL(Vector3::AXIS_Z));

	ClassRegistry::bind_method(D_METHOD("get_closest_points_between_segments", "p1", "p2", "q1", "q2"), &Geometry3D::get_closest_points_between_segments);

	ClassRegistry::bind_method(D_METHOD("get_closest_point_to_segment", "point", "s1", "s2"), &Geometry3D::get_closest_point_to_segment);

	ClassRegistry::bind_method(D_METHOD("get_closest_point_to_segment_uncapped", "point", "s1", "s2"), &Geometry3D::get_closest_point_to_segment_uncapped);

	ClassRegistry::bind_method(D_METHOD("get_triangle_barycentric_coords", "point", "a", "b", "c"), &Geometry3D::get_triangle_barycentric_coords);

	ClassRegistry::bind_method(D_METHOD("ray_intersects_triangle", "from", "dir", "a", "b", "c"), &Geometry3D::ray_intersects_triangle);
	ClassRegistry::bind_method(D_METHOD("segment_intersects_triangle", "from", "to", "a", "b", "c"), &Geometry3D::segment_intersects_triangle);
	ClassRegistry::bind_method(D_METHOD("segment_intersects_sphere", "from", "to", "sphere_position", "sphere_radius"), &Geometry3D::segment_intersects_sphere);
	ClassRegistry::bind_method(D_METHOD("segment_intersects_cylinder", "from", "to", "height", "radius"), &Geometry3D::segment_intersects_cylinder);
	ClassRegistry::bind_method(D_METHOD("segment_intersects_convex", "from", "to", "planes"), &Geometry3D::segment_intersects_convex);

	ClassRegistry::bind_method(D_METHOD("clip_polygon", "points", "plane"), &Geometry3D::clip_polygon);
	ClassRegistry::bind_method(D_METHOD("tetrahedralize_delaunay", "points"), &Geometry3D::tetrahedralize_delaunay);
}

////// Marshalls //////

Marshalls *Marshalls::get_singleton() {
	return singleton;
}

String Marshalls::variant_to_base64(const Variant &in_var_arg, bool in_full_objects) {
	int len;
	Error err = encode_variant(in_var_arg, nullptr, len, in_full_objects);
	RETURN_VALUE_IF_MSG(err != OK, "", "Error when trying to encode Variant.");

	Vector<uint8_t> buff;
	buff.resize(len);
	uint8_t *w = buff.ptrw();

	err = encode_variant(in_var_arg, &w[0], len, in_full_objects);
	RETURN_VALUE_IF_MSG(err != OK, "", "Error when trying to encode Variant.");

	String ret = CryptoCore::b64_encode_str(&w[0], len);
	RETURN_VALUE_IF(ret.is_empty(), ret);

	return ret;
}

Variant Marshalls::base64_to_variant(const String &in_str, bool in_allow_objects) {
	int strlen = in_str.length();
	CharString cstr = in_str.ascii();

	Vector<uint8_t> buf;
	buf.resize(strlen / 4 * 3 + 1);
	uint8_t *w = buf.ptrw();

	size_t len = 0;
	RETURN_VALUE_IF(CryptoCore::b64_decode(&w[0], buf.size(), &len, (unsigned char *)cstr.get_data(), strlen) != OK, Variant());

	Variant v;
	Error err = decode_variant(v, &w[0], len, nullptr, in_allow_objects);
	RETURN_VALUE_IF_MSG(err != OK, Variant(), "Error when trying to decode Variant.");

	return v;
}

String Marshalls::raw_to_base64(const Vector<uint8_t> &in_arr) {
	String ret = CryptoCore::b64_encode_str(in_arr.ptr(), in_arr.size());
	RETURN_VALUE_IF(ret.is_empty(), ret);
	return ret;
}

Vector<uint8_t> Marshalls::base64_to_raw(const String &in_str) {
	int strlen = in_str.length();
	CharString cstr = in_str.ascii();

	size_t arr_len = 0;
	Vector<uint8_t> buf;
	{
		buf.resize(strlen / 4 * 3 + 1);
		uint8_t *w = buf.ptrw();

		RETURN_VALUE_IF(CryptoCore::b64_decode(&w[0], buf.size(), &arr_len, (unsigned char *)cstr.get_data(), strlen) != OK, Vector<uint8_t>());
	}
	buf.resize(arr_len);

	return buf;
}

String Marshalls::utf8_to_base64(const String &in_str) {
	if (in_str.is_empty()) {
		return String();
	}
	CharString cstr = in_str.utf8();
	String ret = CryptoCore::b64_encode_str((unsigned char *)cstr.get_data(), cstr.length());
	RETURN_VALUE_IF(ret.is_empty(), ret);
	return ret;
}

String Marshalls::base64_to_utf8(const String &in_str) {
	int strlen = in_str.length();
	CharString cstr = in_str.ascii();

	Vector<uint8_t> buf;
	buf.resize(strlen / 4 * 3 + 1 + 1);
	uint8_t *w = buf.ptrw();

	size_t len = 0;
	RETURN_VALUE_IF(CryptoCore::b64_decode(&w[0], buf.size(), &len, (unsigned char *)cstr.get_data(), strlen) != OK, String());

	w[len] = 0;
	String ret = String::utf8((char *)&w[0]);

	return ret;
}

void Marshalls::register_members() {
	ClassRegistry::bind_method(D_METHOD("variant_to_base64", "variant", "full_objects"), &Marshalls::variant_to_base64, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("base64_to_variant", "base64_str", "allow_objects"), &Marshalls::base64_to_variant, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("raw_to_base64", "array"), &Marshalls::raw_to_base64);
	ClassRegistry::bind_method(D_METHOD("base64_to_raw", "base64_str"), &Marshalls::base64_to_raw);

	ClassRegistry::bind_method(D_METHOD("utf8_to_base64", "utf8_str"), &Marshalls::utf8_to_base64);
	ClassRegistry::bind_method(D_METHOD("base64_to_utf8", "base64_str"), &Marshalls::base64_to_utf8);
}

////// Semaphore //////

void Semaphore::wait() {
	semaphore.wait();
}

bool Semaphore::try_wait() {
	return semaphore.try_wait();
}

void Semaphore::post(int in_count) {
	RETURN_IF(in_count <= 0);
	semaphore.post(in_count);
}

void Semaphore::register_members() {
	ClassRegistry::bind_method(D_METHOD("wait"), &Semaphore::wait);
	ClassRegistry::bind_method(D_METHOD("try_wait"), &Semaphore::try_wait);
	ClassRegistry::bind_method(D_METHOD("post", "count"), &Semaphore::post, DEFVAL(1));
}

////// Mutex //////

void Mutex::lock() {
	mutex.lock();
}

bool Mutex::try_lock() {
	return mutex.try_lock();
}

void Mutex::unlock() {
	mutex.unlock();
}

void Mutex::register_members() {
	ClassRegistry::bind_method(D_METHOD("lock"), &Mutex::lock);
	ClassRegistry::bind_method(D_METHOD("try_lock"), &Mutex::try_lock);
	ClassRegistry::bind_method(D_METHOD("unlock"), &Mutex::unlock);
}

////// Thread //////

void Thread::_start_func(void *in_ud) {
	Ref<Thread> *tud = (Ref<Thread> *)in_ud;
	Ref<Thread> t = *tud;
	heap_delete(tud);

	if (!t->target_callable.is_valid()) {
		t->running.clear();
		RETURN_AFTER_ERROR_MSG(vformat("Could not call function '%s' on previously freed instance to start thread %s.", t->target_callable.get_method(), t->get_id()));
	}

	// Finding out a suitable name for the thread can involve querying a node, if the target is one.
	// We know this is safe (unless the user is causing life cycle race conditions, which would be a bug on their part).
	set_current_thread_safe_for_nodes(true);
	String func_name = t->target_callable.is_custom() ? t->target_callable.get_custom()->get_as_text() : String(t->target_callable.get_method());
	set_current_thread_safe_for_nodes(false);
	::Thread::set_name(func_name);

	// To avoid a circular reference between the thread and the script which can possibly contain a reference
	// to the thread, we will do the call (keeping a reference up to that point) and then break chains with it.
	// When the call returns, we will reference the thread again if possible.
	ObjectID th_instance_id = t->get_instance_id();
	Callable target_callable = t->target_callable;
	String id = t->get_id();
	t = Ref<Thread>();

	Callable::CallError ce;
	Variant ret;
	target_callable.callp(nullptr, 0, ret, ce);
	// If script properly kept a reference to the thread, we should be able to re-reference it now
	// (well, or if the call failed, since we had to break chains anyway because the outcome isn't known upfront).
	t = ObjectRegistry::get_ref<Thread>(th_instance_id);
	if (t.is_valid()) {
		t->ret = ret;
		t->running.clear();
	} else {
		// We could print a warning here, but the Thread object will be eventually destroyed
		// noticing wait_to_finish() hasn't been called on it, and it will print a warning itself.
	}

	if (ce.error != Callable::CallError::CALL_OK) {
		RETURN_AFTER_ERROR_MSG(vformat("Could not call function '%s' to start thread %s: %s.", func_name, id, Variant::get_callable_error_text(target_callable, nullptr, 0, ce)));
	}
}

Error Thread::start(const Callable &in_callable, Priority in_priority) {
	RETURN_VALUE_IF_MSG(is_started(), ERR_ALREADY_IN_USE, "Thread already started.");
	RETURN_VALUE_IF(!in_callable.is_valid(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_BAD_INDEX(in_priority, PRIORITY_MAX, ERR_INVALID_PARAMETER);

	ret = Variant();
	target_callable = in_callable;
	running.set();

	Ref<Thread> *ud = heap_new(Ref<Thread>(this));

	::Thread::Settings s;
	s.priority = (::Thread::Priority)in_priority;
	thread.start(_start_func, ud, s);

	return OK;
}

String Thread::get_id() const {
	return itos(thread.get_id());
}

bool Thread::is_started() const {
	return thread.is_started();
}

bool Thread::is_alive() const {
	return running.is_set();
}

Variant Thread::wait_to_finish() {
	RETURN_VALUE_IF_MSG(!is_started(), Variant(), "Thread must have been started to wait for its completion.");
	thread.wait_to_finish();
	Variant r = ret;
	target_callable = Callable();

	return r;
}

void Thread::set_thread_safety_checks_enabled(bool in_enabled) {
	RETURN_IF_MSG(::Thread::is_main_thread(), "This call is forbidden on the main thread.");
	set_current_thread_safe_for_nodes(!in_enabled);
}

bool Thread::is_main_thread() {
	return ::Thread::is_main_thread();
}

void Thread::register_members() {
	ClassRegistry::bind_method(D_METHOD("start", "callable", "priority"), &Thread::start, DEFVAL(PRIORITY_NORMAL));
	ClassRegistry::bind_method(D_METHOD("get_id"), &Thread::get_id);
	ClassRegistry::bind_method(D_METHOD("is_started"), &Thread::is_started);
	ClassRegistry::bind_method(D_METHOD("is_alive"), &Thread::is_alive);
	ClassRegistry::bind_method(D_METHOD("wait_to_finish"), &Thread::wait_to_finish);

	ClassRegistry::bind_static_method("Thread", D_METHOD("set_thread_safety_checks_enabled", "enabled"), &Thread::set_thread_safety_checks_enabled);
	ClassRegistry::bind_static_method("Thread", D_METHOD("is_main_thread"), &Thread::is_main_thread);

	BIND_ENUM_VALUE(PRIORITY_LOW);
	BIND_ENUM_VALUE(PRIORITY_NORMAL);
	BIND_ENUM_VALUE(PRIORITY_HIGH);
}

namespace Special {

////// ClassRegistry //////

PackedStringArray ClassRegistry::get_class_list() const {
	LocalVector<StringName> classes;
	::ClassRegistry::get_class_list(classes);

	PackedStringArray ret;
	ret.resize(classes.size());
	String *ptrw = ret.ptrw();
	int idx = 0;
	for (const StringName &cls : classes) {
		ptrw[idx] = cls;
		idx++;
	}

	return ret;
}

PackedStringArray ClassRegistry::get_inheriters_from_class(const StringName &in_class) const {
	LocalVector<StringName> classes;
	::ClassRegistry::get_inheriters_from_class(in_class, classes);

	PackedStringArray ret;
	ret.resize(classes.size());
	int idx = 0;
	for (const StringName &E : classes) {
		ret.set(idx++, E);
	}

	return ret;
}

StringName ClassRegistry::get_parent_class(const StringName &in_class) const {
	return ::ClassRegistry::get_parent_class(in_class);
}

bool ClassRegistry::class_exists(const StringName &in_class) const {
	return ::ClassRegistry::class_exists(in_class);
}

bool ClassRegistry::is_parent_class(const StringName &in_class, const StringName &in_inherits) const {
	return ::ClassRegistry::is_parent_class(in_class, in_inherits);
}

bool ClassRegistry::can_instantiate(const StringName &in_class) const {
	return ::ClassRegistry::can_instantiate(in_class);
}

Variant ClassRegistry::instantiate(const StringName &in_class) const {
	Object *obj = ::ClassRegistry::instantiate(in_class);
	if (!obj) {
		return Variant();
	}

	RefCounted *r = Object::cast_to<RefCounted>(obj);
	if (r) {
		return Ref<RefCounted>(r);
	} else {
		return obj;
	}
}

ClassRegistry::APIType ClassRegistry::class_get_api_type(const StringName &in_class) const {
	::ClassRegistry::APIType api_type = ::ClassRegistry::get_api_type(in_class);
	return (APIType)api_type;
}

bool ClassRegistry::class_has_signal(const StringName &in_class, const StringName &in_signal) const {
	return ::ClassRegistry::has_signal(in_class, in_signal);
}

Dictionary ClassRegistry::class_get_signal(const StringName &in_class, const StringName &in_signal) const {
	MethodInfo signal;
	if (::ClassRegistry::get_signal(in_class, in_signal, &signal)) {
		return signal.operator Dictionary();
	} else {
		return Dictionary();
	}
}

TypedArray<Dictionary> ClassRegistry::class_get_signal_list(const StringName &in_class, bool in_no_inheritance) const {
	List<MethodInfo> signals;
	::ClassRegistry::get_signal_list(in_class, &signals, in_no_inheritance);
	TypedArray<Dictionary> ret;

	for (const MethodInfo &E : signals) {
		ret.push_back(E.operator Dictionary());
	}

	return ret;
}

TypedArray<Dictionary> ClassRegistry::class_get_property_list(const StringName &in_class, bool in_no_inheritance) const {
	List<PropertyInfo> plist;
	::ClassRegistry::get_property_list(in_class, &plist, in_no_inheritance);
	TypedArray<Dictionary> ret;
	for (const PropertyInfo &E : plist) {
		ret.push_back(E.operator Dictionary());
	}

	return ret;
}

StringName ClassRegistry::class_get_property_getter(const StringName &in_class, const StringName &in_property) {
	return ::ClassRegistry::get_property_getter(in_class, in_property);
}

StringName ClassRegistry::class_get_property_setter(const StringName &in_class, const StringName &in_property) {
	return ::ClassRegistry::get_property_setter(in_class, in_property);
}

Variant ClassRegistry::class_get_property(RequiredParam<Object> in_object, const StringName &in_property) const {
	EXTRACT_PARAM_OR_FAIL_V(object, in_object, Variant());
	Variant ret;
	::ClassRegistry::get_property(object, in_property, ret);
	return ret;
}

Error ClassRegistry::class_set_property(RequiredParam<Object> in_object, const StringName &in_property, const Variant &in_value) const {
	EXTRACT_PARAM_OR_FAIL_V(object, in_object, ERR_INVALID_PARAMETER);
	bool valid;
	if (!::ClassRegistry::set_property(object, in_property, in_value, &valid)) {
		return ERR_UNAVAILABLE;
	} else if (!valid) {
		return ERR_INVALID_DATA;
	}
	return OK;
}

Variant ClassRegistry::class_get_property_default_value(const StringName &in_class, const StringName &in_property) const {
	bool valid;
	Variant ret = ::ClassRegistry::class_get_default_property_value(in_class, in_property, &valid);
	if (valid) {
		return ret;
	}
	return Variant();
}

bool ClassRegistry::class_has_method(const StringName &in_class, const StringName &in_method, bool in_no_inheritance) const {
	return ::ClassRegistry::has_method(in_class, in_method, in_no_inheritance);
}

int ClassRegistry::class_get_method_argument_count(const StringName &in_class, const StringName &in_method, bool in_no_inheritance) const {
	return ::ClassRegistry::get_method_argument_count(in_class, in_method, nullptr, in_no_inheritance);
}

TypedArray<Dictionary> ClassRegistry::class_get_method_list(const StringName &in_class, bool in_no_inheritance) const {
	List<MethodInfo> methods;
	::ClassRegistry::get_method_list(in_class, &methods, in_no_inheritance);
	TypedArray<Dictionary> ret;

	for (const MethodInfo &method : methods) {
		ret.push_back(method.operator Dictionary());
	}

	return ret;
}

Variant ClassRegistry::class_call_static(const Variant **in_arguments, int in_argcount, Callable::CallError &out_call_error) {
	if (in_argcount < 2) {
		out_call_error.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		return Variant::NIL;
	}
	if (!in_arguments[0]->is_string() || !in_arguments[1]->is_string()) {
		out_call_error.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		return Variant::NIL;
	}
	StringName class_ = *in_arguments[0];
	StringName method = *in_arguments[1];
	const MethodBind *bind = ::ClassRegistry::get_method(class_, method);
	RETURN_VALUE_IF_NULL_MSG(bind, Variant::NIL, "Cannot find static method.");
	RETURN_VALUE_IF_MSG(!bind->is_static(), Variant::NIL, "Method is not static.");
	return bind->call(nullptr, in_arguments + 2, in_argcount - 2, out_call_error);
}

PackedStringArray ClassRegistry::class_get_integer_constant_list(const StringName &in_class, bool in_no_inheritance) const {
	List<String> constants;
	::ClassRegistry::get_integer_constant_list(in_class, &constants, in_no_inheritance);

	PackedStringArray ret;
	ret.resize(constants.size());
	int idx = 0;
	for (const String &E : constants) {
		ret.set(idx++, E);
	}

	return ret;
}

bool ClassRegistry::class_has_integer_constant(const StringName &in_class, const StringName &in_name_arg) const {
	bool success;
	::ClassRegistry::get_integer_constant(in_class, in_name_arg, &success);
	return success;
}

int64_t ClassRegistry::class_get_integer_constant(const StringName &in_class, const StringName &in_name_arg) const {
	bool found;
	int64_t c = ::ClassRegistry::get_integer_constant(in_class, in_name_arg, &found);
	RETURN_VALUE_IF(!found, 0);
	return c;
}

bool ClassRegistry::class_has_enum(const StringName &in_class, const StringName &in_name_arg, bool in_no_inheritance) const {
	return ::ClassRegistry::has_enum(in_class, in_name_arg, in_no_inheritance);
}

PackedStringArray ClassRegistry::class_get_enum_list(const StringName &in_class, bool in_no_inheritance) const {
	List<StringName> enums;
	::ClassRegistry::get_enum_list(in_class, &enums, in_no_inheritance);

	PackedStringArray ret;
	ret.resize(enums.size());
	int idx = 0;
	for (const StringName &E : enums) {
		ret.set(idx++, E);
	}

	return ret;
}

PackedStringArray ClassRegistry::class_get_enum_constants(const StringName &in_class, const StringName &in_enum, bool in_no_inheritance) const {
	List<StringName> constants;
	::ClassRegistry::get_enum_constants(in_class, in_enum, &constants, in_no_inheritance);

	PackedStringArray ret;
	ret.resize(constants.size());
	int idx = 0;
	for (const StringName &E : constants) {
		ret.set(idx++, E);
	}

	return ret;
}

StringName ClassRegistry::class_get_integer_constant_enum(const StringName &in_class, const StringName &in_name_arg, bool in_no_inheritance) const {
	return ::ClassRegistry::get_integer_constant_enum(in_class, in_name_arg, in_no_inheritance);
}

bool ClassRegistry::is_class_enum_bitfield(const StringName &in_class, const StringName &in_enum, bool in_no_inheritance) const {
	return ::ClassRegistry::is_enum_bitfield(in_class, in_enum, in_no_inheritance);
}

bool ClassRegistry::is_class_enabled(const StringName &in_class) const {
	return ::ClassRegistry::is_class_enabled(in_class);
}

bool ClassRegistry::is_class_exposed(const StringName &in_class) const {
	return ::ClassRegistry::is_class_exposed(in_class);
}

#ifdef TOOLS_ENABLED
void ClassRegistry::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	bool first_argument_is_class = false;
	if (in_idx_arg == 0) {
		first_argument_is_class = (pf == "get_inheriters_from_class" || pf == "get_parent_class" ||
				pf == "class_exists" || pf == "can_instantiate" || pf == "instantiate" ||
				pf == "class_has_signal" || pf == "class_get_signal" || pf == "class_get_signal_list" ||
				pf == "class_get_property_list" || pf == "class_get_property" || pf == "class_set_property" ||
				pf == "class_has_method" || pf == "class_get_method_list" ||
				pf == "class_get_integer_constant_list" || pf == "class_has_integer_constant" || pf == "class_get_integer_constant" ||
				pf == "class_has_enum" || pf == "class_get_enum_list" || pf == "class_get_enum_constants" || pf == "class_get_integer_constant_enum" ||
				pf == "is_class_enabled" || pf == "is_class_exposed" || pf == "is_class_enum_bitfield" || pf == "class_get_api_type");
	}
	if (first_argument_is_class || pf == "is_parent_class") {
		LocalVector<StringName> classes;
		::ClassRegistry::get_class_list(classes);
		for (const StringName &E : classes) {
			if (::ClassRegistry::is_class_exposed(E)) {
				out_options->push_back(E.string().quote());
			}
		}
	}

	Object::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

void ClassRegistry::register_members() {
	::ClassRegistry::bind_method(D_METHOD("get_class_list"), &ClassRegistry::get_class_list);
	::ClassRegistry::bind_method(D_METHOD("get_inheriters_from_class", "class"), &ClassRegistry::get_inheriters_from_class);
	::ClassRegistry::bind_method(D_METHOD("get_parent_class", "class"), &ClassRegistry::get_parent_class);
	::ClassRegistry::bind_method(D_METHOD("class_exists", "class"), &ClassRegistry::class_exists);
	::ClassRegistry::bind_method(D_METHOD("is_parent_class", "class", "inherits"), &ClassRegistry::is_parent_class);
	::ClassRegistry::bind_method(D_METHOD("can_instantiate", "class"), &ClassRegistry::can_instantiate);
	::ClassRegistry::bind_method(D_METHOD("instantiate", "class"), &ClassRegistry::instantiate);

	::ClassRegistry::bind_method(D_METHOD("class_get_api_type", "class"), &ClassRegistry::class_get_api_type);

	::ClassRegistry::bind_method(D_METHOD("class_has_signal", "class", "signal"), &ClassRegistry::class_has_signal);
	::ClassRegistry::bind_method(D_METHOD("class_get_signal", "class", "signal"), &ClassRegistry::class_get_signal);
	::ClassRegistry::bind_method(D_METHOD("class_get_signal_list", "class", "no_inheritance"), &ClassRegistry::class_get_signal_list, DEFVAL(false));

	::ClassRegistry::bind_method(D_METHOD("class_get_property_list", "class", "no_inheritance"), &ClassRegistry::class_get_property_list, DEFVAL(false));
	::ClassRegistry::bind_method(D_METHOD("class_get_property_getter", "class", "property"), &ClassRegistry::class_get_property_getter);
	::ClassRegistry::bind_method(D_METHOD("class_get_property_setter", "class", "property"), &ClassRegistry::class_get_property_setter);
	::ClassRegistry::bind_method(D_METHOD("class_get_property", "object", "property"), &ClassRegistry::class_get_property);
	::ClassRegistry::bind_method(D_METHOD("class_set_property", "object", "property", "value"), &ClassRegistry::class_set_property);

	::ClassRegistry::bind_method(D_METHOD("class_get_property_default_value", "class", "property"), &ClassRegistry::class_get_property_default_value);

	::ClassRegistry::bind_method(D_METHOD("class_has_method", "class", "method", "no_inheritance"), &ClassRegistry::class_has_method, DEFVAL(false));

	::ClassRegistry::bind_method(D_METHOD("class_get_method_argument_count", "class", "method", "no_inheritance"), &ClassRegistry::class_get_method_argument_count, DEFVAL(false));

	::ClassRegistry::bind_method(D_METHOD("class_get_method_list", "class", "no_inheritance"), &ClassRegistry::class_get_method_list, DEFVAL(false));

	::ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "class_call_static", &ClassRegistry::class_call_static, MethodInfo("class_call_static", PropertyInfo(Variant::STRING_NAME, "class"), PropertyInfo(Variant::STRING_NAME, "method")));

	::ClassRegistry::bind_method(D_METHOD("class_get_integer_constant_list", "class", "no_inheritance"), &ClassRegistry::class_get_integer_constant_list, DEFVAL(false));

	::ClassRegistry::bind_method(D_METHOD("class_has_integer_constant", "class", "name"), &ClassRegistry::class_has_integer_constant);
	::ClassRegistry::bind_method(D_METHOD("class_get_integer_constant", "class", "name"), &ClassRegistry::class_get_integer_constant);

	::ClassRegistry::bind_method(D_METHOD("class_has_enum", "class", "name", "no_inheritance"), &ClassRegistry::class_has_enum, DEFVAL(false));
	::ClassRegistry::bind_method(D_METHOD("class_get_enum_list", "class", "no_inheritance"), &ClassRegistry::class_get_enum_list, DEFVAL(false));
	::ClassRegistry::bind_method(D_METHOD("class_get_enum_constants", "class", "enum", "no_inheritance"), &ClassRegistry::class_get_enum_constants, DEFVAL(false));
	::ClassRegistry::bind_method(D_METHOD("class_get_integer_constant_enum", "class", "name", "no_inheritance"), &ClassRegistry::class_get_integer_constant_enum, DEFVAL(false));

	::ClassRegistry::bind_method(D_METHOD("is_class_enum_bitfield", "class", "enum", "no_inheritance"), &ClassRegistry::is_class_enum_bitfield, DEFVAL(false));

	::ClassRegistry::bind_method(D_METHOD("is_class_enabled", "class"), &ClassRegistry::is_class_enabled);
	::ClassRegistry::bind_method(D_METHOD("is_class_exposed", "class"), &ClassRegistry::is_class_exposed);

	BIND_ENUM_VALUE(API_CORE);
	BIND_ENUM_VALUE(API_EDITOR);
	BIND_ENUM_VALUE(API_EXTENSION);
	BIND_ENUM_VALUE(API_EDITOR_EXTENSION);
	BIND_ENUM_VALUE(API_NONE);
}

} // namespace Special

////// Engine //////

void Engine::set_physics_ticks_per_second(int in_ips) {
	::Engine::get_singleton()->set_physics_ticks_per_second(in_ips);
}

int Engine::get_physics_ticks_per_second() const {
	return ::Engine::get_singleton()->get_physics_ticks_per_second();
}

void Engine::set_max_physics_steps_per_frame(int in_max_physics_steps) {
	::Engine::get_singleton()->set_max_physics_steps_per_frame(in_max_physics_steps);
}

int Engine::get_max_physics_steps_per_frame() const {
	return ::Engine::get_singleton()->get_max_physics_steps_per_frame();
}

void Engine::set_physics_jitter_fix(double in_threshold) {
	::Engine::get_singleton()->set_physics_jitter_fix(in_threshold);
}

double Engine::get_physics_jitter_fix() const {
	return ::Engine::get_singleton()->get_physics_jitter_fix();
}

double Engine::get_physics_interpolation_fraction() const {
	return ::Engine::get_singleton()->get_physics_interpolation_fraction();
}

void Engine::set_max_fps(int in_fps) {
	::Engine::get_singleton()->set_max_fps(in_fps);
}

int Engine::get_max_fps() const {
	return ::Engine::get_singleton()->get_max_fps();
}

double Engine::get_frames_per_second() const {
	return ::Engine::get_singleton()->get_frames_per_second();
}

uint64_t Engine::get_physics_frames() const {
	return ::Engine::get_singleton()->get_physics_frames();
}

uint64_t Engine::get_process_frames() const {
	return ::Engine::get_singleton()->get_process_frames();
}

void Engine::set_time_scale(double in_scale) {
	::Engine::get_singleton()->set_time_scale(in_scale);
}

double Engine::get_time_scale() {
	return ::Engine::get_singleton()->get_time_scale();
}

int Engine::get_frames_drawn() {
	return ::Engine::get_singleton()->get_frames_drawn();
}

MainLoop *Engine::get_main_loop() const {
	// Needs to remain in OS, since it's actually OS that interacts with it, but it's better exposed here
	return ::OS::get_singleton()->get_main_loop();
}

Dictionary Engine::get_version_info() const {
	return ::Engine::get_singleton()->get_version_info();
}

String Engine::get_license_text() const {
	return ::Engine::get_singleton()->get_license_text();
}

String Engine::get_architecture_name() const {
	return ::Engine::get_singleton()->get_architecture_name();
}

bool Engine::is_in_physics_frame() const {
	return ::Engine::get_singleton()->is_in_physics_frame();
}

bool Engine::has_singleton(const StringName &in_name_arg) const {
	return ::Engine::get_singleton()->has_singleton(in_name_arg);
}

Object *Engine::get_singleton_object(const StringName &in_name_arg) const {
	return ::Engine::get_singleton()->get_singleton_object(in_name_arg);
}

void Engine::register_singleton(const StringName &in_name_arg, RequiredParam<Object> in_instance) {
	EXTRACT_PARAM_OR_FAIL(object, in_instance);
	RETURN_IF_MSG(has_singleton(in_name_arg), vformat("Singleton already registered: '%s'.", String(in_name_arg)));
	RETURN_IF_MSG(!String(in_name_arg).is_valid_ascii_identifier(), vformat("Singleton name is not a valid identifier: '%s'.", in_name_arg));
	::Engine::Singleton s;
	s.class_name = in_name_arg;
	s.name = in_name_arg;
	s.ptr = object;
	s.user_created = true;
	::Engine::get_singleton()->add_singleton(s);
}

void Engine::unregister_singleton(const StringName &in_name_arg) {
	RETURN_IF_MSG(!has_singleton(in_name_arg), vformat("Attempt to remove unregistered singleton: '%s'.", String(in_name_arg)));
	RETURN_IF_MSG(!::Engine::get_singleton()->is_singleton_user_created(in_name_arg), vformat("Attempt to remove non-user created singleton: '%s'.", String(in_name_arg)));
	::Engine::get_singleton()->remove_singleton(in_name_arg);
}

Vector<String> Engine::get_singleton_list() const {
	List<::Engine::Singleton> singletons;
	::Engine::get_singleton()->get_singletons(&singletons);
	Vector<String> ret;
	for (const ::Engine::Singleton &E : singletons) {
		ret.push_back(E.name);
	}
	return ret;
}

Error Engine::register_script_language(RequiredParam<ScriptLanguage> in_language) {
	EXTRACT_PARAM_OR_FAIL_V(language, in_language, ERR_INVALID_PARAMETER);
	return ScriptSystem::register_language(language);
}

Error Engine::unregister_script_language(RequiredParam<const ScriptLanguage> in_language) {
	EXTRACT_PARAM_OR_FAIL_V(language, in_language, ERR_INVALID_PARAMETER);
	return ScriptSystem::unregister_language(language);
}

int Engine::get_script_language_count() {
	return ScriptSystem::get_language_count();
}

ScriptLanguage *Engine::get_script_language(int in_index) const {
	return ScriptSystem::get_language(in_index);
}

TypedArray<ScriptBacktrace> Engine::capture_script_backtraces(bool in_include_variables) const {
	Vector<Ref<ScriptBacktrace>> backtraces = ScriptSystem::capture_script_backtraces(in_include_variables);
	TypedArray<ScriptBacktrace> result;
	result.resize(backtraces.size());
	for (int i = 0; i < backtraces.size(); i++) {
		result[i] = backtraces[i];
	}
	return result;
}

void Engine::set_editor_hint(bool in_enabled) {
	::Engine::get_singleton()->set_editor_hint(in_enabled);
}

bool Engine::is_editor_hint() const {
	return ::Engine::get_singleton()->is_editor_hint();
}

bool Engine::is_embedded_in_editor() const {
	return ::Engine::get_singleton()->is_embedded_in_editor();
}

String Engine::get_write_movie_path() const {
	return ::Engine::get_singleton()->get_write_movie_path();
}

void Engine::set_print_to_stdout(bool in_enabled) {
	::Engine::get_singleton()->set_print_to_stdout(in_enabled);
}

bool Engine::is_printing_to_stdout() const {
	return ::Engine::get_singleton()->is_printing_to_stdout();
}

void Engine::set_print_error_messages(bool in_enabled) {
	::Engine::get_singleton()->set_print_error_messages(in_enabled);
}

bool Engine::is_printing_error_messages() const {
	return ::Engine::get_singleton()->is_printing_error_messages();
}

#ifdef TOOLS_ENABLED
void Engine::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	if (in_idx_arg == 0 && (pf == "has_singleton" || pf == "get_singleton" || pf == "unregister_singleton")) {
		for (const String &E : get_singleton_list()) {
			out_options->push_back(E.quote());
		}
	}
	Object::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

void Engine::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_physics_ticks_per_second", "physics_ticks_per_second"), &Engine::set_physics_ticks_per_second);
	ClassRegistry::bind_method(D_METHOD("get_physics_ticks_per_second"), &Engine::get_physics_ticks_per_second);
	ClassRegistry::bind_method(D_METHOD("set_max_physics_steps_per_frame", "max_physics_steps"), &Engine::set_max_physics_steps_per_frame);
	ClassRegistry::bind_method(D_METHOD("get_max_physics_steps_per_frame"), &Engine::get_max_physics_steps_per_frame);
	ClassRegistry::bind_method(D_METHOD("set_physics_jitter_fix", "physics_jitter_fix"), &Engine::set_physics_jitter_fix);
	ClassRegistry::bind_method(D_METHOD("get_physics_jitter_fix"), &Engine::get_physics_jitter_fix);
	ClassRegistry::bind_method(D_METHOD("get_physics_interpolation_fraction"), &Engine::get_physics_interpolation_fraction);
	ClassRegistry::bind_method(D_METHOD("set_max_fps", "max_fps"), &Engine::set_max_fps);
	ClassRegistry::bind_method(D_METHOD("get_max_fps"), &Engine::get_max_fps);

	ClassRegistry::bind_method(D_METHOD("set_time_scale", "time_scale"), &Engine::set_time_scale);
	ClassRegistry::bind_method(D_METHOD("get_time_scale"), &Engine::get_time_scale);

	ClassRegistry::bind_method(D_METHOD("get_frames_drawn"), &Engine::get_frames_drawn);
	ClassRegistry::bind_method(D_METHOD("get_frames_per_second"), &Engine::get_frames_per_second);
	ClassRegistry::bind_method(D_METHOD("get_physics_frames"), &Engine::get_physics_frames);
	ClassRegistry::bind_method(D_METHOD("get_process_frames"), &Engine::get_process_frames);

	ClassRegistry::bind_method(D_METHOD("get_main_loop"), &Engine::get_main_loop);

	ClassRegistry::bind_method(D_METHOD("get_version_info"), &Engine::get_version_info);
	ClassRegistry::bind_method(D_METHOD("get_license_text"), &Engine::get_license_text);

	ClassRegistry::bind_method(D_METHOD("get_architecture_name"), &Engine::get_architecture_name);

	ClassRegistry::bind_method(D_METHOD("is_in_physics_frame"), &Engine::is_in_physics_frame);

	ClassRegistry::bind_method(D_METHOD("has_singleton", "name"), &Engine::has_singleton);
	ClassRegistry::bind_method(D_METHOD("get_singleton", "name"), &Engine::get_singleton_object);

	ClassRegistry::bind_method(D_METHOD("register_singleton", "name", "instance"), &Engine::register_singleton);
	ClassRegistry::bind_method(D_METHOD("unregister_singleton", "name"), &Engine::unregister_singleton);
	ClassRegistry::bind_method(D_METHOD("get_singleton_list"), &Engine::get_singleton_list);

	ClassRegistry::bind_method(D_METHOD("register_script_language", "language"), &Engine::register_script_language);
	ClassRegistry::bind_method(D_METHOD("unregister_script_language", "language"), &Engine::unregister_script_language);
	ClassRegistry::bind_method(D_METHOD("get_script_language_count"), &Engine::get_script_language_count);
	ClassRegistry::bind_method(D_METHOD("get_script_language", "index"), &Engine::get_script_language);
	ClassRegistry::bind_method(D_METHOD("capture_script_backtraces", "include_variables"), &Engine::capture_script_backtraces, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("is_editor_hint"), &Engine::is_editor_hint);
	ClassRegistry::bind_method(D_METHOD("is_embedded_in_editor"), &Engine::is_embedded_in_editor);

	ClassRegistry::bind_method(D_METHOD("get_write_movie_path"), &Engine::get_write_movie_path);

	ClassRegistry::bind_method(D_METHOD("set_print_to_stdout", "enabled"), &Engine::set_print_to_stdout);
	ClassRegistry::bind_method(D_METHOD("is_printing_to_stdout"), &Engine::is_printing_to_stdout);

	ClassRegistry::bind_method(D_METHOD("set_print_error_messages", "enabled"), &Engine::set_print_error_messages);
	ClassRegistry::bind_method(D_METHOD("is_printing_error_messages"), &Engine::is_printing_error_messages);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "print_error_messages"), "set_print_error_messages", "is_printing_error_messages");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "print_to_stdout"), "set_print_to_stdout", "is_printing_to_stdout");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "physics_ticks_per_second"), "set_physics_ticks_per_second", "get_physics_ticks_per_second");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_physics_steps_per_frame"), "set_max_physics_steps_per_frame", "get_max_physics_steps_per_frame");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_fps"), "set_max_fps", "get_max_fps");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time_scale"), "set_time_scale", "get_time_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "physics_jitter_fix"), "set_physics_jitter_fix", "get_physics_jitter_fix");

	// Those default values need to be specified for the docs generator,
	// to avoid using values from a `--quiet` run.
	ADD_PROPERTY_DEFAULT("print_to_stdout", true);
}

////// EngineDebugger //////

bool EngineDebugger::is_active() {
	return ::EngineDebugger::is_active();
}

void EngineDebugger::register_profiler(const StringName &in_name_arg, Ref<EngineProfiler> in_profiler) {
	RETURN_IF(in_profiler.is_null());
	RETURN_IF_MSG(in_profiler->is_bound(), "Profiler already registered.");
	RETURN_IF_MSG(profilers.has(in_name_arg) || has_profiler(in_name_arg), vformat("Profiler name already in use: '%s'.", in_name_arg));
	Error err = in_profiler->bind(in_name_arg);
	RETURN_IF_MSG(err != OK, vformat("Profiler failed to register with error: %d.", err));
	profilers.insert(in_name_arg, in_profiler);
}

void EngineDebugger::unregister_profiler(const StringName &in_name_arg) {
	RETURN_IF_MSG(!profilers.has(in_name_arg), vformat("Profiler not registered: '%s'.", in_name_arg));
	profilers[in_name_arg]->unbind();
	profilers.erase(in_name_arg);
}

bool EngineDebugger::is_profiling(const StringName &in_name_arg) {
	return ::EngineDebugger::is_profiling(in_name_arg);
}

bool EngineDebugger::has_profiler(const StringName &in_name_arg) {
	return ::EngineDebugger::has_profiler(in_name_arg);
}

void EngineDebugger::profiler_add_frame_data(const StringName &in_name_arg, const Array &in_data_arg) {
	::EngineDebugger::profiler_add_frame_data(in_name_arg, in_data_arg);
}

void EngineDebugger::profiler_enable(const StringName &in_name_arg, bool in_enabled, const Array &in_opts) {
	if (::EngineDebugger::get_singleton()) {
		::EngineDebugger::get_singleton()->profiler_enable(in_name_arg, in_enabled, in_opts);
	}
}

void EngineDebugger::register_message_capture(const StringName &in_name_arg, const Callable &in_callable) {
	RETURN_IF_MSG(captures.has(in_name_arg) || has_capture(in_name_arg), vformat("Capture already registered: '%s'.", in_name_arg));
	captures.insert(in_name_arg, in_callable);
	Callable &c = captures[in_name_arg];
	::EngineDebugger::Capture capture(&c, &EngineDebugger::call_capture);
	::EngineDebugger::register_message_capture(in_name_arg, capture);
}

void EngineDebugger::unregister_message_capture(const StringName &in_name_arg) {
	RETURN_IF_MSG(!captures.has(in_name_arg), vformat("Capture not registered: '%s'.", in_name_arg));
	::EngineDebugger::unregister_message_capture(in_name_arg);
	captures.erase(in_name_arg);
}

bool EngineDebugger::has_capture(const StringName &in_name_arg) {
	return ::EngineDebugger::has_capture(in_name_arg);
}

void EngineDebugger::send_message(const String &in_msg_arg, const Array &in_data_arg) {
	RETURN_IF_MSG(!::EngineDebugger::is_active(), "Can't send message. No active debugger");
	::EngineDebugger::get_singleton()->send_message(in_msg_arg, in_data_arg);
}

void EngineDebugger::debug(bool in_can_continue, bool in_is_error_breakpoint) {
	RETURN_IF_MSG(!::EngineDebugger::is_active(), "Can't send debug. No active debugger");
	::EngineDebugger::get_singleton()->debug(in_can_continue, in_is_error_breakpoint);
}

void EngineDebugger::script_debug(ScriptLanguage *in_lang, bool in_can_continue, bool in_is_error_breakpoint) {
	RETURN_IF_MSG(!::EngineDebugger::get_script_debugger(), "Can't send debug. No active debugger");
	::EngineDebugger::get_script_debugger()->debug(in_lang, in_can_continue, in_is_error_breakpoint);
}

Error EngineDebugger::call_capture(void *in_user, const String &in_cmd, const Array &in_data_arg, bool &out_captured) {
	Callable &capture = *(Callable *)in_user;
	if (!capture.is_valid()) {
		return FAILED;
	}
	Variant cmd = in_cmd, data = in_data_arg;
	const Variant *args[2] = { &cmd, &data };
	Variant retval;
	Callable::CallError err;
	capture.callp(args, 2, retval, err);
	RETURN_VALUE_IF_MSG(err.error != Callable::CallError::CALL_OK, FAILED, vformat("Error calling 'capture' to callable: %s.", Variant::get_callable_error_text(capture, args, 2, err)));
	RETURN_VALUE_IF_MSG(retval.get_type() != Variant::BOOL, FAILED, vformat("Error calling 'capture' to callable: '%s'. Return type is not bool.", String(capture)));
	out_captured = retval;
	return OK;
}

void EngineDebugger::line_poll() {
	RETURN_IF_MSG(!::EngineDebugger::is_active(), "Can't poll. No active debugger");
	::EngineDebugger::get_singleton()->line_poll();
}

void EngineDebugger::set_lines_left(int in_lines) {
	RETURN_IF_MSG(!::EngineDebugger::get_script_debugger(), "Can't set lines left. No active debugger");
	::EngineDebugger::get_script_debugger()->set_lines_left(in_lines);
}

int EngineDebugger::get_lines_left() const {
	RETURN_VALUE_IF_MSG(!::EngineDebugger::get_script_debugger(), 0, "Can't get lines left. No active debugger");
	return ::EngineDebugger::get_script_debugger()->get_lines_left();
}

void EngineDebugger::set_depth(int in_depth) {
	RETURN_IF_MSG(!::EngineDebugger::get_script_debugger(), "Can't set depth. No active debugger");
	::EngineDebugger::get_script_debugger()->set_depth(in_depth);
}

int EngineDebugger::get_depth() const {
	RETURN_VALUE_IF_MSG(!::EngineDebugger::get_script_debugger(), 0, "Can't get depth. No active debugger");
	return ::EngineDebugger::get_script_debugger()->get_depth();
}

bool EngineDebugger::is_breakpoint(int in_line, const StringName &in_source) const {
	RETURN_VALUE_IF_MSG(!::EngineDebugger::get_script_debugger(), false, "Can't check breakpoint. No active debugger");
	return ::EngineDebugger::get_script_debugger()->is_breakpoint(in_line, in_source);
}

bool EngineDebugger::is_skipping_breakpoints() const {
	RETURN_VALUE_IF_MSG(!::EngineDebugger::get_script_debugger(), false, "Can't check skipping breakpoint. No active debugger");
	return ::EngineDebugger::get_script_debugger()->is_skipping_breakpoints();
}

void EngineDebugger::insert_breakpoint(int in_line, const StringName &in_source) {
	RETURN_IF_MSG(!::EngineDebugger::get_script_debugger(), "Can't insert breakpoint. No active debugger");
	::EngineDebugger::get_script_debugger()->insert_breakpoint(in_line, in_source);
}

void EngineDebugger::remove_breakpoint(int in_line, const StringName &in_source) {
	RETURN_IF_MSG(!::EngineDebugger::get_script_debugger(), "Can't remove breakpoint. No active debugger");
	::EngineDebugger::get_script_debugger()->remove_breakpoint(in_line, in_source);
}

void EngineDebugger::clear_breakpoints() {
	RETURN_IF_MSG(!::EngineDebugger::get_script_debugger(), "Can't clear breakpoints. No active debugger");
	::EngineDebugger::get_script_debugger()->clear_breakpoints();
}

EngineDebugger::~EngineDebugger() {
	for (const KeyValue<StringName, Callable> &E : captures) {
		::EngineDebugger::unregister_message_capture(E.key);
	}
	captures.clear();
}

void EngineDebugger::register_members() {
	ClassRegistry::bind_method(D_METHOD("is_active"), &EngineDebugger::is_active);

	ClassRegistry::bind_method(D_METHOD("register_profiler", "name", "profiler"), &EngineDebugger::register_profiler);
	ClassRegistry::bind_method(D_METHOD("unregister_profiler", "name"), &EngineDebugger::unregister_profiler);

	ClassRegistry::bind_method(D_METHOD("is_profiling", "name"), &EngineDebugger::is_profiling);
	ClassRegistry::bind_method(D_METHOD("has_profiler", "name"), &EngineDebugger::has_profiler);

	ClassRegistry::bind_method(D_METHOD("profiler_add_frame_data", "name", "data"), &EngineDebugger::profiler_add_frame_data);
	ClassRegistry::bind_method(D_METHOD("profiler_enable", "name", "enable", "arguments"), &EngineDebugger::profiler_enable, DEFVAL(Array()));

	ClassRegistry::bind_method(D_METHOD("register_message_capture", "name", "callable"), &EngineDebugger::register_message_capture);
	ClassRegistry::bind_method(D_METHOD("unregister_message_capture", "name"), &EngineDebugger::unregister_message_capture);
	ClassRegistry::bind_method(D_METHOD("has_capture", "name"), &EngineDebugger::has_capture);

	ClassRegistry::bind_method(D_METHOD("line_poll"), &EngineDebugger::line_poll);

	ClassRegistry::bind_method(D_METHOD("send_message", "message", "data"), &EngineDebugger::send_message);
	ClassRegistry::bind_method(D_METHOD("debug", "can_continue", "is_error_breakpoint"), &EngineDebugger::debug, DEFVAL(true), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("script_debug", "language", "can_continue", "is_error_breakpoint"), &EngineDebugger::script_debug, DEFVAL(true), DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("set_lines_left", "lines"), &EngineDebugger::set_lines_left);
	ClassRegistry::bind_method(D_METHOD("get_lines_left"), &EngineDebugger::get_lines_left);

	ClassRegistry::bind_method(D_METHOD("set_depth", "depth"), &EngineDebugger::set_depth);
	ClassRegistry::bind_method(D_METHOD("get_depth"), &EngineDebugger::get_depth);

	ClassRegistry::bind_method(D_METHOD("is_breakpoint", "line", "source"), &EngineDebugger::is_breakpoint);
	ClassRegistry::bind_method(D_METHOD("is_skipping_breakpoints"), &EngineDebugger::is_skipping_breakpoints);
	ClassRegistry::bind_method(D_METHOD("insert_breakpoint", "line", "source"), &EngineDebugger::insert_breakpoint);
	ClassRegistry::bind_method(D_METHOD("remove_breakpoint", "line", "source"), &EngineDebugger::remove_breakpoint);
	ClassRegistry::bind_method(D_METHOD("clear_breakpoints"), &EngineDebugger::clear_breakpoints);
}

Variant WeakRef::get_ref() const {
	if (ref.is_null()) {
		return Variant();
	}

	Object *obj = ObjectRegistry::get_instance(ref);
	if (!obj) {
		return Variant();
	}
	RefCounted *r = cast_to<RefCounted>(obj);
	if (r) {
		return Ref<RefCounted>(r);
	}

	return obj;
}

void WeakRef::set_obj(Object *in_object) {
	ref = in_object ? in_object->get_instance_id() : ObjectID();
}

void WeakRef::set_ref(const Ref<RefCounted> &in_ref) {
	ref = in_ref.is_valid() ? in_ref->get_instance_id() : ObjectID();
}

void WeakRef::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_ref"), &WeakRef::get_ref);
}

} // namespace ScriptApi
