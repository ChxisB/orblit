/**************************************************************************/
/*  ground_slot.cpp                                                       */

#include "ground_slot.h"

#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"

void GroundSlot::set_albedo(const Ref<Texture2D> &in_texture) {
	albedo = in_texture;
	emit_changed();
}

Ref<Texture2D> GroundSlot::get_albedo() const {
	return albedo;
}

void GroundSlot::set_normal(const Ref<Texture2D> &in_texture) {
	normal = in_texture;
	emit_changed();
}

Ref<Texture2D> GroundSlot::get_normal() const {
	return normal;
}

void GroundSlot::set_repeat_length(float in_length_arg) {
	RETURN_IF_MSG(!(in_length_arg > 0.0f) || !Math::is_finite(in_length_arg), "Repeat length must be above zero.");
	repeat_length = in_length_arg;
	emit_changed();
}

float GroundSlot::get_repeat_length() const {
	return repeat_length;
}

void GroundSlot::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_albedo", "texture"), &GroundSlot::set_albedo);
	ClassRegistry::bind_method(D_METHOD("get_albedo"), &GroundSlot::get_albedo);
	ClassRegistry::bind_method(D_METHOD("set_normal", "texture"), &GroundSlot::set_normal);
	ClassRegistry::bind_method(D_METHOD("get_normal"), &GroundSlot::get_normal);
	ClassRegistry::bind_method(D_METHOD("set_repeat_length", "length"), &GroundSlot::set_repeat_length);
	ClassRegistry::bind_method(D_METHOD("get_repeat_length"), &GroundSlot::get_repeat_length);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "albedo", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_albedo", "get_albedo");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "normal", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_normal", "get_normal");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "repeat_length", PROPERTY_HINT_RANGE, "0.1,1024,0.1,or_greater,suffix:m"), "set_repeat_length", "get_repeat_length");
}
