/**************************************************************************/
/*  zip_register.cpp                                                      */

#include "zip_register.h"

#include "zip_packer.h"
#include "zip_reader.h"

#include "core/object/class_registry.h"

void initialize_zip_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	ORBLIT_REGISTER_CLASS(ZIPPacker);
	ORBLIT_REGISTER_CLASS(ZIPReader);
}

void uninitialize_zip_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
