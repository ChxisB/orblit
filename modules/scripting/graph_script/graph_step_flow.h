/**************************************************************************/
/*  graph_step_flow.h                                                     */

#pragma once

#include "graph_step_kinds.h"

// Steps that choose a path or a value by chance or by comparison, and the reroutes that only
// carry a wire through a bend.
namespace GraphStepFlow {

Variant eval_pick_random(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_select(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_reroute(GraphCall &in_call, const GraphCompiledStep &in_step_arg);

int run_chance(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_switch(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_reroute(GraphCall &in_call, const GraphCompiledStep &in_step_arg);

String resolve_switch(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);

} // namespace GraphStepFlow
