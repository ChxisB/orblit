/**************************************************************************/
/*  contour_edge_style.cpp                                                */

#include "contour_edge_style.h"

#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"

void ContourEdgeStyle::_write_finite(float &out_field, float in_value) {
	RETURN_IF_MSG(!Math::is_finite(in_value), "The value must be a finite number.");
	out_field = in_value;
	emit_changed();
}

void ContourEdgeStyle::set_from_degrees(float in_degrees) {
	_write_finite(from_degrees, in_degrees);
}

float ContourEdgeStyle::get_from_degrees() const {
	return from_degrees;
}

void ContourEdgeStyle::set_to_degrees(float in_degrees) {
	_write_finite(to_degrees, in_degrees);
}

float ContourEdgeStyle::get_to_degrees() const {
	return to_degrees;
}

void ContourEdgeStyle::set_body_textures(const TypedArray<Texture2D> &in_textures) {
	body_textures = in_textures;
	emit_changed();
}

TypedArray<Texture2D> ContourEdgeStyle::get_body_textures() const {
	return body_textures;
}

void ContourEdgeStyle::set_outer_corner(const Ref<Texture2D> &in_texture) {
	outer_corner = in_texture;
	emit_changed();
}

Ref<Texture2D> ContourEdgeStyle::get_outer_corner() const {
	return outer_corner;
}

void ContourEdgeStyle::set_inner_corner(const Ref<Texture2D> &in_texture) {
	inner_corner = in_texture;
	emit_changed();
}

Ref<Texture2D> ContourEdgeStyle::get_inner_corner() const {
	return inner_corner;
}

void ContourEdgeStyle::set_cap_start(const Ref<Texture2D> &in_texture) {
	cap_start = in_texture;
	emit_changed();
}

Ref<Texture2D> ContourEdgeStyle::get_cap_start() const {
	return cap_start;
}

void ContourEdgeStyle::set_cap_end(const Ref<Texture2D> &in_texture) {
	cap_end = in_texture;
	emit_changed();
}

Ref<Texture2D> ContourEdgeStyle::get_cap_end() const {
	return cap_end;
}

void ContourEdgeStyle::set_offset(float in_offset_arg) {
	_write_finite(offset, in_offset_arg);
}

float ContourEdgeStyle::get_offset() const {
	return offset;
}

void ContourEdgeStyle::set_z_offset(float in_z_offset) {
	_write_finite(z_offset, in_z_offset);
}

float ContourEdgeStyle::get_z_offset() const {
	return z_offset;
}

void ContourEdgeStyle::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_from_degrees", "degrees"), &ContourEdgeStyle::set_from_degrees);
	ClassRegistry::bind_method(D_METHOD("get_from_degrees"), &ContourEdgeStyle::get_from_degrees);
	ClassRegistry::bind_method(D_METHOD("set_to_degrees", "degrees"), &ContourEdgeStyle::set_to_degrees);
	ClassRegistry::bind_method(D_METHOD("get_to_degrees"), &ContourEdgeStyle::get_to_degrees);
	ClassRegistry::bind_method(D_METHOD("set_body_textures", "textures"), &ContourEdgeStyle::set_body_textures);
	ClassRegistry::bind_method(D_METHOD("get_body_textures"), &ContourEdgeStyle::get_body_textures);
	ClassRegistry::bind_method(D_METHOD("set_outer_corner", "texture"), &ContourEdgeStyle::set_outer_corner);
	ClassRegistry::bind_method(D_METHOD("get_outer_corner"), &ContourEdgeStyle::get_outer_corner);
	ClassRegistry::bind_method(D_METHOD("set_inner_corner", "texture"), &ContourEdgeStyle::set_inner_corner);
	ClassRegistry::bind_method(D_METHOD("get_inner_corner"), &ContourEdgeStyle::get_inner_corner);
	ClassRegistry::bind_method(D_METHOD("set_cap_start", "texture"), &ContourEdgeStyle::set_cap_start);
	ClassRegistry::bind_method(D_METHOD("get_cap_start"), &ContourEdgeStyle::get_cap_start);
	ClassRegistry::bind_method(D_METHOD("set_cap_end", "texture"), &ContourEdgeStyle::set_cap_end);
	ClassRegistry::bind_method(D_METHOD("get_cap_end"), &ContourEdgeStyle::get_cap_end);
	ClassRegistry::bind_method(D_METHOD("set_offset", "offset"), &ContourEdgeStyle::set_offset);
	ClassRegistry::bind_method(D_METHOD("get_offset"), &ContourEdgeStyle::get_offset);
	ClassRegistry::bind_method(D_METHOD("set_z_offset", "z_offset"), &ContourEdgeStyle::set_z_offset);
	ClassRegistry::bind_method(D_METHOD("get_z_offset"), &ContourEdgeStyle::get_z_offset);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "from_degrees", PROPERTY_HINT_RANGE, "-360,360,0.1,suffix:°"), "set_from_degrees", "get_from_degrees");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "to_degrees", PROPERTY_HINT_RANGE, "-360,360,0.1,suffix:°"), "set_to_degrees", "get_to_degrees");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "body_textures", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("Texture2D")), "set_body_textures", "get_body_textures");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "outer_corner", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_outer_corner", "get_outer_corner");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "inner_corner", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_inner_corner", "get_inner_corner");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "cap_start", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_cap_start", "get_cap_start");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "cap_end", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_cap_end", "get_cap_end");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "offset", PROPERTY_HINT_RANGE, "-1,1,0.01,or_less,or_greater"), "set_offset", "get_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "z_offset"), "set_z_offset", "get_z_offset");
}
