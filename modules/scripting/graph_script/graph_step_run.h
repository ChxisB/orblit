/**************************************************************************/
/*  graph_step_run.h                                                      */

#pragma once

#include "graph_step_kinds.h"

// What each step kind does. The table in graph_step_kinds.cpp points at these.
namespace GraphStepRun {

Variant eval_variable(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_local(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_operator(GraphCall &in_call, const GraphCompiledStep &in_step_arg);

int run_return(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_branch(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_while(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_count_loop(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_each(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_sequence(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_break(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_set_variable(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_set_local(GraphCall &in_call, const GraphCompiledStep &in_step_arg);

String resolve_variable(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_local(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_set_variable(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_set_local(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_operator(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);

} // namespace GraphStepRun
