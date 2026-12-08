/**************************************************************************/
/*  swarm_register.cpp                                                    */

#include "swarm_register.h"

#include "swarm_system.h"
#include "swarm_world.h"

#include "core/object/class_registry.h"

void initialize_swarm_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(SwarmWorld);
	ORBLIT_REGISTER_CLASS(SwarmSystem);
}

void uninitialize_swarm_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
