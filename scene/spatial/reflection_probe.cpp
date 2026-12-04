/**************************************************************************/
/*  reflection_probe.cpp                                                  */

#include "reflection_probe.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "systems/rendering/rendering_system.h"

void ReflectionProbe::set_intensity(float in_intensity) {
	intensity = in_intensity;
	RS::get_singleton()->reflection_probe_set_intensity(get_base(), in_intensity);
}

float ReflectionProbe::get_intensity() const {
	return intensity;
}

void ReflectionProbe::set_blend_distance(float in_blend_distance) {
	blend_distance = in_blend_distance;
	RS::get_singleton()->reflection_probe_set_blend_distance(get_base(), in_blend_distance);
	update_gizmos();
}

float ReflectionProbe::get_blend_distance() const {
	return blend_distance;
}

void ReflectionProbe::set_ambient_mode(AmbientMode in_mode) {
	ambient_mode = in_mode;
	RS::get_singleton()->reflection_probe_set_ambient_mode(get_base(), RenderingSystemEnums::ReflectionProbeAmbientMode(in_mode));
	notify_property_list_changed();
}

ReflectionProbe::AmbientMode ReflectionProbe::get_ambient_mode() const {
	return ambient_mode;
}

void ReflectionProbe::set_ambient_color(Color in_ambient) {
	ambient_color = in_ambient;
	RS::get_singleton()->reflection_probe_set_ambient_color(get_base(), in_ambient);
}

void ReflectionProbe::set_ambient_color_energy(float in_energy) {
	ambient_color_energy = in_energy;
	RS::get_singleton()->reflection_probe_set_ambient_energy(get_base(), in_energy);
}

float ReflectionProbe::get_ambient_color_energy() const {
	return ambient_color_energy;
}

Color ReflectionProbe::get_ambient_color() const {
	return ambient_color;
}

void ReflectionProbe::set_max_distance(float in_distance) {
	max_distance = CLAMP(in_distance, 0.0, 262'144.0);
	// Reflection rendering breaks if distance exceeds 262,144 units (due to floating-point precision with the near plane being 0.01).
	RS::get_singleton()->reflection_probe_set_max_distance(get_base(), max_distance);
}

float ReflectionProbe::get_max_distance() const {
	return max_distance;
}

void ReflectionProbe::set_mesh_lod_threshold(float in_pixels) {
	mesh_lod_threshold = in_pixels;
	RS::get_singleton()->reflection_probe_set_mesh_lod_threshold(get_base(), in_pixels);
}

float ReflectionProbe::get_mesh_lod_threshold() const {
	return mesh_lod_threshold;
}

void ReflectionProbe::set_size(const Vector3 &in_size_arg) {
	size = in_size_arg;

	for (int i = 0; i < 3; i++) {
		float half_size = size[i] / 2;
		if (half_size < 0.01) {
			half_size = 0.01;
		}

		if (half_size - 0.01 < Math::abs(origin_offset[i])) {
			origin_offset[i] = SIGN(origin_offset[i]) * (half_size - 0.01);
		}
	}

	RS::get_singleton()->reflection_probe_set_size(get_base(), size);
	RS::get_singleton()->reflection_probe_set_origin_offset(get_base(), origin_offset);

	update_gizmos();
}

Vector3 ReflectionProbe::get_size() const {
	return size;
}

void ReflectionProbe::set_origin_offset(const Vector3 &in_offset_arg) {
	origin_offset = in_offset_arg;

	for (int i = 0; i < 3; i++) {
		float half_size = size[i] / 2;
		if (half_size - 0.01 < Math::abs(origin_offset[i])) {
			origin_offset[i] = SIGN(origin_offset[i]) * (half_size - 0.01);
		}
	}
	RS::get_singleton()->reflection_probe_set_size(get_base(), size);
	RS::get_singleton()->reflection_probe_set_origin_offset(get_base(), origin_offset);

	update_gizmos();
}

Vector3 ReflectionProbe::get_origin_offset() const {
	return origin_offset;
}

void ReflectionProbe::set_enable_box_projection(bool in_enable) {
	box_projection = in_enable;
	RS::get_singleton()->reflection_probe_set_enable_box_projection(get_base(), in_enable);
}

bool ReflectionProbe::is_box_projection_enabled() const {
	return box_projection;
}

void ReflectionProbe::set_as_interior(bool in_enable) {
	interior = in_enable;
	RS::get_singleton()->reflection_probe_set_as_interior(get_base(), interior);
}

bool ReflectionProbe::is_set_as_interior() const {
	return interior;
}

void ReflectionProbe::set_enable_shadows(bool in_enable) {
	enable_shadows = in_enable;
	RS::get_singleton()->reflection_probe_set_enable_shadows(get_base(), in_enable);
}

bool ReflectionProbe::are_shadows_enabled() const {
	return enable_shadows;
}

void ReflectionProbe::set_cull_mask(uint32_t in_layers) {
	cull_mask = in_layers;
	RS::get_singleton()->reflection_probe_set_cull_mask(get_base(), in_layers);
}

uint32_t ReflectionProbe::get_cull_mask() const {
	return cull_mask;
}

void ReflectionProbe::set_reflection_mask(uint32_t in_layers) {
	reflection_mask = in_layers;
	RS::get_singleton()->reflection_probe_set_reflection_mask(get_base(), in_layers);
}

uint32_t ReflectionProbe::get_reflection_mask() const {
	return reflection_mask;
}

void ReflectionProbe::set_update_mode(UpdateMode in_mode) {
	update_mode = in_mode;
	RS::get_singleton()->reflection_probe_set_update_mode(get_base(), RenderingSystemEnums::ReflectionProbeUpdateMode(in_mode));
}

ReflectionProbe::UpdateMode ReflectionProbe::get_update_mode() const {
	return update_mode;
}

AABB ReflectionProbe::get_aabb() const {
	AABB aabb;
	aabb.position = -size / 2;
	aabb.size = size;
	return aabb;
}

void ReflectionProbe::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (in_property.name == "ambient_color" || in_property.name == "ambient_color_energy") {
		if (ambient_mode != AMBIENT_COLOR) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	}
}

void ReflectionProbe::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_intensity", "intensity"), &ReflectionProbe::set_intensity);
	ClassRegistry::bind_method(D_METHOD("get_intensity"), &ReflectionProbe::get_intensity);

	ClassRegistry::bind_method(D_METHOD("set_blend_distance", "blend_distance"), &ReflectionProbe::set_blend_distance);
	ClassRegistry::bind_method(D_METHOD("get_blend_distance"), &ReflectionProbe::get_blend_distance);

	ClassRegistry::bind_method(D_METHOD("set_ambient_mode", "ambient"), &ReflectionProbe::set_ambient_mode);
	ClassRegistry::bind_method(D_METHOD("get_ambient_mode"), &ReflectionProbe::get_ambient_mode);

	ClassRegistry::bind_method(D_METHOD("set_ambient_color", "ambient"), &ReflectionProbe::set_ambient_color);
	ClassRegistry::bind_method(D_METHOD("get_ambient_color"), &ReflectionProbe::get_ambient_color);

	ClassRegistry::bind_method(D_METHOD("set_ambient_color_energy", "ambient_energy"), &ReflectionProbe::set_ambient_color_energy);
	ClassRegistry::bind_method(D_METHOD("get_ambient_color_energy"), &ReflectionProbe::get_ambient_color_energy);

	ClassRegistry::bind_method(D_METHOD("set_max_distance", "max_distance"), &ReflectionProbe::set_max_distance);
	ClassRegistry::bind_method(D_METHOD("get_max_distance"), &ReflectionProbe::get_max_distance);

	ClassRegistry::bind_method(D_METHOD("set_mesh_lod_threshold", "ratio"), &ReflectionProbe::set_mesh_lod_threshold);
	ClassRegistry::bind_method(D_METHOD("get_mesh_lod_threshold"), &ReflectionProbe::get_mesh_lod_threshold);

	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &ReflectionProbe::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &ReflectionProbe::get_size);

	ClassRegistry::bind_method(D_METHOD("set_origin_offset", "origin_offset"), &ReflectionProbe::set_origin_offset);
	ClassRegistry::bind_method(D_METHOD("get_origin_offset"), &ReflectionProbe::get_origin_offset);

	ClassRegistry::bind_method(D_METHOD("set_as_interior", "enable"), &ReflectionProbe::set_as_interior);
	ClassRegistry::bind_method(D_METHOD("is_set_as_interior"), &ReflectionProbe::is_set_as_interior);

	ClassRegistry::bind_method(D_METHOD("set_enable_box_projection", "enable"), &ReflectionProbe::set_enable_box_projection);
	ClassRegistry::bind_method(D_METHOD("is_box_projection_enabled"), &ReflectionProbe::is_box_projection_enabled);

	ClassRegistry::bind_method(D_METHOD("set_enable_shadows", "enable"), &ReflectionProbe::set_enable_shadows);
	ClassRegistry::bind_method(D_METHOD("are_shadows_enabled"), &ReflectionProbe::are_shadows_enabled);

	ClassRegistry::bind_method(D_METHOD("set_cull_mask", "layers"), &ReflectionProbe::set_cull_mask);
	ClassRegistry::bind_method(D_METHOD("get_cull_mask"), &ReflectionProbe::get_cull_mask);

	ClassRegistry::bind_method(D_METHOD("set_reflection_mask", "layers"), &ReflectionProbe::set_reflection_mask);
	ClassRegistry::bind_method(D_METHOD("get_reflection_mask"), &ReflectionProbe::get_reflection_mask);

	ClassRegistry::bind_method(D_METHOD("set_update_mode", "mode"), &ReflectionProbe::set_update_mode);
	ClassRegistry::bind_method(D_METHOD("get_update_mode"), &ReflectionProbe::get_update_mode);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "update_mode", PROPERTY_HINT_ENUM, "Once (Fast),Always (Slow)"), "set_update_mode", "get_update_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "intensity", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_intensity", "get_intensity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blend_distance", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater,suffix:m"), "set_blend_distance", "get_blend_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_distance", PROPERTY_HINT_RANGE, "0,16384,0.1,or_greater,exp,suffix:m"), "set_max_distance", "get_max_distance");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "size", PROPERTY_HINT_NONE, "suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "origin_offset", PROPERTY_HINT_NONE, "suffix:m"), "set_origin_offset", "get_origin_offset");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "box_projection"), "set_enable_box_projection", "is_box_projection_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "interior"), "set_as_interior", "is_set_as_interior");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enable_shadows"), "set_enable_shadows", "are_shadows_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cull_mask", PROPERTY_HINT_LAYERS_3D_RENDER), "set_cull_mask", "get_cull_mask");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "reflection_mask", PROPERTY_HINT_LAYERS_3D_RENDER), "set_reflection_mask", "get_reflection_mask");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "mesh_lod_threshold", PROPERTY_HINT_RANGE, "0,1024,0.1"), "set_mesh_lod_threshold", "get_mesh_lod_threshold");

	ADD_GROUP("Ambient", "ambient_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "ambient_mode", PROPERTY_HINT_ENUM, "Disabled,Environment,Constant Color"), "set_ambient_mode", "get_ambient_mode");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "ambient_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_ambient_color", "get_ambient_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ambient_color_energy", PROPERTY_HINT_RANGE, "0,16,0.01"), "set_ambient_color_energy", "get_ambient_color_energy");

	BIND_ENUM_VALUE(UPDATE_ONCE);
	BIND_ENUM_VALUE(UPDATE_ALWAYS);

	BIND_ENUM_VALUE(AMBIENT_DISABLED);
	BIND_ENUM_VALUE(AMBIENT_ENVIRONMENT);
	BIND_ENUM_VALUE(AMBIENT_COLOR);
}

ReflectionProbe::ReflectionProbe() {
	RID probe = RenderingSystem::get_singleton()->reflection_probe_create();
	set_base(probe);
	set_disable_scale(true);
}

ReflectionProbe::~ReflectionProbe() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RS::get_singleton()->free_rid(get_base());
}
