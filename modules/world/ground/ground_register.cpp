/**************************************************************************/
/*  ground_register.cpp                                                   */

#ifndef SPATIAL_DISABLED

#include "ground_register.h"

#include "ground_brush.h"
#include "ground_grass_surface.h"
#include "ground_palette.h"
#include "ground_prop.h"
#include "ground_slot.h"
#include "ground_spatial.h"
#include "ground_stroke.h"
#include "ground_tile.h"

#include "core/object/class_registry.h"

void initialize_ground_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(GroundTile);
	ORBLIT_REGISTER_CLASS(GroundBrush);
	ORBLIT_REGISTER_CLASS(GroundStroke);
	ORBLIT_REGISTER_CLASS(GroundSlot);
	ORBLIT_REGISTER_CLASS(GroundPalette);
	ORBLIT_REGISTER_CLASS(GroundProp);
	ORBLIT_REGISTER_CLASS(GroundGrass);
	ORBLIT_REGISTER_INTERNAL_CLASS(GroundGrassSurface);
	ORBLIT_REGISTER_CLASS(Ground3D);
#ifndef NAVIGATION_SPATIAL_DISABLED
	Ground3D::navmesh_parse_init();
#endif // NAVIGATION_SPATIAL_DISABLED
}

void uninitialize_ground_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}

#endif // SPATIAL_DISABLED
