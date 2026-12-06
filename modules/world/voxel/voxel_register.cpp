/**************************************************************************/
/*  voxel_register.cpp                                                    */

#include "voxel_register.h"

#include "voxel_terrain_3d.h"

#include "core/object/class_registry.h"

void initialize_voxel_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(VoxelTerrain3D);
}

void uninitialize_voxel_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
