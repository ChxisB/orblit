/**************************************************************************/
/*  graph_step_latent.cpp                                                 */

#include "graph_step_latent.h"

#include "graph_call.h"
#include "graph_step_reflect.h"

#include "scene/stage/stage.h"

namespace {

// These numbers follow the port lists in graph_step_kinds.cpp.
constexpr int THEN = 0;
constexpr int SECONDS = 1;
constexpr int ARGUMENTS = 1;
constexpr int AWAIT_TARGET = 1;

int resume_then(GraphCall &in_call, GraphPending &in_frame_arg) {
	in_frame_arg.done = true;
	return THEN;
}

// The step puts what the signal sent on its second output, as one array.
// shortcut: one array for any signal, so a signal with three arguments is read by index. Give
// the step a pin per argument when a graph needs it.
int resume_arguments(GraphCall &in_call, GraphPending &in_frame_arg) {
	in_call.store(in_call.get_step(in_frame_arg.step), ARGUMENTS, in_frame_arg.container);
	in_frame_arg.done = true;
	return THEN;
}

} // namespace

namespace GraphStepLatent {

GraphPending make_frame(const GraphCompiledStep &in_step_arg, int (*in_resume)(GraphCall &, GraphPending &)) {
	GraphPending frame;
	frame.step = in_step_arg.index;
	frame.resume = in_resume;
	return frame;
}

int suspend(GraphCall &in_call, const GraphPending &in_frame_arg, Object *in_emitter, const StringName &in_signal) {
	in_call.wait_for(in_emitter, in_signal, in_frame_arg);
	return GraphFlow::END;
}

int run_wait(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Stage *stage = Stage::get_singleton();
	if (!stage) {
		in_call.fail(in_step_arg, "needs a stage to keep the time.");
		return GraphFlow::END;
	}
	// The timer stops with the stage, so a paused game also pauses every wait.
	const Ref<StageTimer> timer = stage->create_timer(in_call.input(in_step_arg, SECONDS), false);
	return suspend(in_call, make_frame(in_step_arg, resume_then), timer.ptr(), CACHED_NAME("timeout"));
}

int run_await_signal(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Object *emitter = GraphStepReflect::read_target(in_call, in_step_arg, AWAIT_TARGET);
	if (!emitter) {
		return GraphFlow::END;
	}
	const StringName signal = in_step_arg.parameters["signal"];
	if (!emitter->has_signal(signal)) {
		in_call.fail(in_step_arg, vformat("the object has no signal named '%s'.", signal));
		return GraphFlow::END;
	}
	return suspend(in_call, make_frame(in_step_arg, resume_arguments), emitter, signal);
}

String resolve_await_signal(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const Variant signal = in_step_arg.parameters.get("signal", Variant());
	const bool is_text = signal.get_type() == Variant::STRING || signal.get_type() == Variant::STRING_NAME;
	return is_text && !String(signal).is_empty() ? String() : "the step needs a 'signal' parameter.";
}

} // namespace GraphStepLatent
