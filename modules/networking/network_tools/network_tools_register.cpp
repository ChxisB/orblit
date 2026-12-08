/**************************************************************************/
/*  network_tools_register.cpp                                            */

#include "network_tools_register.h"

#include "network_clock.h"
#include "network_simulator.h"
#include "remote_interpolator.h"

#include "core/object/class_registry.h"

void initialize_network_tools_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(NetworkSimulator);
	ORBLIT_REGISTER_CLASS(NetworkClock);
	ORBLIT_REGISTER_CLASS(RemoteInterpolator);
}

void uninitialize_network_tools_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
