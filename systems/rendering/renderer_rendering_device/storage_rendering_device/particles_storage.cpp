/**************************************************************************/
/*  particles_storage.cpp                                                 */

#include "particles_storage.h"

#include "systems/rendering/renderer_rendering_device/effects/sort_effects.h"
#include "systems/rendering/renderer_rendering_device/renderer_compositor_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/texture_storage.h"
#include "systems/rendering/renderer_viewport.h"
#include "systems/rendering/rendering_system_globals.h"

using namespace RendererRD;

ParticlesStorage *ParticlesStorage::singleton = nullptr;

// A node scaled to zero has no inverse. Everything it draws collapses to a point, so identity is as good as any answer.
static Transform3D emission_inverse(const Transform3D &in_emission_transform) {
	if (in_emission_transform.basis.determinant() == 0) {
		return Transform3D();
	}
	return in_emission_transform.affine_inverse();
}

ParticlesStorage *ParticlesStorage::get_singleton() {
	return singleton;
}

ParticlesStorage::ParticlesStorage() {
	singleton = this;

	MaterialStorage *material_storage = MaterialStorage::get_singleton();

	/* Effects */

	sort_effects = heap_new(SortEffects);

	/* Particles */

	{
		String defines = "#define SAMPLERS_BINDING_FIRST_INDEX " + itos(SAMPLERS_BINDING_FIRST_INDEX) + "\n";
		// Initialize particles
		Vector<String> particles_modes;
		particles_modes.push_back("");
		particles_shader.shader.initialize(particles_modes, defines);
	}
	MaterialStorage::get_singleton()->shader_set_data_request_function(MaterialStorage::SHADER_TYPE_PARTICLES, _create_particles_shader_funcs);
	MaterialStorage::get_singleton()->material_set_data_request_function(MaterialStorage::SHADER_TYPE_PARTICLES, _create_particles_material_funcs);

	{
		ShaderCompiler::DefaultIdentifierActions actions;

		actions.renames["COLOR"] = "PARTICLE.color";
		actions.renames["VELOCITY"] = "PARTICLE.velocity";
		actions.renames["MASS"] = "mass";
		actions.renames["ACTIVE"] = "particle_active";
		actions.renames["RESTART"] = "restart";
		actions.renames["CUSTOM"] = "PARTICLE.custom";
		actions.renames["AMOUNT_RATIO"] = "FRAME.amount_ratio";
		for (int i = 0; i < ParticlesShader::MAX_USERDATAS; i++) {
			String udname = "USERDATA" + itos(i + 1);
			actions.renames[udname] = "PARTICLE.userdata" + itos(i + 1);
			actions.usage_defines[udname] = "#define USERDATA" + itos(i + 1) + "_USED\n";
		}
		actions.renames["TRANSFORM"] = "PARTICLE.xform";
		actions.renames["TIME"] = "frame_history.data[0].time";
		actions.renames["PI"] = String::num(Math::PI);
		actions.renames["TAU"] = String::num(Math::TAU);
		actions.renames["E"] = String::num(Math::E);
		actions.renames["LIFETIME"] = "params.lifetime";
		actions.renames["DELTA"] = "local_delta";
		actions.renames["NUMBER"] = "particle_number";
		actions.renames["INDEX"] = "index";
		//actions.renames["GRAVITY"] = "current_gravity";
		actions.renames["EMISSION_TRANSFORM"] = "FRAME.emission_transform";
		actions.renames["EMITTER_VELOCITY"] = "FRAME.emitter_velocity";
		actions.renames["INTERPOLATE_TO_END"] = "FRAME.interp_to_end";
		actions.renames["RANDOM_SEED"] = "FRAME.random_seed";
		actions.renames["FLAG_EMIT_POSITION"] = "EMISSION_FLAG_HAS_POSITION";
		actions.renames["FLAG_EMIT_ROT_SCALE"] = "EMISSION_FLAG_HAS_ROTATION_SCALE";
		actions.renames["FLAG_EMIT_VELOCITY"] = "EMISSION_FLAG_HAS_VELOCITY";
		actions.renames["FLAG_EMIT_COLOR"] = "EMISSION_FLAG_HAS_COLOR";
		actions.renames["FLAG_EMIT_CUSTOM"] = "EMISSION_FLAG_HAS_CUSTOM";
		actions.renames["RESTART_POSITION"] = "restart_position";
		actions.renames["RESTART_ROT_SCALE"] = "restart_rotation_scale";
		actions.renames["RESTART_VELOCITY"] = "restart_velocity";
		actions.renames["RESTART_COLOR"] = "restart_color";
		actions.renames["RESTART_CUSTOM"] = "restart_custom";
		actions.renames["emit_subparticle"] = "emit_subparticle";
		actions.renames["COLLIDED"] = "collided";
		actions.renames["COLLISION_NORMAL"] = "collision_normal";
		actions.renames["COLLISION_DEPTH"] = "collision_depth";
		actions.renames["ATTRACTOR_FORCE"] = "attractor_force";

		actions.render_mode_defines["disable_force"] = "#define DISABLE_FORCE\n";
		actions.render_mode_defines["disable_velocity"] = "#define DISABLE_VELOCITY\n";
		actions.render_mode_defines["keep_data"] = "#define ENABLE_KEEP_DATA\n";
		actions.render_mode_defines["collision_use_scale"] = "#define USE_COLLISION_SCALE\n";

		actions.base_texture_binding_index = 1;
		actions.texture_layout_set = 3;
		actions.base_uniform_string = "material.";
		actions.base_varying_index = 10;

		actions.default_filter = ShaderLanguage::FILTER_LINEAR_MIPMAP;
		actions.default_repeat = ShaderLanguage::REPEAT_ENABLE;
		actions.global_buffer_array_variable = "global_shader_uniforms.data";

		particles_shader.compiler.initialize(actions);
	}

	{
		// default material and shader for particles shader
		particles_shader.default_shader = material_storage->shader_allocate();
		material_storage->shader_initialize(particles_shader.default_shader);
		material_storage->shader_set_code(particles_shader.default_shader, R"(
// Default particles shader.

shader_type particles;

void process() {
	COLOR = vec4(1.0);
}
)");
		particles_shader.default_material = material_storage->material_allocate();
		material_storage->material_initialize(particles_shader.default_material);
		material_storage->material_set_shader(particles_shader.default_material, particles_shader.default_shader);

		ParticleProcessMaterialData *md = static_cast<ParticleProcessMaterialData *>(material_storage->material_get_data(particles_shader.default_material, MaterialStorage::SHADER_TYPE_PARTICLES));
		particles_shader.default_shader_rd = particles_shader.shader.version_get_shader(md->shader_data->version, 0);

		Vector<RenderingDevice::Uniform> uniforms;

		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.binding = 2;
			u.append_id(material_storage->global_shader_uniforms_get_storage_buffer());
			uniforms.push_back(u);
		}

		material_storage->samplers_rd_get_default().append_uniforms(uniforms, SAMPLERS_BINDING_FIRST_INDEX);

		particles_shader.base_uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, particles_shader.default_shader_rd, BASE_UNIFORM_SET);
	}

	{
		Vector<String> copy_modes;
		for (int i = 0; i <= ParticlesShader::MAX_USERDATAS; i++) {
			if (i == 0) {
				copy_modes.push_back("\n#define MODE_FILL_INSTANCES\n");
				copy_modes.push_back("\n#define MODE_FILL_SORT_BUFFER\n#define USE_SORT_BUFFER\n");
				copy_modes.push_back("\n#define MODE_FILL_INSTANCES\n#define USE_SORT_BUFFER\n");
			} else {
				copy_modes.push_back("\n#define MODE_FILL_INSTANCES\n#define USERDATA_COUNT " + itos(i) + "\n");
				copy_modes.push_back("\n#define MODE_FILL_SORT_BUFFER\n#define USE_SORT_BUFFER\n#define USERDATA_COUNT " + itos(i) + "\n");
				copy_modes.push_back("\n#define MODE_FILL_INSTANCES\n#define USE_SORT_BUFFER\n#define USERDATA_COUNT " + itos(i) + "\n");
			}
		}

		particles_shader.copy_shader.initialize(copy_modes);

		particles_shader.copy_shader_version = particles_shader.copy_shader.version_create();

		for (int i = 0; i <= ParticlesShader::MAX_USERDATAS; i++) {
			for (int j = 0; j < ParticlesShader::COPY_MODE_MAX; j++) {
				particles_shader.copy_pipelines[i][j].create_compute_pipeline(particles_shader.copy_shader.version_get_shader(particles_shader.copy_shader_version, i * ParticlesShader::COPY_MODE_MAX + j));
			}
		}
	}
}

ParticlesStorage::~ParticlesStorage() {
	for (int i = 0; i <= ParticlesShader::MAX_USERDATAS; i++) {
		for (int j = 0; j < ParticlesShader::COPY_MODE_MAX; j++) {
			particles_shader.copy_pipelines[i][j].free();
		}
	}

	particles_shader.copy_shader.version_free(particles_shader.copy_shader_version);

	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	material_storage->material_free(particles_shader.default_material);
	material_storage->shader_free(particles_shader.default_shader);

	if (sort_effects) {
		heap_delete(sort_effects);
		sort_effects = nullptr;
	}

	singleton = nullptr;
}

bool ParticlesStorage::free(RID in_rid) {
	if (owns_particles(in_rid)) {
		particles_free(in_rid);
		return true;
	} else if (owns_particles_collision(in_rid)) {
		particles_collision_free(in_rid);
		return true;
	} else if (owns_particles_collision_instance(in_rid)) {
		particles_collision_instance_free(in_rid);
		return true;
	}

	return false;
}

/* PARTICLES */

RID ParticlesStorage::particles_allocate() {
	return particles_owner.allocate_rid();
}

void ParticlesStorage::particles_initialize(RID in_rid) {
	particles_owner.initialize_rid(in_rid);
}

void ParticlesStorage::particles_free(RID in_rid) {
	Particles *particles = particles_owner.get_or_null(in_rid);

	particles->dependency.deleted_notify(in_rid);
	particles->update_list.remove_from_list();

	_particles_free_data(particles);
	particles_owner.free(in_rid);
}

void ParticlesStorage::particles_set_mode(RID in_particles, RenderingSystemEnums::ParticlesMode in_mode) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	if (particles->mode == in_mode) {
		return;
	}

	_particles_free_data(particles);

	particles->mode = in_mode;
}

void ParticlesStorage::particles_set_emitting(RID in_particles, bool in_emitting) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->emitting = in_emitting;
}

bool ParticlesStorage::particles_get_emitting(RID in_particles) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_VALUE_IF_NULL(particles, false);

	return particles->emitting;
}

void ParticlesStorage::_particles_free_emission_buffer(Particles *particles) {
	if (particles->emission_buffer != nullptr) {
		particles->emission_buffer = nullptr;
		particles->emission_buffer_data.clear();
		RenderingDevice::get_singleton()->free_rid(particles->emission_storage_buffer);
		particles->emission_storage_buffer = RID();
	}
}

void ParticlesStorage::_particles_free_data(Particles *particles) {
	_particles_free_render_data(particles);
	_particles_free_emission_buffer(particles);
}

void ParticlesStorage::_particles_free_render_data(Particles *particles) {
	if (particles->particle_buffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(particles->particle_buffer);
		particles->particle_buffer = RID();
		RenderingDevice::get_singleton()->free_rid(particles->particle_instance_buffer);
		particles->particle_instance_buffer = RID();
	}

	particles->userdata_count = 0;

	if (particles->frame_params_buffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(particles->frame_params_buffer);
		particles->frame_params_buffer = RID();
	}
	particles->particles_transforms_buffer_uniform_set = RID();

	if (RenderingDevice::get_singleton()->uniform_set_is_valid(particles->trail_bind_pose_uniform_set)) {
		RenderingDevice::get_singleton()->free_rid(particles->trail_bind_pose_uniform_set);
	}
	particles->trail_bind_pose_uniform_set = RID();

	if (particles->trail_bind_pose_buffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(particles->trail_bind_pose_buffer);
		particles->trail_bind_pose_buffer = RID();
	}
	if (RenderingDevice::get_singleton()->uniform_set_is_valid(particles->collision_textures_uniform_set)) {
		RenderingDevice::get_singleton()->free_rid(particles->collision_textures_uniform_set);
	}
	particles->collision_textures_uniform_set = RID();

	if (particles->particles_sort_buffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(particles->particles_sort_buffer);
		particles->particles_sort_buffer = RID();
		particles->particles_sort_uniform_set = RID();
	}

	if (particles->unused_emission_storage_buffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(particles->unused_emission_storage_buffer);
		particles->unused_emission_storage_buffer = RID();
	}

	if (particles->unused_trail_storage_buffer.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(particles->unused_trail_storage_buffer);
		particles->unused_trail_storage_buffer = RID();
	}

	if (RenderingDevice::get_singleton()->uniform_set_is_valid(particles->particles_material_uniform_set)) {
		//will need to be re-created
		RenderingDevice::get_singleton()->free_rid(particles->particles_material_uniform_set);
	}
	particles->particles_material_uniform_set = RID();
}

void ParticlesStorage::particles_set_amount(RID in_particles, int in_amount) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	if (particles->amount == in_amount) {
		return;
	}

	_particles_free_data(particles);

	particles->amount = in_amount;

	particles->prev_ticks = 0;
	particles->phase = 0;
	particles->prev_phase = 0;
	particles->clear = true;

	particles->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_PARTICLES);
}

void ParticlesStorage::particles_set_amount_ratio(RID in_particles, float in_amount_ratio) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->amount_ratio = in_amount_ratio;
}

void ParticlesStorage::particles_set_lifetime(RID in_particles, double in_lifetime) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	particles->lifetime = in_lifetime;
}

void ParticlesStorage::particles_set_one_shot(RID in_particles, bool in_one_shot) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	particles->one_shot = in_one_shot;
}

void ParticlesStorage::particles_set_pre_process_time(RID in_particles, double in_time) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	particles->pre_process_time = in_time;
}

void ParticlesStorage::particles_request_process_time(RID in_particles, real_t in_request_process_time, real_t in_request_process_time_residual) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	particles->request_process_time = in_request_process_time;
	particles->request_process_time_residual = in_request_process_time_residual;
}

void ParticlesStorage::particles_set_explosiveness_ratio(RID in_particles, real_t in_ratio) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	particles->explosiveness = in_ratio;
}
void ParticlesStorage::particles_set_randomness_ratio(RID in_particles, real_t in_ratio) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	particles->randomness = in_ratio;
}

void ParticlesStorage::particles_set_custom_aabb(RID in_particles, const AABB &in_aabb_arg) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	particles->custom_aabb = in_aabb_arg;
	particles->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
}

void ParticlesStorage::particles_set_speed_scale(RID in_particles, double in_scale) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->speed_scale = in_scale;
}
void ParticlesStorage::particles_set_use_local_coordinates(RID in_particles, bool in_enable) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->use_local_coords = in_enable;
	particles->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_PARTICLES);
}

void ParticlesStorage::particles_set_fixed_fps(RID in_particles, int in_fps) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->fixed_fps = in_fps;

	_particles_free_data(particles);

	particles->prev_ticks = 0;
	particles->phase = 0;
	particles->prev_phase = 0;
	particles->clear = true;

	particles->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_PARTICLES);
}

void ParticlesStorage::particles_set_interpolate(RID in_particles, bool in_enable) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->interpolate = in_enable;
}

void ParticlesStorage::particles_set_fractional_delta(RID in_particles, bool in_enable) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->fractional_delta = in_enable;
}

void ParticlesStorage::particles_set_trails(RID in_particles, bool in_enable, double in_length_arg) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	RETURN_IF(in_length_arg < 0.01 - CMP_EPSILON);
	in_length_arg = MIN(10.0, in_length_arg);

	particles->trails_enabled = in_enable;
	particles->trail_lifetime = in_length_arg;

	_particles_free_data(particles);

	particles->prev_ticks = 0;
	particles->phase = 0;
	particles->prev_phase = 0;
	particles->clear = true;

	particles->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_PARTICLES);
}

void ParticlesStorage::particles_set_trail_bind_poses(RID in_particles, const Vector<Transform3D> &in_bind_poses) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	if (particles->trail_bind_pose_buffer.is_valid() && particles->trail_bind_poses.size() != in_bind_poses.size()) {
		_particles_free_data(particles);

		particles->prev_ticks = 0;
		particles->phase = 0;
		particles->prev_phase = 0;
		particles->clear = true;
	}
	particles->trail_bind_poses = in_bind_poses;
	particles->trail_bind_poses_dirty = true;

	particles->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_PARTICLES);
}

void ParticlesStorage::particles_set_collision_base_size(RID in_particles, real_t in_size_arg) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->collision_base_size = in_size_arg;
}

void ParticlesStorage::particles_set_transform_align(RID in_particles, RenderingSystemEnums::ParticlesTransformAlign in_transform_align) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->transform_align = in_transform_align;
}

void ParticlesStorage::particles_set_transform_align_channel_filter(RID in_particles, RenderingSystemEnums::ParticlesTransformAlignCustomSrc in_transform_align_channel_filter) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->transform_align_src = in_transform_align_channel_filter;
}

void ParticlesStorage::particles_set_transform_align_axis(RID in_particles, RenderingSystemEnums::ParticlesTransformAlignAxis in_rotation_axis) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->transform_align_axis = in_rotation_axis;
}

void ParticlesStorage::particles_set_process_material(RID in_particles, RID in_material) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->process_material = in_material;
	particles->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_PARTICLES); //the instance buffer may have changed
}

RID ParticlesStorage::particles_get_process_material(RID in_particles) const {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_VALUE_IF_NULL(particles, RID());

	return particles->process_material;
}

void ParticlesStorage::particles_set_draw_order(RID in_particles, RenderingSystemEnums::ParticlesDrawOrder in_order_arg) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->draw_order = in_order_arg;
}

void ParticlesStorage::particles_set_draw_passes(RID in_particles, int in_passes) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->draw_passes.resize(in_passes);
}

void ParticlesStorage::particles_set_draw_pass_mesh(RID in_particles, int in_pass, RID in_mesh) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	RETURN_IF_BAD_INDEX(in_pass, particles->draw_passes.size());
	particles->draw_passes.write[in_pass] = in_mesh;
}

void ParticlesStorage::particles_restart(RID in_particles) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->restart_request = true;
}

void ParticlesStorage::particles_set_seed(RID in_particles, uint32_t in_seed) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	particles->random_seed = in_seed;
}

void ParticlesStorage::_particles_allocate_emission_buffer(Particles *particles) {
	RETURN_IF(particles->emission_buffer != nullptr);

	particles->emission_buffer_data.resize(sizeof(ParticleEmissionBuffer::Data) * particles->amount + sizeof(uint32_t) * 4);
	memset(particles->emission_buffer_data.ptrw(), 0, particles->emission_buffer_data.size());
	particles->emission_buffer = reinterpret_cast<ParticleEmissionBuffer *>(particles->emission_buffer_data.ptrw());
	particles->emission_buffer->particle_max = particles->amount;

	particles->emission_storage_buffer = RenderingDevice::get_singleton()->storage_buffer_create(particles->emission_buffer_data.size(), particles->emission_buffer_data);

	if (RenderingDevice::get_singleton()->uniform_set_is_valid(particles->particles_material_uniform_set)) {
		//will need to be re-created
		RenderingDevice::get_singleton()->free_rid(particles->particles_material_uniform_set);
		particles->particles_material_uniform_set = RID();
	}
}

void ParticlesStorage::_particles_ensure_unused_emission_buffer(Particles *particles) {
	if (particles->unused_emission_storage_buffer.is_null()) {
		// For rendering devices that do not support empty arrays (like C++),
		// we need to size the buffer with at least 1 element.
		particles->unused_emission_storage_buffer = RenderingDevice::get_singleton()->storage_buffer_create(sizeof(ParticleEmissionBuffer));
	}
}

void ParticlesStorage::_particles_ensure_unused_trail_buffer(Particles *particles) {
	if (particles->unused_trail_storage_buffer.is_null()) {
		particles->unused_trail_storage_buffer = RenderingDevice::get_singleton()->storage_buffer_create(16 * sizeof(float)); // Size of mat4.
	}
}

void ParticlesStorage::particles_set_subemitter(RID in_particles, RID in_subemitter_particles) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	RETURN_IF(in_particles == in_subemitter_particles);

	particles->sub_emitter = in_subemitter_particles;

	if (RenderingDevice::get_singleton()->uniform_set_is_valid(particles->particles_material_uniform_set)) {
		RenderingDevice::get_singleton()->free_rid(particles->particles_material_uniform_set);
		particles->particles_material_uniform_set = RID(); //clear and force to re create sub emitting
	}
}

void ParticlesStorage::particles_emit(RID in_particles, const Transform3D &in_transform, const Vector3 &in_velocity, const Color &in_color, const Color &in_custom, uint32_t in_emit_flags) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	RETURN_IF(particles->amount == 0);

	if (particles->emitting) {
		particles->clear = true;
		particles->emitting = false;
	}

	if (particles->emission_buffer == nullptr) {
		_particles_allocate_emission_buffer(particles);
	}

	particles->inactive = false;
	particles->inactive_time = 0;

	int32_t idx = particles->emission_buffer->particle_count;
	if (idx < particles->emission_buffer->particle_max) {
		RendererRD::MaterialStorage::store_transform(in_transform, particles->emission_buffer->data[idx].xform);

		particles->emission_buffer->data[idx].velocity[0] = in_velocity.x;
		particles->emission_buffer->data[idx].velocity[1] = in_velocity.y;
		particles->emission_buffer->data[idx].velocity[2] = in_velocity.z;

		particles->emission_buffer->data[idx].custom[0] = in_custom.r;
		particles->emission_buffer->data[idx].custom[1] = in_custom.g;
		particles->emission_buffer->data[idx].custom[2] = in_custom.b;
		particles->emission_buffer->data[idx].custom[3] = in_custom.a;

		particles->emission_buffer->data[idx].color[0] = in_color.r;
		particles->emission_buffer->data[idx].color[1] = in_color.g;
		particles->emission_buffer->data[idx].color[2] = in_color.b;
		particles->emission_buffer->data[idx].color[3] = in_color.a;

		particles->emission_buffer->data[idx].flags = in_emit_flags;
		particles->emission_buffer->particle_count++;
	}
}

void ParticlesStorage::particles_request_process(RID in_particles) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	if (!particles->dirty) {
		particles->dirty = true;

		if (!particles->update_list.in_list()) {
			particle_update_list.add(&particles->update_list);
		}
	}
}

AABB ParticlesStorage::particles_get_current_aabb(RID in_particles) {
	const Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_VALUE_IF_NULL(particles, AABB());

	int total_amount = particles->amount;
	if (particles->trails_enabled && particles->trail_bind_poses.size() > 1) {
		total_amount *= particles->trail_bind_poses.size();
	}

	uint32_t particle_data_size = sizeof(ParticleData) + sizeof(float) * 4 * particles->userdata_count;
	Vector<uint8_t> buffer = RenderingDevice::get_singleton()->buffer_get_data(particles->particle_buffer);
	RETURN_VALUE_IF(buffer.size() != (int)(total_amount * particle_data_size), AABB());

	Transform3D inv = emission_inverse(particles->emission_transform);

	AABB aabb;
	if (buffer.size()) {
		bool first = true;

		const uint8_t *data_ptr = (const uint8_t *)buffer.ptr();

		for (int i = 0; i < total_amount; i++) {
			const ParticleData &particle_data = *(const ParticleData *)&data_ptr[particle_data_size * i];
			if (particle_data.active) {
				Vector3 pos = Vector3(particle_data.xform[12], particle_data.xform[13], particle_data.xform[14]);
				if (!particles->use_local_coords) {
					pos = inv.xform(pos);
				}
				if (first) {
					aabb.position = pos;
					first = false;
				} else {
					aabb.expand_to(pos);
				}
			}
		}
	}

	float longest_axis_size = 0;
	for (int i = 0; i < particles->draw_passes.size(); i++) {
		if (particles->draw_passes[i].is_valid()) {
			AABB maabb = MeshStorage::get_singleton()->mesh_get_aabb(particles->draw_passes[i], RID());
			longest_axis_size = MAX(maabb.get_longest_axis_size(), longest_axis_size);
		}
	}

	aabb.grow_by(longest_axis_size);

	return aabb;
}

AABB ParticlesStorage::particles_get_aabb(RID in_particles) const {
	const Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_VALUE_IF_NULL(particles, AABB());

	return particles->custom_aabb;
}

void ParticlesStorage::particles_set_emission_transform(RID in_particles, const Transform3D &in_transform) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->emission_transform = in_transform;
}

void ParticlesStorage::particles_set_emitter_velocity(RID in_particles, const Vector3 &in_velocity) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->emitter_velocity = in_velocity;
}

void ParticlesStorage::particles_set_interp_to_end(RID in_particles, float in_interp) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	particles->interp_to_end = in_interp;
}

int ParticlesStorage::particles_get_draw_passes(RID in_particles) const {
	const Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_VALUE_IF_NULL(particles, 0);

	return particles->draw_passes.size();
}

RID ParticlesStorage::particles_get_draw_pass_mesh(RID in_particles, int in_pass) const {
	const Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_VALUE_IF_NULL(particles, RID());
	RETURN_VALUE_IF_BAD_INDEX(in_pass, particles->draw_passes.size(), RID());

	return particles->draw_passes[in_pass];
}

void ParticlesStorage::particles_update_dependency(RID in_particles, DependencyTracker *in_instance) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	in_instance->update_dependency(&particles->dependency);
}

void ParticlesStorage::particles_get_instance_buffer_motion_vectors_offsets(RID in_particles, uint32_t &out_current_offset, uint32_t &out_prev_offset) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	out_current_offset = particles->instance_motion_vectors_current_offset;
	out_prev_offset = particles->instance_motion_vectors_previous_offset;
}

void ParticlesStorage::particles_add_collision(RID in_particles, RID in_particles_collision_instance) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	particles->collisions.insert(in_particles_collision_instance);
}

void ParticlesStorage::particles_remove_collision(RID in_particles, RID in_particles_collision_instance) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	particles->collisions.erase(in_particles_collision_instance);
}

void ParticlesStorage::particles_set_canvas_sdf_collision(RID in_particles, bool in_enable, const Transform2D &in_xform, const Rect2 &in_to_screen, RID in_texture) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);
	particles->has_sdf_collision = in_enable;
	particles->sdf_collision_transform = in_xform;
	particles->sdf_collision_to_screen = in_to_screen;
	particles->sdf_collision_texture = in_texture;
}

void ParticlesStorage::_particles_process(Particles *in_particles, double in_delta_arg) {
	TextureStorage *texture_storage = TextureStorage::get_singleton();
	MaterialStorage *material_storage = MaterialStorage::get_singleton();

	if (in_particles->particles_material_uniform_set.is_null() || !RenderingDevice::get_singleton()->uniform_set_is_valid(in_particles->particles_material_uniform_set)) {
		thread_local LocalVector<RenderingDevice::Uniform> uniforms;
		uniforms.clear();

		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.binding = 0;
			u.append_id(in_particles->frame_params_buffer);
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.binding = 1;
			u.append_id(in_particles->particle_buffer);
			uniforms.push_back(u);
		}

		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.binding = 2;
			if (in_particles->emission_storage_buffer.is_valid()) {
				u.append_id(in_particles->emission_storage_buffer);
			} else {
				_particles_ensure_unused_emission_buffer(in_particles);
				u.append_id(in_particles->unused_emission_storage_buffer);
			}
			uniforms.push_back(u);
		}
		{
			RenderingDevice::Uniform u;
			u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
			u.binding = 3;
			Particles *sub_emitter = particles_owner.get_or_null(in_particles->sub_emitter);
			if (sub_emitter) {
				if (sub_emitter->emission_buffer == nullptr) { //no emission buffer, allocate emission buffer
					_particles_allocate_emission_buffer(sub_emitter);
				}
				u.append_id(sub_emitter->emission_storage_buffer);
			} else {
				_particles_ensure_unused_emission_buffer(in_particles);
				u.append_id(in_particles->unused_emission_storage_buffer);
			}
			uniforms.push_back(u);
		}

		in_particles->particles_material_uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, particles_shader.default_shader_rd, 1);
	}

	double new_phase = Math::fmod((double)(in_particles->phase + (in_delta_arg / in_particles->lifetime)), 1.0);

	//move back history (if there is any)
	for (uint32_t i = in_particles->frame_history.size() - 1; i > 0; i--) {
		in_particles->frame_history[i] = in_particles->frame_history[i - 1];
	}
	//update current frame
	ParticlesFrameParams &frame_params = in_particles->frame_history[0];

	if (in_particles->clear) {
		in_particles->cycle_number = 0;
	} else if (new_phase < in_particles->phase) {
		if (in_particles->one_shot) {
			in_particles->emitting = false;
		}
		in_particles->cycle_number++;
	}

	frame_params.emitting = in_particles->emitting;
	frame_params.system_phase = new_phase;
	frame_params.prev_system_phase = in_particles->phase;

	in_particles->phase = new_phase;

	frame_params.time = RendererCompositorRD::get_singleton()->get_total_time();
	frame_params.delta = in_delta_arg;
	frame_params.random_seed = in_particles->random_seed;
	frame_params.explosiveness = in_particles->explosiveness;
	frame_params.randomness = in_particles->randomness;

	if (in_particles->use_local_coords) {
		RendererRD::MaterialStorage::store_transform(Transform3D(), frame_params.emission_transform);
	} else {
		RendererRD::MaterialStorage::store_transform(in_particles->emission_transform, frame_params.emission_transform);
	}

	frame_params.cycle = in_particles->cycle_number;
	frame_params.frame = in_particles->frame_counter++;
	frame_params.amount_ratio = in_particles->amount_ratio;
	frame_params.pad1 = 0;
	frame_params.pad2 = 0;
	frame_params.emitter_velocity[0] = in_particles->emitter_velocity.x;
	frame_params.emitter_velocity[1] = in_particles->emitter_velocity.y;
	frame_params.emitter_velocity[2] = in_particles->emitter_velocity.z;
	frame_params.interp_to_end = in_particles->interp_to_end;

	{ //collision and attractors

		frame_params.collider_count = 0;
		frame_params.attractor_count = 0;
		frame_params.particle_size = in_particles->collision_base_size;

		RID collision_3d_textures[ParticlesFrameParams::MAX_3D_TEXTURES];
		RID collision_heightmap_texture;

		Transform3D to_particles;
		if (in_particles->use_local_coords) {
			to_particles = emission_inverse(in_particles->emission_transform);
		}

		if (in_particles->has_sdf_collision && RenderingDevice::get_singleton()->texture_is_valid(in_particles->sdf_collision_texture)) {
			//2D collision

			Transform2D xform = in_particles->sdf_collision_transform; //will use dotproduct manually so invert beforehand

			if (!in_particles->use_local_coords) {
				Transform2D emission;
				emission.columns[0] = Vector2(in_particles->emission_transform.basis.get_column(0).x, in_particles->emission_transform.basis.get_column(0).y);
				emission.columns[1] = Vector2(in_particles->emission_transform.basis.get_column(1).x, in_particles->emission_transform.basis.get_column(1).y);
				emission.set_origin(Vector2(in_particles->emission_transform.origin.x, in_particles->emission_transform.origin.y));
				xform = xform * emission.affine_inverse();
			}

			Transform2D revert = xform.affine_inverse();
			frame_params.collider_count = 1;
			frame_params.colliders[0].transform[0] = xform.columns[0][0];
			frame_params.colliders[0].transform[1] = xform.columns[0][1];
			frame_params.colliders[0].transform[2] = 0;
			frame_params.colliders[0].transform[3] = xform.columns[2][0];

			frame_params.colliders[0].transform[4] = xform.columns[1][0];
			frame_params.colliders[0].transform[5] = xform.columns[1][1];
			frame_params.colliders[0].transform[6] = 0;
			frame_params.colliders[0].transform[7] = xform.columns[2][1];

			frame_params.colliders[0].transform[8] = revert.columns[0][0];
			frame_params.colliders[0].transform[9] = revert.columns[0][1];
			frame_params.colliders[0].transform[10] = 0;
			frame_params.colliders[0].transform[11] = revert.columns[2][0];

			frame_params.colliders[0].transform[12] = revert.columns[1][0];
			frame_params.colliders[0].transform[13] = revert.columns[1][1];
			frame_params.colliders[0].transform[14] = 0;
			frame_params.colliders[0].transform[15] = revert.columns[2][1];

			frame_params.colliders[0].extents[0] = in_particles->sdf_collision_to_screen.size.x;
			frame_params.colliders[0].extents[1] = in_particles->sdf_collision_to_screen.size.y;
			frame_params.colliders[0].extents[2] = in_particles->sdf_collision_to_screen.position.x;
			frame_params.colliders[0].scale = in_particles->sdf_collision_to_screen.position.y;
			frame_params.colliders[0].texture_index = 0;
			frame_params.colliders[0].type = ParticlesFrameParams::COLLISION_TYPE_2D_SDF;

			collision_heightmap_texture = in_particles->sdf_collision_texture;

			//replace in all other history frames where used because parameters are no longer valid if screen moves
			for (ParticlesFrameParams &params : in_particles->frame_history) {
				if (params.collider_count > 0 && params.colliders[0].type == ParticlesFrameParams::COLLISION_TYPE_2D_SDF) {
					params.colliders[0] = frame_params.colliders[0];
				}
			}
		}

		uint32_t collision_3d_textures_used = 0;
		for (const RID &E : in_particles->collisions) {
			ParticlesCollisionInstance *pci = particles_collision_instance_owner.get_or_null(E);
			if (!pci || !pci->active) {
				continue;
			}
			ParticlesCollision *pc = particles_collision_owner.get_or_null(pci->collision);
			CONTINUE_IF(!pc);

			Transform3D to_collider = pci->transform;
			if (in_particles->use_local_coords) {
				to_collider = to_particles * to_collider;
			}
			Vector3 scale = to_collider.basis.get_scale();
			to_collider.basis.orthonormalize();

			if (pc->type <= RenderingSystemEnums::PARTICLES_COLLISION_TYPE_VECTOR_FIELD_ATTRACT) {
				//attractor
				if (frame_params.attractor_count >= ParticlesFrameParams::MAX_ATTRACTORS) {
					continue;
				}

				ParticlesFrameParams::Attractor &attr = frame_params.attractors[frame_params.attractor_count];

				RendererRD::MaterialStorage::store_transform(to_collider, attr.transform);
				attr.strength = pc->attractor_strength;
				attr.attenuation = pc->attractor_attenuation;
				attr.directionality = pc->attractor_directionality;

				switch (pc->type) {
					case RenderingSystemEnums::PARTICLES_COLLISION_TYPE_SPHERE_ATTRACT: {
						attr.type = ParticlesFrameParams::ATTRACTOR_TYPE_SPHERE;
						float radius = pc->radius;
						radius *= (scale.x + scale.y + scale.z) / 3.0;
						attr.extents[0] = radius;
						attr.extents[1] = radius;
						attr.extents[2] = radius;
					} break;
					case RenderingSystemEnums::PARTICLES_COLLISION_TYPE_BOX_ATTRACT: {
						attr.type = ParticlesFrameParams::ATTRACTOR_TYPE_BOX;
						Vector3 extents = pc->extents * scale;
						attr.extents[0] = extents.x;
						attr.extents[1] = extents.y;
						attr.extents[2] = extents.z;
					} break;
					case RenderingSystemEnums::PARTICLES_COLLISION_TYPE_VECTOR_FIELD_ATTRACT: {
						if (collision_3d_textures_used >= ParticlesFrameParams::MAX_3D_TEXTURES) {
							continue;
						}
						attr.type = ParticlesFrameParams::ATTRACTOR_TYPE_VECTOR_FIELD;
						Vector3 extents = pc->extents * scale;
						attr.extents[0] = extents.x;
						attr.extents[1] = extents.y;
						attr.extents[2] = extents.z;
						attr.texture_index = collision_3d_textures_used;

						collision_3d_textures[collision_3d_textures_used] = pc->field_texture;
						collision_3d_textures_used++;
					} break;
					default: {
					}
				}

				frame_params.attractor_count++;
			} else {
				//collider
				if (frame_params.collider_count >= ParticlesFrameParams::MAX_COLLIDERS) {
					continue;
				}

				ParticlesFrameParams::Collider &col = frame_params.colliders[frame_params.collider_count];

				RendererRD::MaterialStorage::store_transform(to_collider, col.transform);
				switch (pc->type) {
					case RenderingSystemEnums::PARTICLES_COLLISION_TYPE_SPHERE_COLLIDE: {
						col.type = ParticlesFrameParams::COLLISION_TYPE_SPHERE;
						float radius = pc->radius;
						radius *= (scale.x + scale.y + scale.z) / 3.0;
						col.extents[0] = radius;
						col.extents[1] = radius;
						col.extents[2] = radius;
					} break;
					case RenderingSystemEnums::PARTICLES_COLLISION_TYPE_BOX_COLLIDE: {
						col.type = ParticlesFrameParams::COLLISION_TYPE_BOX;
						Vector3 extents = pc->extents * scale;
						col.extents[0] = extents.x;
						col.extents[1] = extents.y;
						col.extents[2] = extents.z;
					} break;
					case RenderingSystemEnums::PARTICLES_COLLISION_TYPE_SDF_COLLIDE: {
						if (collision_3d_textures_used >= ParticlesFrameParams::MAX_3D_TEXTURES) {
							continue;
						}
						col.type = ParticlesFrameParams::COLLISION_TYPE_SDF;
						Vector3 extents = pc->extents * scale;
						col.extents[0] = extents.x;
						col.extents[1] = extents.y;
						col.extents[2] = extents.z;
						col.texture_index = collision_3d_textures_used;
						col.scale = (scale.x + scale.y + scale.z) * 0.333333333333; //non uniform scale non supported

						collision_3d_textures[collision_3d_textures_used] = pc->field_texture;
						collision_3d_textures_used++;
					} break;
					case RenderingSystemEnums::PARTICLES_COLLISION_TYPE_HEIGHTFIELD_COLLIDE: {
						if (collision_heightmap_texture != RID()) { //already taken
							continue;
						}

						col.type = ParticlesFrameParams::COLLISION_TYPE_HEIGHT_FIELD;
						Vector3 extents = pc->extents * scale;
						col.extents[0] = extents.x;
						col.extents[1] = extents.y;
						col.extents[2] = extents.z;
						collision_heightmap_texture = pc->heightfield_texture;
					} break;
					default: {
					}
				}

				frame_params.collider_count++;
			}
		}

		bool different = false;
		if (collision_3d_textures_used == in_particles->collision_3d_textures_used) {
			for (int i = 0; i < ParticlesFrameParams::MAX_3D_TEXTURES; i++) {
				if (in_particles->collision_3d_textures[i] != collision_3d_textures[i]) {
					different = true;
					break;
				}
			}
		}

		if (collision_heightmap_texture != in_particles->collision_heightmap_texture) {
			different = true;
		}

		bool uniform_set_valid = RenderingDevice::get_singleton()->uniform_set_is_valid(in_particles->collision_textures_uniform_set);

		if (different || !uniform_set_valid) {
			if (uniform_set_valid) {
				RenderingDevice::get_singleton()->free_rid(in_particles->collision_textures_uniform_set);
			}

			thread_local LocalVector<RenderingDevice::Uniform> uniforms;
			uniforms.clear();

			{
				RenderingDevice::Uniform u;
				u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
				u.binding = 0;
				for (uint32_t i = 0; i < ParticlesFrameParams::MAX_3D_TEXTURES; i++) {
					RID rd_tex;
					if (i < collision_3d_textures_used) {
						if (TextureStorage::get_singleton()->texture_get_type(collision_3d_textures[i]) == TextureStorage::TYPE_3D) {
							rd_tex = TextureStorage::get_singleton()->texture_get_rd_texture(collision_3d_textures[i]);
						}
					}

					if (rd_tex == RID()) {
						rd_tex = texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_3D_WHITE);
					}
					u.append_id(rd_tex);
				}
				uniforms.push_back(u);
			}
			{
				RenderingDevice::Uniform u;
				u.uniform_type = RenderingDevice::UNIFORM_TYPE_TEXTURE;
				u.binding = 1;
				if (collision_heightmap_texture.is_valid()) {
					u.append_id(collision_heightmap_texture);
				} else {
					u.append_id(texture_storage->texture_rd_get_default(TextureStorage::DEFAULT_RD_TEXTURE_BLACK));
				}
				uniforms.push_back(u);
			}
			in_particles->collision_textures_uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, particles_shader.default_shader_rd, 2);
			in_particles->collision_heightmap_texture = collision_heightmap_texture;
		}
	}

	ParticlesShader::PushConstant push_constant;

	int process_amount = in_particles->amount;

	if (in_particles->trails_enabled && in_particles->trail_bind_poses.size() > 1) {
		process_amount *= in_particles->trail_bind_poses.size();
	}
	push_constant.clear = in_particles->clear;
	push_constant.total_particles = in_particles->amount;
	push_constant.lifetime = in_particles->lifetime;
	push_constant.trail_size = in_particles->trail_params.size();
	push_constant.use_fractional_delta = in_particles->fractional_delta;
	push_constant.sub_emitter_mode = !in_particles->emitting && in_particles->emission_buffer && (in_particles->emission_buffer->particle_count > 0 || in_particles->force_sub_emit);
	push_constant.trail_pass = false;

	in_particles->force_sub_emit = false; //reset

	Particles *sub_emitter = particles_owner.get_or_null(in_particles->sub_emitter);

	if (sub_emitter && sub_emitter->emission_storage_buffer.is_valid()) {
		//	print_line("updating subemitter buffer");
		int32_t zero[4] = { 0, sub_emitter->amount, 0, 0 };
		RenderingDevice::get_singleton()->buffer_update(sub_emitter->emission_storage_buffer, 0, sizeof(uint32_t) * 4, zero);
		push_constant.can_emit = true;

		if (sub_emitter->emitting) {
			sub_emitter->emitting = false;
			sub_emitter->clear = true; //will need to clear if it was emitting, sorry
		}
		//make sure the sub emitter processes particles too
		sub_emitter->inactive = false;
		sub_emitter->inactive_time = 0;

		sub_emitter->force_sub_emit = true;

	} else {
		push_constant.can_emit = false;
	}

	if (in_particles->emission_buffer && in_particles->emission_buffer->particle_count) {
		RenderingDevice::get_singleton()->buffer_update(in_particles->emission_storage_buffer, 0, sizeof(uint32_t) * 4 + sizeof(ParticleEmissionBuffer::Data) * in_particles->emission_buffer->particle_count, in_particles->emission_buffer);
		in_particles->emission_buffer->particle_count = 0;
	}

	in_particles->clear = false;

	if (in_particles->trail_params.size() > 1) {
		//fill the trail params
		for (uint32_t i = 0; i < in_particles->trail_params.size(); i++) {
			uint32_t src_idx = i * in_particles->frame_history.size() / in_particles->trail_params.size();
			if (in_particles->speed_scale <= 0.0) {
				// Stop trails.
				src_idx = 0;
			}
			in_particles->trail_params[i] = in_particles->frame_history[src_idx];
		}
	} else {
		in_particles->trail_params[0] = in_particles->frame_history[0];
	}

	RenderingDevice::get_singleton()->buffer_update(in_particles->frame_params_buffer, 0, sizeof(ParticlesFrameParams) * in_particles->trail_params.size(), in_particles->trail_params.ptr());

	ParticleProcessMaterialData *m = static_cast<ParticleProcessMaterialData *>(material_storage->material_get_data(in_particles->process_material, MaterialStorage::SHADER_TYPE_PARTICLES));
	if (!m) {
		m = static_cast<ParticleProcessMaterialData *>(material_storage->material_get_data(particles_shader.default_material, MaterialStorage::SHADER_TYPE_PARTICLES));
	}

	RETURN_IF_NULL(m);

	in_particles->has_collision_cache = m->shader_data->uses_collision;

	//todo should maybe compute all particle systems together?
	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, m->shader_data->pipeline.get_rid());
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, particles_shader.base_uniform_set, BASE_UNIFORM_SET);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, in_particles->particles_material_uniform_set, MATERIAL_UNIFORM_SET);
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, in_particles->collision_textures_uniform_set, COLLISION_TEXTURTES_UNIFORM_SET);

	if (m->uniform_set.is_valid() && RenderingDevice::get_singleton()->uniform_set_is_valid(m->uniform_set)) {
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, m->uniform_set, 3);
		m->set_as_used();
	}

	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(ParticlesShader::PushConstant));

	if (in_particles->trails_enabled && in_particles->trail_bind_poses.size() > 1) {
		//trails requires two passes in order to catch particle starts
		RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, process_amount / in_particles->trail_bind_poses.size(), 1, 1);

		RenderingDevice::get_singleton()->compute_list_add_barrier(compute_list);

		push_constant.trail_pass = true;
		RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(ParticlesShader::PushConstant));
		RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, process_amount - in_particles->amount, 1, 1);
	} else {
		RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, process_amount, 1, 1);
	}

	RenderingDevice::get_singleton()->compute_list_end();
}

void ParticlesStorage::particles_set_view_axis(RID in_particles, const Vector3 &in_axis, const Vector3 &in_up_axis) {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_IF_NULL(particles);

	if (particles->draw_order != RenderingSystemEnums::PARTICLES_DRAW_ORDER_VIEW_DEPTH && particles->transform_align != RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_Z_BILLBOARD && particles->transform_align != RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_Z_BILLBOARD_Y_TO_VELOCITY && particles->transform_align != RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_LOCAL_BILLBOARD) {
		return;
	}

	if (particles->particle_buffer.is_null() || particles->trail_bind_pose_uniform_set.is_null()) {
		return; //particles have not processed yet
	}

	bool do_sort = particles->draw_order == RenderingSystemEnums::PARTICLES_DRAW_ORDER_VIEW_DEPTH;

	//copy to sort buffer
	if (do_sort && particles->particles_sort_buffer == RID()) {
		uint32_t size = particles->amount;
		if (size & 1) {
			size++; //make multiple of 16
		}
		size *= sizeof(float) * 2;
		particles->particles_sort_buffer = RenderingDevice::get_singleton()->storage_buffer_create(size);

		{
			Vector<RenderingDevice::Uniform> uniforms;

			{
				RenderingDevice::Uniform u;
				u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
				u.binding = 0;
				u.append_id(particles->particles_sort_buffer);
				uniforms.push_back(u);
			}

			particles->particles_sort_uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, particles_shader.copy_shader.version_get_shader(particles_shader.copy_shader_version, ParticlesShader::COPY_MODE_FILL_SORT_BUFFER), 1);
		}
	}

	ParticlesShader::CopyPushConstant copy_push_constant;

	if (particles->trails_enabled && particles->trail_bind_poses.size() > 1) {
		int fixed_fps = 60.0;
		if (particles->fixed_fps > 0) {
			fixed_fps = particles->fixed_fps;
		}

		copy_push_constant.trail_size = particles->trail_bind_poses.size();
		copy_push_constant.trail_total = particles->frame_history.size();
		copy_push_constant.frame_delta = 1.0 / fixed_fps;
	} else {
		copy_push_constant.trail_size = 1;
		copy_push_constant.trail_total = 1;
		copy_push_constant.frame_delta = 0.0;
	}

	copy_push_constant.order_by_lifetime = (particles->draw_order == RenderingSystemEnums::PARTICLES_DRAW_ORDER_LIFETIME || particles->draw_order == RenderingSystemEnums::PARTICLES_DRAW_ORDER_REVERSE_LIFETIME);
	copy_push_constant.lifetime_split = (MIN(int(particles->amount * particles->phase), particles->amount - 1) + 1) % particles->amount;
	copy_push_constant.lifetime_reverse = particles->draw_order == RenderingSystemEnums::PARTICLES_DRAW_ORDER_REVERSE_LIFETIME;
	copy_push_constant.motion_vectors_current_offset = particles->instance_motion_vectors_current_offset;

	copy_push_constant.frame_remainder = particles->interpolate ? particles->frame_remainder : 0.0;
	copy_push_constant.total_particles = particles->amount;
	copy_push_constant.copy_mode_2d = false;

	Vector3 axis = -in_axis; // cameras look to z negative

	if (particles->use_local_coords) {
		axis = particles->emission_transform.basis.xform_inv(axis).normalized();
	}

	copy_push_constant.sort_direction[0] = axis.x;
	copy_push_constant.sort_direction[1] = axis.y;
	copy_push_constant.sort_direction[2] = axis.z;

	copy_push_constant.align_up[0] = in_up_axis.x;
	copy_push_constant.align_up[1] = in_up_axis.y;
	copy_push_constant.align_up[2] = in_up_axis.z;

	copy_push_constant.align_mode = particles->transform_align;
	copy_push_constant.align_src = particles->transform_align_src;
	copy_push_constant.align_axis = uint32_t(particles->transform_align_axis);
	copy_push_constant.pad2 = uint32_t(0);

	if (do_sort) {
		RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();

		RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, particles_shader.copy_pipelines[particles->userdata_count][ParticlesShader::COPY_MODE_FILL_SORT_BUFFER].get_rid());
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, particles->particles_copy_uniform_set, 0);
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, particles->particles_sort_uniform_set, 1);
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, particles->trail_bind_pose_uniform_set, 2);
		RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &copy_push_constant, sizeof(ParticlesShader::CopyPushConstant));

		RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, particles->amount, 1, 1);

		RenderingDevice::get_singleton()->compute_list_end();
		sort_effects->sort_buffer(particles->particles_sort_uniform_set, particles->amount);
	}

	if (particles->trails_enabled && particles->trail_bind_poses.size() > 1) {
		copy_push_constant.total_particles *= particles->trail_bind_poses.size();
	}

	RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
	uint32_t copy_mode = do_sort ? ParticlesShader::COPY_MODE_FILL_INSTANCES_WITH_SORT_BUFFER : ParticlesShader::COPY_MODE_FILL_INSTANCES;
	copy_push_constant.copy_mode_2d = particles->mode == RenderingSystemEnums::PARTICLES_MODE_2D ? 1 : 0;
	RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, particles_shader.copy_pipelines[particles->userdata_count][copy_mode].get_rid());
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, particles->particles_copy_uniform_set, 0);
	if (do_sort) {
		RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, particles->particles_sort_uniform_set, 1);
	}
	RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, particles->trail_bind_pose_uniform_set, 2);

	RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &copy_push_constant, sizeof(ParticlesShader::CopyPushConstant));

	RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, copy_push_constant.total_particles, 1, 1);

	RenderingDevice::get_singleton()->compute_list_end();
}

void ParticlesStorage::_particles_update_buffers(Particles *particles) {
	uint32_t userdata_count = 0;

	if (particles->process_material.is_valid()) {
		ParticleProcessMaterialData *material_data = static_cast<ParticleProcessMaterialData *>(MaterialStorage::get_singleton()->material_get_data(particles->process_material, MaterialStorage::SHADER_TYPE_PARTICLES));
		if (material_data && material_data->shader_data->version.is_valid() && material_data->shader_data->valid) {
			userdata_count = material_data->shader_data->userdata_count;
		}
	}

	bool uses_motion_vectors = RSG::viewport->get_num_viewports_with_motion_vectors() > 0 || (RendererCompositorStorage::get_singleton()->get_num_compositor_effects_with_motion_vectors() > 0);
	bool index_draw_order = particles->draw_order == RenderingSystemEnums::ParticlesDrawOrder::PARTICLES_DRAW_ORDER_INDEX;
	bool enable_motion_vectors = uses_motion_vectors && index_draw_order && !particles->instance_motion_vectors_enabled;
	bool only_instances_changed = false;

	if (userdata_count != particles->userdata_count) {
		// Mismatch userdata, re-create all buffers. Emitted particles that are still queued survive.
		_particles_free_render_data(particles);
	} else if (enable_motion_vectors) {
		// Only motion vectors are required, release the transforms buffer and uniform set.
		if (particles->particle_instance_buffer.is_valid()) {
			RenderingDevice::get_singleton()->free_rid(particles->particle_instance_buffer);
			particles->particle_instance_buffer = RID();
		}

		particles->particles_transforms_buffer_uniform_set = RID();
		only_instances_changed = true;
	} else if (!particles->particle_buffer.is_null()) {
		// No operation is required because a buffer already exists, return early.
		return;
	}

	if (particles->amount > 0) {
		int total_amount = particles->amount;
		if (particles->trails_enabled && particles->trail_bind_poses.size() > 1) {
			total_amount *= particles->trail_bind_poses.size();
		}

		uint32_t xform_size = particles->mode == RenderingSystemEnums::PARTICLES_MODE_2D ? 2 : 3;
		if (particles->particle_buffer.is_null()) {
			particles->particle_buffer = RenderingDevice::get_singleton()->storage_buffer_create((sizeof(ParticleData) + userdata_count * sizeof(float) * 4) * total_amount);
			particles->userdata_count = userdata_count;
			particles->restart_request = true;
		}

		PackedByteArray data;
		uint32_t particle_instance_buffer_size = total_amount * (xform_size + 1 + 1) * sizeof(float) * 4;
		if (uses_motion_vectors) {
			particle_instance_buffer_size *= 2;
			particles->instance_motion_vectors_enabled = true;
		}

		data.resize_initialized(particle_instance_buffer_size);

		particles->particle_instance_buffer = RenderingDevice::get_singleton()->storage_buffer_create(particle_instance_buffer_size, data);

		{
			Vector<RenderingDevice::Uniform> uniforms;

			{
				RenderingDevice::Uniform u;
				u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
				u.binding = 1;
				u.append_id(particles->particle_buffer);
				uniforms.push_back(u);
			}
			{
				RenderingDevice::Uniform u;
				u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
				u.binding = 2;
				u.append_id(particles->particle_instance_buffer);
				uniforms.push_back(u);
			}

			particles->particles_copy_uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, particles_shader.copy_shader.version_get_shader(particles_shader.copy_shader_version, 0), 0);
		}

		particles->instance_motion_vectors_current_offset = 0;
		particles->instance_motion_vectors_previous_offset = 0;
		particles->instance_motion_vectors_last_change = -1;

		if (only_instances_changed) {
			// Notify the renderer the instances uniform must be retrieved again, as it's the only element that has been changed because motion vectors were enabled.
			particles->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_PARTICLES_INSTANCES);
		}
	}
}
void ParticlesStorage::update_particles() {
	if (!particle_update_list.first()) {
		return;
	}

	RENDER_TIMESTAMP("Update GPUParticles");
	uint32_t frame = RSG::rasterizer->get_frame_number();
	bool uses_motion_vectors = RSG::viewport->get_num_viewports_with_motion_vectors() > 0 || (RendererCompositorStorage::get_singleton()->get_num_compositor_effects_with_motion_vectors() > 0);
	while (particle_update_list.first()) {
		//use transform feedback to process particles

		Particles *particles = particle_update_list.first()->self();

		particles->update_list.remove_from_list();
		particles->dirty = false;

		_particles_update_buffers(particles);

		if (particles->restart_request) {
			particles->prev_ticks = 0;
			particles->phase = 0;
			particles->prev_phase = 0;
			particles->clear = true;
			particles->restart_request = false;
			particles->frame_remainder = 0.0;
		}

		if (particles->inactive && !particles->emitting) {
			//go next
			continue;
		}
		if (particles->emitting) {
			if (particles->inactive) {
				//restart system from scratch
				particles->prev_ticks = 0;
				particles->phase = 0;
				particles->prev_phase = 0;
				particles->clear = true;
			}
			particles->inactive = false;
			particles->inactive_time = 0;
		} else {
			particles->inactive_time += particles->speed_scale * RendererCompositorRD::get_singleton()->get_frame_delta_time();
			if (particles->inactive_time > particles->lifetime * 1.2) {
				particles->inactive = true;
				continue;
			}
		}

		// TODO: Should use display refresh rate for all this.
		float screen_hz = 60;

		int fixed_fps = 0;
		if (particles->fixed_fps > 0) {
			fixed_fps = particles->fixed_fps;
		} else if (particles->trails_enabled && particles->trail_bind_poses.size() > 1) {
			fixed_fps = screen_hz;
		}
		{
			//update trails
			int history_size = 1;
			int trail_steps = 1;
			if (particles->trails_enabled && particles->trail_bind_poses.size() > 1) {
				history_size = MAX(1, int(particles->trail_lifetime * fixed_fps));
				trail_steps = particles->trail_bind_poses.size();
			}

			if (uint32_t(history_size) != particles->frame_history.size()) {
				particles->frame_history.resize(history_size);
				memset(particles->frame_history.ptr(), 0, sizeof(ParticlesFrameParams) * history_size);
				// Set the frame number so that we are able to distinguish an uninitialized
				// frame from the true frame number zero. See issue #88712 for details.
				for (int i = 0; i < history_size; i++) {
					particles->frame_history[i].frame = UINT32_MAX;
				}
			}

			if (uint32_t(trail_steps) != particles->trail_params.size() || particles->frame_params_buffer.is_null()) {
				particles->trail_params.resize(trail_steps);
				if (particles->frame_params_buffer.is_valid()) {
					RenderingDevice::get_singleton()->free_rid(particles->frame_params_buffer);
				}
				particles->frame_params_buffer = RenderingDevice::get_singleton()->storage_buffer_create(sizeof(ParticlesFrameParams) * trail_steps);
			}

			if (particles->trail_bind_poses.size() > 1 && particles->trail_bind_pose_buffer.is_null()) {
				particles->trail_bind_pose_buffer = RenderingDevice::get_singleton()->storage_buffer_create(sizeof(float) * 16 * particles->trail_bind_poses.size());
				particles->trail_bind_poses_dirty = true;
			}

			if (particles->trail_bind_pose_uniform_set.is_null()) {
				Vector<RenderingDevice::Uniform> uniforms;
				{
					RenderingDevice::Uniform u;
					u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
					u.binding = 0;
					if (particles->trail_bind_pose_buffer.is_valid()) {
						u.append_id(particles->trail_bind_pose_buffer);
					} else {
						_particles_ensure_unused_trail_buffer(particles);
						u.append_id(particles->unused_trail_storage_buffer);
					}
					uniforms.push_back(u);
				}

				particles->trail_bind_pose_uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, particles_shader.copy_shader.version_get_shader(particles_shader.copy_shader_version, 0), 2);
			}

			if (particles->trail_bind_pose_buffer.is_valid() && particles->trail_bind_poses_dirty) {
				if (particles_shader.pose_update_buffer.size() < uint32_t(particles->trail_bind_poses.size()) * 16) {
					particles_shader.pose_update_buffer.resize(particles->trail_bind_poses.size() * 16);
				}

				for (int i = 0; i < particles->trail_bind_poses.size(); i++) {
					RendererRD::MaterialStorage::store_transform(particles->trail_bind_poses[i], &particles_shader.pose_update_buffer[i * 16]);
				}

				RenderingDevice::get_singleton()->buffer_update(particles->trail_bind_pose_buffer, 0, particles->trail_bind_poses.size() * 16 * sizeof(float), particles_shader.pose_update_buffer.ptr());
			}
		}

		float todo = particles->clear ? particles->pre_process_time : 0;
		todo = todo > particles->request_process_time ? todo : particles->request_process_time;
		todo = todo > particles->request_process_time_residual ? todo : particles->request_process_time_residual;

		if (todo > 0.0) {
			real_t frame_time;
			if (fixed_fps > 0) {
				frame_time = 1.0 / fixed_fps;
			} else {
				frame_time = 1.0 / 30.0;
			}

			float tmp_scale = particles->speed_scale;
			// We need this otherwise the speed scale of the particle system influences the TODO.
			particles->speed_scale = 1.0;
			if (particles->clear) {
				todo = particles->pre_process_time;
				while (todo > 0.0) {
					_particles_process(particles, frame_time > todo ? todo : frame_time);
					todo -= frame_time;
				}
			}
			if (particles->request_process_time > 0.0) {
				todo = particles->request_process_time;
				while (todo > 0.0) {
					_particles_process(particles, frame_time > todo ? todo : frame_time);
					todo -= frame_time;
				}
			}
			if (particles->request_process_time_residual > 0.0) {
				particles->emitting = false;
				todo = particles->request_process_time_residual;
				while (todo > 0.0) {
					_particles_process(particles, frame_time > todo ? todo : frame_time);
					todo -= frame_time;
				}
			}
			particles->speed_scale = tmp_scale;
		}

		particles->request_process_time = 0.0;
		particles->request_process_time_residual = 0.0;

		float time_scale = MAX(particles->speed_scale, 0.0);
		if (fixed_fps > 0) {
			float frame_time = 1.0 / fixed_fps;
			float delta = (float)RendererCompositorRD::get_singleton()->get_frame_delta_time();
			if (delta > 0.1) { //avoid recursive stalls if fps goes below 10
				delta = 0.1;
			} else if (delta < 0.0) {
				delta = 0.0;
			}
			todo = particles->frame_remainder + delta * time_scale;

			while (todo >= frame_time || particles->clear) {
				_particles_process(particles, frame_time);
				todo -= frame_time;
			}

			particles->frame_remainder = todo;
		} else {
			_particles_process(particles, RendererCompositorRD::get_singleton()->get_frame_delta_time() * time_scale);
		}
		// Ensure that memory is initialized (the code above should ensure that _particles_process is always called at least once upon clearing).
		ASSERT_IN_DEV_BUILD(!particles->clear);

		int total_amount = particles->amount;
		if (particles->trails_enabled && particles->trail_bind_poses.size() > 1) {
			total_amount *= particles->trail_bind_poses.size();
		}

		// Swap offsets for motion vectors. Motion vectors can only be used when the draw order keeps the indices consistent across frames.
		bool index_draw_order = particles->draw_order == RenderingSystemEnums::ParticlesDrawOrder::PARTICLES_DRAW_ORDER_INDEX;
		particles->instance_motion_vectors_previous_offset = particles->instance_motion_vectors_current_offset;
		if (uses_motion_vectors && index_draw_order && particles->instance_motion_vectors_enabled && (frame - particles->instance_motion_vectors_last_change) == 1) {
			particles->instance_motion_vectors_current_offset = total_amount - particles->instance_motion_vectors_current_offset;
		}

		particles->instance_motion_vectors_last_change = frame;

		// Copy particles to instance buffer.
		if (particles->draw_order != RenderingSystemEnums::PARTICLES_DRAW_ORDER_VIEW_DEPTH && particles->transform_align != RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_Z_BILLBOARD && particles->transform_align != RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_Z_BILLBOARD_Y_TO_VELOCITY && particles->transform_align != RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_LOCAL_BILLBOARD) {
			//does not need view dependent operation, do copy here
			ParticlesShader::CopyPushConstant copy_push_constant;

			// Affect 2D only.
			if (particles->use_local_coords) {
				// In local mode, particle positions are calculated locally (relative to the node position)
				// and they're also drawn locally.
				// It works as expected, so we just pass an identity transform.
				//RendererRD::MaterialStorage::store_transform(Transform3D(), copy_push_constant.inv_emission_transform);
				copy_push_constant.inv_emission_transform[0] = 1.0;
				copy_push_constant.inv_emission_transform[1] = 0.0;
				copy_push_constant.inv_emission_transform[2] = 0.0;
				copy_push_constant.inv_emission_transform[3] = 0.0;
				copy_push_constant.inv_emission_transform[4] = 1.0;
				copy_push_constant.inv_emission_transform[5] = 0.0;
				copy_push_constant.inv_emission_transform[6] = 0.0;
				copy_push_constant.inv_emission_transform[7] = 0.0;
				copy_push_constant.inv_emission_transform[8] = 1.0;
				copy_push_constant.inv_emission_transform[9] = 0.0;
				copy_push_constant.inv_emission_transform[10] = 0.0;
				copy_push_constant.inv_emission_transform[11] = 0.0;
			} else {
				// In global mode, particle positions are calculated globally (relative to the canvas origin)
				// but they're drawn locally.
				// So, we need to pass the inverse of the emission transform to bring the
				// particles to local coordinates before drawing.
				Transform3D inv = emission_inverse(particles->emission_transform);
				copy_push_constant.inv_emission_transform[0] = inv.basis.rows[0][0];
				copy_push_constant.inv_emission_transform[1] = inv.basis.rows[1][0];
				copy_push_constant.inv_emission_transform[2] = inv.basis.rows[2][0];
				copy_push_constant.inv_emission_transform[3] = inv.basis.rows[0][1];
				copy_push_constant.inv_emission_transform[4] = inv.basis.rows[1][1];
				copy_push_constant.inv_emission_transform[5] = inv.basis.rows[2][1];
				copy_push_constant.inv_emission_transform[6] = inv.basis.rows[0][2];
				copy_push_constant.inv_emission_transform[7] = inv.basis.rows[1][2];
				copy_push_constant.inv_emission_transform[8] = inv.basis.rows[2][2];
				copy_push_constant.inv_emission_transform[9] = inv.origin.x;
				copy_push_constant.inv_emission_transform[10] = inv.origin.y;
				copy_push_constant.inv_emission_transform[11] = inv.origin.z;
			}

			copy_push_constant.total_particles = total_amount;
			copy_push_constant.frame_remainder = particles->interpolate ? particles->frame_remainder : 0.0;
			copy_push_constant.align_mode = particles->transform_align;
			copy_push_constant.align_up[0] = 0;
			copy_push_constant.align_up[1] = 0;
			copy_push_constant.align_up[2] = 0;
			copy_push_constant.align_src = particles->transform_align_src;
			copy_push_constant.align_axis = uint32_t(particles->transform_align_axis);

			if (particles->trails_enabled && particles->trail_bind_poses.size() > 1) {
				copy_push_constant.trail_size = particles->trail_bind_poses.size();
				copy_push_constant.trail_total = particles->frame_history.size();
				copy_push_constant.frame_delta = 1.0 / fixed_fps;
			} else {
				copy_push_constant.trail_size = 1;
				copy_push_constant.trail_total = 1;
				copy_push_constant.frame_delta = 0.0;
			}

			copy_push_constant.order_by_lifetime = (particles->draw_order == RenderingSystemEnums::PARTICLES_DRAW_ORDER_LIFETIME || particles->draw_order == RenderingSystemEnums::PARTICLES_DRAW_ORDER_REVERSE_LIFETIME);
			copy_push_constant.lifetime_split = (MIN(int(particles->amount * particles->phase), particles->amount - 1) + 1) % particles->amount;
			copy_push_constant.lifetime_reverse = particles->draw_order == RenderingSystemEnums::PARTICLES_DRAW_ORDER_REVERSE_LIFETIME;
			copy_push_constant.motion_vectors_current_offset = particles->instance_motion_vectors_current_offset;

			RenderingDevice::ComputeListID compute_list = RenderingDevice::get_singleton()->compute_list_begin();
			copy_push_constant.copy_mode_2d = particles->mode == RenderingSystemEnums::PARTICLES_MODE_2D ? 1 : 0;
			RenderingDevice::get_singleton()->compute_list_bind_compute_pipeline(compute_list, particles_shader.copy_pipelines[particles->userdata_count][ParticlesShader::COPY_MODE_FILL_INSTANCES].get_rid());
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, particles->particles_copy_uniform_set, 0);
			RenderingDevice::get_singleton()->compute_list_bind_uniform_set(compute_list, particles->trail_bind_pose_uniform_set, 2);
			RenderingDevice::get_singleton()->compute_list_set_push_constant(compute_list, &copy_push_constant, sizeof(ParticlesShader::CopyPushConstant));

			RenderingDevice::get_singleton()->compute_list_dispatch_threads(compute_list, total_amount, 1, 1);

			RenderingDevice::get_singleton()->compute_list_end();
		}

		particles->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
	}
}

Dependency *ParticlesStorage::particles_get_dependency(RID in_particles) const {
	Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_VALUE_IF_NULL(particles, nullptr);

	return &particles->dependency;
}

bool ParticlesStorage::particles_is_inactive(RID in_particles) const {
	const Particles *particles = particles_owner.get_or_null(in_particles);
	RETURN_VALUE_IF_NULL(particles, false);
	return !particles->emitting && particles->inactive;
}

/* Particles SHADER */

void ParticlesStorage::ParticlesShaderData::set_code(const String &in_code_arg) {
	ParticlesStorage *particles_storage = ParticlesStorage::get_singleton();
	//compile

	code = in_code_arg;
	valid = false;
	ubo_size = 0;
	uniforms.clear();
	uses_collision = false;

	if (code.is_empty()) {
		return; //just invalid, but no error
	}

	ShaderCompiler::GeneratedCode gen_code;
	ShaderCompiler::IdentifierActions actions;
	actions.entry_point_stages["start"] = ShaderCompiler::STAGE_COMPUTE;
	actions.entry_point_stages["process"] = ShaderCompiler::STAGE_COMPUTE;

	/*
	uses_time = false;

	actions.render_mode_flags["use_half_res_pass"] = &uses_half_res;
	actions.render_mode_flags["use_quarter_res_pass"] = &uses_quarter_res;

	actions.usage_flag_pointers["TIME"] = &uses_time;
*/

	actions.usage_flag_pointers["COLLIDED"] = &uses_collision;

	userdata_count = 0;
	for (uint32_t i = 0; i < ParticlesShader::MAX_USERDATAS; i++) {
		userdatas_used[i] = false;
		actions.usage_flag_pointers["USERDATA" + itos(i + 1)] = &userdatas_used[i];
	}

	actions.uniforms = &uniforms;

	Error err = particles_storage->particles_shader.compiler.compile(RenderingSystemEnums::SHADER_PARTICLES, code, &actions, path, gen_code);
	RETURN_IF_MSG(err != OK, "Shader compilation failed.");

	if (version.is_null()) {
		version = particles_storage->particles_shader.shader.version_create();
	} else {
		pipeline.free();
	}

	for (uint32_t i = 0; i < ParticlesShader::MAX_USERDATAS; i++) {
		if (userdatas_used[i]) {
			userdata_count++;
		}
	}

	particles_storage->particles_shader.shader.version_set_compute_code(version, gen_code.code, gen_code.uniforms, gen_code.stage_globals[ShaderCompiler::STAGE_COMPUTE], gen_code.defines);
	RETURN_IF(!particles_storage->particles_shader.shader.version_is_valid(version));

	ubo_size = gen_code.uniform_total_size;
	ubo_offsets = gen_code.uniform_offsets;
	texture_uniforms = gen_code.texture_uniforms;

	//update pipelines

	pipeline.create_compute_pipeline(particles_storage->particles_shader.shader.version_get_shader(version, 0));

	valid = true;
}

bool ParticlesStorage::ParticlesShaderData::is_animated() const {
	return false;
}

bool ParticlesStorage::ParticlesShaderData::casts_shadows() const {
	return false;
}

RenderingSystemTypes::ShaderNativeSourceCode ParticlesStorage::ParticlesShaderData::get_native_source_code() const {
	return ParticlesStorage::get_singleton()->particles_shader.shader.version_get_native_source_code(version);
}

Pair<ShaderRD *, RID> ParticlesStorage::ParticlesShaderData::get_native_shader_and_version() const {
	return { &ParticlesStorage::get_singleton()->particles_shader.shader, version };
}

ParticlesStorage::ParticlesShaderData::~ParticlesShaderData() {
	pipeline.free();

	if (version.is_valid()) {
		ParticlesStorage::get_singleton()->particles_shader.shader.version_free(version);
	}
}

MaterialStorage::ShaderData *ParticlesStorage::_create_particles_shader_func() {
	ParticlesShaderData *shader_data = heap_new(ParticlesShaderData);
	return shader_data;
}

bool ParticlesStorage::ParticleProcessMaterialData::update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty) {
	return update_parameters_uniform_set(in_parameters, in_uniform_dirty, in_textures_dirty, shader_data->uniforms, shader_data->ubo_offsets.ptr(), shader_data->texture_uniforms, shader_data->default_texture_params, shader_data->ubo_size, uniform_set, ParticlesStorage::get_singleton()->particles_shader.shader.version_get_shader(shader_data->version, 0), 3, true, false);
}

ParticlesStorage::ParticleProcessMaterialData::~ParticleProcessMaterialData() {
	free_parameters_uniform_set(uniform_set);
}

MaterialStorage::MaterialData *ParticlesStorage::_create_particles_material_func(ParticlesShaderData *in_shader) {
	ParticleProcessMaterialData *material_data = heap_new(ParticleProcessMaterialData);
	material_data->shader_data = in_shader;
	//update will happen later anyway so do nothing.
	return material_data;
}
////////

/* PARTICLES COLLISION API */

RID ParticlesStorage::particles_collision_allocate() {
	return particles_collision_owner.allocate_rid();
}
void ParticlesStorage::particles_collision_initialize(RID in_rid) {
	particles_collision_owner.initialize_rid(in_rid, ParticlesCollision());
}

void ParticlesStorage::particles_collision_free(RID in_rid) {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_rid);

	if (particles_collision->heightfield_texture.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(particles_collision->heightfield_texture);
	}
	particles_collision->dependency.deleted_notify(in_rid);
	particles_collision_owner.free(in_rid);
}

RID ParticlesStorage::particles_collision_get_heightfield_framebuffer(RID in_particles_collision) const {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_VALUE_IF_NULL(particles_collision, RID());
	RETURN_VALUE_IF(particles_collision->type != RenderingSystemEnums::PARTICLES_COLLISION_TYPE_HEIGHTFIELD_COLLIDE, RID());

	if (particles_collision->heightfield_texture == RID()) {
		//create
		const int resolutions[RenderingSystemEnums::PARTICLES_COLLISION_HEIGHTFIELD_RESOLUTION_MAX] = { 256, 512, 1024, 2048, 4096, 8192 };
		Size2i size;
		if (particles_collision->extents.x > particles_collision->extents.z) {
			size.x = resolutions[particles_collision->heightfield_resolution];
			size.y = int32_t(particles_collision->extents.z / particles_collision->extents.x * size.x);
		} else {
			size.y = resolutions[particles_collision->heightfield_resolution];
			size.x = int32_t(particles_collision->extents.x / particles_collision->extents.z * size.y);
		}

		RenderingDevice::TextureFormat tf;
		tf.format = RenderingDevice::DATA_FORMAT_D32_SFLOAT;
		tf.width = size.x;
		tf.height = size.y;
		tf.texture_type = RenderingDevice::TEXTURE_TYPE_2D;
		tf.usage_bits = RenderingDevice::TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice::TEXTURE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;

		particles_collision->heightfield_texture = RenderingDevice::get_singleton()->texture_create(tf, RenderingDevice::TextureView());

		Vector<RID> fb_tex;
		fb_tex.push_back(particles_collision->heightfield_texture);
		particles_collision->heightfield_fb = RenderingDevice::get_singleton()->framebuffer_create(fb_tex);
		particles_collision->heightfield_fb_size = size;
	}

	return particles_collision->heightfield_fb;
}

void ParticlesStorage::particles_collision_set_collision_type(RID in_particles_collision, RenderingSystemEnums::ParticlesCollisionType in_type_arg) {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_IF_NULL(particles_collision);

	if (in_type_arg == particles_collision->type) {
		return;
	}

	if (particles_collision->heightfield_texture.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(particles_collision->heightfield_texture);
		particles_collision->heightfield_texture = RID();
	}
	particles_collision->type = in_type_arg;
	particles_collision->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
}

void ParticlesStorage::particles_collision_set_cull_mask(RID in_particles_collision, uint32_t in_cull_mask) {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_IF_NULL(particles_collision);
	particles_collision->cull_mask = in_cull_mask;
	particles_collision->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_CULL_MASK);
}

uint32_t ParticlesStorage::particles_collision_get_cull_mask(RID in_particles_collision) const {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_VALUE_IF_NULL(particles_collision, 0);
	return particles_collision->cull_mask;
}

uint32_t ParticlesStorage::particles_collision_get_height_field_mask(RID in_particles_collision) const {
	const ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_VALUE_IF_NULL(particles_collision, false);
	return particles_collision->heightfield_mask;
}

void ParticlesStorage::particles_collision_set_height_field_mask(RID in_particles_collision, uint32_t in_heightfield_mask) {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_IF_NULL(particles_collision);
	particles_collision->heightfield_mask = in_heightfield_mask;
}

void ParticlesStorage::particles_collision_set_sphere_radius(RID in_particles_collision, real_t in_radius) {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_IF_NULL(particles_collision);

	particles_collision->radius = in_radius;
	particles_collision->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
}

void ParticlesStorage::particles_collision_set_box_extents(RID in_particles_collision, const Vector3 &in_extents) {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_IF_NULL(particles_collision);

	particles_collision->extents = in_extents;
	particles_collision->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
}

void ParticlesStorage::particles_collision_set_attractor_strength(RID in_particles_collision, real_t in_strength) {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_IF_NULL(particles_collision);

	particles_collision->attractor_strength = in_strength;
}

void ParticlesStorage::particles_collision_set_attractor_directionality(RID in_particles_collision, real_t in_directionality) {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_IF_NULL(particles_collision);

	particles_collision->attractor_directionality = in_directionality;
}

void ParticlesStorage::particles_collision_set_attractor_attenuation(RID in_particles_collision, real_t in_curve) {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_IF_NULL(particles_collision);

	particles_collision->attractor_attenuation = in_curve;
}

void ParticlesStorage::particles_collision_set_field_texture(RID in_particles_collision, RID in_texture) {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_IF_NULL(particles_collision);

	particles_collision->field_texture = in_texture;
}

void ParticlesStorage::particles_collision_height_field_update(RID in_particles_collision) {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_IF_NULL(particles_collision);
	particles_collision->dependency.changed_notify(Dependency::DEPENDENCY_CHANGED_AABB);
}

void ParticlesStorage::particles_collision_set_height_field_resolution(RID in_particles_collision, RenderingSystemEnums::ParticlesCollisionHeightfieldResolution in_resolution) {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_IF_NULL(particles_collision);
	RETURN_IF_BAD_INDEX(in_resolution, RenderingSystemEnums::PARTICLES_COLLISION_HEIGHTFIELD_RESOLUTION_MAX);

	if (particles_collision->heightfield_resolution == in_resolution) {
		return;
	}

	particles_collision->heightfield_resolution = in_resolution;

	if (particles_collision->heightfield_texture.is_valid()) {
		RenderingDevice::get_singleton()->free_rid(particles_collision->heightfield_texture);
		particles_collision->heightfield_texture = RID();
	}
}

AABB ParticlesStorage::particles_collision_get_aabb(RID in_particles_collision) const {
	ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_VALUE_IF_NULL(particles_collision, AABB());

	switch (particles_collision->type) {
		case RenderingSystemEnums::PARTICLES_COLLISION_TYPE_SPHERE_ATTRACT:
		case RenderingSystemEnums::PARTICLES_COLLISION_TYPE_SPHERE_COLLIDE: {
			AABB aabb;
			aabb.position = -Vector3(1, 1, 1) * particles_collision->radius;
			aabb.size = Vector3(2, 2, 2) * particles_collision->radius;
			return aabb;
		}
		default: {
			AABB aabb;
			aabb.position = -particles_collision->extents;
			aabb.size = particles_collision->extents * 2;
			return aabb;
		}
	}
}

Vector3 ParticlesStorage::particles_collision_get_extents(RID in_particles_collision) const {
	const ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_VALUE_IF_NULL(particles_collision, Vector3());
	return particles_collision->extents;
}

bool ParticlesStorage::particles_collision_is_heightfield(RID in_particles_collision) const {
	const ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_VALUE_IF_NULL(particles_collision, false);
	return particles_collision->type == RenderingSystemEnums::PARTICLES_COLLISION_TYPE_HEIGHTFIELD_COLLIDE;
}

Dependency *ParticlesStorage::particles_collision_get_dependency(RID in_particles_collision) const {
	ParticlesCollision *pc = particles_collision_owner.get_or_null(in_particles_collision);
	RETURN_VALUE_IF_NULL(pc, nullptr);

	return &pc->dependency;
}

/* Particles collision instance */

RID ParticlesStorage::particles_collision_instance_create(RID in_collision) {
	ParticlesCollisionInstance pci;
	pci.collision = in_collision;
	return particles_collision_instance_owner.make_rid(pci);
}

void ParticlesStorage::particles_collision_instance_free(RID in_rid) {
	particles_collision_instance_owner.free(in_rid);
}

void ParticlesStorage::particles_collision_instance_set_transform(RID in_collision_instance, const Transform3D &in_transform) {
	ParticlesCollisionInstance *pci = particles_collision_instance_owner.get_or_null(in_collision_instance);
	RETURN_IF_NULL(pci);
	pci->transform = in_transform;
}

void ParticlesStorage::particles_collision_instance_set_active(RID in_collision_instance, bool in_active) {
	ParticlesCollisionInstance *pci = particles_collision_instance_owner.get_or_null(in_collision_instance);
	RETURN_IF_NULL(pci);
	pci->active = in_active;
}
