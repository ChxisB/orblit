/**************************************************************************/
/*  sky_uniforms.cpp                                                      */

#include "sky_uniforms.h"

SkyUniforms::SkyUniforms(const Ref<ShaderMaterial> &in_material) :
		material(in_material) {
}

void SkyUniforms::set(const StringName &in_name_arg, const Variant &in_value) {
	if (material.is_null()) {
		return;
	}
	const Variant *previous = last.getptr(in_name_arg);
	if (previous != nullptr && *previous == in_value) {
		return;
	}
	last[in_name_arg] = in_value;
	material->set_shader_parameter(in_name_arg, in_value);
	if (follower.is_valid()) {
		follower->set_shader_parameter(in_name_arg, in_value);
	}
	write_count++;
}

void SkyUniforms::follow(const Ref<ShaderMaterial> &in_material) {
	follower = in_material;
	for (const KeyValue<StringName, Variant> &each : last) {
		follower->set_shader_parameter(each.key, each.value);
	}
}
