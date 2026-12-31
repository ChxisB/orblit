/**************************************************************************/
/*  sky_cycle_register.cpp                                                */

#include "sky_cycle_register.h"

#include "sky_cloud_front.h"
#include "sky_cycle.h"
#include "sky_lightning.h"
#include "sky_precipitation.h"
#include "sky_weather.h"

#include "core/object/class_registry.h"

void initialize_sky_cycle_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	ORBLIT_REGISTER_CLASS(SkyWeather);
	ORBLIT_REGISTER_CLASS(SkyCycle);
	ORBLIT_REGISTER_INTERNAL_CLASS(SkyCloudFront);
	ORBLIT_REGISTER_INTERNAL_CLASS(SkyPrecipitation);
	ORBLIT_REGISTER_INTERNAL_CLASS(SkyLightning);
}

void uninitialize_sky_cycle_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
