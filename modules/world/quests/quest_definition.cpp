/**************************************************************************/
/*  quest_definition.cpp                                                  */

#include "quest_definition.h"

#include "core/object/class_registry.h"

QuestRules QuestDefinition::get_rules() const {
	QuestRules rules;
	rules.ordered = ordered;
	rules.objectives.resize(objectives.size());
	for (int i = 0; i < objectives.size(); i++) {
		const Ref<QuestObjective> objective = objectives[i];
		if (objective.is_valid()) {
			rules.objectives[i].key = objective->get_event_key();
			rules.objectives[i].required = objective->get_required();
		}
	}
	return rules;
}

void QuestDefinition::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_quest_id", "quest_id"), &QuestDefinition::set_quest_id);
	ClassRegistry::bind_method(D_METHOD("get_quest_id"), &QuestDefinition::get_quest_id);
	ClassRegistry::bind_method(D_METHOD("set_title", "title"), &QuestDefinition::set_title);
	ClassRegistry::bind_method(D_METHOD("get_title"), &QuestDefinition::get_title);
	ClassRegistry::bind_method(D_METHOD("set_description", "description"), &QuestDefinition::set_description);
	ClassRegistry::bind_method(D_METHOD("get_description"), &QuestDefinition::get_description);
	ClassRegistry::bind_method(D_METHOD("set_ordered", "ordered"), &QuestDefinition::set_ordered);
	ClassRegistry::bind_method(D_METHOD("is_ordered"), &QuestDefinition::is_ordered);
	ClassRegistry::bind_method(D_METHOD("set_objectives", "objectives"), &QuestDefinition::set_objectives);
	ClassRegistry::bind_method(D_METHOD("get_objectives"), &QuestDefinition::get_objectives);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "quest_id"), "set_quest_id", "get_quest_id");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "title"), "set_title", "get_title");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "description", PROPERTY_HINT_MULTILINE_TEXT), "set_description", "get_description");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "ordered"), "set_ordered", "is_ordered");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "objectives", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("QuestObjective")), "set_objectives", "get_objectives");
}
