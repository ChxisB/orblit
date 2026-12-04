/**************************************************************************/
/*  world_generation_register.cpp                                         */

#include "world_generation_register.h"

#include "world_falloff_pass.h"
#include "world_generator.h"
#include "world_grid.h"
#include "world_noise_pass.h"
#include "world_palette.h"
#include "world_pass.h"
#include "world_scatter_pass.h"
#include "world_threshold_pass.h"

#include "core/object/class_registry.h"

void initialize_world_generation_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(WorldGrid);
	ORBLIT_REGISTER_CLASS(WorldPass);
	ORBLIT_REGISTER_CLASS(WorldNoisePass);
	ORBLIT_REGISTER_CLASS(WorldFalloffPass);
	ORBLIT_REGISTER_CLASS(WorldThresholdPass);
	ORBLIT_REGISTER_CLASS(WorldScatterPass);
	ORBLIT_REGISTER_CLASS(WorldGenerator);
	ORBLIT_REGISTER_CLASS(WorldPalette);
}

void uninitialize_world_generation_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
