/**************************************************************************/
/*  engine_debugger.h                                                     */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/vector.h"
#include "core/object/ref_counted.h"
#include "core/string/string_name.h"
#include "core/string/ustring.h"
#include "core/variant/array.h"

class RemoteDebuggerPeer;
class ScriptDebugger;

class EngineDebugger {
public:
	typedef void (*ProfilingToggle)(void *in_user, bool in_enable, const Array &in_opts);
	typedef void (*ProfilingTick)(void *in_user, double in_frame_time, double in_process_time, double in_physics_time, double in_physics_frame_time);
	typedef void (*ProfilingAdd)(void *in_user, const Array &in_arr);

	typedef Error (*CaptureFunc)(void *in_user, const String &in_msg_arg, const Array &in_args, bool &out_captured);

	typedef Ref<RemoteDebuggerPeer> (*CreatePeerFunc)(const String &in_uri);

	class Profiler {
		friend class EngineDebugger;

		ProfilingToggle toggle = nullptr;
		ProfilingAdd add = nullptr;
		ProfilingTick tick = nullptr;
		void *data = nullptr;
		bool active = false;

	public:
		Profiler() {}
		Profiler(void *in_data_arg, ProfilingToggle in_toggle, ProfilingAdd in_add, ProfilingTick in_tick) {
			data = in_data_arg;
			toggle = in_toggle;
			add = in_add;
			tick = in_tick;
		}
	};

	class Capture {
		friend class EngineDebugger;

		CaptureFunc capture = nullptr;
		void *data = nullptr;

	public:
		Capture() {}
		Capture(void *in_data_arg, CaptureFunc in_capture) {
			data = in_data_arg;
			capture = in_capture;
		}
	};

private:
	double frame_time = 0.0;
	double process_time = 0.0;
	double physics_time = 0.0;
	double physics_frame_time = 0.0;

	uint32_t poll_every = 0;

protected:
	static inline EngineDebugger *singleton = nullptr;
	static inline ScriptDebugger *script_debugger = nullptr;

	static inline HashMap<StringName, Profiler> profilers;
	static inline HashMap<StringName, Capture> captures;
	static inline HashMap<String, CreatePeerFunc> protocols;

	static void (*allow_focus_steal_fn)();

public:
	_FORCE_INLINE_ static EngineDebugger *get_singleton() { return singleton; }
	_FORCE_INLINE_ static bool is_active() { return singleton != nullptr && script_debugger != nullptr; }

	_FORCE_INLINE_ static ScriptDebugger *get_script_debugger() { return script_debugger; }

	static void initialize(const String &in_uri, bool in_skip_breakpoints, bool in_ignore_error_breaks, const Vector<String> &in_breakpoints, void (*in_allow_focus_steal_fn)());
	static void deinitialize();
	static void register_profiler(const StringName &in_name_arg, const Profiler &in_profiler);
	static void unregister_profiler(const StringName &in_name_arg);
	static bool is_profiling(const StringName &in_name_arg);
	static bool has_profiler(const StringName &in_name_arg);
	static void profiler_add_frame_data(const StringName &in_name_arg, const Array &in_data_arg);

	static void register_message_capture(const StringName &in_name_arg, Capture in_func_arg);
	static void unregister_message_capture(const StringName &in_name_arg);
	static bool has_capture(const StringName &in_name_arg);

	static void register_uri_handler(const String &in_protocol, CreatePeerFunc in_func_arg);

	void iteration(uint64_t in_frame_ticks, uint64_t in_process_ticks, uint64_t in_physics_ticks, double in_physics_frame_time);
	void profiler_enable(const StringName &in_name_arg, bool in_enabled, const Array &in_opts = Array());
	Error capture_parse(const StringName &in_name_arg, const String &in_msg_arg, const Array &in_args, bool &out_captured);

	void line_poll() {
		// The purpose of this is just processing events every now and then when the script might get too busy otherwise bugs like infinite loops can't be caught.
		if (unlikely(poll_every % 2048) == 0) {
			poll_events(false);
		}
		poll_every++;
	}

	virtual void poll_events(bool in_is_idle) {}
	virtual void send_message(const String &in_msg_arg, const Array &in_data_arg) = 0;
	virtual void send_error(const String &in_func_arg, const String &in_file, int in_line, const String &in_err, const String &in_descr, bool in_editor_notify, ErrorHandlerType in_type_arg) = 0;
	virtual void debug(bool in_can_continue = true, bool in_is_error_breakpoint = false) = 0;

	virtual ~EngineDebugger();
};
