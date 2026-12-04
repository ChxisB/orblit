/**************************************************************************/
/*  remote_debugger.cpp                                                   */

#include "remote_debugger.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/debugger/debugger_marshalls.h"
#include "core/debugger/engine_debugger.h"
#include "core/debugger/engine_profiler.h"
#include "core/debugger/script_debugger.h"
#include "core/input/input.h"
#include "core/io/resource_loader.h"
#include "core/math/expression.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "systems/display/display_system.h"

class RemoteDebugger::PerformanceProfiler : public EngineProfiler {
	Object *performance = nullptr;
	int last_perf_time = 0;
	uint64_t last_monitor_modification_time = 0;

public:
	void toggle(bool in_enable, const Array &in_opts) override {}
	void add(const Array &in_data_arg) override {}
	void tick(double in_frame_time, double in_process_time, double in_physics_time, double in_physics_frame_time) override {
		if (!performance) {
			return;
		}

		uint64_t pt = OS::get_singleton()->get_ticks_msec();
		if (pt - last_perf_time < 1000) {
			return;
		}
		last_perf_time = pt;

		Array custom_monitor_names = performance->call("get_custom_monitor_names");
		Array custom_monitor_types = performance->call("get_custom_monitor_types");

		Array custom_monitor_data;
		custom_monitor_data.push_back(custom_monitor_names);
		custom_monitor_data.push_back(custom_monitor_types);

		uint64_t monitor_modification_time = performance->call("get_monitor_modification_time");
		if (monitor_modification_time > last_monitor_modification_time) {
			last_monitor_modification_time = monitor_modification_time;
			EngineDebugger::get_singleton()->send_message("performance:profile_names", custom_monitor_data);
		}

		int max = performance->get("MONITOR_MAX");
		Array arr;
		arr.resize(max + custom_monitor_names.size());
		for (int i = 0; i < max; i++) {
			arr[i] = performance->call("get_monitor", i);
		}

		for (int i = 0; i < custom_monitor_names.size(); i++) {
			Variant monitor_value = performance->call("get_custom_monitor", custom_monitor_names[i]);
			if (!monitor_value.is_num()) {
				PRINT_ERROR(vformat("Value of custom monitor '%s' is not a number.", String(custom_monitor_names[i])));
				arr[i + max] = Variant();
			} else {
				arr[i + max] = monitor_value;
			}
		}

		EngineDebugger::get_singleton()->send_message("performance:profile_frame", arr);
	}

	explicit PerformanceProfiler(Object *in_performance) {
		performance = in_performance;
	}
};

Error RemoteDebugger::_put_msg(const String &in_message, const Array &in_data_arg) {
	Array msg = { in_message, Thread::get_caller_id(), in_data_arg };
	Error err = peer->put_message(msg);
	if (err != OK) {
		n_messages_dropped++;
	}
	return err;
}

void RemoteDebugger::_err_handler(void *in_this, const char *in_func_arg, const char *in_file, int in_line, const char *in_err, const char *in_descr, bool in_editor_notify, ErrorHandlerType in_type_arg) {
	RemoteDebugger *rd = static_cast<RemoteDebugger *>(in_this);
	if (rd->flushing && Thread::get_caller_id() == rd->flush_thread) { // Can't handle recursive errors during flush.
		return;
	}

	Vector<ScriptLanguage::StackInfo> si;

	for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
		si = ScriptSystem::get_language(i)->debug_get_current_stack_info();
		if (si.size()) {
			break;
		}
	}

	// send_error will lock internally.
	rd->script_debugger->send_error(String::utf8(in_func_arg), String::utf8(in_file), in_line, String::utf8(in_err), String::utf8(in_descr), in_editor_notify, in_type_arg, si);
}

void RemoteDebugger::_print_handler(void *in_this, const String &in_string_arg, bool in_error_arg, bool in_rich) {
	RemoteDebugger *rd = static_cast<RemoteDebugger *>(in_this);

	if (rd->flushing && Thread::get_caller_id() == rd->flush_thread) { // Can't handle recursive prints during flush.
		return;
	}

	String s = in_string_arg;
	int allowed_chars = MIN(MAX(rd->max_chars_per_second - rd->char_count, 0), s.length());

	if (allowed_chars == 0 && s.length() > 0) {
		return;
	}

	if (allowed_chars < s.length()) {
		s = s.substr(0, allowed_chars);
	}

	MutexLock lock(rd->mutex);

	rd->char_count += allowed_chars;
	bool overflowed = rd->char_count >= rd->max_chars_per_second;
	if (rd->is_peer_connected()) {
		if (overflowed) {
			s += "[...]";
		}

		OutputString output_string;
		output_string.message = s;
		if (in_error_arg) {
			output_string.type = MESSAGE_TYPE_ERROR;
		} else if (in_rich) {
			output_string.type = MESSAGE_TYPE_LOG_RICH;
		} else {
			output_string.type = MESSAGE_TYPE_LOG;
		}
		rd->output_strings.push_back(output_string);

		if (overflowed) {
			output_string.message = "[output overflow, print less text!]";
			output_string.type = MESSAGE_TYPE_ERROR;
			rd->output_strings.push_back(output_string);
		}
	}
}

RemoteDebugger::ErrorMessage RemoteDebugger::_create_overflow_error(const String &in_what, const String &in_descr) {
	ErrorMessage oe;
	oe.error = in_what;
	oe.error_descr = in_descr;
	oe.warning = false;
	uint64_t time = OS::get_singleton()->get_ticks_msec();
	oe.hr = time / 3600000;
	oe.min = (time / 60000) % 60;
	oe.sec = (time / 1000) % 60;
	oe.msec = time % 1000;
	return oe;
}

void RemoteDebugger::flush_output() {
	MutexLock lock(mutex);
	flush_thread = Thread::get_caller_id();
	flushing = true;
	if (!is_peer_connected()) {
		return;
	}

	if (n_messages_dropped > 0) {
		ErrorMessage err_msg = _create_overflow_error("TOO_MANY_MESSAGES", "Too many messages! " + String::num_int64(n_messages_dropped) + " messages were dropped. Profiling might misbheave, try raising 'network/limits/debugger/max_queued_messages' in project setting.");
		if (_put_msg("error", err_msg.serialize()) == OK) {
			n_messages_dropped = 0;
		}
	}

	if (output_strings.size()) {
		// Join output strings so we generate less messages.
		Vector<String> joined_log_strings;
		Vector<String> strings;
		Vector<int> types;
		for (const OutputString &output_string : output_strings) {
			if (output_string.type == MESSAGE_TYPE_ERROR) {
				if (!joined_log_strings.is_empty()) {
					strings.push_back(String("\n").join(joined_log_strings));
					types.push_back(MESSAGE_TYPE_LOG);
					joined_log_strings.clear();
				}
				strings.push_back(output_string.message);
				types.push_back(MESSAGE_TYPE_ERROR);
			} else if (output_string.type == MESSAGE_TYPE_LOG_RICH) {
				if (!joined_log_strings.is_empty()) {
					strings.push_back(String("\n").join(joined_log_strings));
					types.push_back(MESSAGE_TYPE_LOG_RICH);
					joined_log_strings.clear();
				}
				strings.push_back(output_string.message);
				types.push_back(MESSAGE_TYPE_LOG_RICH);
			} else {
				joined_log_strings.push_back(output_string.message);
			}
		}

		if (!joined_log_strings.is_empty()) {
			strings.push_back(String("\n").join(joined_log_strings));
			types.push_back(MESSAGE_TYPE_LOG);
		}

		Array arr = { strings, types };
		_put_msg("output", arr);
		output_strings.clear();
	}

	while (errors.size()) {
		ErrorMessage oe = errors.front()->get();
		_put_msg("error", oe.serialize());
		errors.pop_front();
	}

	// Update limits
	uint64_t ticks = OS::get_singleton()->get_ticks_usec() / 1000;

	if (ticks - last_reset > 1000) {
		last_reset = ticks;
		char_count = 0;
		err_count = 0;
		n_errors_dropped = 0;
		warn_count = 0;
		n_warnings_dropped = 0;
	}
	flushing = false;
}

void RemoteDebugger::send_message(const String &in_message, const Array &in_args) {
	MutexLock lock(mutex);
	if (is_peer_connected()) {
		_put_msg(in_message, in_args);
	}
}

void RemoteDebugger::send_error(const String &in_func_arg, const String &in_file, int in_line, const String &in_err, const String &in_descr, bool in_editor_notify, ErrorHandlerType in_type_arg) {
	ErrorMessage oe;
	oe.error = in_err;
	oe.error_descr = in_descr;
	oe.source_file = in_file;
	oe.source_line = in_line;
	oe.source_func = in_func_arg;
	oe.warning = in_type_arg == ERR_HANDLER_WARNING;
	uint64_t time = OS::get_singleton()->get_ticks_msec();
	oe.hr = time / 3600000;
	oe.min = (time / 60000) % 60;
	oe.sec = (time / 1000) % 60;
	oe.msec = time % 1000;
	oe.callstack.append_array(script_debugger->get_error_stack_info());

	if (flushing && Thread::get_caller_id() == flush_thread) { // Can't handle recursive errors during flush.
		return;
	}

	MutexLock lock(mutex);

	if (oe.warning) {
		warn_count++;
	} else {
		err_count++;
	}

	if (is_peer_connected()) {
		if (oe.warning) {
			if (warn_count > max_warnings_per_second) {
				n_warnings_dropped++;
				if (n_warnings_dropped == 1) {
					// Only print one message about dropping per second
					ErrorMessage overflow = _create_overflow_error("TOO_MANY_WARNINGS", "Too many warnings! Ignoring warnings for up to 1 second.");
					errors.push_back(overflow);
				}
			} else {
				errors.push_back(oe);
			}
		} else {
			if (err_count > max_errors_per_second) {
				n_errors_dropped++;
				if (n_errors_dropped == 1) {
					// Only print one message about dropping per second
					ErrorMessage overflow = _create_overflow_error("TOO_MANY_ERRORS", "Too many errors! Ignoring errors for up to 1 second.");
					errors.push_back(overflow);
				}
			} else {
				errors.push_back(oe);
			}
		}
	}
}

void RemoteDebugger::_send_stack_vars(List<String> &in_names, List<Variant> &in_vals, int in_type_arg) {
	DebuggerMarshalls::ScriptStackVariable stvar;
	List<String>::Element *E = in_names.front();
	List<Variant>::Element *F = in_vals.front();
	while (E) {
		stvar.name = E->get();
		stvar.value = F->get();
		stvar.type = in_type_arg;
		stvar.type_hint = DebuggerMarshalls::parse_type_from_variant(F->get());
		send_message("stack_frame_var", stvar.serialize());
		E = E->next();
		F = F->next();
	}
}

Error RemoteDebugger::_try_capture(const String &in_msg_arg, const Array &in_data_arg, bool &out_captured) {
	const int idx = in_msg_arg.find_char(':');
	out_captured = false;
	if (idx < 0) { // No prefix, unknown message.
		return OK;
	}
	const String cap = in_msg_arg.substr(0, idx);
	if (!has_capture(cap)) {
		return ERR_UNAVAILABLE; // Unknown message...
	}
	const String msg = in_msg_arg.substr(idx + 1);
	return capture_parse(cap, msg, in_data_arg, out_captured);
}

void RemoteDebugger::_poll_messages() {
	MutexLock mutex_lock(mutex);

	peer->poll();
	while (peer->has_message()) {
		Array cmd = peer->get_message();
		CONTINUE_IF(cmd.size() != 3);
		CONTINUE_IF(cmd[0].get_type() != Variant::STRING);
		CONTINUE_IF(cmd[1].get_type() != Variant::INT);
		CONTINUE_IF(cmd[2].get_type() != Variant::ARRAY);

		Thread::ID thread = cmd[1];

		if (!messages.has(thread)) {
			continue; // This thread is not around to receive the messages
		}

		Message msg;
		msg.message = cmd[0];
		msg.data = cmd[2];
		messages[thread].push_back(msg);
	}
}

bool RemoteDebugger::_has_messages() {
	MutexLock mutex_lock(mutex);
	return messages.has(Thread::get_caller_id()) && !messages[Thread::get_caller_id()].is_empty();
}

Array RemoteDebugger::_get_message() {
	MutexLock mutex_lock(mutex);
	RETURN_VALUE_IF(!messages.has(Thread::get_caller_id()), Array());
	List<Message> &message_list = messages[Thread::get_caller_id()];
	RETURN_VALUE_IF(message_list.is_empty(), Array());

	Array msg;
	msg.resize(2);
	msg[0] = message_list.front()->get().message;
	msg[1] = message_list.front()->get().data;
	message_list.pop_front();
	return msg;
}

void RemoteDebugger::debug(bool in_can_continue, bool in_is_error_breakpoint) {
	//this function is called when there is a debugger break (bug on script)
	//or when execution is paused from editor

	{
		MutexLock lock(mutex);
		// Tests that require mutex.
		if (script_debugger->is_skipping_breakpoints() && !in_is_error_breakpoint) {
			return;
		}

		if (script_debugger->is_ignoring_error_breaks() && in_is_error_breakpoint) {
			return;
		}

		RETURN_IF_MSG(!is_peer_connected(), "Script Debugger failed to connect, but being used anyway.");

		if (!peer->can_block()) {
			return; // Peer does not support blocking IO. We could at least send the error though.
		}

		threads_in_break.insert(Thread::get_caller_id());
	}

	ScriptLanguage *script_lang = script_debugger->get_break_language();
	Array msg = {
		in_can_continue,
		script_lang ? script_lang->debug_get_error() : String(),
		script_lang && (script_lang->debug_get_stack_level_count() > 0),
		Thread::get_caller_id()
	};
	if (allow_focus_steal_fn) {
		allow_focus_steal_fn();
	}
	send_message("debug_enter", msg);

	Input::MouseMode mouse_mode = Input::MouseMode::MOUSE_MODE_VISIBLE;

	if (Thread::is_main_thread()) {
		mouse_mode = Input::get_singleton()->get_mouse_mode();
		if (mouse_mode != Input::MouseMode::MOUSE_MODE_VISIBLE) {
			Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_VISIBLE);
		}
	} else {
		MutexLock mutex_lock(mutex);
		messages.insert(Thread::get_caller_id(), List<Message>());
	}

	while (is_peer_connected()) {
		flush_output();

		_poll_messages();

		if (_has_messages()) {
			Array cmd = _get_message();

			CONTINUE_IF(cmd.size() != 2);
			CONTINUE_IF(cmd[0].get_type() != Variant::STRING);
			CONTINUE_IF(cmd[1].get_type() != Variant::ARRAY);

			String command = cmd[0];
			Array data = cmd[1];

			if (command == "step") {
				script_debugger->set_depth(-1);
				script_debugger->set_lines_left(1);
				break;

			} else if (command == "next") {
				script_debugger->set_depth(0);
				script_debugger->set_lines_left(1);
				break;

			} else if (command == "out") {
				script_debugger->set_depth(1);
				script_debugger->set_lines_left(1);
				break;

			} else if (command == "continue") {
				script_debugger->set_depth(-1);
				script_debugger->set_lines_left(-1);
				break;

			} else if (command == "break") {
				PRINT_ERROR("Got break when already broke!");
				break;

			} else if (command == "get_stack_dump") {
				DebuggerMarshalls::ScriptStackDump dump;
				if (script_lang) {
					int slc = script_lang->debug_get_stack_level_count();
					for (int i = 0; i < slc; i++) {
						ScriptLanguage::StackInfo frame;
						frame.file = script_lang->debug_get_stack_level_source(i);
						frame.line = script_lang->debug_get_stack_level_line(i);
						frame.func = script_lang->debug_get_stack_level_function(i);
						dump.frames.push_back(frame);
					}
				}
				send_message("stack_dump", dump.serialize());

			} else if (command == "get_stack_frame_vars") {
				RETURN_IF(data.size() != 1);
				if (!script_lang) {
					send_message("stack_frame_vars", Array{ 0 });
					continue;
				}
				int lv = data[0];

				List<String> members;
				List<Variant> member_vals;
				if (ScriptInstance *inst = script_lang->debug_get_stack_level_instance(lv)) {
					members.push_back("self");
					member_vals.push_back(inst->get_owner());
				}
				script_lang->debug_get_stack_level_members(lv, &members, &member_vals);
				RETURN_IF(members.size() != member_vals.size());

				List<String> locals;
				List<Variant> local_vals;
				script_lang->debug_get_stack_level_locals(lv, &locals, &local_vals);
				RETURN_IF(locals.size() != local_vals.size());

				List<String> globals;
				List<Variant> globals_vals;
				script_lang->debug_get_globals(&globals, &globals_vals);
				RETURN_IF(globals.size() != globals_vals.size());

				Array var_size = { local_vals.size() + member_vals.size() + globals_vals.size() };
				send_message("stack_frame_vars", var_size);
				_send_stack_vars(locals, local_vals, 0);
				_send_stack_vars(members, member_vals, 1);
				_send_stack_vars(globals, globals_vals, 2);

			} else if (command == "reload_scripts") {
				script_paths_to_reload = data;
			} else if (command == "reload_all_scripts") {
				reload_all_scripts = true;
			} else if (command == "breakpoint") {
				RETURN_IF(data.size() < 3);
				bool set = data[2];
				if (set) {
					script_debugger->insert_breakpoint(data[1], data[0]);
				} else {
					script_debugger->remove_breakpoint(data[1], data[0]);
				}

			} else if (command == "set_skip_breakpoints") {
				RETURN_IF(data.is_empty());
				script_debugger->set_skip_breakpoints(data[0]);
			} else if (command == "set_ignore_error_breaks") {
				RETURN_IF(data.is_empty());
				script_debugger->set_ignore_error_breaks(data[0]);
			} else if (command == "evaluate") {
				String expression_str = data[0];
				int frame = data[1];

				PackedStringArray input_names;
				Array input_vals;

				if (frame > -1) {
					List<String> locals;
					List<Variant> local_vals;
					script_debugger->get_break_language()->debug_get_stack_level_locals(frame, &locals, &local_vals);
					RETURN_IF(locals.size() != local_vals.size());

					for (const String &S : locals) {
						input_names.append(S);
					}

					for (const Variant &V : local_vals) {
						input_vals.append(V);
					}
				}

				List<String> globals;
				List<Variant> globals_vals;
				script_debugger->get_break_language()->debug_get_globals(&globals, &globals_vals);
				RETURN_IF(globals.size() != globals_vals.size());

				for (const String &S : globals) {
					input_names.append(S);
				}

				for (const Variant &V : globals_vals) {
					input_vals.append(V);
				}

				LocalVector<StringName> native_types;
				ClassRegistry::get_class_list(native_types);
				for (const StringName &class_name : native_types) {
					if (!ClassRegistry::is_class_exposed(class_name) || !Engine::get_singleton()->has_singleton(class_name) || Engine::get_singleton()->is_singleton_editor_only(class_name)) {
						continue;
					}

					input_names.append(class_name);
					input_vals.append(Engine::get_singleton()->get_singleton_object(class_name));
				}

				LocalVector<StringName> user_types;
				ScriptSystem::get_global_class_list(user_types);
				for (const StringName &class_name : user_types) {
					String scr_path = ScriptSystem::get_global_class_path(class_name);
					Ref<Script> scr = ResourceLoader::load(scr_path, "Script");
					CONTINUE_IF_MSG(scr.is_null(), vformat(R"(Could not load the global class %s from resource path: "%s".)", class_name, scr_path));

					input_names.append(class_name);
					input_vals.append(scr);
				}

				ScriptInstance *breaked_instance = nullptr;
				if (frame > -1) {
					breaked_instance = script_lang->debug_get_stack_level_instance(frame);
				}

				Expression expression;
				expression.parse(expression_str, input_names);
				const Variant return_val = expression.execute(input_vals, breaked_instance != nullptr ? breaked_instance->get_owner() : nullptr);

				DebuggerMarshalls::ScriptStackVariable stvar;
				stvar.name = expression_str;
				stvar.value = return_val;
				stvar.type = 3;

				send_message("evaluation_return", stvar.serialize());
			} else {
				bool captured = false;
				CONTINUE_IF(_try_capture(command, data, captured) != OK);
				if (!captured) {
					PRINT_WARNING(vformat("Unknown message received from debugger: %s.", command));
				}
			}
		} else {
			OS::get_singleton()->delay_usec(10000);
			if (Thread::is_main_thread()) {
				// If this is a busy loop on the main thread, events still need to be processed.
				DisplaySystem::get_singleton()->force_process_and_drop_events();
			}
		}
	}

	send_message("debug_exit", Array());

	if (Thread::is_main_thread() && mouse_mode != Input::MouseMode::MOUSE_MODE_VISIBLE) {
		Input::get_singleton()->set_mouse_mode(mouse_mode);
	}

	{
		MutexLock mutex_lock(mutex);

		if (!Thread::is_main_thread()) {
			messages.erase(Thread::get_caller_id());
		}

		threads_in_break.erase(Thread::get_caller_id());
	}
}

void RemoteDebugger::poll_events(bool in_is_idle) {
	{
		MutexLock lock(mutex);
		if (threads_in_break.has(Thread::get_caller_id())) {
			// We're already in `RemoteDebugger::debug`, so messages should be handled there instead.
			return;
		}
	}

	flush_output();

	_poll_messages();

	while (_has_messages()) {
		Array arr = _get_message();

		CONTINUE_IF(arr.size() != 2);
		CONTINUE_IF(arr[0].get_type() != Variant::STRING);
		CONTINUE_IF(arr[1].get_type() != Variant::ARRAY);

		const String cmd = arr[0];
		const int idx = cmd.find_char(':');
		bool parsed = false;
		if (idx < 0) { // Not prefix, use scripts capture.
			capture_parse("core", cmd, arr[1], parsed);
			continue;
		}

		const String cap = cmd.substr(0, idx);
		if (!has_capture(cap)) {
			continue; // Unknown message...
		}

		const String msg = cmd.substr(idx + 1);
		capture_parse(cap, msg, arr[1], parsed);
	}

	// Reload scripts during idle poll only.
	if (in_is_idle) {
		if (reload_all_scripts) {
			for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
				ScriptSystem::get_language(i)->reload_all_scripts();
			}
			reload_all_scripts = false;
		} else if (!script_paths_to_reload.is_empty()) {
			Array scripts_to_reload;
			for (const Variant &v : script_paths_to_reload) {
				const String &path = v;
				Error err = OK;
				Ref<Script> script = ResourceCache::get_ref(path);
				if (script.is_null()) {
					if (path.is_resource_file()) {
						script = ResourceLoader::load(path, "", ResourceFormatLoader::CACHE_MODE_REUSE, &err);
					} else {
						// Built-in script that isn't in ResourceCache, no need to reload.
						continue;
					}
				}
				CONTINUE_IF_MSG(err != OK, vformat("Could not reload script '%s': %s", path, error_names[err]));
				CONTINUE_IF_MSG(script.is_null(), vformat("Could not reload script '%s': Not a script!", path, error_names[err]));
				scripts_to_reload.push_back(script);
			}
			for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
				ScriptSystem::get_language(i)->reload_scripts(scripts_to_reload);
			}
		}
		script_paths_to_reload.clear();
	}
}

Error RemoteDebugger::_core_capture(const String &in_cmd, const Array &in_data_arg, bool &out_captured) {
	out_captured = true;
	if (in_cmd == "reload_scripts") {
		script_paths_to_reload = in_data_arg;
	} else if (in_cmd == "reload_all_scripts") {
		reload_all_scripts = true;
	} else if (in_cmd == "breakpoint") {
		RETURN_VALUE_IF(in_data_arg.size() < 3, ERR_INVALID_DATA);
		bool set = in_data_arg[2];
		if (set) {
			script_debugger->insert_breakpoint(in_data_arg[1], in_data_arg[0]);
		} else {
			script_debugger->remove_breakpoint(in_data_arg[1], in_data_arg[0]);
		}

	} else if (in_cmd == "set_skip_breakpoints") {
		RETURN_VALUE_IF(in_data_arg.is_empty(), ERR_INVALID_DATA);
		script_debugger->set_skip_breakpoints(in_data_arg[0]);
	} else if (in_cmd == "set_ignore_error_breaks") {
		RETURN_VALUE_IF(in_data_arg.is_empty(), ERR_INVALID_DATA);
		script_debugger->set_ignore_error_breaks(in_data_arg[0]);
	} else if (in_cmd == "break") {
		script_debugger->debug(script_debugger->get_break_language());
	} else {
		out_captured = false;
	}
	return OK;
}

Error RemoteDebugger::_profiler_capture(const String &in_cmd, const Array &in_data_arg, bool &out_captured) {
	out_captured = false;
	RETURN_VALUE_IF(in_data_arg.is_empty(), ERR_INVALID_DATA);
	RETURN_VALUE_IF(in_data_arg[0].get_type() != Variant::BOOL, ERR_INVALID_DATA);
	RETURN_VALUE_IF(!has_profiler(in_cmd), ERR_UNAVAILABLE);
	Array opts;
	if (in_data_arg.size() > 1) { // Optional profiler parameters.
		RETURN_VALUE_IF(in_data_arg[1].get_type() != Variant::ARRAY, ERR_INVALID_DATA);
		opts = in_data_arg[1];
	}
	out_captured = true;
	profiler_enable(in_cmd, in_data_arg[0], opts);
	return OK;
}

RemoteDebugger::RemoteDebugger(Ref<RemoteDebuggerPeer> in_peer) {
	peer = in_peer;
	max_chars_per_second = GET_PROJECT_SETTING("network/limits/debugger/max_chars_per_second");
	max_errors_per_second = GET_PROJECT_SETTING("network/limits/debugger/max_errors_per_second");
	max_warnings_per_second = GET_PROJECT_SETTING("network/limits/debugger/max_warnings_per_second");

	// Performance Profiler
	Object *perf = Engine::get_singleton()->get_singleton_object("Performance");
	if (perf) {
		performance_profiler.instantiate(perf);
		performance_profiler->bind("performance");
		profiler_enable("performance", true);
	}

	// Core and profiler captures.
	Capture core_cap(this,
			[](void *in_user, const String &in_cmd, const Array &in_data_arg, bool &out_captured) {
				return static_cast<RemoteDebugger *>(in_user)->_core_capture(in_cmd, in_data_arg, out_captured);
			});
	register_message_capture("core", core_cap);
	Capture profiler_cap(this,
			[](void *in_user, const String &in_cmd, const Array &in_data_arg, bool &out_captured) {
				return static_cast<RemoteDebugger *>(in_user)->_profiler_capture(in_cmd, in_data_arg, out_captured);
			});
	register_message_capture("profiler", profiler_cap);

	// Error handlers
	phl.printfunc = _print_handler;
	phl.userdata = this;
	add_print_handler(&phl);

	eh.errfunc = _err_handler;
	eh.userdata = this;
	add_error_handler(&eh);

	messages.insert(Thread::get_main_id(), List<Message>());
}

RemoteDebugger::~RemoteDebugger() {
	remove_print_handler(&phl);
	remove_error_handler(&eh);
}
