/**************************************************************************/
/*  engine_debugger.cpp                                                   */

#include "engine_debugger.h"

#include "core/debugger/local_debugger.h"
#include "core/debugger/remote_debugger.h"
#include "core/debugger/remote_debugger_peer.h"
#include "core/debugger/script_debugger.h"
#include "core/os/os.h"

void (*EngineDebugger::allow_focus_steal_fn)();

void EngineDebugger::register_profiler(const StringName &in_name_arg, const Profiler &in_func_arg) {
	RETURN_IF_MSG(profilers.has(in_name_arg), vformat("Profiler already registered: '%s'.", in_name_arg));
	profilers.insert(in_name_arg, in_func_arg);
}

void EngineDebugger::unregister_profiler(const StringName &in_name_arg) {
	RETURN_IF_MSG(!profilers.has(in_name_arg), vformat("Profiler not registered: '%s'.", in_name_arg));
	Profiler &p = profilers[in_name_arg];
	if (p.active && p.toggle) {
		p.toggle(p.data, false, Array());
		p.active = false;
	}
	profilers.erase(in_name_arg);
}

void EngineDebugger::register_message_capture(const StringName &in_name_arg, Capture in_func_arg) {
	RETURN_IF_MSG(captures.has(in_name_arg), vformat("Capture already registered: '%s'.", in_name_arg));
	captures.insert(in_name_arg, in_func_arg);
}

void EngineDebugger::unregister_message_capture(const StringName &in_name_arg) {
	RETURN_IF_MSG(!captures.has(in_name_arg), vformat("Capture not registered: '%s'.", in_name_arg));
	captures.erase(in_name_arg);
}

void EngineDebugger::register_uri_handler(const String &in_protocol, CreatePeerFunc in_func_arg) {
	RETURN_IF_MSG(protocols.has(in_protocol), vformat("Protocol handler already registered: '%s'.", in_protocol));
	protocols.insert(in_protocol, in_func_arg);
}

void EngineDebugger::profiler_enable(const StringName &in_name_arg, bool in_enabled, const Array &in_opts) {
	RETURN_IF_MSG(!profilers.has(in_name_arg), vformat("Can't change profiler state, no profiler: '%s'.", in_name_arg));
	Profiler &p = profilers[in_name_arg];
	if (p.toggle) {
		p.toggle(p.data, in_enabled, in_opts);
	}
	p.active = in_enabled;
}

void EngineDebugger::profiler_add_frame_data(const StringName &in_name_arg, const Array &in_data_arg) {
	RETURN_IF_MSG(!profilers.has(in_name_arg), vformat("Can't add frame data, no profiler: '%s'.", in_name_arg));
	Profiler &p = profilers[in_name_arg];
	if (p.active && p.add) {
		p.add(p.data, in_data_arg);
	}
}

bool EngineDebugger::is_profiling(const StringName &in_name_arg) {
	return profilers.has(in_name_arg) && profilers[in_name_arg].active;
}

bool EngineDebugger::has_profiler(const StringName &in_name_arg) {
	return profilers.has(in_name_arg);
}

bool EngineDebugger::has_capture(const StringName &in_name_arg) {
	return captures.has(in_name_arg);
}

Error EngineDebugger::capture_parse(const StringName &in_name_arg, const String &in_msg_arg, const Array &in_args, bool &out_captured) {
	out_captured = false;
	RETURN_VALUE_IF_MSG(!captures.has(in_name_arg), ERR_UNCONFIGURED, vformat("Capture not registered: '%s'.", in_name_arg));
	const Capture &cap = captures[in_name_arg];
	return cap.capture(cap.data, in_msg_arg, in_args, out_captured);
}

void EngineDebugger::iteration(uint64_t in_frame_ticks, uint64_t in_process_ticks, uint64_t in_physics_ticks, double in_physics_frame_time) {
	frame_time = USEC_TO_SEC(in_frame_ticks);
	process_time = USEC_TO_SEC(in_process_ticks);
	physics_time = USEC_TO_SEC(in_physics_ticks);
	physics_frame_time = in_physics_frame_time;
	// Notify tick to running profilers
	for (KeyValue<StringName, Profiler> &E : profilers) {
		Profiler &p = E.value;
		if (!p.active || !p.tick) {
			continue;
		}
		p.tick(p.data, frame_time, process_time, physics_time, physics_frame_time);
	}
	singleton->poll_events(true);
}

void EngineDebugger::initialize(const String &in_uri, bool in_skip_breakpoints, bool in_ignore_error_breaks, const Vector<String> &in_breakpoints, void (*in_allow_focus_steal_fn)()) {
	register_uri_handler("tcp://", RemoteDebuggerPeerTCP::create_tcp); // TCP is the default protocol. Platforms/modules can add more.
#ifdef UNIX_ENABLED
	register_uri_handler("unix://", RemoteDebuggerPeerTCP::create_unix);
#endif
	if (in_uri.is_empty()) {
		return;
	}
	if (in_uri == "local://") {
		singleton = heap_new(LocalDebugger);
		script_debugger = heap_new(ScriptDebugger);
		// Tell the OS that we want to handle termination signals.
		OS::get_singleton()->initialize_debugging();
	} else if (in_uri.contains("://")) {
		const String proto = in_uri.substr(0, in_uri.find("://") + 3);
		CreatePeerFunc *create_fn = protocols.getptr(proto);
		RETURN_IF_NULL_MSG(create_fn, vformat("Invalid protocol: %s.", proto));

		Ref<RemoteDebuggerPeer> peer = (*create_fn)(in_uri);
		if (peer.is_null()) {
			return;
		}
		singleton = heap_new(RemoteDebugger(Ref<RemoteDebuggerPeer>(peer)));
		script_debugger = heap_new(ScriptDebugger);
		// Notify editor of our pid (to allow focus stealing).
		Array msg = { OS::get_singleton()->get_process_id() };
		singleton->send_message("set_pid", msg);
	}
	if (!singleton) {
		return;
	}

	// There is a debugger, parse breakpoints.
	ScriptDebugger *singleton_script_debugger = singleton->get_script_debugger();
	singleton_script_debugger->set_skip_breakpoints(in_skip_breakpoints);
	singleton_script_debugger->set_ignore_error_breaks(in_ignore_error_breaks);

	for (int i = 0; i < in_breakpoints.size(); i++) {
		const String &bp = in_breakpoints[i];
		int sp = bp.rfind_char(':');
		CONTINUE_IF_MSG(sp == -1, vformat("Invalid breakpoint: '%s', expected file:line format.", bp));

		singleton_script_debugger->insert_breakpoint(bp.substr(sp + 1).to_int(), bp.substr(0, sp));
	}

	allow_focus_steal_fn = in_allow_focus_steal_fn;
}

void EngineDebugger::deinitialize() {
	if (singleton) {
		// Stop all profilers
		for (const KeyValue<StringName, Profiler> &E : profilers) {
			if (E.value.active) {
				singleton->profiler_enable(E.key, false);
			}
		}

		// Flush any remaining message
		singleton->poll_events(false);

		heap_delete(singleton);
		singleton = nullptr;
	}

	// Clear profilers/captures/protocol handlers.
	profilers.clear();
	captures.clear();
	protocols.clear();
}

EngineDebugger::~EngineDebugger() {
	heap_delete(script_debugger);
	script_debugger = nullptr;
	singleton = nullptr;
}
