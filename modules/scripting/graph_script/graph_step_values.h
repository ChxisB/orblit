/**************************************************************************/
/*  graph_step_values.h                                                   */

#pragma once

#include "graph_step_kinds.h"

// Steps that make, read or change a value.
namespace GraphStepValues {

// Gives the value the resolve function of the step stored. Constants, preloads and resource
// paths are worked out once, when the function compiles.
Variant eval_stored(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_make_array(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_make_dictionary(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_compose(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_decompose(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_convert(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_cast(GraphCall &in_call, const GraphCompiledStep &in_step_arg);

String resolve_constant(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_compose(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_decompose(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_convert(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_cast(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);

} // namespace GraphStepValues
