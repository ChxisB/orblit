/**************************************************************************/
/*  graph_step_reflect.h                                                  */

#pragma once

#include "graph_step_kinds.h"

#include "core/object/method_info.h"

// The steps that mirror what the engine registers: methods, properties, signals and the
// builtin and utility functions. Their ports come from reflection, so no step is written by
// hand for one method.

namespace GraphStepReflect {

// The object on a target port. A target with nothing wired is the owner of the script, and a
// target that is gone fails the call.
Object *read_target(GraphCall &in_call, const GraphCompiledStep &in_step_arg, int in_port_arg);

// A method with no declared return type may still give a value, if it says so.
bool returns_value(const MethodInfo &in_info);

String derive_method(const Dictionary &in_parameters, GraphDerivedPorts &out_ports);
String derive_static(const Dictionary &in_parameters, GraphDerivedPorts &out_ports);
String derive_parent(const Dictionary &in_parameters, GraphDerivedPorts &out_ports);
String derive_builtin(const Dictionary &in_parameters, GraphDerivedPorts &out_ports);
String derive_utility(const Dictionary &in_parameters, GraphDerivedPorts &out_ports);
String derive_get_property(const Dictionary &in_parameters, GraphDerivedPorts &out_ports);
String derive_set_property(const Dictionary &in_parameters, GraphDerivedPorts &out_ports);
String derive_emit_on(const Dictionary &in_parameters, GraphDerivedPorts &out_ports);
String derive_new(const Dictionary &in_parameters, GraphDerivedPorts &out_ports);

String resolve_method(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_static(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_parent(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_builtin(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_utility(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_emit(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_connect(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_call_function(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);

Variant eval_call_method(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_call_builtin(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_call_utility(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_get_property(GraphCall &in_call, const GraphCompiledStep &in_step_arg);

int run_call_method(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_call_static(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_call_parent(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_call_builtin(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_call_utility(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_call_function(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_set_property(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_new(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_free(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_emit(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_emit_on(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_connect(GraphCall &in_call, const GraphCompiledStep &in_step_arg);

} // namespace GraphStepReflect
