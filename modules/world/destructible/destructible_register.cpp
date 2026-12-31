/**************************************************************************/
/*  destructible_register.cpp                                             */

#include "destructible_register.h"

#include "destructible.h"

#include "core/object/class_registry.h"

void initialize_destructible_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(Destructible3D);
}

void uninitialize_destructible_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
