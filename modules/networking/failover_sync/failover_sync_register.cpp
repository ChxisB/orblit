/**************************************************************************/
/*  failover_sync_register.cpp                                            */

#include "failover_sync_register.h"

#include "failover_sync.h"

#include "core/object/class_registry.h"

void initialize_failover_sync_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(FailoverSync);
}

void uninitialize_failover_sync_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
