/**************************************************************************/
/*  rts_register.cpp                                                      */

#include "rts_register.h"

#include "rts_camera_3d.h"
#include "rts_unit_definition.h"

#include "core/object/class_registry.h"

void initialize_rts_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(RtsUnitDefinition);
	ORBLIT_REGISTER_CLASS(RtsCamera3D);
}

void uninitialize_rts_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
