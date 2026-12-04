/**************************************************************************/
/*  lightmapper_rendering_device_register.cpp                             */

#include "lightmapper_rendering_device_register.h"

#include "lightmapper_rendering_device.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"
#include "scene/spatial/lightmapper.h"

#ifndef SPATIAL_DISABLED
static Ref<Lightmapper> create_lightmapper_rendering_device() {
	return heap_new(LightmapperRD);
}
#endif

void initialize_lightmapper_rendering_device_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lightmapping/bake_quality/low_quality_ray_count", PROPERTY_HINT_RANGE, "1,4096,1,or_greater"), 32);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lightmapping/bake_quality/medium_quality_ray_count", PROPERTY_HINT_RANGE, "1,4096,1,or_greater"), 128);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lightmapping/bake_quality/high_quality_ray_count", PROPERTY_HINT_RANGE, "1,4096,1,or_greater"), 512);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lightmapping/bake_quality/ultra_quality_ray_count", PROPERTY_HINT_RANGE, "1,4096,1,or_greater"), 2048);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lightmapping/bake_performance/max_rays_per_pass", PROPERTY_HINT_RANGE, "1,256,1,or_greater"), 4);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lightmapping/bake_performance/region_size", PROPERTY_HINT_RANGE, "1,4096,1,or_greater"), 512);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lightmapping/bake_performance/max_transparency_rays", PROPERTY_HINT_RANGE, "1,256,1,or_greater"), 8);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lightmapping/bake_quality/low_quality_probe_ray_count", PROPERTY_HINT_RANGE, "1,4096,1,or_greater"), 64);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lightmapping/bake_quality/medium_quality_probe_ray_count", PROPERTY_HINT_RANGE, "1,4096,1,or_greater"), 256);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lightmapping/bake_quality/high_quality_probe_ray_count", PROPERTY_HINT_RANGE, "1,4096,1,or_greater"), 512);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lightmapping/bake_quality/ultra_quality_probe_ray_count", PROPERTY_HINT_RANGE, "1,4096,1,or_greater"), 2048);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lightmapping/bake_performance/max_rays_per_probe_pass", PROPERTY_HINT_RANGE, "1,256,1,or_greater"), 64);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "rendering/lightmapping/denoising/denoiser", PROPERTY_HINT_ENUM, "JNLM,OIDN"), 0);
#ifndef SPATIAL_DISABLED
	ORBLIT_REGISTER_CLASS(LightmapperRD);
	Lightmapper::create_gpu = create_lightmapper_rendering_device;
#endif
}

void uninitialize_lightmapper_rendering_device_module(ModuleInitializationLevel in_level) {
	if (in_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
