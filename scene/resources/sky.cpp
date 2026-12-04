/**************************************************************************/
/*  sky.cpp                                                               */

#include "sky.h"

#include "core/object/class_registry.h"
#include "systems/rendering/rendering_system.h"

void Sky::set_radiance_size(RadianceSize in_size_arg) {
	RETURN_IF_BAD_INDEX(in_size_arg, RADIANCE_SIZE_MAX);

	radiance_size = in_size_arg;
	static const int size[RADIANCE_SIZE_MAX] = {
		32, 64, 128, 256, 512, 1024, 2048
	};
	RS::get_singleton()->sky_set_radiance_size(sky, size[radiance_size]);
}

Sky::RadianceSize Sky::get_radiance_size() const {
	return radiance_size;
}

void Sky::set_process_mode(ProcessMode in_mode) {
	mode = in_mode;
	RS::get_singleton()->sky_set_mode(sky, RenderingSystemEnums::SkyMode(mode));
}

Sky::ProcessMode Sky::get_process_mode() const {
	return mode;
}

void Sky::set_material(const Ref<Material> &in_material) {
	sky_material = in_material;
	RID material_rid;
	if (sky_material.is_valid()) {
		material_rid = sky_material->get_rid();
	}
	RS::get_singleton()->sky_set_material(sky, material_rid);
}

Ref<Material> Sky::get_material() const {
	return sky_material;
}

RID Sky::get_rid() const {
	return sky;
}

void Sky::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_radiance_size", "size"), &Sky::set_radiance_size);
	ClassRegistry::bind_method(D_METHOD("get_radiance_size"), &Sky::get_radiance_size);

	ClassRegistry::bind_method(D_METHOD("set_process_mode", "mode"), &Sky::set_process_mode);
	ClassRegistry::bind_method(D_METHOD("get_process_mode"), &Sky::get_process_mode);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &Sky::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &Sky::get_material);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "sky_material", PROPERTY_HINT_RESOURCE_TYPE, "PanoramaSkyMaterial,ProceduralSkyMaterial,PhysicalSkyMaterial,ShaderMaterial", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT), "set_material", "get_material");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "process_mode", PROPERTY_HINT_ENUM, "Automatic,High-Quality,High-Quality Incremental,Real-Time"), "set_process_mode", "get_process_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "radiance_size", PROPERTY_HINT_ENUM, "32,64,128,256,512,1024,2048"), "set_radiance_size", "get_radiance_size");

	BIND_ENUM_VALUE(RADIANCE_SIZE_32);
	BIND_ENUM_VALUE(RADIANCE_SIZE_64);
	BIND_ENUM_VALUE(RADIANCE_SIZE_128);
	BIND_ENUM_VALUE(RADIANCE_SIZE_256);
	BIND_ENUM_VALUE(RADIANCE_SIZE_512);
	BIND_ENUM_VALUE(RADIANCE_SIZE_1024);
	BIND_ENUM_VALUE(RADIANCE_SIZE_2048);
	BIND_ENUM_VALUE(RADIANCE_SIZE_MAX);

	BIND_ENUM_VALUE(PROCESS_MODE_AUTOMATIC);
	BIND_ENUM_VALUE(PROCESS_MODE_QUALITY);
	BIND_ENUM_VALUE(PROCESS_MODE_INCREMENTAL);
	BIND_ENUM_VALUE(PROCESS_MODE_REALTIME);
}

Sky::Sky() {
	sky = RS::get_singleton()->sky_create();
}

Sky::~Sky() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RS::get_singleton()->free_rid(sky);
}
