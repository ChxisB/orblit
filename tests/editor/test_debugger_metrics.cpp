/**************************************************************************/
/*  test_debugger_metrics.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_debugger_metrics)

#ifdef TOOLS_ENABLED

#include "editor/debugger/debugger_metrics.h"
#include "editor/inspector/editor_property_name_processor.h"

namespace TestDebuggerMetrics {

static SystemsDebugger::ScriptFunctionInfo script_function(int in_signature, double in_total) {
	SystemsDebugger::ScriptFunctionInfo function;
	function.sig_id = in_signature;
	function.call_count = 2;
	function.total_time = in_total;
	return function;
}

TEST_CASE("[Editor][Debugger] A profiler frame becomes categories") {
	SystemsDebugger::SystemsProfilerFrame frame;
	frame.frame_number = 7;
	frame.physics_time = 0.5;
	frame.script_time = 0.25;
	SystemsDebugger::ServerInfo server;
	server.name = "audio_thread";
	SystemsDebugger::ServerFunctionInfo mix;
	mix.name = "mix_step";
	mix.time = 0.125;
	server.functions.push_back(mix);
	frame.servers.push_back(server);
	frame.script_functions.push_back(script_function(1, 1.0));
	frame.script_functions.push_back(script_function(2, 2.0));
	frame.script_functions.push_back(script_function(3, 3.0));

	HashMap<int, String> signatures;
	signatures[1] = "res://a.gd::12::go";
	signatures[2] = "res://a.tscn::Script_1::4::stop";

	const bool owns_names = !EditorPropertyNameProcessor::get_singleton();
	EditorPropertyNameProcessor *names = owns_names ? heap_new(EditorPropertyNameProcessor) : EditorPropertyNameProcessor::get_singleton();
	const EditorProfiler::Metric metric = DebuggerMetrics::script_metric(frame, signatures, *names);
	if (owns_names) {
		heap_delete(names);
	}

	CHECK(metric.valid);
	CHECK(metric.frame_number == 7);
	REQUIRE(metric.categories.size() == 3);
	CHECK(metric.categories[0].signature == StringName("category_frame_time"));
	CHECK(metric.categories[0].items.size() == 3);
	CHECK(metric.categories[0].items[0].total == 0.5);
	CHECK(metric.categories[1].signature == StringName("categ::audio_thread"));
	CHECK(metric.categories[1].total_time == 0.125);
	CHECK(metric.categories[1].items[0].signature == StringName("categ::audio_thread::mix_step"));

	const EditorProfiler::Metric::Category &scripts = metric.categories[2];
	CHECK(scripts.total_time == 0.25);
	REQUIRE(scripts.items.size() == 3);
	CHECK(scripts.items[0].script == "res://a.gd");
	CHECK(scripts.items[0].line == 12);
	CHECK(scripts.items[0].name == "go");
	CHECK(scripts.items[0].calls == 2);
	CHECK(scripts.items[1].script == "res://a.tscn::Script_1");
	CHECK(scripts.items[1].line == 4);
	// A function the game never named still shows up.
	CHECK(scripts.items[2].name == "SigErr 3");
}

TEST_CASE("[Editor][Debugger] A visual profiler frame keeps each area's times") {
	SystemsDebugger::VisualProfilerFrame frame;
	frame.frame_number = 4;
	RenderingSystemTypes::FrameProfileArea area;
	area.name = "Shadows";
	area.cpu_msec = 1.5;
	area.gpu_msec = 2.5;
	frame.areas.push_back(area);

	const EditorVisualProfiler::Metric metric = DebuggerMetrics::visual_metric(frame);
	CHECK(metric.valid);
	CHECK(metric.frame_number == 4);
	REQUIRE(metric.areas.size() == 1);
	CHECK(metric.areas[0].name == "Shadows");
	CHECK(metric.areas[0].cpu_time == 1.5);
	CHECK(metric.areas[0].gpu_time == 2.5);
}

} // namespace TestDebuggerMetrics

#endif // TOOLS_ENABLED
