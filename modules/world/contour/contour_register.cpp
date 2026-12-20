/**************************************************************************/
/*  contour_register.cpp                                                  */

#include "contour_register.h"

#include "contour_2d.h"
#include "contour_edge_style.h"
#include "contour_points.h"
#include "contour_style.h"

#include "core/object/class_registry.h"

void initialize_contour_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(Contour2D);
	ORBLIT_REGISTER_CLASS(ContourEdgeStyle);
	ORBLIT_REGISTER_CLASS(ContourPoints);
	ORBLIT_REGISTER_CLASS(ContourStyle);
}

void uninitialize_contour_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
