/**************************************************************************/
/*  particle_process_shader.h                                             */

#pragma once

#include "scene/resources/particle_process_material.h"

// Writes the GPU program of one ParticleProcessMaterial. The text depends on
// which features are on and which curves are set. Slider values are uniforms.
class ParticleShaderWriter {
	const ParticleProcessMaterial &material;
	const bool flat;
	const bool rotates_in_3d;
	const bool emits_sub_particles;
	const bool emits_from_points;
	String code;

	[[nodiscard]] bool _has_curve(ParticleProcessMaterial::Parameter in_parameter) const;
	[[nodiscard]] bool _has_flag(ParticleProcessMaterial::ParticleFlags in_flag) const;
	void _add_if(bool in_wanted, const char *in_text);
	void _add_sampler_if(bool in_wanted, const char *in_name);

	// Declarations, in the order they appear in the shader.
	void _write_header();
	void _write_uniforms();
	void _write_rotation_velocity_uniforms();
	void _write_emission_uniforms();
	void _write_sub_emitter_uniforms();
	void _write_curve_uniforms();
	void _write_turbulence_uniforms();
	void _write_helper_functions();
	void _write_parameter_structs();
	void _write_initial_parameters();
	void _write_display_over_lifetime();
	void _write_emission_position();
	void _write_movement_functions();
	void _write_orbit_displacement();
	void _write_flat_orbit();
	void _write_physics_over_lifetime();

	// The start() function.
	void _write_start();
	void _write_start_position();
	void _write_start_velocity();

	// The process() function, step by step.
	void _write_process();
	void _write_process_setup();
	void _write_controlled_velocity();
	void _write_forces();
	void _write_damping();
	void _write_collision();
	void _write_turbulence();
	void _write_final_velocity();
	void _write_rotation();
	void _write_orientation();
	void _write_scale();
	void _write_rotation_velocity();
	void _write_sub_emitter();

public:
	explicit ParticleShaderWriter(const ParticleProcessMaterial &in_material);

	[[nodiscard]] String write();
};
