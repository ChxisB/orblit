/**************************************************************************/
/*  attributes_register.cpp                                               */

#include "attributes_register.h"

#include "attribute_definition.h"
#include "attribute_set.h"

#include "core/object/class_registry.h"

void initialize_attributes_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(AttributeDefinition);
	ORBLIT_REGISTER_CLASS(AttributeSet);
}

void uninitialize_attributes_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
