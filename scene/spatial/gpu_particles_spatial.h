/**************************************************************************/
/*  gpu_particles_spatial.h                                                    */

#pragma once

#include "scene/resources/spatial/skin.h"
#include "scene/spatial/visual_instance_spatial.h"

class Mesh;

class GPUParticles3D : public GeometryInstance3D {
private:
	ORBLIT_CLASS(GPUParticles3D, GeometryInstance3D);

public:
	enum DrawOrder {
		DRAW_ORDER_INDEX,
		DRAW_ORDER_LIFETIME,
		DRAW_ORDER_REVERSE_LIFETIME,
		DRAW_ORDER_VIEW_DEPTH,
	};

	enum TransformAlign {
		TRANSFORM_ALIGN_DISABLED = RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_DISABLED,
		TRANSFORM_ALIGN_Z_BILLBOARD = RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_Z_BILLBOARD,
		TRANSFORM_ALIGN_Y_TO_VELOCITY = RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_Y_TO_VELOCITY,
		TRANSFORM_ALIGN_Z_BILLBOARD_Y_TO_VELOCITY = RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_Z_BILLBOARD_Y_TO_VELOCITY,
		TRANSFORM_ALIGN_LOCAL_BILLBOARD = RenderingSystemEnums::PARTICLES_TRANSFORM_ALIGN_LOCAL_BILLBOARD,
	};

	enum {
		MAX_DRAW_PASSES = 4
	};

private:
	RID particles;

	bool emitting = false;
	bool active = false;
	bool signal_canceled = false;
	bool one_shot = false;
	int amount = 0;
	float amount_ratio = 1.0;
	double lifetime = 0.0;
	double pre_process_time = 0.0;
	real_t explosiveness_ratio = 0.0;
	real_t randomness_ratio = 0.0;
	double speed_scale = 0.0;
	AABB visibility_aabb;
	bool local_coords = false;
	int fixed_fps = 0;
	bool fractional_delta = false;
	bool interpolate = true;
	EntityPath sub_emitter;
	real_t collision_base_size = 0.01;
	uint32_t seed = 0;
	bool use_fixed_seed = false;

	bool trail_enabled = false;
	double trail_lifetime = 0.3;

	TransformAlign transform_align = TRANSFORM_ALIGN_DISABLED;
	RenderingSystemEnums::ParticlesTransformAlignCustomSrc transform_align_channel_filter = RenderingSystemEnums::ParticlesTransformAlignCustomSrc::PARTICLES_ALIGN_CHANNEL_FILTER_X;
	RenderingSystemEnums::ParticlesTransformAlignAxis transform_align_axis = RenderingSystemEnums::ParticlesTransformAlignAxis::PARTICLES_ALIGN_AXIS_Y;
	bool transform_align_use_velocity = true;

	Ref<Material> process_material;

	DrawOrder draw_order = DRAW_ORDER_INDEX;

	Vector<Ref<Mesh>> draw_passes;
	Ref<Skin> skin;

	double time = 0.0;
	double emission_time = 0.0;
	double active_time = 0.0;
	float interp_to_end_factor = 0;
	Vector3 previous_velocity;
	Vector3 previous_position;

	void _attach_sub_emitter();

	void _skinning_changed();

protected:
	static void register_members();
	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;

public:
	AABB get_aabb() const override;

	void set_emitting(bool in_emitting);
	void set_amount(int in_amount);
	void set_lifetime(double in_lifetime);
	void set_one_shot(bool in_one_shot);
	void set_pre_process_time(double in_time);
	void set_explosiveness_ratio(real_t in_ratio);
	void set_randomness_ratio(real_t in_ratio);
	void set_visibility_aabb(const AABB &in_aabb_arg);
	void set_use_local_coordinates(bool in_enable);
	void set_process_material(const Ref<Material> &in_material);
	void set_speed_scale(double in_scale);
	void set_collision_base_size(real_t in_ratio);
	void set_trail_enabled(bool in_enabled);
	void set_trail_lifetime(double in_seconds);
	void set_interp_to_end(float in_interp);

	bool is_emitting() const;
	int get_amount() const;

	double get_lifetime() const;
	bool get_one_shot() const;
	double get_pre_process_time() const;
	real_t get_explosiveness_ratio() const;
	real_t get_randomness_ratio() const;
	AABB get_visibility_aabb() const;
	bool get_use_local_coordinates() const;
	Ref<Material> get_process_material() const;
	double get_speed_scale() const;
	real_t get_collision_base_size() const;
	bool is_trail_enabled() const;
	double get_trail_lifetime() const;
	float get_interp_to_end() const;

	void set_amount_ratio(float in_ratio);
	float get_amount_ratio() const;

	void set_fixed_fps(int in_count);
	int get_fixed_fps() const;

	void set_fractional_delta(bool in_enable);
	bool get_fractional_delta() const;

	void set_interpolate(bool in_enable);
	bool get_interpolate() const;

	void set_draw_order(DrawOrder in_order_arg);
	DrawOrder get_draw_order() const;

	void set_draw_passes(int in_count);
	int get_draw_passes() const;

	void set_draw_pass_mesh(int in_pass, const Ref<Mesh> &in_mesh);
	Ref<Mesh> get_draw_pass_mesh(int in_pass) const;

	PackedStringArray get_configuration_warnings() const override;

	void set_sub_emitter(const EntityPath &in_path);
	EntityPath get_sub_emitter() const;

	void set_skin(const Ref<Skin> &in_skin);
	Ref<Skin> get_skin() const;

	void set_transform_align(TransformAlign in_align);
	TransformAlign get_transform_align() const;

	void set_transform_align_channel_filter(RenderingSystemEnums::ParticlesTransformAlignCustomSrc in_align_channel_filter);
	RenderingSystemEnums::ParticlesTransformAlignCustomSrc get_transform_align_channel_filter() const;

	void set_transform_align_axis(RenderingSystemEnums::ParticlesTransformAlignAxis in_axis);
	RenderingSystemEnums::ParticlesTransformAlignAxis get_transform_align_axis() const;

	void restart(bool in_keep_seed = false);

	void set_use_fixed_seed(bool in_use_fixed_seed);
	bool get_use_fixed_seed() const;

	void set_seed(uint32_t in_seed);
	uint32_t get_seed() const;
	void request_particles_process(real_t in_requested_process_time, real_t in_request_process_time_residual = 0.0f);

	enum EmitFlags {
		EMIT_FLAG_POSITION = RenderingSystemEnums::PARTICLES_EMIT_FLAG_POSITION,
		EMIT_FLAG_ROTATION_SCALE = RenderingSystemEnums::PARTICLES_EMIT_FLAG_ROTATION_SCALE,
		EMIT_FLAG_VELOCITY = RenderingSystemEnums::PARTICLES_EMIT_FLAG_VELOCITY,
		EMIT_FLAG_COLOR = RenderingSystemEnums::PARTICLES_EMIT_FLAG_COLOR,
		EMIT_FLAG_CUSTOM = RenderingSystemEnums::PARTICLES_EMIT_FLAG_CUSTOM
	};

	void emit_particle(const Transform3D &in_transform, const Vector3 &in_velocity, const Color &in_color, const Color &in_custom, uint32_t in_emit_flags);

	AABB capture_aabb() const;
	void convert_from_particles(Entity *in_particles);

	GPUParticles3D();
	~GPUParticles3D();
};

DECLARE_VARIANT_ENUM(GPUParticles3D::DrawOrder)
DECLARE_VARIANT_ENUM(GPUParticles3D::TransformAlign)
DECLARE_VARIANT_ENUM(GPUParticles3D::EmitFlags)
