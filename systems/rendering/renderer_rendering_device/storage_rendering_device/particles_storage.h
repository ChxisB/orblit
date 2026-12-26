/**************************************************************************/
/*  particles_storage.h                                                   */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/rid_owner.h"
#include "core/containers/self_list.h"
#include "systems/rendering/renderer_rendering_device/pipeline_deferred_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/shaders/particles.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/particles_copy.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/material_storage.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/mesh_storage.h"
#include "systems/rendering/rendering_system_types.h"
#include "systems/rendering/shader_compiler.h"
#include "systems/rendering/storage/particles_storage.h"
#include "systems/rendering/storage/utilities.h"

namespace RendererRD {

class SortEffects;

class ParticlesStorage : public RendererParticlesStorage {
private:
	static ParticlesStorage *singleton;

	/* EFFECTS */
	SortEffects *sort_effects = nullptr;

	/* PARTICLES */

	enum {
		BASE_UNIFORM_SET,
		MATERIAL_UNIFORM_SET,
		COLLISION_TEXTURTES_UNIFORM_SET,
	};

	const int SAMPLERS_BINDING_FIRST_INDEX = 3;

	struct ParticleData {
		float xform[16];
		float velocity[3];
		uint32_t active;
		float color[4];
		float custom[4];
	};

	struct ParticlesFrameParams {
		enum {
			MAX_ATTRACTORS = 32,
			MAX_COLLIDERS = 32,
			MAX_3D_TEXTURES = 7
		};

		enum AttractorType {
			ATTRACTOR_TYPE_SPHERE,
			ATTRACTOR_TYPE_BOX,
			ATTRACTOR_TYPE_VECTOR_FIELD,
		};

		struct Attractor {
			float transform[16];
			float extents[3]; //exents or radius
			uint32_t type;

			uint32_t texture_index; //texture index for vector field
			float strength;
			float attenuation;
			float directionality;
		};

		enum CollisionType {
			COLLISION_TYPE_SPHERE,
			COLLISION_TYPE_BOX,
			COLLISION_TYPE_SDF,
			COLLISION_TYPE_HEIGHT_FIELD,
			COLLISION_TYPE_2D_SDF,

		};

		struct Collider {
			float transform[16];
			float extents[3]; //exents or radius
			uint32_t type;

			uint32_t texture_index; //texture index for vector field
			float scale;
			uint32_t pad[2];
		};

		uint32_t emitting;
		float system_phase;
		float prev_system_phase;
		uint32_t cycle;

		float explosiveness;
		float randomness;
		float time;
		float delta;

		uint32_t frame;
		float amount_ratio;
		uint32_t pad1;
		uint32_t pad2;

		uint32_t random_seed;
		uint32_t attractor_count;
		uint32_t collider_count;
		float particle_size;

		float emission_transform[16];

		float emitter_velocity[3];
		float interp_to_end;

		Attractor attractors[MAX_ATTRACTORS];
		Collider colliders[MAX_COLLIDERS];
	};

	struct ParticleEmissionBuffer {
		struct Data {
			float xform[16];
			float velocity[3];
			uint32_t flags;
			float color[4];
			float custom[4];
		};

		int32_t particle_count;
		int32_t particle_max;
		uint32_t pad1;
		uint32_t pad2;
		Data data[1]; //its 2020 and empty arrays are still non standard in C++
	};

	struct Particles {
		RenderingSystemEnums::ParticlesMode mode = RenderingSystemEnums::PARTICLES_MODE_3D;
		bool inactive = true;
		double inactive_time = 0.0;
		bool emitting = false;
		bool one_shot = false;
		int amount = 0;
		double lifetime = 1.0;
		double pre_process_time = 0.0;
		real_t request_process_time = 0.0;
		real_t request_process_time_residual = 0.0;
		real_t explosiveness = 0.0;
		real_t randomness = 0.0;
		bool restart_request = false;
		AABB custom_aabb = AABB(Vector3(-4, -4, -4), Vector3(8, 8, 8));
		bool use_local_coords = false;
		bool has_collision_cache = false;

		bool has_sdf_collision = false;
		Transform2D sdf_collision_transform;
		Rect2 sdf_collision_to_screen;
		RID sdf_collision_texture;

		RID process_material;
		uint32_t frame_counter = 0;

		RenderingSystemEnums::ParticlesTransformAlign transform_align = RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_DISABLED;
		RenderingSystemEnums::ParticlesTransformAlignCustomSrc transform_align_src = RenderingSystemEnums::PARTICLES_ALIGN_CHANNEL_FILTER_X;
		RenderingSystemEnums::ParticlesTransformAlignAxis transform_align_axis = RenderingSystemEnums::ParticlesTransformAlignAxis::PARTICLES_ALIGN_AXIS_Y;

		RenderingSystemEnums::ParticlesDrawOrder draw_order = RenderingSystemEnums::PARTICLES_DRAW_ORDER_INDEX;

		Vector<RID> draw_passes;
		Vector<Transform3D> trail_bind_poses;
		bool trail_bind_poses_dirty = false;
		RID trail_bind_pose_buffer;
		RID trail_bind_pose_uniform_set;

		RID particle_buffer;
		RID particle_instance_buffer;
		RID frame_params_buffer;

		uint32_t userdata_count = 0;

		RID particles_material_uniform_set;
		RID particles_copy_uniform_set;
		RID particles_transforms_buffer_uniform_set;
		RID collision_textures_uniform_set;

		RID collision_3d_textures[ParticlesFrameParams::MAX_3D_TEXTURES];
		uint32_t collision_3d_textures_used = 0;
		RID collision_heightmap_texture;

		RID particles_sort_buffer;
		RID particles_sort_uniform_set;

		bool dirty = false;
		SelfList<Particles> update_list;

		RID sub_emitter;

		double phase = 0.0;
		double prev_phase = 0.0;
		uint64_t prev_ticks = 0;
		uint32_t random_seed = 0;

		uint32_t cycle_number = 0;

		double speed_scale = 1.0;

		int fixed_fps = 30;
		bool interpolate = true;
		bool fractional_delta = false;
		double frame_remainder = 0;
		real_t collision_base_size = 0.01;

		uint32_t instance_motion_vectors_current_offset = 0;
		uint32_t instance_motion_vectors_previous_offset = 0;
		uint64_t instance_motion_vectors_last_change = -1;
		bool instance_motion_vectors_enabled = false;

		bool clear = true;

		bool force_sub_emit = false;

		Transform3D emission_transform;
		Vector3 emitter_velocity;
		float interp_to_end = 0.0;
		float amount_ratio = 1.0;

		Vector<uint8_t> emission_buffer_data;

		ParticleEmissionBuffer *emission_buffer = nullptr;
		RID emission_storage_buffer;

		RID unused_emission_storage_buffer;
		RID unused_trail_storage_buffer;

		HashSet<RID> collisions;

		Dependency dependency;

		double trail_lifetime = 0.3;
		bool trails_enabled = false;
		LocalVector<ParticlesFrameParams> frame_history;
		LocalVector<ParticlesFrameParams> trail_params;

		Particles() :
				update_list(this) {
			random_seed = Math::rand();
		}
	};

	void _particles_process(Particles *in_particles, double in_delta_arg);
	void _particles_allocate_emission_buffer(Particles *particles);
	void _particles_ensure_unused_emission_buffer(Particles *particles);
	void _particles_ensure_unused_trail_buffer(Particles *particles);
	void _particles_free_data(Particles *particles);
	void _particles_free_render_data(Particles *particles);
	void _particles_free_emission_buffer(Particles *particles);
	void _particles_update_buffers(Particles *particles);

	struct ParticlesShader {
		struct PushConstant {
			float lifetime;
			uint32_t clear;
			uint32_t total_particles;
			uint32_t trail_size;

			uint32_t use_fractional_delta;
			uint32_t sub_emitter_mode;
			uint32_t can_emit;
			uint32_t trail_pass;
		};

		ParticlesShaderRD shader;
		ShaderCompiler compiler;

		RID default_shader;
		RID default_material;
		RID default_shader_rd;

		RID base_uniform_set;

		struct CopyPushConstant {
			float sort_direction[3];
			uint32_t total_particles;

			uint32_t trail_size;
			uint32_t trail_total;
			float frame_delta;
			float frame_remainder;

			float align_up[3];
			uint32_t align_mode;

			uint32_t lifetime_split;
			uint32_t lifetime_reverse;
			uint32_t motion_vectors_current_offset;
			struct {
				uint32_t order_by_lifetime : 1;
				uint32_t copy_mode_2d : 1;
			};

			float inv_emission_transform[12];

			uint32_t align_src;
			uint32_t align_axis;
			uint32_t pad1;
			uint32_t pad2;
		};

		enum {
			MAX_USERDATAS = 6
		};
		enum {
			COPY_MODE_FILL_INSTANCES,
			COPY_MODE_FILL_SORT_BUFFER,
			COPY_MODE_FILL_INSTANCES_WITH_SORT_BUFFER,
			COPY_MODE_MAX,
		};

		ParticlesCopyShaderRD copy_shader;
		RID copy_shader_version;
		PipelineDeferredRD copy_pipelines[MAX_USERDATAS + 1][COPY_MODE_MAX];

		LocalVector<float> pose_update_buffer;

	} particles_shader;

	SelfList<Particles>::List particle_update_list;

	mutable RID_Owner<Particles, true> particles_owner;

	/* Particle Shader */

	struct ParticlesShaderData : public MaterialStorage::ShaderData {
		bool valid = false;
		RID version;
		bool uses_collision = false;

		Vector<ShaderCompiler::GeneratedCode::Texture> texture_uniforms;

		Vector<uint32_t> ubo_offsets;
		uint32_t ubo_size = 0;

		String code;

		PipelineDeferredRD pipeline;

		bool uses_time = false;

		bool userdatas_used[ParticlesShader::MAX_USERDATAS] = {};
		uint32_t userdata_count = 0;

		virtual void set_code(const String &in_Code);
		virtual bool is_animated() const;
		virtual bool casts_shadows() const;
		virtual RenderingSystemTypes::ShaderNativeSourceCode get_native_source_code() const;
		virtual Pair<ShaderRD *, RID> get_native_shader_and_version() const;

		ParticlesShaderData() {}
		virtual ~ParticlesShaderData();
	};

	MaterialStorage::ShaderData *_create_particles_shader_func();
	static MaterialStorage::ShaderData *_create_particles_shader_funcs() {
		return ParticlesStorage::get_singleton()->_create_particles_shader_func();
	}

	struct ParticleProcessMaterialData : public MaterialStorage::MaterialData {
		ParticlesShaderData *shader_data = nullptr;
		RID uniform_set;

		virtual void set_render_priority(int in_priority) {}
		virtual void set_next_pass(RID in_pass) {}
		virtual bool update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty);
		virtual ~ParticleProcessMaterialData();
	};

	MaterialStorage::MaterialData *_create_particles_material_func(ParticlesShaderData *in_shader);
	static MaterialStorage::MaterialData *_create_particles_material_funcs(MaterialStorage::ShaderData *in_shader) {
		return ParticlesStorage::get_singleton()->_create_particles_material_func(static_cast<ParticlesShaderData *>(in_shader));
	}

	/* Particles Collision */

	struct ParticlesCollision {
		RenderingSystemEnums::ParticlesCollisionType type = RenderingSystemEnums::PARTICLES_COLLISION_TYPE_SPHERE_ATTRACT;
		uint32_t cull_mask = 0xFFFFFFFF;
		float radius = 1.0;
		Vector3 extents = Vector3(1, 1, 1);
		float attractor_strength = 1.0;
		float attractor_attenuation = 1.0;
		float attractor_directionality = 0.0;
		RID field_texture;
		RID heightfield_texture;
		RID heightfield_fb;
		Size2i heightfield_fb_size;
		uint32_t heightfield_mask = (1 << 20) - 1;

		RenderingSystemEnums::ParticlesCollisionHeightfieldResolution heightfield_resolution = RenderingSystemEnums::PARTICLES_COLLISION_HEIGHTFIELD_RESOLUTION_1024;

		Dependency dependency;
	};

	struct ParticlesCollisionInstance {
		RID collision;
		Transform3D transform;
		bool active = false;
	};

	mutable RID_Owner<ParticlesCollision, true> particles_collision_owner;

	mutable RID_Owner<ParticlesCollisionInstance> particles_collision_instance_owner;

public:
	static ParticlesStorage *get_singleton();

	ParticlesStorage();
	virtual ~ParticlesStorage();

	bool free(RID in_rid);

	/* PARTICLES */

	bool owns_particles(RID in_rid) { return particles_owner.owns(in_rid); }

	virtual RID particles_allocate() override;
	virtual void particles_initialize(RID in_rid) override;
	virtual void particles_free(RID in_rid) override;

	virtual void particles_set_mode(RID in_particles, RenderingSystemEnums::ParticlesMode in_mode) override;
	virtual void particles_set_emitting(RID in_particles, bool in_emitting) override;
	virtual void particles_set_amount(RID in_particles, int in_amount) override;
	virtual void particles_set_amount_ratio(RID in_particles, float in_amount_ratio) override;
	virtual void particles_set_lifetime(RID in_particles, double in_lifetime) override;
	virtual void particles_set_one_shot(RID in_particles, bool in_one_shot) override;
	virtual void particles_set_pre_process_time(RID in_particles, double in_time) override;
	virtual void particles_request_process_time(RID in_particles, real_t in_request_process_time, real_t in_request_process_time_residual) override;
	virtual void particles_set_explosiveness_ratio(RID in_particles, real_t in_ratio) override;
	virtual void particles_set_randomness_ratio(RID in_particles, real_t in_ratio) override;
	virtual void particles_set_custom_aabb(RID in_particles, const AABB &in_aabb_arg) override;
	virtual void particles_set_speed_scale(RID in_particles, double in_scale) override;
	virtual void particles_set_use_local_coordinates(RID in_particles, bool in_enable) override;
	virtual void particles_set_process_material(RID in_particles, RID in_material) override;
	virtual RID particles_get_process_material(RID in_particles) const override;

	virtual void particles_set_fixed_fps(RID in_particles, int in_fps) override;
	virtual void particles_set_interpolate(RID in_particles, bool in_enable) override;
	virtual void particles_set_fractional_delta(RID in_particles, bool in_enable) override;
	virtual void particles_set_collision_base_size(RID in_particles, real_t in_size_arg) override;

	virtual void particles_set_transform_align(RID in_particles, RenderingSystemEnums::ParticlesTransformAlign in_transform_align) override;
	virtual void particles_set_transform_align_channel_filter(RID in_particles, RenderingSystemEnums::ParticlesTransformAlignCustomSrc in_transform_align_channel_filter) override;
	virtual void particles_set_transform_align_axis(RID in_particles, RenderingSystemEnums::ParticlesTransformAlignAxis in_rotation_axis) override;

	virtual void particles_set_seed(RID in_particles, uint32_t in_seed) override;

	virtual void particles_set_trails(RID in_particles, bool in_enable, double in_length_arg) override;
	virtual void particles_set_trail_bind_poses(RID in_particles, const Vector<Transform3D> &in_bind_poses) override;

	virtual void particles_restart(RID in_particles) override;
	virtual void particles_emit(RID in_particles, const Transform3D &in_transform, const Vector3 &in_velocity, const Color &in_color, const Color &in_custom, uint32_t in_emit_flags) override;

	virtual void particles_set_subemitter(RID in_particles, RID in_subemitter_particles) override;

	virtual void particles_set_draw_order(RID in_particles, RenderingSystemEnums::ParticlesDrawOrder in_order_arg) override;

	virtual void particles_set_draw_passes(RID in_particles, int in_count) override;
	virtual void particles_set_draw_pass_mesh(RID in_particles, int in_pass, RID in_mesh) override;

	virtual void particles_request_process(RID in_particles) override;
	virtual AABB particles_get_current_aabb(RID in_particles) override;
	virtual AABB particles_get_aabb(RID in_particles) const override;

	virtual void particles_set_emission_transform(RID in_particles, const Transform3D &in_transform) override;
	virtual void particles_set_emitter_velocity(RID in_particles, const Vector3 &in_velocity) override;
	virtual void particles_set_interp_to_end(RID in_particles, float in_interp_to_end) override;

	virtual bool particles_get_emitting(RID in_particles) override;
	virtual int particles_get_draw_passes(RID in_particles) const override;
	virtual RID particles_get_draw_pass_mesh(RID in_particles, int in_pass) const override;

	virtual void particles_set_view_axis(RID in_particles, const Vector3 &in_axis, const Vector3 &in_up_axis) override;

	virtual bool particles_is_inactive(RID in_particles) const override;

	_FORCE_INLINE_ RenderingSystemEnums::ParticlesMode particles_get_mode(RID in_particles) {
		Particles *particles = particles_owner.get_or_null(in_particles);
		RETURN_VALUE_IF_NULL(particles, RenderingSystemEnums::PARTICLES_MODE_2D);
		return particles->mode;
	}

	_FORCE_INLINE_ uint32_t particles_get_frame_counter(RID in_particles) {
		Particles *particles = particles_owner.get_or_null(in_particles);
		RETURN_VALUE_IF_NULL(particles, false);
		return particles->frame_counter;
	}

	_FORCE_INLINE_ uint32_t particles_get_amount(RID in_particles, uint32_t &out_trail_divisor) {
		Particles *particles = particles_owner.get_or_null(in_particles);
		RETURN_VALUE_IF_NULL(particles, 0);

		if (particles->trails_enabled && particles->trail_bind_poses.size() > 1) {
			out_trail_divisor = particles->trail_bind_poses.size();
		} else {
			out_trail_divisor = 1;
		}

		return particles->amount * out_trail_divisor;
	}

	_FORCE_INLINE_ bool particles_has_collision(RID in_particles) {
		Particles *particles = particles_owner.get_or_null(in_particles);
		RETURN_VALUE_IF_NULL(particles, false);

		return particles->has_collision_cache;
	}

	_FORCE_INLINE_ uint32_t particles_is_using_local_coords(RID in_particles) {
		Particles *particles = particles_owner.get_or_null(in_particles);
		RETURN_VALUE_IF_NULL(particles, false);

		return particles->use_local_coords;
	}

	_FORCE_INLINE_ RID particles_get_instance_buffer_uniform_set(RID in_particles, RID in_shader, uint32_t in_set_arg) {
		Particles *particles = particles_owner.get_or_null(in_particles);
		RETURN_VALUE_IF_NULL(particles, RID());
		if (particles->particles_transforms_buffer_uniform_set.is_null() || !RenderingDevice::get_singleton()->uniform_set_is_valid(particles->particles_transforms_buffer_uniform_set)) {
			_particles_update_buffers(particles);
			Vector<RenderingDevice::Uniform> uniforms;

			{
				RenderingDevice::Uniform u;
				u.uniform_type = RenderingDevice::UNIFORM_TYPE_STORAGE_BUFFER;
				u.binding = 0;
				u.append_id(particles->particle_instance_buffer);
				uniforms.push_back(u);
				u.binding = 1;
				u.set_id(0, MeshStorage::get_singleton()->get_default_rd_storage_buffer());
				uniforms.push_back(u);
			}

			particles->particles_transforms_buffer_uniform_set = RenderingDevice::get_singleton()->uniform_set_create(uniforms, in_shader, in_set_arg);
		}

		return particles->particles_transforms_buffer_uniform_set;
	}

	void particles_get_instance_buffer_motion_vectors_offsets(RID in_particles, uint32_t &out_current_offset, uint32_t &out_prev_offset);

	virtual void particles_add_collision(RID in_particles, RID in_particles_collision_instance) override;
	virtual void particles_remove_collision(RID in_particles, RID in_particles_collision_instance) override;
	void particles_set_canvas_sdf_collision(RID in_particles, bool in_enable, const Transform2D &in_xform, const Rect2 &in_to_screen, RID in_texture);

	virtual void update_particles() override;

	void particles_update_dependency(RID in_particles, DependencyTracker *in_instance);
	Dependency *particles_get_dependency(RID in_particles) const;

	/* Particles Collision */

	bool owns_particles_collision(RID in_rid) { return particles_collision_owner.owns(in_rid); }

	virtual RID particles_collision_allocate() override;
	virtual void particles_collision_initialize(RID in_particles_collision) override;
	virtual void particles_collision_free(RID in_rid) override;

	virtual void particles_collision_set_collision_type(RID in_particles_collision, RenderingSystemEnums::ParticlesCollisionType in_type_arg) override;
	virtual void particles_collision_set_cull_mask(RID in_particles_collision, uint32_t in_cull_mask) override;
	virtual void particles_collision_set_sphere_radius(RID in_particles_collision, real_t in_radius) override; //for spheres
	virtual void particles_collision_set_box_extents(RID in_particles_collision, const Vector3 &in_extents) override; //for non-spheres
	virtual void particles_collision_set_attractor_strength(RID in_particles_collision, real_t in_strength) override;
	virtual void particles_collision_set_attractor_directionality(RID in_particles_collision, real_t in_directionality) override;
	virtual void particles_collision_set_attractor_attenuation(RID in_particles_collision, real_t in_curve) override;
	virtual void particles_collision_set_field_texture(RID in_particles_collision, RID in_texture) override; //for SDF and vector field, heightfield is dynamic
	virtual void particles_collision_height_field_update(RID in_particles_collision) override; //for SDF and vector field
	virtual void particles_collision_set_height_field_resolution(RID in_particles_collision, RenderingSystemEnums::ParticlesCollisionHeightfieldResolution in_resolution) override; //for SDF and vector field
	virtual AABB particles_collision_get_aabb(RID in_particles_collision) const override;
	Vector3 particles_collision_get_extents(RID in_particles_collision) const;
	virtual bool particles_collision_is_heightfield(RID in_particles_collision) const override;
	RID particles_collision_get_heightfield_framebuffer(RID in_particles_collision) const;
	virtual uint32_t particles_collision_get_height_field_mask(RID in_particles_collision) const override;
	virtual void particles_collision_set_height_field_mask(RID in_particles_collision, uint32_t in_heightfield_mask) override;
	virtual uint32_t particles_collision_get_cull_mask(RID in_particles_collision) const override;

	Dependency *particles_collision_get_dependency(RID in_particles) const;

	//used from 2D and 3D
	bool owns_particles_collision_instance(RID in_rid) { return particles_collision_instance_owner.owns(in_rid); }

	virtual RID particles_collision_instance_create(RID in_collision) override;
	virtual void particles_collision_instance_free(RID in_rid) override;
	virtual void particles_collision_instance_set_transform(RID in_collision_instance, const Transform3D &in_transform) override;
	virtual void particles_collision_instance_set_active(RID in_collision_instance, bool in_active) override;
};

} // namespace RendererRD
