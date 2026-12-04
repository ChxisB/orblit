/**************************************************************************/
/*  graph_script_register.cpp                                             */

#include "graph_script_register.h"

#include "dialogue_box.h"
#include "graph_call.h"
#include "graph_debug.h"
#include "graph_debug_link.h"
#include "graph_script.h"
#include "graph_script_language.h"
#include "graph_step_dialogue.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"

static GraphScriptLanguage *script_language_graph = nullptr;

void initialize_graph_script_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GLOBAL_DEF(PropertyInfo(Variant::INT, "graph_script/runtime/step_budget", PROPERTY_HINT_RANGE, "1,100000000,1"), 1000000);
	GLOBAL_DEF(PropertyInfo(Variant::STRING, GraphStepDialogue::PREFAB_SETTING, PROPERTY_HINT_FILE, "*.oscn,*.oscnb,*.oresb"), "");
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, GraphStepDialogue::RATE_SETTING, PROPERTY_HINT_RANGE, "0,200,0.1,or_greater,suffix:chars/s"), 0.0);
	GLOBAL_DEF(PropertyInfo(Variant::DICTIONARY, GraphStepDialogue::SPEAKERS_SETTING), Dictionary());
	ORBLIT_REGISTER_CLASS(GraphScript);
	ORBLIT_REGISTER_CLASS(DialogueBox);
	ORBLIT_REGISTER_ABSTRACT_CLASS(GraphCall);
	ORBLIT_REGISTER_CLASS(GraphDebugLink);
	GraphDebug::initialize();
	script_language_graph = memnew(GraphScriptLanguage);
	ScriptSystem::register_language(script_language_graph);
}

void uninitialize_graph_script_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GraphDebug::deinitialize();
	ScriptSystem::unregister_language(script_language_graph);
	memdelete(script_language_graph);
	script_language_graph = nullptr;
}
