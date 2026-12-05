/**************************************************************************/
/*  inventory_register.cpp                                                */

#include "inventory_register.h"

#include "inventory.h"
#include "item_definition.h"

#include "core/object/class_registry.h"

void initialize_inventory_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(ItemDefinition);
	ORBLIT_REGISTER_CLASS(Inventory);
}

void uninitialize_inventory_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
