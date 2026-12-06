/**************************************************************************/
/*  rollback_sync_register.cpp                                            */

#include "rollback_sync_register.h"

#include "fixed_point.h"
#include "rollback_sync.h"

#include "core/object/class_registry.h"

void initialize_rollback_sync_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_ABSTRACT_CLASS(FixedPoint);
	ORBLIT_REGISTER_CLASS(RollbackSync);
}

void uninitialize_rollback_sync_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
