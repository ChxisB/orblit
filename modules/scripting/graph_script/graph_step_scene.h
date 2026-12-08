/**************************************************************************/
/*  graph_step_scene.h                                                    */

#pragma once

#include "graph_step_kinds.h"

// Steps that reach the running game: its entities, stage, singletons, resources and input.
namespace GraphStepScene {

Variant eval_self(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_stage(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_singleton(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_autoload(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_entity_at_path(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_input_action(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_in_group(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
Variant eval_entities_in_group(GraphCall &in_call, const GraphCompiledStep &in_step_arg);

int run_instantiate_prefab(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_print(GraphCall &in_call, const GraphCompiledStep &in_step_arg);

String resolve_singleton(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_autoload(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_preload(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_resource_path(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_input_action(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);
String resolve_group(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables);

} // namespace GraphStepScene
