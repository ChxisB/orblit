/**************************************************************************/
/*  item_definition.cpp                                                   */

#include "item_definition.h"

#include "core/object/class_registry.h"

void ItemDefinition::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_item_id", "item_id"), &ItemDefinition::set_item_id);
	ClassRegistry::bind_method(D_METHOD("get_item_id"), &ItemDefinition::get_item_id);
	ClassRegistry::bind_method(D_METHOD("set_display_name", "display_name"), &ItemDefinition::set_display_name);
	ClassRegistry::bind_method(D_METHOD("get_display_name"), &ItemDefinition::get_display_name);
	ClassRegistry::bind_method(D_METHOD("set_description", "description"), &ItemDefinition::set_description);
	ClassRegistry::bind_method(D_METHOD("get_description"), &ItemDefinition::get_description);
	ClassRegistry::bind_method(D_METHOD("set_icon", "icon"), &ItemDefinition::set_icon);
	ClassRegistry::bind_method(D_METHOD("get_icon"), &ItemDefinition::get_icon);
	ClassRegistry::bind_method(D_METHOD("set_max_stack", "max_stack"), &ItemDefinition::set_max_stack);
	ClassRegistry::bind_method(D_METHOD("get_max_stack"), &ItemDefinition::get_max_stack);
	ClassRegistry::bind_method(D_METHOD("set_weight", "weight"), &ItemDefinition::set_weight);
	ClassRegistry::bind_method(D_METHOD("get_weight"), &ItemDefinition::get_weight);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "item_id"), "set_item_id", "get_item_id");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "display_name"), "set_display_name", "get_display_name");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "description", PROPERTY_HINT_MULTILINE_TEXT), "set_description", "get_description");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "icon", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_icon", "get_icon");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_stack", PROPERTY_HINT_RANGE, "1,99999,1,or_greater"), "set_max_stack", "get_max_stack");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "weight", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater"), "set_weight", "get_weight");
}
