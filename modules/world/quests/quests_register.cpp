/**************************************************************************/
/*  quests_register.cpp                                                   */

#include "quests_register.h"

#include "quest_definition.h"
#include "quest_log.h"
#include "quest_objective.h"

#include "core/object/class_registry.h"

void initialize_quests_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(QuestObjective);
	ORBLIT_REGISTER_CLASS(QuestDefinition);
	ORBLIT_REGISTER_CLASS(QuestLog);
}

void uninitialize_quests_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
