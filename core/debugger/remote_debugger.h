/**************************************************************************/
/*  remote_debugger.h                                                     */

#pragma once

#include "core/debugger/debugger_marshalls.h"
#include "core/debugger/engine_debugger.h"
#include "core/debugger/remote_debugger_peer.h"
#include "core/string/ustring.h"
#include "core/variant/array.h"

class RemoteDebugger : public EngineDebugger {
public:
	enum MessageType {
		MESSAGE_TYPE_LOG,
		MESSAGE_TYPE_ERROR,
		MESSAGE_TYPE_LOG_RICH,
		MESSAGE_TYPE_EDITOR,
	};

private:
	typedef DebuggerMarshalls::OutputError ErrorMessage;

	class PerformanceProfiler;

	Ref<PerformanceProfiler> performance_profiler;

	Ref<RemoteDebuggerPeer> peer;

	struct OutputString {
		String message;
		MessageType type;
	};
	List<OutputString> output_strings;
	List<ErrorMessage> errors;

	int n_messages_dropped = 0;
	int max_errors_per_second = 0;
	int max_chars_per_second = 0;
	int max_warnings_per_second = 0;
	int n_errors_dropped = 0;
	int n_warnings_dropped = 0;
	int char_count = 0;
	int err_count = 0;
	int warn_count = 0;
	int last_reset = 0;
	bool reload_all_scripts = false;
	Array script_paths_to_reload;

	// Make handlers and send_message thread safe.
	Mutex mutex;
	bool flushing = false;
	Thread::ID flush_thread = 0;

	struct Message {
		String message;
		Array data;
	};

	HashMap<Thread::ID, List<Message>> messages;
	HashSet<Thread::ID> threads_in_break;

	void _poll_messages();
	bool _has_messages();
	Array _get_message();

	PrintHandlerList phl;
	static void _print_handler(void *in_this, const String &in_string_arg, bool in_error_arg, bool in_rich);
	ErrorHandlerList eh;
	static void _err_handler(void *in_this, const char *in_func_arg, const char *in_file, int in_line, const char *in_err, const char *in_descr, bool in_editor_notify, ErrorHandlerType in_type_arg);

	ErrorMessage _create_overflow_error(const String &in_what, const String &in_descr);
	Error _put_msg(const String &in_message, const Array &in_data_arg);

	bool is_peer_connected() { return peer->is_peer_connected(); }
	void flush_output();

	void _send_stack_vars(List<String> &in_names, List<Variant> &in_vals, int in_type_arg);

	Error _profiler_capture(const String &in_cmd, const Array &in_data_arg, bool &out_captured);
	Error _core_capture(const String &in_cmd, const Array &in_data_arg, bool &out_captured);
	Error _try_capture(const String &in_name_arg, const Array &in_data_arg, bool &out_captured);

public:
	// Overrides
	void poll_events(bool in_is_idle);
	void send_message(const String &in_message, const Array &in_args);
	void send_error(const String &in_func_arg, const String &in_file, int in_line, const String &in_err, const String &in_descr, bool in_editor_notify, ErrorHandlerType in_type_arg);
	void debug(bool in_can_continue = true, bool in_is_error_breakpoint = false);

	explicit RemoteDebugger(Ref<RemoteDebuggerPeer> in_peer);
	~RemoteDebugger();
};
