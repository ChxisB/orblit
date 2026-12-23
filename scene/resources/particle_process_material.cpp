/**************************************************************************/
/*  particle_process_material.cpp                                         */

// Picks and shares the shader program of each particle material.

#include "particle_process_material.h"

#include "core/object/class_registry.h"
#include "scene/resources/particle_process_shader.h"
#include "systems/rendering/rendering_system.h"

#include <type_traits>

Mutex ParticleProcessMaterial::shader_map_mutex;
HashMap<uint64_t, ParticleProcessMaterial::ShaderData> ParticleProcessMaterial::shader_map;
Mutex ParticleProcessMaterial::dirty_materials_mutex;
SelfList<ParticleProcessMaterial>::List ParticleProcessMaterial::dirty_materials;

namespace {

// Packs the settings that pick a program into one number, lowest bits first.
struct ParticleShaderKey {
	uint64_t value = 0;
	int used = 0;

	// A setting wider than its field is cut, so it cannot spill into the next.
	void add(uint64_t in_setting, int in_bits) {
		value |= (in_setting & ((uint64_t(1) << in_bits) - 1)) << used;
		used += in_bits;
	}
};

} // namespace

uint64_t ParticleProcessMaterial::_compute_key() const {
	ParticleShaderKey key;
	for (const Ref<Texture2D> &texture : tex_parameters) {
		key.add(texture.is_valid(), 1);
	}
	for (const bool flag : particle_flags) {
		key.add(flag, 1);
	}
	key.add(emission_shape, 3);
	key.add(sub_emitter_mode, 3);
	key.add(collision_mode, 2);

	const bool tints_from_points = emission_shape >= EMISSION_SHAPE_POINTS && emission_color_texture.is_valid();
	const bool orbits_per_axis = Object::cast_to<CurveXYZTexture>(tex_parameters[PARAM_ORBIT_VELOCITY].ptr()) != nullptr;
	const bool spins_by_curve = using_rotation_velocity_3d && Object::cast_to<CurveXYZTexture>(rotation_velocity_3d_curve.ptr()) != nullptr;
	const bool features[] = {
		color_ramp.is_valid(),
		color_initial_ramp.is_valid(),
		alpha_curve.is_valid(),
		emission_curve.is_valid(),
		velocity_limit_curve.is_valid(),
		tints_from_points,
		orbits_per_axis,
		use_scale_3d,
		use_rotation_3d,
		using_rotation_velocity_3d,
		spins_by_curve,
		turbulence_enabled,
		attractor_interaction_enabled,
		collision_scale,
	};
	// The three enums take 8 bits and everything else one bit each. A bit is left
	// over, so no settings can produce NO_SHADER_KEY.
	static_assert(int(PARAM_MAX) + int(PARTICLE_FLAG_MAX) + 8 + std::extent_v<decltype(features)> < 64, "The shader key is full.");
	for (const bool feature : features) {
		key.add(feature, 1);
	}
	return key.value;
}

void ParticleProcessMaterial::_update_shader() {
	if (!_is_initialized()) {
		_mark_ready();
	}

	const uint64_t key = _compute_key();
	if (key == current_key || _try_switch_to_shared_shader(key)) {
		return;
	}

	// Built outside the lock. Shader creation can wait on worker threads that
	// are making materials of their own and need the same lock.
	const RID built = RS::get_singleton()->shader_create_from_code(ParticleShaderWriter(*this).write());
	_share_shader(key, built);
}

bool ParticleProcessMaterial::_try_switch_to_shared_shader(uint64_t in_key) {
	MutexLock lock(shader_map_mutex);
	_try_release_shader();
	current_key = in_key;

	ShaderData *shared = shader_map.getptr(in_key);
	if (!shared) {
		return false;
	}
	_use_shader(*shared);
	return true;
}

// The caller holds shader_map_mutex.
bool ParticleProcessMaterial::_try_release_shader() {
	ShaderData *shared = shader_map.getptr(current_key);
	if (!shared) {
		return false;
	}
	shared->users--;
	if (shared->users == 0) {
		RS::get_singleton()->free_rid(shared->shader);
		shader_map.erase(current_key);
		shader_rid = RID();
	}
	return true;
}

void ParticleProcessMaterial::_share_shader(uint64_t in_key, RID in_shader) {
	MutexLock lock(shader_map_mutex);
	ShaderData *shared = shader_map.getptr(in_key);
	if (unlikely(shared)) {
		// Another thread built the same shader first, so theirs is kept.
		RS::get_singleton()->free_rid(in_shader);
	} else {
		ShaderData built;
		built.shader = in_shader;
		shared = &shader_map.insert(in_key, built)->value;
	}
	_use_shader(*shared);
}

// The caller holds shader_map_mutex.
void ParticleProcessMaterial::_use_shader(ShaderData &in_shared) {
	in_shared.users++;
	shader_rid = in_shared.shader;
	RS::get_singleton()->material_set_shader(_get_material(), shader_rid);
}

void ParticleProcessMaterial::flush_changes() {
	MutexLock lock(dirty_materials_mutex);

	while (SelfList<ParticleProcessMaterial> *dirty = dirty_materials.first()) {
		dirty->self()->_update_shader();
		dirty->remove_from_list();
	}
}

// Sliders change uniforms at once. Feature changes wait for the next frame, so
// several of them build one shader. A material still being set up gets its
// shader on first use.
void ParticleProcessMaterial::_queue_shader_change() {
	if (_is_initialized()) {
		MutexLock lock(dirty_materials_mutex);
		if (!element.in_list()) {
			dirty_materials.add(&element);
		}
	}
}

// For callers that cannot wait for the next flush. It changes no setting.
void ParticleProcessMaterial::_update_shader_now() const {
	const_cast<ParticleProcessMaterial *>(this)->_update_shader();
}

RID ParticleProcessMaterial::get_rid() const {
	_update_shader_now();
	return Material::get_rid();
}

RID ParticleProcessMaterial::get_shader_rid() const {
	_update_shader_now();
	return shader_rid;
}

// Every value goes through its setter, which also hands the shader its uniform.
ParticleProcessMaterial::ParticleProcessMaterial() :
		element(this) {
	_set_material(RS::get_singleton()->material_create());

	_apply_motion_defaults();
	_apply_shape_defaults();
	_apply_turbulence_defaults();
	set_gravity(Vector3(0, -9.8, 0));
	set_lifetime_randomness(0);
	_apply_event_defaults();
	set_color(Color(1, 1, 1, 1));
}

void ParticleProcessMaterial::_apply_motion_defaults() {
	set_direction(Vector3(1, 0, 0));
	set_spread(45);
	set_flatness(0);

	// Everything up to the animation offset starts at zero, apart from scale.
	for (int i = PARAM_INITIAL_LINEAR_VELOCITY; i <= PARAM_ANIM_OFFSET; i++) {
		set_param_min(Parameter(i), i == PARAM_SCALE ? 1 : 0);
	}
	for (int i = PARAM_INITIAL_LINEAR_VELOCITY; i <= PARAM_ANIM_OFFSET; i++) {
		set_param_max(Parameter(i), i == PARAM_SCALE ? 1 : 0);
	}
	// Radial velocity and scale over velocity keep the shader's own defaults.
	set_param_min(PARAM_DIRECTIONAL_VELOCITY, 1);
	set_param_max(PARAM_DIRECTIONAL_VELOCITY, 1);
}

void ParticleProcessMaterial::_apply_shape_defaults() {
	set_use_scale_3d(false);
	set_scale_3d_min(Vector3(1, 1, 1));
	set_scale_3d_max(Vector3(1, 1, 1));
	set_use_rotation_3d(false);
	set_rotation_3d_min(Vector3());
	set_rotation_3d_max(Vector3());

	set_emission_shape(EMISSION_SHAPE_POINT);
	set_emission_sphere_radius(1);
	set_emission_box_extents(Vector3(1, 1, 1));
	set_emission_ring_axis(Vector3(0, 0, 1));
	set_emission_ring_height(1);
	set_emission_ring_radius(1);
	set_emission_ring_inner_radius(0);
	set_emission_ring_cone_angle(90);
	set_emission_shape_offset(Vector3());
	set_emission_shape_scale(Vector3(1, 1, 1));
}

void ParticleProcessMaterial::_apply_turbulence_defaults() {
	set_turbulence_enabled(false);
	set_turbulence_noise_speed(Vector3());
	set_turbulence_noise_strength(1);
	set_turbulence_noise_scale(9);
	set_turbulence_noise_speed_random(0.2);
	set_param_min(PARAM_TURB_VEL_INFLUENCE, 0.1);
	set_param_max(PARAM_TURB_VEL_INFLUENCE, 0.1);
	set_param_min(PARAM_TURB_INIT_DISPLACEMENT, 0);
	set_param_max(PARAM_TURB_INIT_DISPLACEMENT, 0);
}

// What happens on collision, near attractors and for sub emitters.
void ParticleProcessMaterial::_apply_event_defaults() {
	set_sub_emitter_mode(SUB_EMITTER_DISABLED);
	set_sub_emitter_frequency(4);
	set_sub_emitter_amount_at_end(1);
	set_sub_emitter_amount_at_collision(1);
	set_sub_emitter_amount_at_start(1);
	set_sub_emitter_keep_velocity(false);

	set_attractor_interaction_enabled(true);
	set_collision_mode(COLLISION_DISABLED);
	set_collision_bounce(0);
	set_collision_friction(0);
	set_collision_use_scale(false);
}

ParticleProcessMaterial::~ParticleProcessMaterial() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	MutexLock lock(shader_map_mutex);

	if (_try_release_shader()) {
		RS::get_singleton()->material_set_shader(_get_material(), RID());
	}
}
