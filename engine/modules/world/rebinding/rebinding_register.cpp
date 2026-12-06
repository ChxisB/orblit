/**************************************************************************/
/*  rebinding_register.cpp                                                */

#include "rebinding_register.h"

#include "input_rebinder.h"

#include "core/object/class_registry.h"

void initialize_rebinding_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(InputRebinder);
}

void uninitialize_rebinding_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
