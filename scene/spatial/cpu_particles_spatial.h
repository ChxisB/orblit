/**************************************************************************/
/*  cpu_particles_spatial.h                                               */

#pragma once

#include "scene/resources/curve.h"
#include "scene/resources/gradient.h"
#include "scene/spatial/visual_instance_spatial.h"

class Mesh;
class ParticleProcessMaterial;
class RandomNumberGenerator;

class CPUParticles3D : public GeometryInstance3D {
private:
	ORBLIT_CLASS(CPUParticles3D, GeometryInstance3D);

public:
	enum DrawOrder {
		DRAW_ORDER_INDEX,
		DRAW_ORDER_LIFETIME,
		DRAW_ORDER_VIEW_DEPTH,
		DRAW_ORDER_MAX
	};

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
		PARAM_MAX
	};

	enum ParticleFlags {
		PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY,
		PARTICLE_FLAG_ROTATE_Y,
		PARTICLE_FLAG_DISABLE_Z,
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

private:
	bool emitting = false;
	bool active = false;

	struct Particle {
		Transform3D transform;
		Color color;
		real_t custom[4] = {};
		Vector3 velocity;
		bool active = false;
		real_t angle_rand = 0.0;
		real_t scale_rand = 0.0;
		real_t hue_rot_rand = 0.0;
		real_t anim_offset_rand = 0.0;
		Color start_color_rand;
		double time = 0.0;
		double lifetime = 0.0;
		Color base_color;

		uint32_t seed = 0;
	};

	double time = 0.0;
	double frame_remainder = 0.0;
	int cycle = 0;
	bool redraw = false;

	RID multimesh;

	Vector<Particle> particles;
	Vector<float> particle_data;
	Vector<int> particle_order;

	struct SortLifetime {
		const Particle *particles = nullptr;

		bool operator()(int in_a_arg, int in_b_arg) const {
			return particles[in_a_arg].time > particles[in_b_arg].time;
		}
	};

	struct SortAxis {
		const Particle *particles = nullptr;
		Vector3 axis;
		bool operator()(int in_a_arg, int in_b_arg) const {
			return axis.dot(particles[in_a_arg].transform.origin) < axis.dot(particles[in_b_arg].transform.origin);
		}
	};

	//

	bool one_shot = false;

	double lifetime = 1.0;
	double pre_process_time = 0.0;
	real_t _request_process_time = 0.0;
	real_t _request_process_time_residual = 0.0;
	real_t explosiveness_ratio = 0.0;
	real_t randomness_ratio = 0.0;
	double lifetime_randomness = 0.0;
	double speed_scale = 1.0;
	AABB visibility_aabb;
	bool local_coords = false;
	int fixed_fps = 0;
	bool fractional_delta = true;
	uint32_t seed = 0;
	bool use_fixed_seed = false;

	Transform3D inv_emission_transform;

	SafeFlag can_update;

	DrawOrder draw_order = DRAW_ORDER_INDEX;

	Ref<Mesh> mesh;

	////////

	Vector3 direction = Vector3(1, 0, 0);
	real_t spread = 45.0;
	real_t flatness = 0.0;

	real_t parameters_min[PARAM_MAX] = {};
	real_t parameters_max[PARAM_MAX] = {};

	Ref<Curve> curve_parameters[PARAM_MAX];
	Color color = Color(1, 1, 1, 1);
	Ref<Gradient> color_ramp;
	Ref<Gradient> color_initial_ramp;

	bool particle_flags[PARTICLE_FLAG_MAX] = {};

	EmissionShape emission_shape = EMISSION_SHAPE_POINT;
	real_t emission_sphere_radius = 1.0;
	Vector3 emission_box_extents = Vector3(1, 1, 1);
	Vector<Vector3> emission_points;
	Vector<Vector3> emission_normals;
	Vector<Color> emission_colors;
	Vector3 emission_ring_axis;
	real_t emission_ring_height = 0.0;
	real_t emission_ring_radius = 0.0;
	real_t emission_ring_inner_radius = 0.0;
	real_t emission_ring_cone_angle = 0.0;

	Ref<Curve> scale_curve_x;
	Ref<Curve> scale_curve_y;
	Ref<Curve> scale_curve_z;
	bool split_scale = false;

	Vector3 gravity = Vector3(0, -9.8, 0);

	Ref<RandomNumberGenerator> rng;

	/* One step of the whole system. */
	struct Step {
		double delta = 0.0;
		double previous_time = 0.0;
		Transform3D emission_transform;
	};

	Mutex update_mutex;

	/* Simulation. */
	void _set_emitting();
	void _run_first_frame();
	void _update_internal();
	bool _try_run_requested_time();
	bool _try_run_frame(double in_delta);
	void _run_for(float in_duration);
	double _fixed_frame_time() const;
	void _advance_clock(double in_delta);
	void _particles_process(double in_delta_arg);
	bool _try_step_particle(Particle &io_particle, int in_index, const Step &in_step);
	double _restart_time(int in_index) const;
	bool _is_due_in_step(int in_index, const Step &in_step, double &out_since) const;

	/* Emission. */
	void _emit_particle(Particle &io_particle, int in_index, const Step &in_step);
	void _draw_traits(Particle &io_particle, int in_index);
	Vector3 _random_planar_velocity();
	Vector3 _random_cone_velocity();
	void _place_on_shape(Particle &io_particle);
	void _place_on_points(Particle &io_particle);
	Vector3 _random_sphere_point();
	Vector3 _random_ring_point();

	/* Motion and looks. */
	real_t _param_between(Parameter in_param, real_t in_weight) const;
	void _move_particle(Particle &io_particle, float in_life_ratio, double in_delta, const Vector3 &in_emitter_origin);
	Vector3 _force_on(const Particle &in_particle, float in_life_ratio, const Vector3 &in_from_emitter, uint32_t &io_draws) const;
	void _damp_velocity(Particle &io_particle, float in_life_ratio, double in_delta, uint32_t &io_draws) const;
	void _spin_particle(Particle &io_particle, float in_life_ratio, uint32_t &io_draws) const;
	void _color_particle(Particle &io_particle, float in_life_ratio) const;
	void _orient_particle(Particle &io_particle) const;
	void _orient_in_plane(Particle &io_particle) const;
	Vector3 _scale_over_life(float in_life_ratio) const;
	void _scale_particle(Particle &io_particle, float in_life_ratio) const;

	/* Upload. */
	bool _try_sort_draw_order();
	void _write_transform(const Particle &in_particle, float *out_floats) const;
	void _update_particle_data_buffer();
	void _set_redraw(bool in_redraw);
	void _update_render_thread();
	void _follow_transform();

	/* Conversion from GPU particles. */
	void _copy_material(const Ref<ParticleProcessMaterial> &in_material);
	void _copy_looks(const Ref<ParticleProcessMaterial> &in_material);
	void _copy_emission(const Ref<ParticleProcessMaterial> &in_material);
	void _copy_param(const Ref<ParticleProcessMaterial> &in_material, Parameter in_param);
	bool _is_property_shown(const String &in_name) const;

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
	void set_lifetime_randomness(double in_random);
	void set_use_local_coordinates(bool in_enable);
	void set_speed_scale(double in_scale);

	bool is_emitting() const;
	int get_amount() const;
	double get_lifetime() const;
	bool get_one_shot() const;
	double get_pre_process_time() const;
	real_t get_explosiveness_ratio() const;
	real_t get_randomness_ratio() const;
	AABB get_visibility_aabb() const;
	double get_lifetime_randomness() const;
	bool get_use_local_coordinates() const;
	double get_speed_scale() const;

	void set_fixed_fps(int in_count);
	int get_fixed_fps() const;

	void set_fractional_delta(bool in_enable);
	bool get_fractional_delta() const;

	void set_draw_order(DrawOrder in_order_arg);
	DrawOrder get_draw_order() const;

	void set_mesh(const Ref<Mesh> &in_mesh);
	Ref<Mesh> get_mesh() const;

	void set_use_fixed_seed(bool in_use_fixed_seed = false);
	bool get_use_fixed_seed() const;

	void set_seed(uint32_t in_seed);
	uint32_t get_seed() const;

	void request_particles_process(real_t in_requested_process_time, real_t in_request_process_time_residual = 0.0f);

	///////////////////

	void set_direction(Vector3 in_direction);
	Vector3 get_direction() const;

	void set_spread(real_t in_spread);
	real_t get_spread() const;

	void set_flatness(real_t in_flatness);
	real_t get_flatness() const;

	void set_param_min(Parameter in_param, real_t in_value);
	real_t get_param_min(Parameter in_param) const;

	void set_param_max(Parameter in_param, real_t in_value);
	real_t get_param_max(Parameter in_param) const;

	void set_param_curve(Parameter in_param, const Ref<Curve> &in_curve);
	Ref<Curve> get_param_curve(Parameter in_param) const;

	void set_color(const Color &in_color);
	Color get_color() const;

	void set_color_ramp(const Ref<Gradient> &in_ramp);
	Ref<Gradient> get_color_ramp() const;

	void set_color_initial_ramp(const Ref<Gradient> &in_ramp);
	Ref<Gradient> get_color_initial_ramp() const;

	void set_particle_flag(ParticleFlags in_particle_flag, bool in_enable);
	bool get_particle_flag(ParticleFlags in_particle_flag) const;

	void set_emission_shape(EmissionShape in_shape);
	void set_emission_sphere_radius(real_t in_radius);
	void set_emission_box_extents(Vector3 in_extents);
	void set_emission_points(const Vector<Vector3> &in_points_arg);
	void set_emission_normals(const Vector<Vector3> &in_normals);
	void set_emission_colors(const Vector<Color> &in_colors);
	void set_emission_ring_axis(Vector3 in_axis);
	void set_emission_ring_height(real_t in_height_arg);
	void set_emission_ring_radius(real_t in_radius);
	void set_emission_ring_inner_radius(real_t in_radius);
	void set_emission_ring_cone_angle(real_t in_angle);
	void set_scale_curve_x(Ref<Curve> in_scale_curve);
	void set_scale_curve_y(Ref<Curve> in_scale_curve);
	void set_scale_curve_z(Ref<Curve> in_scale_curve);
	void set_split_scale(bool in_split_scale);

	EmissionShape get_emission_shape() const;
	real_t get_emission_sphere_radius() const;
	Vector3 get_emission_box_extents() const;
	Vector<Vector3> get_emission_points() const;
	Vector<Vector3> get_emission_normals() const;
	Vector<Color> get_emission_colors() const;
	Vector3 get_emission_ring_axis() const;
	real_t get_emission_ring_height() const;
	real_t get_emission_ring_radius() const;
	real_t get_emission_ring_inner_radius() const;
	real_t get_emission_ring_cone_angle() const;
	Ref<Curve> get_scale_curve_x() const;
	Ref<Curve> get_scale_curve_y() const;
	Ref<Curve> get_scale_curve_z() const;
	bool get_split_scale();

	void set_gravity(const Vector3 &in_gravity);
	Vector3 get_gravity() const;

	PackedStringArray get_configuration_warnings() const override;

	void restart(bool in_keep_seed = false);

	void convert_from_particles(Entity *in_particles);

	AABB capture_aabb() const;

	CPUParticles3D();
	~CPUParticles3D();
};

DECLARE_VARIANT_ENUM(CPUParticles3D::DrawOrder)
DECLARE_VARIANT_ENUM(CPUParticles3D::Parameter)
DECLARE_VARIANT_ENUM(CPUParticles3D::ParticleFlags)
DECLARE_VARIANT_ENUM(CPUParticles3D::EmissionShape)
