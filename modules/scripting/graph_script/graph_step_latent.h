/**************************************************************************/
/*  graph_step_latent.h                                                   */

#pragma once

#include "graph_call.h"
#include "graph_step_kinds.h"

// Steps that set the call aside until something happens. The call carries on from the same
// step, with its loops and locals as they were.
namespace GraphStepLatent {

// A frame for the step. The call carries on from it through in_resume.
GraphPending make_frame(const GraphCompiledStep &in_step_arg, int (*in_resume)(GraphCall &, GraphPending &));
// Sets the call aside until the emitter sends the signal, and returns where the flow goes in the
// meantime, which is nowhere. The signal arrives in the container of the frame as an array.
int suspend(GraphCall &in_call, const GraphPending &in_frame_arg, Object *in_emitter, const StringName &in_signal);

int run_wait(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_await_signal(GraphCall &in_call, const GraphCompiledStep &in_step_arg);

String resolve_await_signal(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);

} // namespace GraphStepLatent
