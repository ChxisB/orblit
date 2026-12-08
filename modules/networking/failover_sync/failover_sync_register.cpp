/**************************************************************************/
/*  failover_sync_register.cpp                                            */

#include "failover_sync_register.h"

void initialize_failover_sync_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}

void uninitialize_failover_sync_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
