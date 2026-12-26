/**************************************************************************/
/*  interior_register.cpp                                                 */

#include "interior_register.h"

#include "interior_material_3d.h"

#include "core/object/class_registry.h"

void initialize_interior_module(ModuleInitializationLevel in_level) {
	if (in_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		ORBLIT_REGISTER_CLASS(InteriorMaterial3D);
	}
}

void uninitialize_interior_module(ModuleInitializationLevel in_level) {
	if (in_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		InteriorMaterial3D::cleanup_shader();
	}
}
