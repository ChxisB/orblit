/**************************************************************************/
/*  script_editor_debugger_profiling.cpp                                  */

#include "core/object/callable_mp.h"
#include "editor/debugger/debugger_metrics.h"
#include "editor/debugger/editor_debugger_speed.h"
#include "editor/debugger/editor_expression_evaluator.h"
#include "editor/debugger/editor_performance_profiler.h"
#include "editor/debugger/editor_profiler.h"
#include "editor/debugger/editor_visual_profiler.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/inspector/editor_property_name_processor.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/tab_container.h"
#include "systems/debugger/systems_debugger.h"

// The tabs that ask the game to measure something. Tabs show in the order they
// are added here.
void ScriptEditorDebugger::_build_profiler_tabs() {
	expression_evaluator = heap_new(EditorExpressionEvaluator);
	expression_evaluator->set_name(TTRC("Evaluator"));
	expression_evaluator->set_editor_debugger(this);
	tabs->add_child(expression_evaluator);

	const Callable activate = member_callable(this, &ScriptEditorDebugger::_profiler_activate);

	profiler = heap_new(EditorProfiler);
	profiler->set_name(TTRC("Profiler"));
	tabs->add_child(profiler);
	profiler->connect("enable_profiling", activate.bind(PROFILER_SCRIPTS_SYSTEMS));
	profiler->connect("break_request", member_callable(this, &ScriptEditorDebugger::_profiler_seeked));

	visual_profiler = heap_new(EditorVisualProfiler);
	visual_profiler->set_name(TTRC("Visual Profiler"));
	tabs->add_child(visual_profiler);
	visual_profiler->connect("enable_profiling", activate.bind(PROFILER_VISUAL));

	performance_profiler = heap_new(EditorPerformanceProfiler);
	tabs->add_child(performance_profiler);
}

void ScriptEditorDebugger::_profiler_activate(bool in_enable, int in_profiler) {
	Array request = { in_enable };
	switch (in_profiler) {
		case PROFILER_VISUAL: {
			_put_msg("profiler:visual", request);
		} break;
		case PROFILER_SCRIPTS_SYSTEMS: {
			if (in_enable) {
				// The game announces its function signatures again on each run.
				profiler_signature.clear();
				const int max_functions = GET_EDITOR_SETTING("debugger/profiler_frame_max_functions");
				const bool native_calls = GET_EDITOR_SETTING("debugger/profile_native_calls");
				request.push_back(Array{ CLAMP(max_functions, 16, 512), native_calls });
			}
			_put_msg("profiler:servers", request);
		} break;
		default:
			RETURN_AFTER_ERROR_MSG("Invalid profiler type");
	}
}

// The profiler shows the frame that was picked, so the game holds still.
void ScriptEditorDebugger::_profiler_seeked() {
	if (!is_breaked()) {
		debug_break();
	}
}

void ScriptEditorDebugger::_msg_servers_drawn(uint64_t in_thread_id, const Array &in_data_arg) {
	can_request_idle_draw = true;
}

void ScriptEditorDebugger::_msg_performance_profile_frame(uint64_t in_thread_id, const Array &in_data_arg) {
	Vector<float> values;
	values.resize(in_data_arg.size());
	for (int i = 0; i < values.size(); i++) {
		values.write[i] = in_data_arg[i];
	}
	performance_profiler->add_profile_frame(values);
	speed->show_frame(values);
}

// The custom monitors the game has registered.
void ScriptEditorDebugger::_msg_performance_profile_names(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() != 2);
	const Array name_data = in_data_arg[0];
	const Array type_data = in_data_arg[1];
	// The profiler reads a type for every new name.
	RETURN_IF(type_data.size() < name_data.size());

	Vector<StringName> monitors;
	for (int i = 0; i < name_data.size(); i++) {
		RETURN_IF(name_data[i].get_type() != Variant::STRING_NAME);
		monitors.push_back(name_data[i]);
	}

	PackedInt32Array types;
	for (int i = 0; i < type_data.size(); i++) {
		RETURN_IF(type_data[i].get_type() != Variant::INT);
		types.push_back(type_data[i]);
	}

	performance_profiler->update_monitors(monitors, types);
}

void ScriptEditorDebugger::_msg_visual_hardware_info(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() < 2);
	visual_profiler->set_hardware_info(in_data_arg[0], in_data_arg[1]);
}

void ScriptEditorDebugger::_msg_visual_profile_frame(uint64_t in_thread_id, const Array &in_data_arg) {
	SystemsDebugger::VisualProfilerFrame frame;
	frame.deserialize(in_data_arg);
	visual_profiler->add_frame_metric(DebuggerMetrics::visual_metric(frame));
}

// Script frames name their functions by number. This is where the names arrive.
void ScriptEditorDebugger::_msg_servers_function_signature(uint64_t in_thread_id, const Array &in_data_arg) {
	SystemsDebugger::ScriptFunctionSignature signature;
	signature.deserialize(in_data_arg);
	profiler_signature[signature.id] = signature.name;
}

void ScriptEditorDebugger::_msg_servers_profile_common(const Array &in_data_arg, const bool in_final) {
	SystemsDebugger::SystemsProfilerFrame frame;
	frame.deserialize(in_data_arg);
	const EditorPropertyNameProcessor &names = *EditorPropertyNameProcessor::get_singleton();
	profiler->add_frame_metric(DebuggerMetrics::script_metric(frame, profiler_signature, names), in_final);
}

void ScriptEditorDebugger::_msg_servers_profile_frame(uint64_t in_thread_id, const Array &in_data_arg) {
	_msg_servers_profile_common(in_data_arg, false);
}

void ScriptEditorDebugger::_msg_servers_profile_total(uint64_t in_thread_id, const Array &in_data_arg) {
	_msg_servers_profile_common(in_data_arg, true);
}
