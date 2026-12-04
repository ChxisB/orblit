/**************************************************************************/
/*  graph_step_dialogue.h                                                 */

#pragma once

#include "graph_step_kinds.h"

// Steps that show a line of dialogue and follow the flow wire of the choice a player picks.
namespace GraphStepDialogue {

// The project setting that names the prefab to show a message in. Empty means a DialogueBox.
constexpr const char *PREFAB_SETTING = "graph_script/dialogue/prefab";
// The characters a second a DialogueBox types at. 0 shows a line whole.
constexpr const char *RATE_SETTING = "graph_script/dialogue/characters_per_second";
// A dictionary from a speaker id to a dictionary with an optional name and colour.
constexpr const char *SPEAKERS_SETTING = "graph_script/dialogue/speakers";
constexpr int MAX_CHOICES = 10;

Variant eval_choice(GraphCall &in_call, const GraphCompiledStep &in_step_arg);
int run_message(GraphCall &in_call, const GraphCompiledStep &in_step_arg);

String derive_message(const Dictionary &in_parameters, GraphDerivedPorts &out_ports);

} // namespace GraphStepDialogue
