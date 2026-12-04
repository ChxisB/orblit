/**************************************************************************/
/*  sky_uniforms.cpp                                                      */

#include "sky_uniforms.h"

SkyUniforms::SkyUniforms(const Ref<ShaderMaterial> &p_material) :
		material(p_material) {
}

void SkyUniforms::set(const StringName &p_name, const Variant &p_value) {
	if (material.is_null()) {
		return;
	}
	const Variant *previous = last.getptr(p_name);
	if (previous != nullptr && *previous == p_value) {
		return;
	}
	last[p_name] = p_value;
	material->set_shader_parameter(p_name, p_value);
	write_count++;
}
