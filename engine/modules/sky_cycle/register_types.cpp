/**************************************************************************/
/*  register_types.cpp                                                    */

#include "register_types.h"

#include "sky_cycle.h"

#include "core/object/class_registry.h"

void initialize_sky_cycle_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(SkyCycle);
}

void uninitialize_sky_cycle_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
