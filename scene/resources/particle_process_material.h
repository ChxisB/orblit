/**************************************************************************/
/*  particle_process_material.h                                           */

#pragma once

#include "core/containers/rid.h"
#include "core/containers/self_list.h"
#include "scene/resources/curve_texture.h"
#include "scene/resources/material.h"

// The settings behind the GPU program that moves and draws particles. Numbers
// and textures reach the program as uniforms. A change to which features are on
// needs another program, and materials with the same features share one.
//
// Path following, emitter points deformed by bones and proper trails are not
// supported.
class ParticleProcessMaterial : public Material {
	ORBLIT_CLASS(ParticleProcessMaterial, Material);

	friend class ParticleShaderWriter;

public:
	// Each of these is a value picked per particle between a minimum and a
	// maximum, with an optional curve over the particle's life.
	enum Parameter {
		PARAM_INITIAL_LINEAR_VELOCITY,
		PARAM_ANGULAR_VELOCITY,
		PARAM_ORBIT_VELOCITY,
		PARAM_LINEAR_ACCEL,
		PARAM_RADIAL_ACCEL,
		PARAM_TANGENTIAL_ACCEL,
		PARAM_DAMPING,
		PARAM_ANGLE,
		PARAM_SCALE,
		PARAM_HUE_VARIATION,
		PARAM_ANIM_SPEED,
		PARAM_ANIM_OFFSET,
		PARAM_TURB_INFLUENCE_OVER_LIFE,
		PARAM_TURB_VEL_INFLUENCE,
		PARAM_TURB_INIT_DISPLACEMENT,
		PARAM_RADIAL_VELOCITY,
		PARAM_DIRECTIONAL_VELOCITY,
		PARAM_SCALE_OVER_VELOCITY,
		PARAM_MAX
	};

	// The four enums below and PARAM_MAX are packed into a 64 bit shader key.
	// Check _compute_key() when one of them grows.
	enum ParticleFlags {
		PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY,
		PARTICLE_FLAG_ROTATE_Y,
		PARTICLE_FLAG_DISABLE_Z,
		PARTICLE_FLAG_DAMPING_AS_FRICTION,
		PARTICLE_FLAG_INHERIT_EMITTER_SCALE,
		PARTICLE_FLAG_PRESERVE_COLOR,
		PARTICLE_FLAG_MAX
	};

	enum EmissionShape {
		EMISSION_SHAPE_POINT,
		EMISSION_SHAPE_SPHERE,
		EMISSION_SHAPE_SPHERE_SURFACE,
		EMISSION_SHAPE_BOX,
		EMISSION_SHAPE_POINTS,
		EMISSION_SHAPE_DIRECTED_POINTS,
		EMISSION_SHAPE_RING,
		EMISSION_SHAPE_MAX
	};

	enum SubEmitterMode {
		SUB_EMITTER_DISABLED,
		SUB_EMITTER_CONSTANT,
		SUB_EMITTER_AT_END,
		SUB_EMITTER_AT_COLLISION,
		SUB_EMITTER_AT_START,
		SUB_EMITTER_MAX
	};

	enum CollisionMode {
		COLLISION_DISABLED,
		COLLISION_RIGID,
		COLLISION_HIDE_ON_CONTACT,
		COLLISION_MAX
	};

private:
	struct ShaderData {
		RID shader;
		int users = 0;
	};
	struct ParamUniforms;
	// A minimum and a maximum on each axis.
	struct AxisRange {
		Vector3 minimum;
		Vector3 maximum;
	};
	struct EmissionRing {
		Vector3 axis;
		real_t height = 0.0f;
		real_t radius = 0.0f;
		real_t inner_radius = 0.0f;
		real_t cone_angle = 0.0f;
	};

	// A key no settings can produce, so the first update always picks a shader.
	static constexpr uint64_t NO_SHADER_KEY = UINT64_MAX;

	static Mutex shader_map_mutex;
	static HashMap<uint64_t, ShaderData> shader_map;
	static Mutex dirty_materials_mutex;
	static SelfList<ParticleProcessMaterial>::List dirty_materials;
	// Uniform names per Parameter, built once by init_shaders().
	static ParamUniforms *param_uniforms;

	SelfList<ParticleProcessMaterial> element;
	uint64_t current_key = NO_SHADER_KEY;
	RID shader_rid;

	// Launch.
	Vector3 direction;
	Vector3 gravity;
	Vector3 velocity_pivot;
	float spread = 0.0f;
	float flatness = 0.0f;
	double inherit_emitter_velocity_ratio = 0.0;
	double lifetime_randomness = 0.0;

	// Per particle ranges.
	float params_min[PARAM_MAX] = {};
	float params_max[PARAM_MAX] = {};
	Ref<Texture2D> tex_parameters[PARAM_MAX];
	bool particle_flags[PARTICLE_FLAG_MAX] = {};

	// Color.
	Color color;
	Ref<Texture2D> color_ramp;
	Ref<Texture2D> color_initial_ramp;
	Ref<Texture2D> alpha_curve;
	Ref<Texture2D> emission_curve;
	Ref<Texture2D> velocity_limit_curve;

	// Where particles appear. Point data is set by the editor's generator.
	EmissionShape emission_shape = EMISSION_SHAPE_POINT;
	Vector3 emission_shape_offset;
	Vector3 emission_shape_scale;
	float emission_sphere_radius = 0.0f;
	Vector3 emission_box_extents;
	EmissionRing emission_ring;
	Ref<Texture2D> emission_point_texture;
	int emission_point_count = 1;
	// Optional data for each point.
	Ref<Texture2D> emission_normal_texture;
	Ref<Texture2D> emission_color_texture;

	// Scale and rotation on three axes, used instead of the single values.
	bool use_scale_3d = false;
	AxisRange scale_3d;
	bool use_rotation_3d = false;
	AxisRange rotation_3d;
	bool using_rotation_velocity_3d = false;
	AxisRange rotation_velocity_3d;
	Ref<Texture2D> rotation_velocity_3d_curve;

	bool turbulence_enabled = false;
	float turbulence_noise_strength = 0.0f;
	float turbulence_noise_scale = 0.0f;
	Vector3 turbulence_noise_speed;
	float turbulence_noise_speed_random = 0.0f;

	SubEmitterMode sub_emitter_mode = SUB_EMITTER_DISABLED;
	double sub_emitter_frequency = 0.0;
	int sub_emitter_amount_at_start = 0;
	int sub_emitter_amount_at_end = 0;
	int sub_emitter_amount_at_collision = 0;
	bool sub_emitter_keep_velocity = false;

	bool attractor_interaction_enabled = false;
	CollisionMode collision_mode = COLLISION_DISABLED;
	float collision_friction = 0.0f;
	float collision_bounce = 0.0f;
	bool collision_scale = false;

	[[nodiscard]] uint64_t _compute_key() const;
	void _update_shader();
	void _update_shader_now() const;
	[[nodiscard]] bool _try_switch_to_shared_shader(uint64_t in_key);
	bool _try_release_shader();
	void _share_shader(uint64_t in_key, RID in_shader);
	void _use_shader(ShaderData &in_shared);
	void _queue_shader_change();

	void _apply_motion_defaults();
	void _apply_shape_defaults();
	void _apply_turbulence_defaults();
	void _apply_event_defaults();

	void _set_uniform(const StringName &in_uniform, const Variant &in_value);
	void _set_texture_uniform(const StringName &in_uniform, const Ref<Texture2D> &in_texture);
	// A texture whose presence changes both the program and the inspector.
	void _set_feature_texture(Ref<Texture2D> &r_texture, const StringName &in_uniform, const Ref<Texture2D> &in_texture);
	// A uniform that also moves the emitter's outline in the editor.
	void _set_shape_uniform(const StringName &in_uniform, const Variant &in_value);
	void _emit_emission_shape_changed();

	[[nodiscard]] bool _is_property_hidden(const String &in_name) const;
	[[nodiscard]] bool _is_curve_range_unused(const String &in_name) const;
	void _hide_replaced_axes(PropertyInfo &in_property) const;
	void _validate_editor_property(PropertyInfo &in_property) const;

	static void _bind_launch_methods();
	static void _bind_shape_methods();
	static void _bind_behavior_methods();
	static void _add_param_range(const String &in_name, const char *in_range, Parameter in_param);
	static void _add_param_curve(const String &in_name, const String &in_types, Parameter in_param);
	static void _add_accessor_property(const PropertyInfo &in_info);
	static void _add_flag_properties();
	static void _add_position_properties();
	static void _add_launch_properties();
	static void _add_velocity_properties();
	static void _add_acceleration_properties();
	static void _add_display_properties();
	static void _add_color_properties();
	static void _add_turbulence_properties();
	static void _add_collision_properties();
	static void _add_sub_emitter_properties();
	static void _bind_constants();

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

public:
	// True for a property saved as a minimum and a maximum pair.
	static bool has_min_max_property(const String &in_name_arg);

	static void init_shaders();
	static void finish_shaders();

	void set_direction(Vector3 in_direction);
	Vector3 get_direction() const { return direction; }
	void set_spread(float in_spread);
	float get_spread() const { return spread; }
	void set_flatness(float in_flatness);
	float get_flatness() const { return flatness; }
	void set_velocity_pivot(const Vector3 &in_pivot);
	Vector3 get_velocity_pivot() { return velocity_pivot; }
	void set_inherit_velocity_ratio(double in_ratio);
	double get_inherit_velocity_ratio() { return inherit_emitter_velocity_ratio; }
	void set_gravity(const Vector3 &in_gravity);
	Vector3 get_gravity() const { return gravity; }
	void set_lifetime_randomness(double in_lifetime);
	double get_lifetime_randomness() const { return lifetime_randomness; }

	void set_param(Parameter in_param, const Vector2 &in_value);
	Vector2 get_param(Parameter in_param) const;
	void set_param_min(Parameter in_param, float in_value);
	float get_param_min(Parameter in_param) const;
	void set_param_max(Parameter in_param, float in_value);
	float get_param_max(Parameter in_param) const;
	void set_param_texture(Parameter in_param, const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_param_texture(Parameter in_param) const;
	void set_particle_flag(ParticleFlags in_particle_flag, bool in_enable);
	bool get_particle_flag(ParticleFlags in_particle_flag) const;

	void set_color(const Color &in_color);
	Color get_color() const { return color; }
	void set_color_ramp(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_color_ramp() const { return color_ramp; }
	void set_color_initial_ramp(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_color_initial_ramp() const { return color_initial_ramp; }
	void set_alpha_curve(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_alpha_curve() const { return alpha_curve; }
	void set_emission_curve(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_emission_curve() const { return emission_curve; }
	void set_velocity_limit_curve(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_velocity_limit_curve() const { return velocity_limit_curve; }

	void set_emission_shape(EmissionShape in_shape);
	EmissionShape get_emission_shape() const { return emission_shape; }
	void set_emission_shape_offset(const Vector3 &in_emission_shape_offset);
	Vector3 get_emission_shape_offset() const { return emission_shape_offset; }
	void set_emission_shape_scale(const Vector3 &in_emission_shape_scale);
	Vector3 get_emission_shape_scale() const { return emission_shape_scale; }
	void set_emission_sphere_radius(real_t in_radius);
	real_t get_emission_sphere_radius() const { return emission_sphere_radius; }
	void set_emission_box_extents(Vector3 in_extents);
	Vector3 get_emission_box_extents() const { return emission_box_extents; }
	void set_emission_ring_axis(Vector3 in_axis);
	Vector3 get_emission_ring_axis() const { return emission_ring.axis; }
	void set_emission_ring_height(real_t in_height_arg);
	real_t get_emission_ring_height() const { return emission_ring.height; }
	void set_emission_ring_radius(real_t in_radius);
	real_t get_emission_ring_radius() const { return emission_ring.radius; }
	void set_emission_ring_inner_radius(real_t in_radius);
	real_t get_emission_ring_inner_radius() const { return emission_ring.inner_radius; }
	void set_emission_ring_cone_angle(real_t in_angle);
	real_t get_emission_ring_cone_angle() const { return emission_ring.cone_angle; }
	void set_emission_point_texture(const Ref<Texture2D> &in_points_arg);
	Ref<Texture2D> get_emission_point_texture() const { return emission_point_texture; }
	void set_emission_normal_texture(const Ref<Texture2D> &in_normals);
	Ref<Texture2D> get_emission_normal_texture() const { return emission_normal_texture; }
	void set_emission_color_texture(const Ref<Texture2D> &in_colors);
	Ref<Texture2D> get_emission_color_texture() const { return emission_color_texture; }
	void set_emission_point_count(int in_count);
	int get_emission_point_count() const { return emission_point_count; }

	void set_use_scale_3d(const bool in_use_scale_3d);
	bool is_using_scale_3d() const { return use_scale_3d; }
	void set_scale_3d_min(const Vector3 &in_scale_3d_min);
	Vector3 get_scale_3d_min() const { return scale_3d.minimum; }
	void set_scale_3d_max(const Vector3 &in_scale_3d_max);
	Vector3 get_scale_3d_max() const { return scale_3d.maximum; }
	void set_use_rotation_3d(const bool in_use_rotation_3d);
	bool is_using_rotation_3d() const { return use_rotation_3d; }
	void set_rotation_3d_min(const Vector3 &in_rotation_3d_min);
	Vector3 get_rotation_3d_min() const { return rotation_3d.minimum; }
	void set_rotation_3d_max(const Vector3 &in_rotation_3d_max);
	Vector3 get_rotation_3d_max() const { return rotation_3d.maximum; }
	void set_use_rotation_velocity_3d(bool in_use_rotation_velocity_3d);
	bool is_using_rotation_velocity_3d() const { return using_rotation_velocity_3d; }
	void set_rotation_velocity_3d_min(const Vector3 &in_rotation_velocity_3d_min);
	Vector3 get_rotation_velocity_3d_min() const { return rotation_velocity_3d.minimum; }
	void set_rotation_velocity_3d_max(const Vector3 &in_rotation_velocity_3d_max);
	Vector3 get_rotation_velocity_3d_max() const { return rotation_velocity_3d.maximum; }
	void set_rotation_velocity_3d_curve(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_rotation_velocity_3d_curve() const { return rotation_velocity_3d_curve; }

	void set_turbulence_enabled(bool in_turbulence_enabled);
	bool get_turbulence_enabled() const { return turbulence_enabled; }
	void set_turbulence_noise_strength(float in_turbulence_noise_strength);
	float get_turbulence_noise_strength() const { return turbulence_noise_strength; }
	void set_turbulence_noise_scale(float in_turbulence_noise_scale);
	float get_turbulence_noise_scale() const { return turbulence_noise_scale; }
	void set_turbulence_noise_speed(const Vector3 &in_turbulence_noise_speed);
	Vector3 get_turbulence_noise_speed() const { return turbulence_noise_speed; }
	void set_turbulence_noise_speed_random(float in_turbulence_noise_speed_random);
	float get_turbulence_noise_speed_random() const { return turbulence_noise_speed_random; }

	void set_sub_emitter_mode(SubEmitterMode in_sub_emitter_mode);
	SubEmitterMode get_sub_emitter_mode() const { return sub_emitter_mode; }
	void set_sub_emitter_frequency(double in_frequency);
	double get_sub_emitter_frequency() const { return sub_emitter_frequency; }
	void set_sub_emitter_amount_at_start(int in_amount);
	int get_sub_emitter_amount_at_start() const { return sub_emitter_amount_at_start; }
	void set_sub_emitter_amount_at_end(int in_amount);
	int get_sub_emitter_amount_at_end() const { return sub_emitter_amount_at_end; }
	void set_sub_emitter_amount_at_collision(int in_amount);
	int get_sub_emitter_amount_at_collision() const { return sub_emitter_amount_at_collision; }
	void set_sub_emitter_keep_velocity(bool in_enable);
	bool get_sub_emitter_keep_velocity() const { return sub_emitter_keep_velocity; }

	void set_attractor_interaction_enabled(bool in_enable);
	bool is_attractor_interaction_enabled() const { return attractor_interaction_enabled; }
	void set_collision_mode(CollisionMode in_collision_mode);
	CollisionMode get_collision_mode() const { return collision_mode; }
	void set_collision_friction(float in_friction);
	float get_collision_friction() const { return collision_friction; }
	void set_collision_bounce(float in_bounce);
	float get_collision_bounce() const { return collision_bounce; }
	void set_collision_use_scale(bool in_scale);
	bool is_collision_using_scale() const { return collision_scale; }

	// Builds the program of every material that changed since the last call.
	static void flush_changes();
	virtual RID get_rid() const override;
	virtual RID get_shader_rid() const override;
	virtual Shader::Mode get_shader_mode() const override { return Shader::MODE_PARTICLES; }

	ParticleProcessMaterial();
	~ParticleProcessMaterial();
};

DECLARE_VARIANT_ENUM(ParticleProcessMaterial::Parameter)
DECLARE_VARIANT_ENUM(ParticleProcessMaterial::ParticleFlags)
DECLARE_VARIANT_ENUM(ParticleProcessMaterial::EmissionShape)
DECLARE_VARIANT_ENUM(ParticleProcessMaterial::SubEmitterMode)
DECLARE_VARIANT_ENUM(ParticleProcessMaterial::CollisionMode)
