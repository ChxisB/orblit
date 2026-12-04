/**************************************************************************/
/*  particles_storage.h                                                   */

#pragma once

#ifdef GLES3_ENABLED

#include "backends/opengl/shaders/particles_copy.glsl.gen.h"
#include "core/containers/rid_owner.h"
#include "core/containers/self_list.h"
#include "systems/rendering/storage/particles_storage.h"
#include "systems/rendering/storage/utilities.h"

#include <platform_gl.h>

namespace GLES3 {

enum ParticlesUniformLocation {
	PARTICLES_FRAME_UNIFORM_LOCATION,
	PARTICLES_MATERIAL_UNIFORM_LOCATION,
};

class ParticlesStorage : public RendererParticlesStorage {
private:
	static ParticlesStorage *singleton;

	/* PARTICLES */

	struct ParticleInstanceData3D {
		float xform[12];
		float color[2]; // Color and custom are packed together into one vec4;
		float custom[2];
	};

	struct ParticleInstanceData2D {
		float xform[8];
		float color[2]; // Color and custom are packed together into one vec4;
		float custom[2];
	};

	struct ParticlesViewSort {
		Vector3 z_dir;
		bool operator()(const ParticleInstanceData3D &in_a_arg, const ParticleInstanceData3D &in_b_arg) const {
			return z_dir.dot(Vector3(in_a_arg.xform[3], in_a_arg.xform[7], in_a_arg.xform[11])) < z_dir.dot(Vector3(in_b_arg.xform[3], in_b_arg.xform[7], in_b_arg.xform[11]));
		}
	};

	struct ParticlesFrameParams {
		enum {
			MAX_ATTRACTORS = 32,
			MAX_COLLIDERS = 32,
			MAX_3D_TEXTURES = 0 // GLES3 renderer doesn't support using 3D textures for flow field or collisions.
		};

		enum AttractorType {
			ATTRACTOR_TYPE_SPHERE,
			ATTRACTOR_TYPE_BOX,
			ATTRACTOR_TYPE_VECTOR_FIELD,
		};

		struct Attractor {
			float transform[16];
			float extents[4]; // Extents or radius. w-channel is padding.

			uint32_t type;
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
			float extents[4]; // Extents or radius. w-channel is padding.

			uint32_t type;
			float scale;
			float pad0;
			float pad1;
		};

		uint32_t emitting;
		uint32_t cycle;
		float system_phase;
		float prev_system_phase;

		float explosiveness;
		float randomness;
		float time;
		float delta;

		float particle_size;
		float amount_ratio;
		float pad1;
		float pad2;

		uint32_t random_seed;
		uint32_t attractor_count;
		uint32_t collider_count;
		uint32_t frame;

		float emission_transform[16];
		float emitter_velocity[3];
		float interp_to_end;

		Attractor attractors[MAX_ATTRACTORS];
		Collider colliders[MAX_COLLIDERS];
	};

	static_assert(sizeof(ParticlesFrameParams) % 16 == 0, "ParticlesFrameParams size must be a multiple of 16 bytes");
	static_assert(sizeof(ParticlesFrameParams) < 16384, "ParticlesFrameParams must be 16384 bytes or smaller");

	struct Particles {
		RenderingSystemEnums::ParticlesMode mode = RenderingSystemEnums::PARTICLES_MODE_3D;
		bool inactive = true;
		double inactive_time = 0.0;
		bool emitting = false;
		bool one_shot = false;
		float amount_ratio = 1.0;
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
		GLuint sdf_collision_texture = 0;

		RID process_material;
		uint32_t frame_counter = 0;

		RenderingSystemEnums::ParticlesTransformAlign transform_align = RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_DISABLED;
		RenderingSystemEnums::ParticlesTransformAlignAxis transform_align_axis = RenderingSystemEnums::PARTICLES_ALIGN_AXIS_Y;
		RenderingSystemEnums::ParticlesTransformAlignCustomSrc transform_align_channel_filter = RenderingSystemEnums::PARTICLES_ALIGN_CHANNEL_FILTER_X;
		RenderingSystemEnums::ParticlesDrawOrder draw_order = RenderingSystemEnums::PARTICLES_DRAW_ORDER_INDEX;

		Vector<RID> draw_passes;

		GLuint frame_params_ubo = 0;

		// We may process particles multiple times each frame (if they have a fixed FPS higher than the game FPS).
		// Unfortunately, this means we can't just use a round-robin system of 3 buffers.
		// To ensure the sort buffer is accurate, we copy the last frame instance buffer just before processing.

		// Transform Feedback buffer and VAO for rendering.
		// Each frame we render to this one.
		GLuint front_vertex_array = 0; // Binds process buffer. Used for processing.
		GLuint front_process_buffer = 0; // Transform + color + custom data + userdata + velocity + flags. Only needed for processing.
		GLuint front_instance_buffer = 0; // Transform + color + custom data. In packed format needed for rendering.

		// VAO for transform feedback, contains last frame's data.
		// Read from this one for particles process and then copy to last frame buffer.
		GLuint back_vertex_array = 0; // Binds process buffer. Used for processing.
		GLuint back_process_buffer = 0; // Transform + color + custom data + userdata + velocity + flags. Only needed for processing.
		GLuint back_instance_buffer = 0; // Transform + color + custom data. In packed format needed for rendering.

		uint64_t last_change = 0;

		uint32_t instance_buffer_size_cache = 0;
		uint32_t instance_buffer_stride_cache = 0;
		uint32_t num_attrib_arrays_cache = 0;
		uint32_t process_buffer_stride_cache = 0;

		// Only ever copied to, holds last frame's instance data, then swaps with sort_buffer.
		GLuint last_frame_buffer = 0;
		bool last_frame_buffer_filled = false;
		float last_frame_phase = 0.0;

		// The frame-before-last's instance buffer.
		// Use this to copy data back for sorting or computing AABB.
		GLuint sort_buffer = 0;
		bool sort_buffer_filled = false;
		float sort_buffer_phase = 0.0;

		uint32_t userdata_count = 0;

		bool dirty = false;
		SelfList<Particles> update_list;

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

		bool clear = true;

		Transform3D emission_transform;
		Vector3 emitter_velocity;
		float interp_to_end = 0.0;

		HashSet<RID> collisions;

		Dependency dependency;

		double trail_length = 1.0;
		bool trails_enabled = false;

		Particles() :
				update_list(this) {
			random_seed = Math::rand();
		}
	};

	void _particles_process(Particles *in_particles, double in_delta_arg);
	void _particles_free_data(Particles *particles);
	void _particles_update_buffers(Particles *particles);
	void _particles_allocate_history_buffers(Particles *particles);
	void _particles_update_instance_buffer(Particles *particles, const Vector3 &in_axis, const Vector3 &in_up_axis);

	template <typename T>
	void _particles_reverse_lifetime_sort(Particles *particles);

	struct ParticlesShader {
		RID default_shader;
		RID default_material;
		RID default_shader_version;

		ParticlesCopyShaderGLES3 copy_shader;
		RID copy_shader_version;
	} particles_shader;

	SelfList<Particles>::List particle_update_list;

	mutable RID_Owner<Particles, true> particles_owner;

	/* Particles Collision */

	struct ParticlesCollision {
		RenderingSystemEnums::ParticlesCollisionType type = RenderingSystemEnums::PARTICLES_COLLISION_TYPE_SPHERE_ATTRACT;
		uint32_t cull_mask = 0xFFFFFFFF;
		float radius = 1.0;
		Vector3 extents = Vector3(1, 1, 1);
		float attractor_strength = 1.0;
		float attractor_attenuation = 1.0;
		float attractor_directionality = 0.0;
		GLuint field_texture = 0;
		GLuint heightfield_texture = 0;
		GLuint heightfield_fb = 0;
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
	virtual void particles_emit(RID in_particles, const Transform3D &in_transform, const Vector3 &in_velocity, const Color &in_color, const Color &in_custom, uint32_t in_emit_flags) override;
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
	virtual void particles_set_subemitter(RID in_particles, RID in_subemitter_particles) override;
	virtual void particles_set_view_axis(RID in_particles, const Vector3 &in_axis, const Vector3 &in_up_axis) override;
	virtual void particles_set_collision_base_size(RID in_particles, real_t in_size_arg) override;

	virtual void particles_set_transform_align(RID in_particles, RenderingSystemEnums::ParticlesTransformAlign in_transform_align) override;
	virtual void particles_set_transform_align_channel_filter(RID in_particles, RenderingSystemEnums::ParticlesTransformAlignCustomSrc in_channel_filter) override;
	virtual void particles_set_transform_align_axis(RID in_particles, RenderingSystemEnums::ParticlesTransformAlignAxis in_rotation_axis) override;

	virtual void particles_set_seed(RID in_particles, uint32_t in_seed) override;

	virtual void particles_set_trails(RID in_particles, bool in_enable, double in_length_arg) override;
	virtual void particles_set_trail_bind_poses(RID in_particles, const Vector<Transform3D> &in_bind_poses) override;

	virtual void particles_restart(RID in_particles) override;

	virtual void particles_set_draw_order(RID in_particles, RenderingSystemEnums::ParticlesDrawOrder in_order_arg) override;

	virtual void particles_set_draw_passes(RID in_particles, int in_count) override;
	virtual void particles_set_draw_pass_mesh(RID in_particles, int in_pass, RID in_mesh) override;

	virtual void particles_request_process(RID in_particles) override;
	virtual AABB particles_get_current_aabb(RID in_particles) override;
	virtual AABB particles_get_aabb(RID in_particles) const override;

	virtual void particles_set_emission_transform(RID in_particles, const Transform3D &in_transform) override;
	virtual void particles_set_emitter_velocity(RID in_particles, const Vector3 &in_velocity) override;
	virtual void particles_set_interp_to_end(RID in_particles, float in_interp) override;

	virtual bool particles_get_emitting(RID in_particles) override;
	virtual int particles_get_draw_passes(RID in_particles) const override;
	virtual RID particles_get_draw_pass_mesh(RID in_particles, int in_pass) const override;

	virtual void particles_add_collision(RID in_particles, RID in_instance) override;
	virtual void particles_remove_collision(RID in_particles, RID in_instance) override;

	void particles_set_canvas_sdf_collision(RID in_particles, bool in_enable, const Transform2D &in_xform, const Rect2 &in_to_screen, GLuint in_texture);

	virtual void update_particles() override;
	virtual bool particles_is_inactive(RID in_particles) const override;

	_FORCE_INLINE_ RenderingSystemEnums::ParticlesMode particles_get_mode(RID in_particles) {
		Particles *particles = particles_owner.get_or_null(in_particles);
		RETURN_VALUE_IF_NULL(particles, RenderingSystemEnums::PARTICLES_MODE_2D);
		return particles->mode;
	}

	_FORCE_INLINE_ uint32_t particles_get_amount(RID in_particles) {
		Particles *particles = particles_owner.get_or_null(in_particles);
		RETURN_VALUE_IF_NULL(particles, 0);

		return particles->amount;
	}

	_FORCE_INLINE_ GLuint particles_get_gl_buffer(RID in_particles) {
		Particles *particles = particles_owner.get_or_null(in_particles);

		if ((particles->draw_order == RenderingSystemEnums::PARTICLES_DRAW_ORDER_VIEW_DEPTH || particles->draw_order == RenderingSystemEnums::PARTICLES_DRAW_ORDER_REVERSE_LIFETIME) && particles->sort_buffer_filled) {
			return particles->sort_buffer;
		}
		return particles->back_instance_buffer;
	}

	_FORCE_INLINE_ GLuint particles_get_prev_gl_buffer(RID in_particles) {
		Particles *particles = particles_owner.get_or_null(in_particles);
		RETURN_VALUE_IF_NULL(particles, 0);

		return particles->front_instance_buffer;
	}

	_FORCE_INLINE_ uint64_t particles_get_last_change(RID in_particles) {
		Particles *particles = particles_owner.get_or_null(in_particles);
		RETURN_VALUE_IF_NULL(particles, 0);

		return particles->last_change;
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

	Dependency *particles_get_dependency(RID in_particles) const;

	/* PARTICLES COLLISION */
	bool owns_particles_collision(RID in_rid) { return particles_collision_owner.owns(in_rid); }

	virtual RID particles_collision_allocate() override;
	virtual void particles_collision_initialize(RID in_rid) override;
	virtual void particles_collision_free(RID in_rid) override;

	virtual void particles_collision_set_collision_type(RID in_particles_collision, RenderingSystemEnums::ParticlesCollisionType in_type_arg) override;
	virtual void particles_collision_set_cull_mask(RID in_particles_collision, uint32_t in_cull_mask) override;
	virtual void particles_collision_set_sphere_radius(RID in_particles_collision, real_t in_radius) override;
	virtual void particles_collision_set_box_extents(RID in_particles_collision, const Vector3 &in_extents) override;
	virtual void particles_collision_set_attractor_strength(RID in_particles_collision, real_t in_strength) override;
	virtual void particles_collision_set_attractor_directionality(RID in_particles_collision, real_t in_directionality) override;
	virtual void particles_collision_set_attractor_attenuation(RID in_particles_collision, real_t in_curve) override;
	virtual void particles_collision_set_field_texture(RID in_particles_collision, RID in_texture) override;
	virtual void particles_collision_height_field_update(RID in_particles_collision) override;
	virtual void particles_collision_set_height_field_resolution(RID in_particles_collision, RenderingSystemEnums::ParticlesCollisionHeightfieldResolution in_resolution) override;
	virtual AABB particles_collision_get_aabb(RID in_particles_collision) const override;
	Vector3 particles_collision_get_extents(RID in_particles_collision) const;
	virtual bool particles_collision_is_heightfield(RID in_particles_collision) const override;
	GLuint particles_collision_get_heightfield_framebuffer(RID in_particles_collision) const;
	virtual uint32_t particles_collision_get_height_field_mask(RID in_particles_collision) const override;
	virtual void particles_collision_set_height_field_mask(RID in_particles_collision, uint32_t in_heightfield_mask) override;
	virtual uint32_t particles_collision_get_cull_mask(RID in_particles_collision) const override;

	_FORCE_INLINE_ Size2i particles_collision_get_heightfield_size(RID in_particles_collision) const {
		ParticlesCollision *particles_collision = particles_collision_owner.get_or_null(in_particles_collision);
		RETURN_VALUE_IF_NULL(particles_collision, Size2i());
		RETURN_VALUE_IF(particles_collision->type != RenderingSystemEnums::PARTICLES_COLLISION_TYPE_HEIGHTFIELD_COLLIDE, Size2i());

		return particles_collision->heightfield_fb_size;
	}

	Dependency *particles_collision_get_dependency(RID in_particles) const;

	/* PARTICLES COLLISION INSTANCE*/
	bool owns_particles_collision_instance(RID in_rid) { return particles_collision_instance_owner.owns(in_rid); }

	virtual RID particles_collision_instance_create(RID in_collision) override;
	virtual void particles_collision_instance_free(RID in_rid) override;
	virtual void particles_collision_instance_set_transform(RID in_collision_instance, const Transform3D &in_transform) override;
	virtual void particles_collision_instance_set_active(RID in_collision_instance, bool in_active) override;
};

} // namespace GLES3

#endif // GLES3_ENABLED
