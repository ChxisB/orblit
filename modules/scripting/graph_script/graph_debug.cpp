/**************************************************************************/
/*  graph_debug.cpp                                                       */

#include "graph_debug.h"

#include "graph_call.h"
#include "graph_script_language.h"

#include "core/containers/local_vector.h"
#include "core/debugger/script_debugger.h"

namespace {

// The calls running on this thread, outermost first. The debugger's own counts are per thread too.
thread_local LocalVector<GraphCall *> running;

// A script VM does the same on entering and leaving a function. While a step command waits,
// a level below the one that asked does not count steps.
void shift_depth(ScriptDebugger &in_debugger, int in_by) {
	if (in_debugger.get_lines_left() > 0 && in_debugger.get_depth() >= 0) {
		in_debugger.set_depth(in_debugger.get_depth() + in_by);
	}
}

// The line is only looked up in the map of breakpoints when some breakpoint sits on it, because
// building the source costs more than a step.
bool is_breakpoint(const ScriptDebugger &in_debugger, const GraphCall &in_call) {
	const int line = in_call.get_running_step().id;
	return in_debugger.get_breakpoints().has(line) && in_debugger.is_breakpoint(line, GraphDebug::get_source(in_call));
}

Array cut_array(const Array &in_array, int in_max_subitems, int in_max_depth) {
	const int kept = in_max_subitems < 0 ? in_array.size() : MIN(in_array.size(), in_max_subitems);
	Array cut;
	for (int i = 0; i < kept; i++) {
		cut.push_back(GraphDebug::limit(in_array[i], in_max_subitems, in_max_depth));
	}
	if (kept < in_array.size()) {
		cut.push_back(vformat("... %d more", in_array.size() - kept));
	}
	return cut;
}

Dictionary cut_dictionary(const Dictionary &in_dictionary, int in_max_subitems, int in_max_depth) {
	const Array keys = in_dictionary.keys();
	const int kept = in_max_subitems < 0 ? keys.size() : MIN(keys.size(), in_max_subitems);
	Dictionary cut;
	for (int i = 0; i < kept; i++) {
		cut[keys[i]] = GraphDebug::limit(in_dictionary[keys[i]], in_max_subitems, in_max_depth);
	}
	if (kept < keys.size()) {
		cut["..."] = vformat("%d more", keys.size() - kept);
	}
	return cut;
}

GraphCall *at_level(int in_level) {
	return in_level >= 0 && in_level < int(running.size()) ? running[running.size() - 1 - in_level] : nullptr;
}

Error parse_message(void *in_user, const String &in_msg_arg, const Array &in_args, bool &out_captured) {
	out_captured = in_msg_arg == "wire";
	if (!out_captured) {
		return OK;
	}
	RETURN_VALUE_IF(in_args.size() != 3, ERR_INVALID_DATA);
	const String text = GraphDebug::get_wire_text(GraphDebug::get_wire_value(in_args[0], in_args[1], in_args[2]));
	EngineDebugger::get_singleton()->send_message("graph_debug:wire", Array{ in_args[0], in_args[1], in_args[2], text });
	return OK;
}

} // namespace

GraphDebug::Scope::Scope(GraphCall &in_call) {
	if (!EngineDebugger::is_active()) {
		return;
	}
	listed = true;
	running.push_back(&in_call);
	shift_depth(*EngineDebugger::get_script_debugger(), 1);
}

GraphDebug::Scope::~Scope() {
	if (!listed) {
		return;
	}
	running.remove_at(running.size() - 1);
	// The debugger may have gone since the call began.
	if (EngineDebugger::is_active()) {
		shift_depth(*EngineDebugger::get_script_debugger(), -1);
	}
}

void GraphDebug::_stop_if_due(const GraphCall &in_call) {
	ScriptDebugger *debugger = EngineDebugger::get_script_debugger();
	bool stepped = false;
	if (debugger->get_lines_left() > 0) {
		if (debugger->get_depth() <= 0) {
			debugger->set_lines_left(debugger->get_lines_left() - 1);
		}
		stepped = debugger->get_lines_left() <= 0;
	}
	const bool at_breakpoint = is_breakpoint(*debugger, in_call);
	if (stepped || at_breakpoint) {
		GraphScriptLanguage *language = GraphScriptLanguage::get_singleton();
		language->set_break_reason(at_breakpoint ? "Breakpoint" : "Step");
		debugger->debug(language, true, false);
	}
}

// The error text is already the break reason, because the call reported it before this.
void GraphDebug::on_error() {
	if (!EngineDebugger::is_active()) {
		return;
	}
	ScriptDebugger *debugger = EngineDebugger::get_script_debugger();
	if (!debugger->is_ignoring_error_breaks()) {
		debugger->debug(GraphScriptLanguage::get_singleton(), true, true);
	}
}

int GraphDebug::get_level_count() {
	return running.size();
}

const GraphCall *GraphDebug::get_level(int in_level) {
	return at_level(in_level);
}

Variant GraphDebug::get_wire_value(int in_level, int in_step_id, int in_port_arg) {
	GraphCall *call = at_level(in_level);
	if (!call) {
		return Variant();
	}
	for (const GraphCompiledStep &step : call->get_function().steps) {
		if (step.id == in_step_id) {
			return in_port_arg >= 0 && in_port_arg < step.inputs.size() ? call->peek(step, in_port_arg) : Variant();
		}
	}
	return Variant();
}

void GraphDebug::initialize() {
	EngineDebugger::register_message_capture("graph_debug", EngineDebugger::Capture(nullptr, parse_message));
}

void GraphDebug::deinitialize() {
	EngineDebugger::unregister_message_capture("graph_debug");
}

String GraphDebug::make_source(const String &in_script_path, const StringName &in_function) {
	return in_script_path + "#" + in_function;
}

String GraphDebug::get_source(const GraphCall &in_call) {
	return make_source(in_call.get_instance().get_script()->get_path(), in_call.get_function().name);
}

String GraphDebug::get_wire_text(const Variant &in_value) {
	constexpr int MAX_WIRE_TEXT = 200;
	// shortcut: a packed array is turned to text whole before it is cut here. Cut the array first
	// if hovering a wire that holds a huge one shows a stall.
	const String text = limit(in_value, 16, 3).stringify();
	return text.length() > MAX_WIRE_TEXT ? text.left(MAX_WIRE_TEXT) + "..." : text;
}

Variant GraphDebug::limit(const Variant &in_value, int in_max_subitems, int in_max_depth) {
	const Variant::Type type = in_value.get_type();
	if (type != Variant::ARRAY && type != Variant::DICTIONARY) {
		return in_value;
	}
	if (in_max_depth == 0) {
		const int size = type == Variant::ARRAY ? Array(in_value).size() : Dictionary(in_value).size();
		return vformat("%s (%d items)", Variant::get_type_name(type), size);
	}
	const int deeper = in_max_depth < 0 ? -1 : in_max_depth - 1;
	return type == Variant::ARRAY ? Variant(cut_array(in_value, in_max_subitems, deeper)) : Variant(cut_dictionary(in_value, in_max_subitems, deeper));
}
