/**************************************************************************/
/*  debugger_metrics.cpp                                                  */

#include "debugger_metrics.h"

#include "editor/inspector/editor_property_name_processor.h"

namespace {

using Category = EditorProfiler::Metric::Category;

// A measurement that stands for one call, so its own time is its total.
Category::Item single_call_item(const String &in_name, const StringName &in_signature, float in_time) {
	Category::Item item;
	item.calls = 1;
	item.name = in_name;
	item.signature = in_signature;
	item.total = in_time;
	item.self = in_time;
	return item;
}

Category frame_time_category(const EditorProfiler::Metric &in_metric) {
	Category category;
	category.signature = "category_frame_time";
	category.name = "Frame Time";
	category.total_time = in_metric.frame_time;
	category.items.push_back(single_call_item("Physics Time", "physics_time", in_metric.physics_time));
	category.items.push_back(single_call_item("Process Time", "process_time", in_metric.process_time));
	category.items.push_back(single_call_item("Physics Frame Time", "physics_frame_time", in_metric.physics_frame_time));
	return category;
}

Category server_category(const SystemsDebugger::ServerInfo &in_server, const EditorPropertyNameProcessor &in_names) {
	const String server = in_server.name;
	Category category;
	category.name = in_names.process_name(server, EditorPropertyNameProcessor::STYLE_CAPITALIZED);
	category.signature = "categ::" + server;
	category.items.resize(in_server.functions.size());
	Category::Item *items = category.items.ptrw();
	for (const SystemsDebugger::ServerFunctionInfo &function : in_server.functions) {
		const String name = function.name;
		// The signature keeps the raw name, so it does not change with the language.
		*items = single_call_item(in_names.process_name(name, EditorPropertyNameProcessor::STYLE_CAPITALIZED), "categ::" + server + "::" + name, function.time);
		category.total_time += items->total;
		items++;
	}
	return category;
}

// A signature reads "script::line::function". The script part of a built-in
// script holds one more "::".
void locate_function(const String &in_signature, Category::Item &r_item) {
	const Vector<String> parts = in_signature.split("::");
	const int count = parts.size();
	if (count != 3 && count != 4) {
		return;
	}
	r_item.name = parts[count - 1];
	r_item.line = parts[count - 2].to_int();
	r_item.script = count == 3 ? parts[0] : parts[0] + "::" + parts[1];
}

Category::Item script_item(const SystemsDebugger::ScriptFunctionInfo &in_function, const HashMap<int, String> &in_signatures) {
	Category::Item item;
	item.calls = in_function.call_count;
	item.self = in_function.self_time;
	item.total = in_function.total_time;
	item.internal = in_function.internal_time;

	const HashMap<int, String>::ConstIterator known = in_signatures.find(in_function.sig_id);
	if (!known) {
		item.name = "SigErr " + itos(in_function.sig_id);
		return item;
	}
	item.signature = known->value;
	locate_function(known->value, item);
	return item;
}

Category script_category(const SystemsDebugger::SystemsProfilerFrame &in_frame, const HashMap<int, String> &in_signatures) {
	Category category;
	category.name = "Script Functions";
	category.signature = "script_functions";
	category.total_time = in_frame.script_time;
	category.items.resize(in_frame.script_functions.size());
	Category::Item *items = category.items.ptrw();
	for (int i = 0; i < in_frame.script_functions.size(); i++) {
		items[i] = script_item(in_frame.script_functions[i], in_signatures);
	}
	return category;
}

} // namespace

namespace DebuggerMetrics {

EditorProfiler::Metric script_metric(const SystemsDebugger::SystemsProfilerFrame &in_frame, const HashMap<int, String> &in_signatures, const EditorPropertyNameProcessor &in_names) {
	EditorProfiler::Metric metric;
	metric.valid = true;
	metric.frame_number = in_frame.frame_number;
	metric.frame_time = in_frame.frame_time;
	metric.process_time = in_frame.process_time;
	metric.physics_time = in_frame.physics_time;
	metric.physics_frame_time = in_frame.physics_frame_time;

	if (!in_frame.servers.is_empty()) {
		metric.categories.push_back(frame_time_category(metric));
	}
	for (const SystemsDebugger::ServerInfo &server : in_frame.servers) {
		metric.categories.push_back(server_category(server, in_names));
	}
	metric.categories.push_back(script_category(in_frame, in_signatures));
	return metric;
}

EditorVisualProfiler::Metric visual_metric(const SystemsDebugger::VisualProfilerFrame &in_frame) {
	EditorVisualProfiler::Metric metric;
	metric.frame_number = in_frame.frame_number;
	metric.valid = true;
	metric.areas.resize(in_frame.areas.size());
	EditorVisualProfiler::Metric::Area *areas = metric.areas.ptrw();
	for (int i = 0; i < in_frame.areas.size(); i++) {
		areas[i].name = in_frame.areas[i].name;
		areas[i].cpu_time = in_frame.areas[i].cpu_msec;
		areas[i].gpu_time = in_frame.areas[i].gpu_msec;
	}
	return metric;
}

} // namespace DebuggerMetrics
