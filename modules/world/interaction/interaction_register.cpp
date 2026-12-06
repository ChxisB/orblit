/**************************************************************************/
/*  interaction_register.cpp                                              */

#include "interaction_register.h"

#include "interactable.h"
#include "interactor.h"

#include "core/object/class_registry.h"

void initialize_interaction_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(Interactable3D);
	ORBLIT_REGISTER_CLASS(Interactor3D);
}

void uninitialize_interaction_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
