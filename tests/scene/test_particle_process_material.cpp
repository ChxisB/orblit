/**************************************************************************/
/*  test_particle_process_material.cpp                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_particle_process_material)

#include "scene/resources/particle_process_material.h"
#include "systems/rendering/rendering_system.h"

namespace TestParticleProcessMaterial {

// A shader that does not compile reports no uniforms at all.
static bool declares(const Ref<ParticleProcessMaterial> &in_material, const String &in_uniform) {
	List<PropertyInfo> uniforms;
	RS::get_singleton()->get_shader_parameter_list(in_material->get_shader_rid(), &uniforms);
	for (const PropertyInfo &uniform : uniforms) {
		if (uniform.name == in_uniform) {
			return true;
		}
	}
	return false;
}

TEST_CASE("[Stage][ParticleProcessMaterial] Every emission shape gives a shader that compiles") {
	Ref<CurveXYZTexture> curve;
	curve.instantiate();
	for (int shape = 0; shape < ParticleProcessMaterial::EMISSION_SHAPE_MAX; shape++) {
		for (int flat = 0; flat < 2; flat++) {
			Ref<ParticleProcessMaterial> material;
			material.instantiate();
			material->set_particle_flag(ParticleProcessMaterial::PARTICLE_FLAG_DISABLE_Z, flat == 1);
			material->set_emission_shape(ParticleProcessMaterial::EmissionShape(shape));
			material->set_sub_emitter_mode(ParticleProcessMaterial::SubEmitterMode(shape % ParticleProcessMaterial::SUB_EMITTER_MAX));
			material->set_collision_mode(ParticleProcessMaterial::COLLISION_RIGID);
			material->set_turbulence_enabled(true);
			material->set_use_rotation_3d(true);
			material->set_use_rotation_velocity_3d(true);
			for (int i = 0; i < ParticleProcessMaterial::PARAM_MAX; i++) {
				material->set_param_texture(ParticleProcessMaterial::Parameter(i), curve);
			}

			CHECK(declares(material, "turbulence_noise_strength"));
		}
	}
}

} // namespace TestParticleProcessMaterial
