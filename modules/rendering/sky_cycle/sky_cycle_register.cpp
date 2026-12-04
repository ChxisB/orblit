/**************************************************************************/
/*  sky_cycle_register.cpp                                                */

#include "sky_cycle_register.h"

#include "sky_cycle.h"

#include "core/object/class_registry.h"

void initialize_sky_cycle_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(SkyCycle);
}

void uninitialize_sky_cycle_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
