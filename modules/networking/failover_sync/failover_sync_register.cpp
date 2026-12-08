/**************************************************************************/
/*  failover_sync_register.cpp                                            */

#include "failover_sync_register.h"

void initialize_failover_sync_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}

void uninitialize_failover_sync_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
