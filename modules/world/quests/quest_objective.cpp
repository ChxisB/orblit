/**************************************************************************/
/*  quest_objective.cpp                                                   */

#include "quest_objective.h"

#include "core/object/class_registry.h"

void QuestObjective::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_objective_id", "objective_id"), &QuestObjective::set_objective_id);
	ClassRegistry::bind_method(D_METHOD("get_objective_id"), &QuestObjective::get_objective_id);
	ClassRegistry::bind_method(D_METHOD("set_description", "description"), &QuestObjective::set_description);
	ClassRegistry::bind_method(D_METHOD("get_description"), &QuestObjective::get_description);
	ClassRegistry::bind_method(D_METHOD("set_event_key", "event_key"), &QuestObjective::set_event_key);
	ClassRegistry::bind_method(D_METHOD("get_event_key"), &QuestObjective::get_event_key);
	ClassRegistry::bind_method(D_METHOD("set_required", "required"), &QuestObjective::set_required);
	ClassRegistry::bind_method(D_METHOD("get_required"), &QuestObjective::get_required);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "objective_id"), "set_objective_id", "get_objective_id");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "description", PROPERTY_HINT_MULTILINE_TEXT), "set_description", "get_description");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "event_key"), "set_event_key", "get_event_key");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "required", PROPERTY_HINT_RANGE, "1,99999,1,or_greater"), "set_required", "get_required");
}
