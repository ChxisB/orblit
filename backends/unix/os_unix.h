/**************************************************************************/
/*  os_unix.h                                                             */

#pragma once

#ifdef UNIX_ENABLED

#include "backends/unix/os_unix_iconv.h"
#include "backends/unix/os_unix_process.h"
#include "backends/unix/os_unix_time.h"
#include "core/os/os.h"

class OS_Unix : public OS {
	// Queries only read the state of the children, but they may reap one.
	mutable UnixChildTable child_table;
	UnixClock ticks_clock;
	UnixIconv converter;

protected:
	// UNIX only handles the core functions.
	// inheriting platforms under unix (eg. X11) should handle the rest

	virtual void initialize_core();
	virtual int unix_initialize_audio(int in_audio_driver);

	virtual void finalize_core() override;

public:
	OS_Unix();

	virtual Vector<String> get_video_adapter_driver_info() const override;

	virtual String get_stdin_string(int64_t in_buffer_size = 1024) override;
	virtual PackedByteArray get_stdin_buffer(int64_t in_buffer_size = 1024) override;
	virtual StdHandleType get_stdin_type() const override;
	virtual StdHandleType get_stdout_type() const override;
	virtual StdHandleType get_stderr_type() const override;

	virtual Error open_dynamic_library(const String &in_path, void *&in_library_handle, NativeExtensionData *in_data_arg = nullptr) override;
	virtual Error close_dynamic_library(void *in_library_handle) override;
	virtual Error get_dynamic_library_symbol_handle(void *in_library_handle, const String &in_name_arg, void *&in_symbol_handle, bool in_optional = false) override;

	virtual Error set_cwd(const String &in_cwd) override;
	virtual String get_cwd() const override;

	virtual String get_name() const override;
	virtual String get_distribution_name() const override;
	virtual String get_version() const override;

	virtual String get_temp_path() const override;

	virtual DateTime get_datetime(bool in_utc) const override;
	virtual TimeZoneInfo get_time_zone_info() const override;

	virtual double get_unix_time() const override;

	virtual void delay_usec(uint32_t in_usec) const override;
	virtual uint64_t get_ticks_usec() const override;

	virtual Dictionary get_memory_info() const override;

	virtual String multibyte_to_string(const String &in_encoding, const PackedByteArray &in_array) const override;
	virtual PackedByteArray string_to_multibyte(const String &in_encoding, const String &in_string_arg) const override;

	virtual Error execute(const String &in_path, const List<String> &in_arguments, String *out_pipe_arg = nullptr, int *out_exitcode = nullptr, bool read_stderr = false, Mutex *in_pipe_mutex = nullptr, bool in_open_console = false) override;
	virtual Dictionary execute_with_pipe(const String &in_path, const List<String> &in_arguments, bool in_blocking = true) override;
	virtual Error create_process(const String &in_path, const List<String> &in_arguments, ProcessID *out_child_id = nullptr, bool in_open_console = false) override;
	virtual Error kill(const ProcessID &in_pid) override;
	virtual int get_process_id() const override;
	virtual bool is_process_running(const ProcessID &in_pid) const override;
	virtual int get_process_exit_code(const ProcessID &in_pid) const override;

	virtual bool has_environment(const String &in_var_arg) const override;
	virtual String get_environment(const String &in_var_arg) const override;
	virtual void set_environment(const String &in_var_arg, const String &in_value) const override;
	virtual void unset_environment(const String &in_var_arg) const override;

	virtual String get_locale() const override;

	virtual void initialize_debugging() override;

	virtual String get_executable_path() const override;
	virtual String get_user_data_dir(const String &in_user_dir) const override;

	virtual String expand_path(const String &in_path) const override;
};

class UnixTerminalLogger : public StdLogger {
public:
	virtual void log_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify = false, ErrorType in_type_arg = ERR_ERROR, const Vector<Ref<ScriptBacktrace>> &in_script_backtraces = {}) override;
	virtual ~UnixTerminalLogger();
};

#endif // UNIX_ENABLED
