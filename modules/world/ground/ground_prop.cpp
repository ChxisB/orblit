/**************************************************************************/
/*  ground_prop.cpp                                                       */

#include "ground_prop.h"

#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"

void GroundProp::set_mesh(const Ref<Mesh> &in_mesh) {
	mesh = in_mesh;
	emit_changed();
}

Ref<Mesh> GroundProp::get_mesh() const {
	return mesh;
}

void GroundProp::set_height_offset(float in_offset_arg) {
	RETURN_IF_MSG(!Math::is_finite(in_offset_arg), "Height offset must be finite.");
	height_offset = in_offset_arg;
	emit_changed();
}

float GroundProp::get_height_offset() const {
	return height_offset;
}

void GroundProp::set_density(float in_density) {
	RETURN_IF_MSG(!(in_density >= 0.0f) || !Math::is_finite(in_density), "Density must be zero or more.");
	density = in_density;
	emit_changed();
}

float GroundProp::get_density() const {
	return density;
}

void GroundProp::set_scale_min(float in_scale) {
	RETURN_IF_MSG(!(in_scale > 0.0f) || !Math::is_finite(in_scale), "Scale must be above zero.");
	scale_min = in_scale;
	emit_changed();
}

float GroundProp::get_scale_min() const {
	return scale_min;
}

void GroundProp::set_scale_max(float in_scale) {
	RETURN_IF_MSG(!(in_scale > 0.0f) || !Math::is_finite(in_scale), "Scale must be above zero.");
	scale_max = in_scale;
	emit_changed();
}

float GroundProp::get_scale_max() const {
	return scale_max;
}

void GroundProp::set_slope_max(float in_degrees) {
	RETURN_IF_MSG(!(in_degrees >= 0.0f && in_degrees <= 90.0f), "Slope limit must be from 0 to 90 degrees.");
	slope_max = in_degrees;
	emit_changed();
}

float GroundProp::get_slope_max() const {
	return slope_max;
}

void GroundProp::set_random_yaw(bool in_enabled) {
	random_yaw = in_enabled;
	emit_changed();
}

bool GroundProp::is_random_yaw() const {
	return random_yaw;
}

void GroundProp::set_align_to_normal(bool in_enabled) {
	align_to_normal = in_enabled;
	emit_changed();
}

bool GroundProp::is_aligned_to_normal() const {
	return align_to_normal;
}

void GroundProp::set_cast_shadows(bool in_enabled) {
	cast_shadows = in_enabled;
	emit_changed();
}

bool GroundProp::is_casting_shadows() const {
	return cast_shadows;
}

void GroundProp::set_visibility_range(float in_range_arg) {
	RETURN_IF_MSG(!(in_range_arg >= 0.0f) || !Math::is_finite(in_range_arg), "Visibility range must be zero or more.");
	visibility_range = in_range_arg;
	emit_changed();
}

float GroundProp::get_visibility_range() const {
	return visibility_range;
}

void GroundProp::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_mesh", "mesh"), &GroundProp::set_mesh);
	ClassRegistry::bind_method(D_METHOD("get_mesh"), &GroundProp::get_mesh);
	ClassRegistry::bind_method(D_METHOD("set_height_offset", "offset"), &GroundProp::set_height_offset);
	ClassRegistry::bind_method(D_METHOD("get_height_offset"), &GroundProp::get_height_offset);
	ClassRegistry::bind_method(D_METHOD("set_density", "density"), &GroundProp::set_density);
	ClassRegistry::bind_method(D_METHOD("get_density"), &GroundProp::get_density);
	ClassRegistry::bind_method(D_METHOD("set_scale_min", "scale"), &GroundProp::set_scale_min);
	ClassRegistry::bind_method(D_METHOD("get_scale_min"), &GroundProp::get_scale_min);
	ClassRegistry::bind_method(D_METHOD("set_scale_max", "scale"), &GroundProp::set_scale_max);
	ClassRegistry::bind_method(D_METHOD("get_scale_max"), &GroundProp::get_scale_max);
	ClassRegistry::bind_method(D_METHOD("set_slope_max", "degrees"), &GroundProp::set_slope_max);
	ClassRegistry::bind_method(D_METHOD("get_slope_max"), &GroundProp::get_slope_max);
	ClassRegistry::bind_method(D_METHOD("set_random_yaw", "enabled"), &GroundProp::set_random_yaw);
	ClassRegistry::bind_method(D_METHOD("is_random_yaw"), &GroundProp::is_random_yaw);
	ClassRegistry::bind_method(D_METHOD("set_align_to_normal", "enabled"), &GroundProp::set_align_to_normal);
	ClassRegistry::bind_method(D_METHOD("is_aligned_to_normal"), &GroundProp::is_aligned_to_normal);
	ClassRegistry::bind_method(D_METHOD("set_cast_shadows", "enabled"), &GroundProp::set_cast_shadows);
	ClassRegistry::bind_method(D_METHOD("is_casting_shadows"), &GroundProp::is_casting_shadows);
	ClassRegistry::bind_method(D_METHOD("set_visibility_range", "range"), &GroundProp::set_visibility_range);
	ClassRegistry::bind_method(D_METHOD("get_visibility_range"), &GroundProp::get_visibility_range);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "mesh", PROPERTY_HINT_RESOURCE_TYPE, "Mesh"), "set_mesh", "get_mesh");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height_offset", PROPERTY_HINT_RANGE, "-100,100,0.01,or_less,or_greater,suffix:m"), "set_height_offset", "get_height_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "density", PROPERTY_HINT_RANGE, "0,10,0.001,or_greater"), "set_density", "get_density");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scale_min", PROPERTY_HINT_RANGE, "0.01,100,0.01,or_greater"), "set_scale_min", "get_scale_min");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scale_max", PROPERTY_HINT_RANGE, "0.01,100,0.01,or_greater"), "set_scale_max", "get_scale_max");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "slope_max", PROPERTY_HINT_RANGE, "0,90,0.1,suffix:deg"), "set_slope_max", "get_slope_max");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "random_yaw"), "set_random_yaw", "is_random_yaw");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "align_to_normal"), "set_align_to_normal", "is_aligned_to_normal");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "cast_shadows"), "set_cast_shadows", "is_casting_shadows");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "visibility_range", PROPERTY_HINT_RANGE, "0,10000,0.1,or_greater,suffix:m"), "set_visibility_range", "get_visibility_range");
}
