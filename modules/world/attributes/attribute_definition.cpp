/**************************************************************************/
/*  attribute_definition.cpp                                              */

#include "attribute_definition.h"

#include "core/object/class_registry.h"

void AttributeDefinition::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_attribute_name", "name"), &AttributeDefinition::set_attribute_name);
	ClassRegistry::bind_method(D_METHOD("get_attribute_name"), &AttributeDefinition::get_attribute_name);
	ClassRegistry::bind_method(D_METHOD("set_base_value", "base"), &AttributeDefinition::set_base_value);
	ClassRegistry::bind_method(D_METHOD("get_base_value"), &AttributeDefinition::get_base_value);
	ClassRegistry::bind_method(D_METHOD("set_minimum", "minimum"), &AttributeDefinition::set_minimum);
	ClassRegistry::bind_method(D_METHOD("get_minimum"), &AttributeDefinition::get_minimum);
	ClassRegistry::bind_method(D_METHOD("set_maximum", "maximum"), &AttributeDefinition::set_maximum);
	ClassRegistry::bind_method(D_METHOD("get_maximum"), &AttributeDefinition::get_maximum);
	ClassRegistry::bind_method(D_METHOD("set_pool", "pool"), &AttributeDefinition::set_pool);
	ClassRegistry::bind_method(D_METHOD("is_pool"), &AttributeDefinition::is_pool);
	ClassRegistry::bind_method(D_METHOD("set_regeneration", "rate"), &AttributeDefinition::set_regeneration);
	ClassRegistry::bind_method(D_METHOD("get_regeneration"), &AttributeDefinition::get_regeneration);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "attribute_name"), "set_attribute_name", "get_attribute_name");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "base_value", PROPERTY_HINT_RANGE, "-1000000,1000000,0.01,or_less,or_greater"), "set_base_value", "get_base_value");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "minimum", PROPERTY_HINT_RANGE, "-1000000,1000000,0.01,or_less,or_greater"), "set_minimum", "get_minimum");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "maximum", PROPERTY_HINT_RANGE, "-1000000,1000000,0.01,or_less,or_greater"), "set_maximum", "get_maximum");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "pool"), "set_pool", "is_pool");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "regeneration", PROPERTY_HINT_RANGE, "-1000,1000,0.01,or_less,or_greater,suffix:/s"), "set_regeneration", "get_regeneration");
}
