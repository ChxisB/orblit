/**************************************************************************/
/*  cpu_particles_spatial.cpp                                             */

#include "cpu_particles_spatial.h"

#include "core/config/engine.h"
#include "core/math/random_number_generator.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/curve_texture.h"
#include "scene/resources/gradient_texture.h"
#include "scene/resources/mesh.h"
#include "scene/resources/particle_process_material.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/gpu_particles_spatial.h"
#include "scene/stage/viewport.h"
#include "systems/rendering/rendering_system.h"

// Each instance is a 3x4 transform, then a color and four custom floats.
static constexpr int PARTICLE_TRANSFORM_FLOATS = 12;
static constexpr int PARTICLE_INSTANCE_FLOATS = PARTICLE_TRANSFORM_FLOATS + 4 + 4;

AABB CPUParticles3D::get_aabb() const {
	return AABB();
}

void CPUParticles3D::set_emitting(bool in_emitting) {
	if (emitting == in_emitting) {
		return;
	}

	if (in_emitting && !use_fixed_seed && one_shot) {
		set_seed(Math::rand());
	}

	emitting = in_emitting;
	if (emitting) {
		_set_emitting();
	}
}

void CPUParticles3D::_set_emitting() {
	active = true;
	set_internal_frame_enabled(true);
	_run_first_frame();
}

// The first frame runs at once, so emission does not lag a frame behind.
void CPUParticles3D::_run_first_frame() {
	if (emitting && time == 0) {
		_update_internal();
	}
}

void CPUParticles3D::set_amount(int in_amount) {
	RETURN_IF_MSG(in_amount < 1, "Amount of particles must be greater than 0.");

	particles.resize(in_amount);
	Particle *particle = particles.ptrw();
	for (int i = 0; i < in_amount; i++) {
		particle[i].active = false;
		// Shaders read custom.w before the first emission.
		particle[i].custom[3] = 1.0;
	}

	// Zeroed, because a transform change can upload the buffer before the first step fills it.
	particle_data.resize_initialized(PARTICLE_INSTANCE_FLOATS * in_amount);
	RS::get_singleton()->multimesh_set_visible_instances(multimesh, -1);
	RS::get_singleton()->multimesh_allocate_data(multimesh, in_amount, RenderingSystemEnums::MULTIMESH_TRANSFORM_3D, true, true);

	particle_order.resize(in_amount);
}

void CPUParticles3D::set_lifetime(double in_lifetime) {
	RETURN_IF_MSG(in_lifetime <= 0, "Particles lifetime must be greater than 0.");
	lifetime = in_lifetime;
}

void CPUParticles3D::set_one_shot(bool in_one_shot) {
	one_shot = in_one_shot;
}

void CPUParticles3D::set_pre_process_time(double in_time) {
	pre_process_time = in_time;
}

void CPUParticles3D::set_explosiveness_ratio(real_t in_ratio) {
	explosiveness_ratio = in_ratio;
}

void CPUParticles3D::set_randomness_ratio(real_t in_ratio) {
	randomness_ratio = in_ratio;
}

void CPUParticles3D::set_visibility_aabb(const AABB &in_aabb_arg) {
	RS::get_singleton()->multimesh_set_custom_aabb(multimesh, in_aabb_arg);
	visibility_aabb = in_aabb_arg;
	update_gizmos();
}

void CPUParticles3D::set_lifetime_randomness(double in_random) {
	lifetime_randomness = in_random;
}

void CPUParticles3D::set_use_local_coordinates(bool in_enable) {
	local_coords = in_enable;
}

void CPUParticles3D::set_speed_scale(double in_scale) {
	speed_scale = in_scale;
}

bool CPUParticles3D::is_emitting() const {
	return emitting;
}

int CPUParticles3D::get_amount() const {
	return particles.size();
}

double CPUParticles3D::get_lifetime() const {
	return lifetime;
}

bool CPUParticles3D::get_one_shot() const {
	return one_shot;
}

double CPUParticles3D::get_pre_process_time() const {
	return pre_process_time;
}

real_t CPUParticles3D::get_explosiveness_ratio() const {
	return explosiveness_ratio;
}

real_t CPUParticles3D::get_randomness_ratio() const {
	return randomness_ratio;
}

AABB CPUParticles3D::get_visibility_aabb() const {
	return visibility_aabb;
}

double CPUParticles3D::get_lifetime_randomness() const {
	return lifetime_randomness;
}

bool CPUParticles3D::get_use_local_coordinates() const {
	return local_coords;
}

double CPUParticles3D::get_speed_scale() const {
	return speed_scale;
}

void CPUParticles3D::set_draw_order(DrawOrder in_order_arg) {
	RETURN_IF_BAD_INDEX(in_order_arg, DRAW_ORDER_MAX);
	draw_order = in_order_arg;
}

CPUParticles3D::DrawOrder CPUParticles3D::get_draw_order() const {
	return draw_order;
}

void CPUParticles3D::set_mesh(const Ref<Mesh> &in_mesh) {
	mesh = in_mesh;
	if (mesh.is_valid()) {
		RS::get_singleton()->multimesh_set_mesh(multimesh, mesh->get_rid());
	} else {
		RS::get_singleton()->multimesh_set_mesh(multimesh, RID());
	}

	update_configuration_warnings();
}

Ref<Mesh> CPUParticles3D::get_mesh() const {
	return mesh;
}

void CPUParticles3D::set_fixed_fps(int in_count) {
	fixed_fps = in_count;
}

int CPUParticles3D::get_fixed_fps() const {
	return fixed_fps;
}

void CPUParticles3D::set_fractional_delta(bool in_enable) {
	fractional_delta = in_enable;
}

bool CPUParticles3D::get_fractional_delta() const {
	return fractional_delta;
}

static bool _can_animate_particles(const Ref<Material> &in_material) {
	if (Object::cast_to<ShaderMaterial>(in_material.ptr())) {
		return true;
	}
	const StandardMaterial3D *standard = Object::cast_to<StandardMaterial3D>(in_material.ptr());
	return standard && standard->get_billboard_mode() == StandardMaterial3D::BILLBOARD_PARTICLES;
}

PackedStringArray CPUParticles3D::get_configuration_warnings() const {
	PackedStringArray warnings = GeometryInstance3D::get_configuration_warnings();

	bool animates = false;
	if (mesh.is_valid()) {
		for (int i = 0; i < mesh->get_surface_count(); i++) {
			animates = animates || _can_animate_particles(mesh->surface_get_material(i));
		}
	} else {
		warnings.push_back(RTR("Nothing is visible because no mesh has been assigned."));
	}
	animates = animates || _can_animate_particles(get_material_override());

	const bool wants_animation = get_param_max(PARAM_ANIM_SPEED) != 0.0 || get_param_max(PARAM_ANIM_OFFSET) != 0.0 || curve_parameters[PARAM_ANIM_SPEED].is_valid() || curve_parameters[PARAM_ANIM_OFFSET].is_valid();
	if (wants_animation && !animates) {
		warnings.push_back(RTR("CPUParticles3D animation requires the usage of a StandardMaterial3D whose Billboard Mode is set to \"Particle Billboard\"."));
	}

	return warnings;
}

void CPUParticles3D::restart(bool in_keep_seed) {
	time = 0;
	frame_remainder = 0;
	cycle = 0;

	Particle *particle = particles.ptrw();
	for (int i = 0; i < particles.size(); i++) {
		particle[i].active = false;
	}
	if (!in_keep_seed && !use_fixed_seed) {
		seed = Math::rand();
	}

	emitting = true;
	_set_emitting();
}

void CPUParticles3D::set_direction(Vector3 in_direction) {
	direction = in_direction;
}

Vector3 CPUParticles3D::get_direction() const {
	return direction;
}

void CPUParticles3D::set_spread(real_t in_spread) {
	spread = in_spread;
}

real_t CPUParticles3D::get_spread() const {
	return spread;
}

void CPUParticles3D::set_flatness(real_t in_flatness) {
	flatness = in_flatness;
}

real_t CPUParticles3D::get_flatness() const {
	return flatness;
}

void CPUParticles3D::set_param_min(Parameter in_param, real_t in_value) {
	RETURN_IF_BAD_INDEX(in_param, PARAM_MAX);

	parameters_min[in_param] = in_value;
	if (parameters_min[in_param] > parameters_max[in_param]) {
		set_param_max(in_param, in_value);
	}

	update_configuration_warnings();
}

real_t CPUParticles3D::get_param_min(Parameter in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PARAM_MAX, 0);

	return parameters_min[in_param];
}

void CPUParticles3D::set_param_max(Parameter in_param, real_t in_value) {
	RETURN_IF_BAD_INDEX(in_param, PARAM_MAX);

	parameters_max[in_param] = in_value;
	if (parameters_min[in_param] > parameters_max[in_param]) {
		set_param_min(in_param, in_value);
	}

	update_configuration_warnings();
}

real_t CPUParticles3D::get_param_max(Parameter in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PARAM_MAX, 0);

	return parameters_max[in_param];
}

// The range a new curve gets in the editor. Zero leaves the curve as it is.
static const Vector2 CURVE_RANGES[CPUParticles3D::PARAM_MAX] = {
	Vector2(), // Initial linear velocity.
	Vector2(-360, 360), // Angular velocity.
	Vector2(-500, 500), // Orbit velocity.
	Vector2(-200, 200), // Linear acceleration.
	Vector2(-200, 200), // Radial acceleration.
	Vector2(-200, 200), // Tangential acceleration.
	Vector2(0, 100), // Damping.
	Vector2(-1, 1), // Angle.
	Vector2(), // Scale.
	Vector2(-1, 1), // Hue variation.
	Vector2(0, 200), // Animation speed.
	Vector2(), // Animation offset.
};

void CPUParticles3D::set_param_curve(Parameter in_param, const Ref<Curve> &in_curve) {
	RETURN_IF_BAD_INDEX(in_param, PARAM_MAX);

	curve_parameters[in_param] = in_curve;

	const Vector2 range = CURVE_RANGES[in_param];
	if (in_curve.is_valid() && range != Vector2()) {
		in_curve->ensure_default_setup(range.x, range.y);
	}

	update_configuration_warnings();
}

Ref<Curve> CPUParticles3D::get_param_curve(Parameter in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PARAM_MAX, Ref<Curve>());

	return curve_parameters[in_param];
}

void CPUParticles3D::set_color(const Color &in_color) {
	color = in_color;
}

Color CPUParticles3D::get_color() const {
	return color;
}

void CPUParticles3D::set_color_ramp(const Ref<Gradient> &in_ramp) {
	color_ramp = in_ramp;
}

Ref<Gradient> CPUParticles3D::get_color_ramp() const {
	return color_ramp;
}

void CPUParticles3D::set_color_initial_ramp(const Ref<Gradient> &in_ramp) {
	color_initial_ramp = in_ramp;
}

Ref<Gradient> CPUParticles3D::get_color_initial_ramp() const {
	return color_initial_ramp;
}

void CPUParticles3D::set_particle_flag(ParticleFlags in_particle_flag, bool in_enable) {
	RETURN_IF_BAD_INDEX(in_particle_flag, PARTICLE_FLAG_MAX);
	particle_flags[in_particle_flag] = in_enable;
	if (in_particle_flag == PARTICLE_FLAG_DISABLE_Z) {
		notify_property_list_changed();
	}
}

bool CPUParticles3D::get_particle_flag(ParticleFlags in_particle_flag) const {
	RETURN_VALUE_IF_BAD_INDEX(in_particle_flag, PARTICLE_FLAG_MAX, false);
	return particle_flags[in_particle_flag];
}

void CPUParticles3D::set_emission_shape(EmissionShape in_shape) {
	RETURN_IF_BAD_INDEX(in_shape, EMISSION_SHAPE_MAX);
	emission_shape = in_shape;
	update_gizmos();
}

void CPUParticles3D::set_emission_sphere_radius(real_t in_radius) {
	emission_sphere_radius = in_radius;
	update_gizmos();
}

void CPUParticles3D::set_emission_box_extents(Vector3 in_extents) {
	emission_box_extents = in_extents;
	update_gizmos();
}

void CPUParticles3D::set_emission_points(const Vector<Vector3> &in_points_arg) {
	emission_points = in_points_arg;
}

void CPUParticles3D::set_emission_normals(const Vector<Vector3> &in_normals) {
	emission_normals = in_normals;
}

void CPUParticles3D::set_emission_colors(const Vector<Color> &in_colors) {
	emission_colors = in_colors;
}

void CPUParticles3D::set_emission_ring_axis(Vector3 in_axis) {
	emission_ring_axis = in_axis;
	update_gizmos();
}

void CPUParticles3D::set_emission_ring_height(real_t in_height_arg) {
	emission_ring_height = in_height_arg;
	update_gizmos();
}

void CPUParticles3D::set_emission_ring_radius(real_t in_radius) {
	emission_ring_radius = in_radius;
	update_gizmos();
}

void CPUParticles3D::set_emission_ring_inner_radius(real_t in_radius) {
	emission_ring_inner_radius = in_radius;
	update_gizmos();
}

void CPUParticles3D::set_emission_ring_cone_angle(real_t in_angle) {
	emission_ring_cone_angle = in_angle;
	update_gizmos();
}

void CPUParticles3D::set_scale_curve_x(Ref<Curve> in_scale_curve) {
	scale_curve_x = in_scale_curve;
}

void CPUParticles3D::set_scale_curve_y(Ref<Curve> in_scale_curve) {
	scale_curve_y = in_scale_curve;
}

void CPUParticles3D::set_scale_curve_z(Ref<Curve> in_scale_curve) {
	scale_curve_z = in_scale_curve;
}

void CPUParticles3D::set_split_scale(bool in_split_scale) {
	split_scale = in_split_scale;
	notify_property_list_changed();
}

real_t CPUParticles3D::get_emission_sphere_radius() const {
	return emission_sphere_radius;
}

Vector3 CPUParticles3D::get_emission_box_extents() const {
	return emission_box_extents;
}

Vector<Vector3> CPUParticles3D::get_emission_points() const {
	return emission_points;
}

Vector<Vector3> CPUParticles3D::get_emission_normals() const {
	return emission_normals;
}

Vector<Color> CPUParticles3D::get_emission_colors() const {
	return emission_colors;
}

Vector3 CPUParticles3D::get_emission_ring_axis() const {
	return emission_ring_axis;
}

real_t CPUParticles3D::get_emission_ring_height() const {
	return emission_ring_height;
}

real_t CPUParticles3D::get_emission_ring_radius() const {
	return emission_ring_radius;
}

real_t CPUParticles3D::get_emission_ring_inner_radius() const {
	return emission_ring_inner_radius;
}

real_t CPUParticles3D::get_emission_ring_cone_angle() const {
	return emission_ring_cone_angle;
}

CPUParticles3D::EmissionShape CPUParticles3D::get_emission_shape() const {
	return emission_shape;
}

void CPUParticles3D::set_gravity(const Vector3 &in_gravity) {
	gravity = in_gravity;
}

Vector3 CPUParticles3D::get_gravity() const {
	return gravity;
}

Ref<Curve> CPUParticles3D::get_scale_curve_x() const {
	return scale_curve_x;
}

Ref<Curve> CPUParticles3D::get_scale_curve_y() const {
	return scale_curve_y;
}

Ref<Curve> CPUParticles3D::get_scale_curve_z() const {
	return scale_curve_z;
}

bool CPUParticles3D::get_split_scale() {
	return split_scale;
}

AABB CPUParticles3D::capture_aabb() const {
	RS::get_singleton()->multimesh_set_custom_aabb(multimesh, AABB());
	return RS::get_singleton()->multimesh_get_aabb(multimesh);
}

void CPUParticles3D::set_use_fixed_seed(bool in_use_fixed_seed) {
	if (in_use_fixed_seed == use_fixed_seed) {
		return;
	}
	use_fixed_seed = in_use_fixed_seed;
	notify_property_list_changed();
}

bool CPUParticles3D::get_use_fixed_seed() const {
	return use_fixed_seed;
}

void CPUParticles3D::set_seed(uint32_t in_seed) {
	seed = in_seed;
}

uint32_t CPUParticles3D::get_seed() const {
	return seed;
}

void CPUParticles3D::request_particles_process(real_t in_request_process_time, real_t in_request_process_time_residual) {
	_request_process_time = in_request_process_time;
	_request_process_time_residual = in_request_process_time_residual;
	_update_internal();
}

// Settings the current emission shape and flags leave unused stay out of the inspector.
bool CPUParticles3D::_is_property_shown(const String &in_name) const {
	if (in_name == "emission_sphere_radius") {
		return emission_shape == EMISSION_SHAPE_SPHERE || emission_shape == EMISSION_SHAPE_SPHERE_SURFACE;
	}
	if (in_name == "emission_box_extents") {
		return emission_shape == EMISSION_SHAPE_BOX;
	}
	if (in_name == "emission_points") {
		return emission_shape == EMISSION_SHAPE_POINTS || emission_shape == EMISSION_SHAPE_DIRECTED_POINTS;
	}
	if (in_name == "emission_normals") {
		return emission_shape == EMISSION_SHAPE_DIRECTED_POINTS;
	}
	if (in_name.begins_with("emission_ring_")) {
		return emission_shape == EMISSION_SHAPE_RING;
	}
	if (in_name.begins_with("orbit_")) {
		return particle_flags[PARTICLE_FLAG_DISABLE_Z];
	}
	if (in_name.begins_with("scale_curve_")) {
		return split_scale;
	}
	return in_name != "seed" || use_fixed_seed;
}

void CPUParticles3D::_validate_property(PropertyInfo &in_property) const {
	if (Engine::get_singleton()->is_editor_hint() && in_property.name == "emitting") {
		in_property.hint = one_shot ? PROPERTY_HINT_ONESHOT : PROPERTY_HINT_NONE;
	} else if (!_is_property_shown(in_property.name)) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

/* Simulation. */

static uint32_t _particle_hash(uint32_t in_value) {
	in_value = ((in_value >> uint32_t(16)) ^ in_value) * uint32_t(0x45d9f3b);
	in_value = ((in_value >> uint32_t(16)) ^ in_value) * uint32_t(0x45d9f3b);
	return (in_value >> uint32_t(16)) ^ in_value;
}

// Park and Miller's minimal generator. A particle starts it from its own seed on every
// step, so each of its random factors stays put for its whole life.
static real_t _particle_random(uint32_t &io_state) {
	int state = int(io_state);
	if (state == 0) {
		state = 305420679;
	}
	const int quotient = state / 127773;
	state = 16807 * (state - quotient * 127773) - 2836 * quotient;
	if (state < 0) {
		state += 2147483647;
	}
	io_state = uint32_t(state);
	return (io_state % uint32_t(65536)) / 65535.0;
}

static real_t _sample_or_default(const Ref<Curve> &in_curve, real_t in_at, real_t in_default = 1.0) {
	return in_curve.is_valid() ? in_curve->sample(in_at) : in_default;
}

// Turns a color's hue while keeping its luminance.
static Basis _hue_rotation(real_t in_angle) {
	static const Basis LUMINANCE(0.299, 0.587, 0.114, 0.299, 0.587, 0.114, 0.299, 0.587, 0.114);
	static const Basis WITH_COSINE(0.701, -0.587, -0.114, -0.299, 0.413, -0.114, -0.300, -0.588, 0.886);
	static const Basis WITH_SINE(0.168, 0.330, -0.497, -0.328, 0.035, 0.292, 1.250, -1.050, -0.203);

	const real_t cosine = Math::cos(in_angle);
	const real_t sine = Math::sin(in_angle);
	Basis rotation;
	for (int row = 0; row < 3; row++) {
		rotation[row] = LUMINANCE[row] + WITH_COSINE[row] * cosine + WITH_SINE[row] * sine;
	}
	return rotation;
}

static Vector3 _turned_in_plane(const Vector3 &in_velocity, const Vector3 &in_normal) {
	const Vector2 normal(in_normal.x, in_normal.y);
	Transform2D facing;
	facing.columns[0] = normal;
	facing.columns[1] = normal.orthogonal();
	const Vector2 turned = facing.basis_xform(Vector2(in_velocity.x, in_velocity.y));
	return Vector3(turned.x, turned.y, in_velocity.z);
}

static Vector3 _turned_in_space(const Vector3 &in_velocity, const Vector3 &in_normal) {
	const Vector3 up = Math::abs(in_normal.z) < 0.999 ? Vector3(0.0, 0.0, 1.0) : Vector3(0, 1.0, 0.0);
	const Vector3 tangent = up.cross(in_normal).normalized();
	Basis facing;
	facing.set_column(0, tangent);
	facing.set_column(1, tangent.cross(in_normal).normalized());
	facing.set_column(2, in_normal);
	return facing.xform(in_velocity);
}

// Points the Y axis along the velocity, then squares the other two axes to it.
static void _align_y_to(Basis &io_basis, const Vector3 &in_velocity) {
	io_basis.set_column(1, in_velocity.length() > 0.0f ? in_velocity.normalized() : io_basis.get_column(1).normalized());
	if (io_basis.get_column(1) == io_basis.get_column(0)) {
		io_basis.set_column(0, io_basis.get_column(1).cross(io_basis.get_column(2)).normalized());
		io_basis.set_column(2, io_basis.get_column(0).cross(io_basis.get_column(1)).normalized());
	} else {
		io_basis.set_column(2, io_basis.get_column(0).cross(io_basis.get_column(1)).normalized());
		io_basis.set_column(0, io_basis.get_column(1).cross(io_basis.get_column(2)).normalized());
	}
}

// Swings an origin around the emitter, clockwise to match the GPU particle shader.
static void _orbit_emitter(Vector3 &io_origin, const Vector3 &in_from_emitter, real_t in_angle) {
	const Vector2 flat(in_from_emitter.x, in_from_emitter.y);
	const Vector2 turned = Transform2D(-in_angle, Vector2()).basis_xform(flat);
	io_origin -= Vector3(flat.x, flat.y, 0);
	io_origin += Vector3(turned.x, turned.y, 0);
}

static void _flatten(Vector3 &io_velocity, Vector3 &io_origin) {
	io_velocity.z = 0.0;
	io_origin.z = 0.0;
}

real_t CPUParticles3D::_param_between(Parameter in_param, real_t in_weight) const {
	return Math::lerp(parameters_min[in_param], parameters_max[in_param], in_weight);
}

double CPUParticles3D::_fixed_frame_time() const {
	return fixed_fps > 0 ? 1.0 / fixed_fps : 1.0 / 30.0;
}

void CPUParticles3D::_update_internal() {
	if (particles.is_empty() || !is_visible_in_stage()) {
		_set_redraw(false);
		return;
	}

	const double delta = get_frame_delta();
	if (!active && !emitting) {
		set_internal_frame_enabled(false);
		_set_redraw(false);
		time = 0;
		frame_remainder = 0;
		cycle = 0;
		return;
	}
	_set_redraw(true);

	const bool ran_request = _try_run_requested_time();
	const bool ran_frame = _try_run_frame(delta);
	if (ran_request || ran_frame) {
		_update_particle_data_buffer();
	}
}

// The preprocess time and any time asked for by request_particles_process().
bool CPUParticles3D::_try_run_requested_time() {
	float longest = time == 0 ? pre_process_time : 0;
	longest = longest > _request_process_time ? longest : _request_process_time;
	longest = longest > _request_process_time_residual ? longest : _request_process_time_residual;
	const bool requested = longest > 0.0;

	if (requested) {
		// The speed scale would otherwise stretch the time asked for.
		const float kept_speed_scale = speed_scale;
		speed_scale = 1.0;
		if (time == 0) {
			_run_for(pre_process_time);
		}
		if (_request_process_time > 0.0) {
			emitting = true;
			_run_for(_request_process_time);
		}
		// The residual only ages the particles already out.
		if (_request_process_time_residual > 0.0) {
			emitting = false;
			_run_for(_request_process_time_residual);
		}
		speed_scale = kept_speed_scale;
	}

	_request_process_time = 0;
	_request_process_time_residual = 0;
	return requested;
}

void CPUParticles3D::_run_for(float in_duration) {
	const real_t frame_time = _fixed_frame_time();
	for (float left = in_duration; left > 0.0; left -= frame_time) {
		_particles_process(frame_time > left ? left : frame_time);
	}
}

// With a fixed frame rate, time is paid out in whole steps and the rest is carried over.
bool CPUParticles3D::_try_run_frame(double in_delta) {
	if (fixed_fps <= 0) {
		_particles_process(in_delta);
		return true;
	}

	const double frame_time = _fixed_frame_time();
	// A long frame is cut short, so a slow machine does not fall further behind.
	double left = frame_remainder + CLAMP(in_delta, 0.0, 0.1);
	bool ran = false;
	while (left >= frame_time) {
		_particles_process(frame_time);
		ran = true;
		left -= frame_time;
	}
	frame_remainder = left;
	return ran;
}

void CPUParticles3D::_advance_clock(double in_delta) {
	time += in_delta;
	if (time <= lifetime) {
		return;
	}

	time = Math::fmod(time, lifetime);
	cycle++;
	if (one_shot && cycle > 0) {
		set_emitting(false);
		notify_property_list_changed();
	}
}

void CPUParticles3D::_particles_process(double in_delta_arg) {
	Step step;
	step.delta = in_delta_arg * speed_scale;
	step.previous_time = time;
	_advance_clock(step.delta);
	if (!local_coords) {
		step.emission_transform = get_global_transform_interpolated();
	}

	bool any_alive = false;
	Particle *particle = particles.ptrw();
	for (int i = 0; i < particles.size(); i++) {
		if (_try_step_particle(particle[i], i, step)) {
			any_alive = true;
		}
	}

	if (!Math::is_equal_approx(time, 0.0) && active && !any_alive) {
		active = false;
		emit_signal(SCENE_NAME(finished));
	}
}

// False for a particle that is waiting to be emitted.
bool CPUParticles3D::_try_step_particle(Particle &io_particle, int in_index, const Step &in_step) {
	if (!emitting && !io_particle.active) {
		return false;
	}

	double delta = in_step.delta;
	double since_restart = 0.0;
	const bool due = _is_due_in_step(in_index, in_step, since_restart);
	if (due && fractional_delta) {
		delta = since_restart;
	}

	float life_ratio = 0.0;
	if (due || io_particle.time * (1.0 - explosiveness_ratio) > io_particle.lifetime) {
		if (!emitting) {
			io_particle.active = false;
			return false;
		}
		_emit_particle(io_particle, in_index, in_step);
	} else if (!io_particle.active) {
		return false;
	} else if (io_particle.time > io_particle.lifetime) {
		io_particle.active = false;
		life_ratio = 1.0;
	} else {
		io_particle.time += delta;
		io_particle.custom[1] = io_particle.time / lifetime;
		life_ratio = io_particle.time / io_particle.lifetime;
		_move_particle(io_particle, life_ratio, delta, in_step.emission_transform.origin);
	}

	_color_particle(io_particle, life_ratio);
	_orient_particle(io_particle);
	_scale_particle(io_particle, life_ratio);
	if (particle_flags[PARTICLE_FLAG_DISABLE_Z]) {
		_flatten(io_particle.velocity, io_particle.transform.origin);
	}
	io_particle.transform.origin += io_particle.velocity * delta;
	return true;
}

// The moment in each cycle when a particle is emitted again.
double CPUParticles3D::_restart_time(int in_index) const {
	const int count = particles.size();
	double phase = double(in_index) / double(count);

	if (randomness_ratio > 0.0) {
		// A slot the clock has not reached yet keeps the offset of the cycle before.
		uint32_t draw = cycle;
		if (phase >= time / lifetime) {
			draw -= uint32_t(1);
		}
		draw = draw * uint32_t(count) + uint32_t(in_index);
		const double offset = double(_particle_hash(draw) % uint32_t(65536)) / 65536.0;
		phase += randomness_ratio * offset * 1.0 / double(count);
	}

	phase *= (1.0 - explosiveness_ratio);
	return phase * lifetime;
}

// Whether the restart moment falls inside this step. The step that wraps around the end
// of the lifetime covers both ends of the cycle.
bool CPUParticles3D::_is_due_in_step(int in_index, const Step &in_step, double &out_since) const {
	const double restart_time = _restart_time(in_index);
	if (time > in_step.previous_time) {
		out_since = time - restart_time;
		// The previous time is included, so particles leave on the very first step.
		return restart_time >= in_step.previous_time && restart_time < time;
	}

	if (in_step.delta > 0.0) {
		if (restart_time >= in_step.previous_time) {
			out_since = lifetime - restart_time + time;
			return true;
		}
		out_since = time - restart_time;
		return restart_time < time;
	}
	return false;
}

/* Emission. */

// Every draw below comes from the particle's own seed, so the order of the calls is part
// of how a saved seed looks.
void CPUParticles3D::_emit_particle(Particle &io_particle, int in_index, const Step &in_step) {
	io_particle.active = true;
	_draw_traits(io_particle, in_index);
	io_particle.velocity = particle_flags[PARTICLE_FLAG_DISABLE_Z] ? _random_planar_velocity() : _random_cone_velocity();

	const real_t angle_curve = _sample_or_default(curve_parameters[PARAM_ANGLE], 0.0);
	io_particle.custom[0] = Math::deg_to_rad(angle_curve * _param_between(PARAM_ANGLE, io_particle.angle_rand));
	io_particle.custom[1] = 0.0; // Phase.
	io_particle.custom[2] = _sample_or_default(curve_parameters[PARAM_ANIM_OFFSET], 0.0) * _param_between(PARAM_ANIM_OFFSET, io_particle.anim_offset_rand);
	io_particle.custom[3] = (1.0 - rng->randf() * lifetime_randomness);
	io_particle.transform = Transform3D();
	io_particle.time = 0;
	io_particle.lifetime = lifetime * io_particle.custom[3];
	io_particle.base_color = Color(1, 1, 1, 1);

	_place_on_shape(io_particle);
	if (!local_coords) {
		io_particle.velocity = in_step.emission_transform.basis.xform(io_particle.velocity);
		io_particle.transform = in_step.emission_transform * io_particle.transform;
	}
	if (particle_flags[PARTICLE_FLAG_DISABLE_Z]) {
		_flatten(io_particle.velocity, io_particle.transform.origin);
	}
}

void CPUParticles3D::_draw_traits(Particle &io_particle, int in_index) {
	io_particle.seed = seed + uint32_t(1) + in_index + cycle * get_amount();
	rng->set_seed(io_particle.seed);
	io_particle.angle_rand = rng->randf();
	io_particle.scale_rand = rng->randf();
	io_particle.hue_rot_rand = rng->randf();
	io_particle.anim_offset_rand = rng->randf();
	io_particle.start_color_rand = color_initial_ramp.is_valid() ? color_initial_ramp->get_color_at_offset(rng->randf()) : Color(1, 1, 1, 1);
}

Vector3 CPUParticles3D::_random_planar_velocity() {
	const real_t angle = Math::atan2(direction.y, direction.x) + Math::deg_to_rad((rng->randf() * 2.0 - 1.0) * spread);
	const Vector3 heading(Math::cos(angle), Math::sin(angle), 0.0);
	return heading * _param_between(PARAM_INITIAL_LINEAR_VELOCITY, rng->randf());
}

// A random heading inside the spread cone. Flatness narrows the cone's height.
Vector3 CPUParticles3D::_random_cone_velocity() {
	const real_t yaw = Math::deg_to_rad((rng->randf() * (real_t)2.0 - (real_t)1.0) * spread);
	const real_t pitch = Math::deg_to_rad((rng->randf() * (real_t)2.0 - (real_t)1.0) * ((real_t)1.0 - flatness) * spread);
	const Vector3 local(Math::sin(yaw) * Math::cos(pitch), Math::sin(pitch), Math::cos(yaw) * Math::cos(pitch));

	const Vector3 forward = direction.length_squared() > 0 ? direction.normalized() : Vector3(0, 0, 1);
	Vector3 right = Vector3(0.0, 1.0, 0.0).cross(forward);
	if (right.length_squared() < 0.00000001f) {
		right = Vector3(0.0, 0.0, 1.0);
	}
	right.normalize();
	const Vector3 up = right.cross(forward);

	const Vector3 heading = right * local.x + up * local.y + forward * local.z;
	return heading * _param_between(PARAM_INITIAL_LINEAR_VELOCITY, rng->randf());
}

void CPUParticles3D::_place_on_shape(Particle &io_particle) {
	Vector3 &origin = io_particle.transform.origin;
	switch (emission_shape) {
		case EMISSION_SHAPE_SPHERE: {
			const Vector3 surface = _random_sphere_point();
			origin = Vector3().lerp(surface, rng->randf());
		} break;
		case EMISSION_SHAPE_SPHERE_SURFACE: {
			origin = _random_sphere_point();
		} break;
		case EMISSION_SHAPE_BOX: {
			origin = Vector3(rng->randf() * 2.0 - 1.0, rng->randf() * 2.0 - 1.0, rng->randf() * 2.0 - 1.0) * emission_box_extents;
		} break;
		case EMISSION_SHAPE_POINTS:
		case EMISSION_SHAPE_DIRECTED_POINTS: {
			_place_on_points(io_particle);
		} break;
		case EMISSION_SHAPE_RING: {
			origin = _random_ring_point();
		} break;
		case EMISSION_SHAPE_POINT:
		case EMISSION_SHAPE_MAX:
			break;
	}
}

Vector3 CPUParticles3D::_random_sphere_point() {
	const real_t height = 2.0 * rng->randf() - 1.0;
	const real_t angle = Math::TAU * rng->randf();
	const real_t radius = emission_sphere_radius * Math::sqrt(1.0 - height * height);
	return Vector3(radius * Math::cos(angle), radius * Math::sin(angle), emission_sphere_radius * height);
}

// The point is picked with the global generator, not the particle's own.
void CPUParticles3D::_place_on_points(Particle &io_particle) {
	const int count = emission_points.size();
	if (count == 0) {
		return;
	}

	const int picked = Math::rand() % count;
	io_particle.transform.origin = emission_points.get(picked);

	if (emission_shape == EMISSION_SHAPE_DIRECTED_POINTS && emission_normals.size() == count) {
		const Vector3 normal = emission_normals.get(picked);
		io_particle.velocity = particle_flags[PARTICLE_FLAG_DISABLE_Z] ? _turned_in_plane(io_particle.velocity, normal) : _turned_in_space(io_particle.velocity, normal);
	}
	if (emission_colors.size() == count) {
		io_particle.base_color = emission_colors.get(picked);
	}
}

// A point in the ring, or in the cone frustum when the cone angle narrows one end.
Vector3 CPUParticles3D::_random_ring_point() {
	const real_t outer = MAX(0.001, emission_ring_radius);
	const real_t inner = emission_ring_inner_radius;
	const real_t top = MAX(outer - Math::tan(Math::deg_to_rad(90.0 - emission_ring_cone_angle)) * emission_ring_height, 0.0);

	// Heights are skewed toward the wider end, which has more room.
	real_t along = rng->randf();
	const real_t skew = MAX(MIN(outer, top) / MAX(outer, top), 0.5);
	along = outer < top ? Math::pow(along, skew) : 1.0 - Math::pow(along, skew);

	const real_t angle = rng->randf() * Math::TAU;
	real_t radius = Math::sqrt(rng->randf() * (outer * outer - inner * inner) + inner * inner);
	radius = Math::lerp(radius, radius * (top / outer), along);

	const Vector3 axis = emission_ring_axis == Vector3(0.0, 0.0, 0.0) ? Vector3(0.0, 0.0, 1.0) : emission_ring_axis.normalized();
	const Vector3 not_parallel = axis.abs() == Vector3(1.0, 0.0, 0.0) ? Vector3(0.0, 1.0, 0.0) : Vector3(1.0, 0.0, 0.0);
	Vector3 outward = not_parallel.cross(axis).normalized();
	outward.rotate(axis, angle);
	outward = outward.normalized();
	return outward * radius + (along * emission_ring_height - emission_ring_height / 2.0) * axis;
}

/* Motion and looks. */

void CPUParticles3D::_move_particle(Particle &io_particle, float in_life_ratio, double in_delta, const Vector3 &in_emitter_origin) {
	const bool planar = particle_flags[PARTICLE_FLAG_DISABLE_Z];
	Vector3 position = io_particle.transform.origin;
	if (planar) {
		position.z = 0.0;
	}
	const Vector3 from_emitter = position - in_emitter_origin;

	uint32_t draws = io_particle.seed;
	io_particle.velocity += _force_on(io_particle, in_life_ratio, from_emitter, draws) * in_delta;

	if (planar) {
		const real_t turns = _sample_or_default(curve_parameters[PARAM_ORBIT_VELOCITY], in_life_ratio) * _param_between(PARAM_ORBIT_VELOCITY, _particle_random(draws));
		if (turns != 0.0) {
			_orbit_emitter(io_particle.transform.origin, from_emitter, turns * in_delta * Math::TAU);
		}
	}

	// A velocity curve sets the speed outright.
	const Ref<Curve> &speed_curve = curve_parameters[PARAM_INITIAL_LINEAR_VELOCITY];
	if (speed_curve.is_valid()) {
		io_particle.velocity = io_particle.velocity.normalized() * speed_curve->sample(in_life_ratio);
	}

	_damp_velocity(io_particle, in_life_ratio, in_delta, draws);
	_spin_particle(io_particle, in_life_ratio, draws);
}

// Gravity plus the linear, radial and tangential accelerations.
Vector3 CPUParticles3D::_force_on(const Particle &in_particle, float in_life_ratio, const Vector3 &in_from_emitter, uint32_t &io_draws) const {
	Vector3 force = gravity;
	const Vector3 &velocity = in_particle.velocity;
	if (velocity.length() > 0.0f) {
		force += velocity.normalized() * _sample_or_default(curve_parameters[PARAM_LINEAR_ACCEL], in_life_ratio) * _param_between(PARAM_LINEAR_ACCEL, _particle_random(io_draws));
	}
	if (in_from_emitter.length() > 0.0f) {
		force += in_from_emitter.normalized() * _sample_or_default(curve_parameters[PARAM_RADIAL_ACCEL], in_life_ratio) * _param_between(PARAM_RADIAL_ACCEL, _particle_random(io_draws));
	}

	const Ref<Curve> &tangential = curve_parameters[PARAM_TANGENTIAL_ACCEL];
	if (particle_flags[PARTICLE_FLAG_DISABLE_Z]) {
		const Vector2 swapped(in_from_emitter.y, in_from_emitter.x);
		if (swapped.length() > 0.0f) {
			const Vector2 sideways = (swapped * Vector2(-1.0, 1.0)).normalized();
			force += Vector3(sideways.x, sideways.y, 0.0f) * (_sample_or_default(tangential, in_life_ratio) * _param_between(PARAM_TANGENTIAL_ACCEL, _particle_random(io_draws)));
		}
	} else {
		const Vector3 sideways = in_from_emitter.normalized().cross(gravity.normalized());
		if (sideways.length() > 0.0f) {
			force += sideways.normalized() * (_sample_or_default(tangential, in_life_ratio) * _param_between(PARAM_TANGENTIAL_ACCEL, _particle_random(io_draws)));
		}
	}
	return force;
}

void CPUParticles3D::_damp_velocity(Particle &io_particle, float in_life_ratio, double in_delta, uint32_t &io_draws) const {
	const real_t curve = _sample_or_default(curve_parameters[PARAM_DAMPING], in_life_ratio);
	if (parameters_max[PARAM_DAMPING] + curve > 0.0) {
		real_t speed = io_particle.velocity.length();
		const real_t damping = curve * _param_between(PARAM_DAMPING, _particle_random(io_draws));
		speed -= damping * in_delta;
		io_particle.velocity = speed < 0.0 ? Vector3() : io_particle.velocity.normalized() * speed;
	}
}

// The angle, and the animation offset that plays over the particle's life.
void CPUParticles3D::_spin_particle(Particle &io_particle, float in_life_ratio, uint32_t &io_draws) const {
	real_t angle = _sample_or_default(curve_parameters[PARAM_ANGLE], in_life_ratio) * _param_between(PARAM_ANGLE, io_particle.angle_rand);
	angle += io_particle.custom[1] * lifetime * _sample_or_default(curve_parameters[PARAM_ANGULAR_VELOCITY], in_life_ratio) * _param_between(PARAM_ANGULAR_VELOCITY, _particle_random(io_draws));
	io_particle.custom[0] = Math::deg_to_rad(angle);

	const real_t offset = _sample_or_default(curve_parameters[PARAM_ANIM_OFFSET], in_life_ratio) * _param_between(PARAM_ANIM_OFFSET, io_particle.anim_offset_rand);
	io_particle.custom[2] = offset + in_life_ratio * _sample_or_default(curve_parameters[PARAM_ANIM_SPEED], in_life_ratio) * _param_between(PARAM_ANIM_SPEED, _particle_random(io_draws));
}

void CPUParticles3D::_color_particle(Particle &io_particle, float in_life_ratio) const {
	const real_t hue = _sample_or_default(curve_parameters[PARAM_HUE_VARIATION], in_life_ratio, 0.0) * Math::TAU * _param_between(PARAM_HUE_VARIATION, io_particle.hue_rot_rand);
	const Color shade = color_ramp.is_valid() ? color_ramp->get_color_at_offset(in_life_ratio) * color : color;
	const Vector3 turned = _hue_rotation(hue).xform_inv(Vector3(shade.r, shade.g, shade.b));
	io_particle.color = Color(turned.x, turned.y, turned.z, shade.a) * (io_particle.base_color * io_particle.start_color_rand);
}

void CPUParticles3D::_orient_particle(Particle &io_particle) const {
	if (particle_flags[PARTICLE_FLAG_DISABLE_Z]) {
		_orient_in_plane(io_particle);
		return;
	}

	Basis &basis = io_particle.transform.basis;
	if (particle_flags[PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY]) {
		_align_y_to(basis, io_particle.velocity);
	} else {
		basis.orthonormalize();
	}
	// Turning about Y replaces whatever the alignment above set.
	if (particle_flags[PARTICLE_FLAG_ROTATE_Y]) {
		basis = Basis(Vector3(0, 1, 0), io_particle.custom[0]);
	}
}

void CPUParticles3D::_orient_in_plane(Particle &io_particle) const {
	Basis &basis = io_particle.transform.basis;
	if (particle_flags[PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY]) {
		if (io_particle.velocity.length() > 0.0f) {
			basis.set_column(1, io_particle.velocity.normalized());
		}
		basis.set_column(0, basis.get_column(1).cross(basis.get_column(2)).normalized());
	} else {
		const real_t angle = io_particle.custom[0];
		basis.set_column(0, Vector3(Math::cos(angle), -Math::sin(angle), 0.0));
		basis.set_column(1, Vector3(Math::sin(angle), Math::cos(angle), 0.0));
	}
	basis.set_column(2, Vector3(0, 0, 1));
}

Vector3 CPUParticles3D::_scale_over_life(float in_life_ratio) const {
	if (split_scale) {
		return Vector3(_sample_or_default(scale_curve_x, in_life_ratio), _sample_or_default(scale_curve_y, in_life_ratio), _sample_or_default(scale_curve_z, in_life_ratio));
	}
	const real_t uniform = _sample_or_default(curve_parameters[PARAM_SCALE], in_life_ratio);
	return Vector3(uniform, uniform, uniform);
}

void CPUParticles3D::_scale_particle(Particle &io_particle, float in_life_ratio) const {
	Basis &basis = io_particle.transform.basis;
	basis = basis.orthonormalized();

	Vector3 scale = _scale_over_life(in_life_ratio) * _param_between(PARAM_SCALE, io_particle.scale_rand);
	for (int axis = 0; axis < 3; axis++) {
		// A zero scale would leave a basis that cannot be inverted.
		if (scale[axis] < CMP_EPSILON) {
			scale[axis] = CMP_EPSILON;
		}
	}
	basis.scale(scale);
}

/* Upload. */

// A dead particle gets a zero transform, which hides it.
void CPUParticles3D::_write_transform(const Particle &in_particle, float *out_floats) const {
	if (!in_particle.active) {
		memset(out_floats, 0, sizeof(float) * PARTICLE_TRANSFORM_FLOATS);
		return;
	}

	const Transform3D shown = local_coords ? in_particle.transform : inv_emission_transform * in_particle.transform;
	for (int row = 0; row < 3; row++) {
		out_floats[row * 4 + 0] = shown.basis.rows[row][0];
		out_floats[row * 4 + 1] = shown.basis.rows[row][1];
		out_floats[row * 4 + 2] = shown.basis.rows[row][2];
		out_floats[row * 4 + 3] = shown.origin[row];
	}
}

// False when there is no viewport to take the camera from.
bool CPUParticles3D::_try_sort_draw_order() {
	if (draw_order == DRAW_ORDER_INDEX) {
		return true;
	}

	int *order = particle_order.ptrw();
	const int count = particles.size();
	for (int i = 0; i < count; i++) {
		order[i] = i;
	}

	if (draw_order == DRAW_ORDER_LIFETIME) {
		SortArray<int, SortLifetime> sorter;
		sorter.compare.particles = particles.ptr();
		sorter.sort(order, count);
		return true;
	}

	RETURN_VALUE_IF_NULL(get_viewport(), false);
	const Camera3D *camera = get_viewport()->get_camera_3d();
	if (camera) {
		// This is the stage's camera, so the editor view can sort differently.
		const Vector3 toward_viewer = camera->get_global_transform().basis.get_column(2);
		SortArray<int, SortAxis> sorter;
		sorter.compare.particles = particles.ptr();
		sorter.compare.axis = local_coords ? inv_emission_transform.xform(toward_viewer).normalized() : toward_viewer.normalized();
		sorter.sort(order, count);
	}
	return true;
}

void CPUParticles3D::_update_particle_data_buffer() {
	MutexLock lock(update_mutex);
	if (!_try_sort_draw_order()) {
		return;
	}

	const int *order = draw_order == DRAW_ORDER_INDEX ? nullptr : particle_order.ptr();
	float *out = particle_data.ptrw();
	for (int i = 0; i < particles.size(); i++, out += PARTICLE_INSTANCE_FLOATS) {
		const Particle &particle = particles[order ? order[i] : i];
		_write_transform(particle, out);

		float *tint = out + PARTICLE_TRANSFORM_FLOATS;
		tint[0] = particle.color.r;
		tint[1] = particle.color.g;
		tint[2] = particle.color.b;
		tint[3] = particle.color.a;
		for (int c = 0; c < 4; c++) {
			tint[4 + c] = particle.custom[c];
		}
	}

	can_update.set();
}

void CPUParticles3D::_set_redraw(bool in_redraw) {
	if (redraw == in_redraw) {
		return;
	}
	redraw = in_redraw;

	MutexLock lock(update_mutex);
	const Callable upload = member_callable(this, &CPUParticles3D::_update_render_thread);
	if (redraw) {
		RS::get_singleton()->connect("frame_pre_draw", upload);
	} else if (RS::get_singleton()->is_connected("frame_pre_draw", upload)) {
		RS::get_singleton()->disconnect("frame_pre_draw", upload);
	}
	RS::get_singleton()->instance_geometry_set_flag(get_instance(), RenderingSystemEnums::INSTANCE_FLAG_DRAW_NEXT_FRAME_IF_VISIBLE, redraw);
	RS::get_singleton()->multimesh_set_visible_instances(multimesh, redraw ? -1 : 0);
}

void CPUParticles3D::_update_render_thread() {
	MutexLock lock(update_mutex);
	if (can_update.is_set()) {
		RS::get_singleton()->multimesh_set_buffer(multimesh, particle_data);
		can_update.clear();
	}
}

void CPUParticles3D::_follow_transform() {
	const Transform3D global_transform = get_global_transform();
	if (unlikely(global_transform.basis.determinant() == 0)) {
		return;
	}
	inv_emission_transform = global_transform.affine_inverse();
	if (local_coords) {
		return;
	}

	// World space particles stay put, so their places relative to this entity change.
	float *out = particle_data.ptrw();
	for (int i = 0; i < particles.size(); i++, out += PARTICLE_INSTANCE_FLOATS) {
		_write_transform(particles[i], out);
	}
	can_update.set();
}

void CPUParticles3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			set_internal_frame_enabled(emitting);
			_run_first_frame();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_set_redraw(false);
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_run_first_frame();
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			_update_internal();
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			_follow_transform();
		} break;
	}
}

void CPUParticles3D::_copy_param(const Ref<ParticleProcessMaterial> &in_material, Parameter in_param) {
	const ParticleProcessMaterial::Parameter source = ParticleProcessMaterial::Parameter(in_param);
	set_param_min(in_param, in_material->get_param_min(source));
	const Ref<CurveTexture> texture = in_material->get_param_texture(source);
	if (texture.is_valid()) {
		set_param_curve(in_param, texture->get_curve());
	}
	set_param_max(in_param, in_material->get_param_max(source));
}

void CPUParticles3D::_copy_looks(const Ref<ParticleProcessMaterial> &in_material) {
	set_color(in_material->get_color());
	const Ref<GradientTexture1D> over_life = in_material->get_color_ramp();
	if (over_life.is_valid()) {
		set_color_ramp(over_life->get_gradient());
	}
	const Ref<GradientTexture1D> at_start = in_material->get_color_initial_ramp();
	if (at_start.is_valid()) {
		set_color_initial_ramp(at_start->get_gradient());
	}

	static_assert(int(PARTICLE_FLAG_DISABLE_Z) == int(ParticleProcessMaterial::PARTICLE_FLAG_DISABLE_Z));
	for (int flag = 0; flag < PARTICLE_FLAG_MAX; flag++) {
		set_particle_flag(ParticleFlags(flag), in_material->get_particle_flag(ParticleProcessMaterial::ParticleFlags(flag)));
	}
}

void CPUParticles3D::_copy_emission(const Ref<ParticleProcessMaterial> &in_material) {
	set_emission_shape(EmissionShape(in_material->get_emission_shape()));
	set_emission_sphere_radius(in_material->get_emission_sphere_radius());
	set_emission_box_extents(in_material->get_emission_box_extents());
	set_emission_ring_height(in_material->get_emission_ring_height());
	set_emission_ring_radius(in_material->get_emission_ring_radius());
	set_emission_ring_inner_radius(in_material->get_emission_ring_inner_radius());
	set_emission_ring_cone_angle(in_material->get_emission_ring_cone_angle());
}

void CPUParticles3D::_copy_material(const Ref<ParticleProcessMaterial> &in_material) {
	set_direction(in_material->get_direction());
	set_spread(in_material->get_spread());
	set_flatness(in_material->get_flatness());
	_copy_looks(in_material);
	_copy_emission(in_material);

	const Ref<CurveXYZTexture> per_axis = in_material->get_param_texture(ParticleProcessMaterial::PARAM_SCALE);
	if (per_axis.is_valid()) {
		split_scale = true;
		scale_curve_x = per_axis->get_curve_x();
		scale_curve_y = per_axis->get_curve_y();
		scale_curve_z = per_axis->get_curve_z();
	}

	set_gravity(in_material->get_gravity());
	set_lifetime_randomness(in_material->get_lifetime_randomness());

	// The process material lists the same parameters first, in the same order.
	static_assert(int(PARAM_ANIM_OFFSET) == int(ParticleProcessMaterial::PARAM_ANIM_OFFSET));
	for (int param = 0; param < PARAM_MAX; param++) {
		_copy_param(in_material, Parameter(param));
	}
}

void CPUParticles3D::convert_from_particles(Entity *in_particles) {
	GPUParticles3D *source = Object::cast_to<GPUParticles3D>(in_particles);
	RETURN_IF_NULL_MSG(source, "Only GPUParticles3D nodes can be converted to CPUParticles3D.");

	set_emitting(source->is_emitting());
	set_amount(source->get_amount());
	set_lifetime(source->get_lifetime());
	set_one_shot(source->get_one_shot());
	set_pre_process_time(source->get_pre_process_time());
	set_explosiveness_ratio(source->get_explosiveness_ratio());
	set_randomness_ratio(source->get_randomness_ratio());
	set_visibility_aabb(source->get_visibility_aabb());
	set_use_local_coordinates(source->get_use_local_coordinates());
	set_fixed_fps(source->get_fixed_fps());
	set_fractional_delta(source->get_fractional_delta());
	set_speed_scale(source->get_speed_scale());
	// The CPU list has no reverse lifetime order, so the values after Lifetime differ.
	const bool by_depth = source->get_draw_order() == GPUParticles3D::DRAW_ORDER_VIEW_DEPTH;
	set_draw_order(by_depth ? DRAW_ORDER_VIEW_DEPTH : DrawOrder(MIN(int(source->get_draw_order()), int(DRAW_ORDER_LIFETIME))));
	set_mesh(source->get_draw_pass_mesh(0));

	const Ref<ParticleProcessMaterial> material = source->get_process_material();
	if (material.is_valid()) {
		_copy_material(material);
	}
}

void CPUParticles3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_emitting", "emitting"), &CPUParticles3D::set_emitting);
	ClassRegistry::bind_method(D_METHOD("set_amount", "amount"), &CPUParticles3D::set_amount);
	ClassRegistry::bind_method(D_METHOD("set_lifetime", "secs"), &CPUParticles3D::set_lifetime);
	ClassRegistry::bind_method(D_METHOD("set_one_shot", "enable"), &CPUParticles3D::set_one_shot);
	ClassRegistry::bind_method(D_METHOD("set_pre_process_time", "secs"), &CPUParticles3D::set_pre_process_time);
	ClassRegistry::bind_method(D_METHOD("set_explosiveness_ratio", "ratio"), &CPUParticles3D::set_explosiveness_ratio);
	ClassRegistry::bind_method(D_METHOD("set_randomness_ratio", "ratio"), &CPUParticles3D::set_randomness_ratio);
	ClassRegistry::bind_method(D_METHOD("set_visibility_aabb", "aabb"), &CPUParticles3D::set_visibility_aabb);
	ClassRegistry::bind_method(D_METHOD("set_lifetime_randomness", "random"), &CPUParticles3D::set_lifetime_randomness);
	ClassRegistry::bind_method(D_METHOD("set_use_local_coordinates", "enable"), &CPUParticles3D::set_use_local_coordinates);
	ClassRegistry::bind_method(D_METHOD("set_fixed_fps", "fps"), &CPUParticles3D::set_fixed_fps);
	ClassRegistry::bind_method(D_METHOD("set_fractional_delta", "enable"), &CPUParticles3D::set_fractional_delta);
	ClassRegistry::bind_method(D_METHOD("set_speed_scale", "scale"), &CPUParticles3D::set_speed_scale);

	ClassRegistry::bind_method(D_METHOD("is_emitting"), &CPUParticles3D::is_emitting);
	ClassRegistry::bind_method(D_METHOD("get_amount"), &CPUParticles3D::get_amount);
	ClassRegistry::bind_method(D_METHOD("get_lifetime"), &CPUParticles3D::get_lifetime);
	ClassRegistry::bind_method(D_METHOD("get_one_shot"), &CPUParticles3D::get_one_shot);
	ClassRegistry::bind_method(D_METHOD("get_pre_process_time"), &CPUParticles3D::get_pre_process_time);
	ClassRegistry::bind_method(D_METHOD("get_explosiveness_ratio"), &CPUParticles3D::get_explosiveness_ratio);
	ClassRegistry::bind_method(D_METHOD("get_randomness_ratio"), &CPUParticles3D::get_randomness_ratio);
	ClassRegistry::bind_method(D_METHOD("get_visibility_aabb"), &CPUParticles3D::get_visibility_aabb);
	ClassRegistry::bind_method(D_METHOD("get_lifetime_randomness"), &CPUParticles3D::get_lifetime_randomness);
	ClassRegistry::bind_method(D_METHOD("get_use_local_coordinates"), &CPUParticles3D::get_use_local_coordinates);
	ClassRegistry::bind_method(D_METHOD("get_fixed_fps"), &CPUParticles3D::get_fixed_fps);
	ClassRegistry::bind_method(D_METHOD("get_fractional_delta"), &CPUParticles3D::get_fractional_delta);
	ClassRegistry::bind_method(D_METHOD("get_speed_scale"), &CPUParticles3D::get_speed_scale);

	ClassRegistry::bind_method(D_METHOD("set_draw_order", "order"), &CPUParticles3D::set_draw_order);

	ClassRegistry::bind_method(D_METHOD("get_draw_order"), &CPUParticles3D::get_draw_order);

	ClassRegistry::bind_method(D_METHOD("set_mesh", "mesh"), &CPUParticles3D::set_mesh);
	ClassRegistry::bind_method(D_METHOD("get_mesh"), &CPUParticles3D::get_mesh);

	ClassRegistry::bind_method(D_METHOD("set_use_fixed_seed", "use_fixed_seed"), &CPUParticles3D::set_use_fixed_seed);
	ClassRegistry::bind_method(D_METHOD("get_use_fixed_seed"), &CPUParticles3D::get_use_fixed_seed);

	ClassRegistry::bind_method(D_METHOD("set_seed", "seed"), &CPUParticles3D::set_seed);
	ClassRegistry::bind_method(D_METHOD("get_seed"), &CPUParticles3D::get_seed);

	ClassRegistry::bind_method(D_METHOD("restart", "keep_seed"), &CPUParticles3D::restart, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("request_particles_process", "process_time", "process_time_residual"), &CPUParticles3D::request_particles_process, DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("capture_aabb"), &CPUParticles3D::capture_aabb);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "emitting", PROPERTY_HINT_ONESHOT), "set_emitting", "is_emitting");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "amount", PROPERTY_HINT_RANGE, "1,1000000,1,exp"), "set_amount", "get_amount"); // FIXME: Evaluate support for `exp` in integer properties, or remove this.
	ADD_GROUP("Time", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lifetime", PROPERTY_HINT_RANGE, "0.01,600.0,0.01,or_greater,exp,suffix:s"), "set_lifetime", "get_lifetime");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "one_shot"), "set_one_shot", "get_one_shot");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "preprocess", PROPERTY_HINT_RANGE, "0.00,10.0,0.01,or_greater,exp,suffix:s"), "set_pre_process_time", "get_pre_process_time");

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed_scale", PROPERTY_HINT_RANGE, "0,64,0.01"), "set_speed_scale", "get_speed_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "explosiveness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_explosiveness_ratio", "get_explosiveness_ratio");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "randomness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_randomness_ratio", "get_randomness_ratio");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_fixed_seed"), "set_use_fixed_seed", "get_use_fixed_seed");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed", PROPERTY_HINT_RANGE, "0," + itos(UINT32_MAX) + ",1"), "set_seed", "get_seed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lifetime_randomness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_lifetime_randomness", "get_lifetime_randomness");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "fixed_fps", PROPERTY_HINT_RANGE, "0,1000,1,suffix:FPS"), "set_fixed_fps", "get_fixed_fps");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "fract_delta"), "set_fractional_delta", "get_fractional_delta");
	ADD_GROUP("Drawing", "");
	ADD_PROPERTY(PropertyInfo(Variant::AABB, "visibility_aabb", PROPERTY_HINT_NONE, "suffix:m"), "set_visibility_aabb", "get_visibility_aabb");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "local_coords"), "set_use_local_coordinates", "get_use_local_coordinates");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "draw_order", PROPERTY_HINT_ENUM, "Index,Lifetime,View Depth"), "set_draw_order", "get_draw_order");
	// Specify all types for explicit ordering in the inspector,
	// but list generic Mesh last to allow extended types to show up at the end.
	// Keep the order in sync with MeshInstance3D's `mesh` property,
	// with the exception of moving QuadMesh to the beginning so that it's automatically instanced on node creation.
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "mesh", PROPERTY_HINT_RESOURCE_TYPE, "QuadMesh,BoxMesh,SphereMesh,CapsuleMesh,CylinderMesh,PrismMesh,TorusMesh,PlaneMesh,TextMesh,RibbonTrailMesh,TubeTrailMesh,PointMesh,ArrayMesh,ImmediateMesh,PlaceholderMesh,Mesh", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT), "set_mesh", "get_mesh");

	BIND_ENUM_VALUE(DRAW_ORDER_INDEX);
	BIND_ENUM_VALUE(DRAW_ORDER_LIFETIME);
	BIND_ENUM_VALUE(DRAW_ORDER_VIEW_DEPTH);

	ADD_PROPERTY_DEFAULT("seed", 0);

	////////////////////////////////

	ClassRegistry::bind_method(D_METHOD("set_direction", "direction"), &CPUParticles3D::set_direction);
	ClassRegistry::bind_method(D_METHOD("get_direction"), &CPUParticles3D::get_direction);

	ClassRegistry::bind_method(D_METHOD("set_spread", "degrees"), &CPUParticles3D::set_spread);
	ClassRegistry::bind_method(D_METHOD("get_spread"), &CPUParticles3D::get_spread);

	ClassRegistry::bind_method(D_METHOD("set_flatness", "amount"), &CPUParticles3D::set_flatness);
	ClassRegistry::bind_method(D_METHOD("get_flatness"), &CPUParticles3D::get_flatness);

	ClassRegistry::bind_method(D_METHOD("set_param_min", "param", "value"), &CPUParticles3D::set_param_min);
	ClassRegistry::bind_method(D_METHOD("get_param_min", "param"), &CPUParticles3D::get_param_min);

	ClassRegistry::bind_method(D_METHOD("set_param_max", "param", "value"), &CPUParticles3D::set_param_max);
	ClassRegistry::bind_method(D_METHOD("get_param_max", "param"), &CPUParticles3D::get_param_max);

	ClassRegistry::bind_method(D_METHOD("set_param_curve", "param", "curve"), &CPUParticles3D::set_param_curve);
	ClassRegistry::bind_method(D_METHOD("get_param_curve", "param"), &CPUParticles3D::get_param_curve);

	ClassRegistry::bind_method(D_METHOD("set_color", "color"), &CPUParticles3D::set_color);
	ClassRegistry::bind_method(D_METHOD("get_color"), &CPUParticles3D::get_color);

	ClassRegistry::bind_method(D_METHOD("set_color_ramp", "ramp"), &CPUParticles3D::set_color_ramp);
	ClassRegistry::bind_method(D_METHOD("get_color_ramp"), &CPUParticles3D::get_color_ramp);

	ClassRegistry::bind_method(D_METHOD("set_color_initial_ramp", "ramp"), &CPUParticles3D::set_color_initial_ramp);
	ClassRegistry::bind_method(D_METHOD("get_color_initial_ramp"), &CPUParticles3D::get_color_initial_ramp);

	ClassRegistry::bind_method(D_METHOD("set_particle_flag", "particle_flag", "enable"), &CPUParticles3D::set_particle_flag);
	ClassRegistry::bind_method(D_METHOD("get_particle_flag", "particle_flag"), &CPUParticles3D::get_particle_flag);

	ClassRegistry::bind_method(D_METHOD("set_emission_shape", "shape"), &CPUParticles3D::set_emission_shape);
	ClassRegistry::bind_method(D_METHOD("get_emission_shape"), &CPUParticles3D::get_emission_shape);

	ClassRegistry::bind_method(D_METHOD("set_emission_sphere_radius", "radius"), &CPUParticles3D::set_emission_sphere_radius);
	ClassRegistry::bind_method(D_METHOD("get_emission_sphere_radius"), &CPUParticles3D::get_emission_sphere_radius);

	ClassRegistry::bind_method(D_METHOD("set_emission_box_extents", "extents"), &CPUParticles3D::set_emission_box_extents);
	ClassRegistry::bind_method(D_METHOD("get_emission_box_extents"), &CPUParticles3D::get_emission_box_extents);

	ClassRegistry::bind_method(D_METHOD("set_emission_points", "array"), &CPUParticles3D::set_emission_points);
	ClassRegistry::bind_method(D_METHOD("get_emission_points"), &CPUParticles3D::get_emission_points);

	ClassRegistry::bind_method(D_METHOD("set_emission_normals", "array"), &CPUParticles3D::set_emission_normals);
	ClassRegistry::bind_method(D_METHOD("get_emission_normals"), &CPUParticles3D::get_emission_normals);

	ClassRegistry::bind_method(D_METHOD("set_emission_colors", "array"), &CPUParticles3D::set_emission_colors);
	ClassRegistry::bind_method(D_METHOD("get_emission_colors"), &CPUParticles3D::get_emission_colors);

	ClassRegistry::bind_method(D_METHOD("set_emission_ring_axis", "axis"), &CPUParticles3D::set_emission_ring_axis);
	ClassRegistry::bind_method(D_METHOD("get_emission_ring_axis"), &CPUParticles3D::get_emission_ring_axis);

	ClassRegistry::bind_method(D_METHOD("set_emission_ring_height", "height"), &CPUParticles3D::set_emission_ring_height);
	ClassRegistry::bind_method(D_METHOD("get_emission_ring_height"), &CPUParticles3D::get_emission_ring_height);

	ClassRegistry::bind_method(D_METHOD("set_emission_ring_radius", "radius"), &CPUParticles3D::set_emission_ring_radius);
	ClassRegistry::bind_method(D_METHOD("get_emission_ring_radius"), &CPUParticles3D::get_emission_ring_radius);

	ClassRegistry::bind_method(D_METHOD("set_emission_ring_inner_radius", "inner_radius"), &CPUParticles3D::set_emission_ring_inner_radius);
	ClassRegistry::bind_method(D_METHOD("get_emission_ring_inner_radius"), &CPUParticles3D::get_emission_ring_inner_radius);

	ClassRegistry::bind_method(D_METHOD("set_emission_ring_cone_angle", "cone_angle"), &CPUParticles3D::set_emission_ring_cone_angle);
	ClassRegistry::bind_method(D_METHOD("get_emission_ring_cone_angle"), &CPUParticles3D::get_emission_ring_cone_angle);

	ClassRegistry::bind_method(D_METHOD("get_gravity"), &CPUParticles3D::get_gravity);
	ClassRegistry::bind_method(D_METHOD("set_gravity", "accel_vec"), &CPUParticles3D::set_gravity);

	ClassRegistry::bind_method(D_METHOD("get_split_scale"), &CPUParticles3D::get_split_scale);
	ClassRegistry::bind_method(D_METHOD("set_split_scale", "split_scale"), &CPUParticles3D::set_split_scale);

	ClassRegistry::bind_method(D_METHOD("get_scale_curve_x"), &CPUParticles3D::get_scale_curve_x);
	ClassRegistry::bind_method(D_METHOD("set_scale_curve_x", "scale_curve"), &CPUParticles3D::set_scale_curve_x);

	ClassRegistry::bind_method(D_METHOD("get_scale_curve_y"), &CPUParticles3D::get_scale_curve_y);
	ClassRegistry::bind_method(D_METHOD("set_scale_curve_y", "scale_curve"), &CPUParticles3D::set_scale_curve_y);

	ClassRegistry::bind_method(D_METHOD("get_scale_curve_z"), &CPUParticles3D::get_scale_curve_z);
	ClassRegistry::bind_method(D_METHOD("set_scale_curve_z", "scale_curve"), &CPUParticles3D::set_scale_curve_z);

	ClassRegistry::bind_method(D_METHOD("convert_from_particles", "particles"), &CPUParticles3D::convert_from_particles);

	ADD_SIGNAL(MethodInfo("finished"));

	ADD_GROUP("Emission Shape", "emission_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "emission_shape", PROPERTY_HINT_ENUM, "Point,Sphere,Sphere Surface,Box,Points,Directed Points,Ring", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), "set_emission_shape", "get_emission_shape");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_sphere_radius", PROPERTY_HINT_RANGE, "0.01,128,0.01"), "set_emission_sphere_radius", "get_emission_sphere_radius");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "emission_box_extents"), "set_emission_box_extents", "get_emission_box_extents");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR3_ARRAY, "emission_points"), "set_emission_points", "get_emission_points");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR3_ARRAY, "emission_normals"), "set_emission_normals", "get_emission_normals");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_COLOR_ARRAY, "emission_colors"), "set_emission_colors", "get_emission_colors");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "emission_ring_axis"), "set_emission_ring_axis", "get_emission_ring_axis");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_ring_height", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater"), "set_emission_ring_height", "get_emission_ring_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_ring_radius", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater"), "set_emission_ring_radius", "get_emission_ring_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_ring_inner_radius", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater"), "set_emission_ring_inner_radius", "get_emission_ring_inner_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_ring_cone_angle", PROPERTY_HINT_RANGE, "0,90,0.01,degrees"), "set_emission_ring_cone_angle", "get_emission_ring_cone_angle");
	ADD_GROUP("Particle Flags", "particle_flag_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "particle_flag_align_y"), "set_particle_flag", "get_particle_flag", PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "particle_flag_rotate_y"), "set_particle_flag", "get_particle_flag", PARTICLE_FLAG_ROTATE_Y);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "particle_flag_disable_z"), "set_particle_flag", "get_particle_flag", PARTICLE_FLAG_DISABLE_Z);
	ADD_GROUP("Direction", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "direction"), "set_direction", "get_direction");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "spread", PROPERTY_HINT_RANGE, "0,180,0.01"), "set_spread", "get_spread");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "flatness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_flatness", "get_flatness");
	ADD_GROUP("Gravity", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "gravity"), "set_gravity", "get_gravity");
	ADD_GROUP("Initial Velocity", "initial_");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "initial_velocity_min", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater"), "set_param_min", "get_param_min", PARAM_INITIAL_LINEAR_VELOCITY);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "initial_velocity_max", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater"), "set_param_max", "get_param_max", PARAM_INITIAL_LINEAR_VELOCITY);
	ADD_GROUP("Angular Velocity", "angular_");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "angular_velocity_min", PROPERTY_HINT_RANGE, "-720,720,0.01,or_less,or_greater"), "set_param_min", "get_param_min", PARAM_ANGULAR_VELOCITY);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "angular_velocity_max", PROPERTY_HINT_RANGE, "-720,720,0.01,or_less,or_greater"), "set_param_max", "get_param_max", PARAM_ANGULAR_VELOCITY);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "angular_velocity_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_param_curve", "get_param_curve", PARAM_ANGULAR_VELOCITY);
	ADD_GROUP("Orbit Velocity", "orbit_");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "orbit_velocity_min", PROPERTY_HINT_RANGE, "-1000,1000,0.01,or_less,or_greater"), "set_param_min", "get_param_min", PARAM_ORBIT_VELOCITY);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "orbit_velocity_max", PROPERTY_HINT_RANGE, "-1000,1000,0.01,or_less,or_greater"), "set_param_max", "get_param_max", PARAM_ORBIT_VELOCITY);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "orbit_velocity_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_param_curve", "get_param_curve", PARAM_ORBIT_VELOCITY);
	ADD_GROUP("Linear Accel", "linear_");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "linear_accel_min", PROPERTY_HINT_RANGE, "-100,100,0.01,or_less,or_greater"), "set_param_min", "get_param_min", PARAM_LINEAR_ACCEL);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "linear_accel_max", PROPERTY_HINT_RANGE, "-100,100,0.01,or_less,or_greater"), "set_param_max", "get_param_max", PARAM_LINEAR_ACCEL);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "linear_accel_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_param_curve", "get_param_curve", PARAM_LINEAR_ACCEL);
	ADD_GROUP("Radial Accel", "radial_");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "radial_accel_min", PROPERTY_HINT_RANGE, "-100,100,0.01,or_less,or_greater"), "set_param_min", "get_param_min", PARAM_RADIAL_ACCEL);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "radial_accel_max", PROPERTY_HINT_RANGE, "-100,100,0.01,or_less,or_greater"), "set_param_max", "get_param_max", PARAM_RADIAL_ACCEL);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "radial_accel_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_param_curve", "get_param_curve", PARAM_RADIAL_ACCEL);
	ADD_GROUP("Tangential Accel", "tangential_");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "tangential_accel_min", PROPERTY_HINT_RANGE, "-100,100,0.01,or_less,or_greater"), "set_param_min", "get_param_min", PARAM_TANGENTIAL_ACCEL);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "tangential_accel_max", PROPERTY_HINT_RANGE, "-100,100,0.01,or_less,or_greater"), "set_param_max", "get_param_max", PARAM_TANGENTIAL_ACCEL);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "tangential_accel_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_param_curve", "get_param_curve", PARAM_TANGENTIAL_ACCEL);
	ADD_GROUP("Damping", "");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "damping_min", PROPERTY_HINT_RANGE, "0,100,0.001,or_greater"), "set_param_min", "get_param_min", PARAM_DAMPING);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "damping_max", PROPERTY_HINT_RANGE, "0,100,0.001,or_greater"), "set_param_max", "get_param_max", PARAM_DAMPING);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "damping_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_param_curve", "get_param_curve", PARAM_DAMPING);
	ADD_GROUP("Angle", "");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "angle_min", PROPERTY_HINT_RANGE, "-720,720,0.1,or_less,or_greater,degrees"), "set_param_min", "get_param_min", PARAM_ANGLE);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "angle_max", PROPERTY_HINT_RANGE, "-720,720,0.1,or_less,or_greater,degrees"), "set_param_max", "get_param_max", PARAM_ANGLE);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "angle_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_param_curve", "get_param_curve", PARAM_ANGLE);
	ADD_GROUP("Scale", "");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "scale_amount_min", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater"), "set_param_min", "get_param_min", PARAM_SCALE);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "scale_amount_max", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater"), "set_param_max", "get_param_max", PARAM_SCALE);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "scale_amount_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_param_curve", "get_param_curve", PARAM_SCALE);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "split_scale"), "set_split_scale", "get_split_scale");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "scale_curve_x", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_scale_curve_x", "get_scale_curve_x");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "scale_curve_y", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_scale_curve_y", "get_scale_curve_y");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "scale_curve_z", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_scale_curve_z", "get_scale_curve_z");
	ADD_GROUP("Color", "");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color"), "set_color", "get_color");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "color_ramp", PROPERTY_HINT_RESOURCE_TYPE, Gradient::get_static_class_name()), "set_color_ramp", "get_color_ramp");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "color_initial_ramp", PROPERTY_HINT_RESOURCE_TYPE, Gradient::get_static_class_name()), "set_color_initial_ramp", "get_color_initial_ramp");

	ADD_GROUP("Hue Variation", "hue_");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "hue_variation_min", PROPERTY_HINT_RANGE, "-1,1,0.01"), "set_param_min", "get_param_min", PARAM_HUE_VARIATION);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "hue_variation_max", PROPERTY_HINT_RANGE, "-1,1,0.01"), "set_param_max", "get_param_max", PARAM_HUE_VARIATION);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "hue_variation_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_param_curve", "get_param_curve", PARAM_HUE_VARIATION);
	ADD_GROUP("Animation", "anim_");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "anim_speed_min", PROPERTY_HINT_RANGE, "0,128,0.01,or_greater,or_less"), "set_param_min", "get_param_min", PARAM_ANIM_SPEED);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "anim_speed_max", PROPERTY_HINT_RANGE, "0,128,0.01,or_greater,or_less"), "set_param_max", "get_param_max", PARAM_ANIM_SPEED);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "anim_speed_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_param_curve", "get_param_curve", PARAM_ANIM_SPEED);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "anim_offset_min", PROPERTY_HINT_RANGE, "0,1,0.0001"), "set_param_min", "get_param_min", PARAM_ANIM_OFFSET);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "anim_offset_max", PROPERTY_HINT_RANGE, "0,1,0.0001"), "set_param_max", "get_param_max", PARAM_ANIM_OFFSET);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "anim_offset_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_param_curve", "get_param_curve", PARAM_ANIM_OFFSET);

	BIND_ENUM_VALUE(PARAM_INITIAL_LINEAR_VELOCITY);
	BIND_ENUM_VALUE(PARAM_ANGULAR_VELOCITY);
	BIND_ENUM_VALUE(PARAM_ORBIT_VELOCITY);
	BIND_ENUM_VALUE(PARAM_LINEAR_ACCEL);
	BIND_ENUM_VALUE(PARAM_RADIAL_ACCEL);
	BIND_ENUM_VALUE(PARAM_TANGENTIAL_ACCEL);
	BIND_ENUM_VALUE(PARAM_DAMPING);
	BIND_ENUM_VALUE(PARAM_ANGLE);
	BIND_ENUM_VALUE(PARAM_SCALE);
	BIND_ENUM_VALUE(PARAM_HUE_VARIATION);
	BIND_ENUM_VALUE(PARAM_ANIM_SPEED);
	BIND_ENUM_VALUE(PARAM_ANIM_OFFSET);
	BIND_ENUM_VALUE(PARAM_MAX);

	BIND_ENUM_VALUE(PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY);
	BIND_ENUM_VALUE(PARTICLE_FLAG_ROTATE_Y);
	BIND_ENUM_VALUE(PARTICLE_FLAG_DISABLE_Z);
	BIND_ENUM_VALUE(PARTICLE_FLAG_MAX);

	BIND_ENUM_VALUE(EMISSION_SHAPE_POINT);
	BIND_ENUM_VALUE(EMISSION_SHAPE_SPHERE);
	BIND_ENUM_VALUE(EMISSION_SHAPE_SPHERE_SURFACE);
	BIND_ENUM_VALUE(EMISSION_SHAPE_BOX);
	BIND_ENUM_VALUE(EMISSION_SHAPE_POINTS);
	BIND_ENUM_VALUE(EMISSION_SHAPE_DIRECTED_POINTS);
	BIND_ENUM_VALUE(EMISSION_SHAPE_RING);
	BIND_ENUM_VALUE(EMISSION_SHAPE_MAX);
}

CPUParticles3D::CPUParticles3D() {
	set_notify_transform(true);

	multimesh = RenderingSystem::get_singleton()->multimesh_create();
	RenderingSystem::get_singleton()->multimesh_set_visible_instances(multimesh, 0);
	set_base(multimesh);

	set_emitting(true);
	set_amount(8);
	set_seed(Math::rand());

	rng.instantiate();

	set_param_min(PARAM_INITIAL_LINEAR_VELOCITY, 0);
	set_param_min(PARAM_ANGULAR_VELOCITY, 0);
	set_param_min(PARAM_ORBIT_VELOCITY, 0);
	set_param_min(PARAM_LINEAR_ACCEL, 0);
	set_param_min(PARAM_RADIAL_ACCEL, 0);
	set_param_min(PARAM_TANGENTIAL_ACCEL, 0);
	set_param_min(PARAM_DAMPING, 0);
	set_param_min(PARAM_ANGLE, 0);
	set_param_min(PARAM_SCALE, 1);
	set_param_min(PARAM_HUE_VARIATION, 0);
	set_param_min(PARAM_ANIM_SPEED, 0);
	set_param_min(PARAM_ANIM_OFFSET, 0);
	set_param_max(PARAM_INITIAL_LINEAR_VELOCITY, 0);
	set_param_max(PARAM_ANGULAR_VELOCITY, 0);
	set_param_max(PARAM_ORBIT_VELOCITY, 0);
	set_param_max(PARAM_LINEAR_ACCEL, 0);
	set_param_max(PARAM_RADIAL_ACCEL, 0);
	set_param_max(PARAM_TANGENTIAL_ACCEL, 0);
	set_param_max(PARAM_DAMPING, 0);
	set_param_max(PARAM_ANGLE, 0);
	set_param_max(PARAM_SCALE, 1);
	set_param_max(PARAM_HUE_VARIATION, 0);
	set_param_max(PARAM_ANIM_SPEED, 0);
	set_param_max(PARAM_ANIM_OFFSET, 0);
	set_emission_shape(EMISSION_SHAPE_POINT);
	set_emission_sphere_radius(1);
	set_emission_box_extents(Vector3(1, 1, 1));
	set_emission_ring_axis(Vector3(0, 0, 1.0));
	set_emission_ring_height(1);
	set_emission_ring_radius(1);
	set_emission_ring_inner_radius(0);
	set_emission_ring_cone_angle(90);

	set_gravity(Vector3(0, -9.8, 0));

	for (int i = 0; i < PARTICLE_FLAG_MAX; i++) {
		particle_flags[i] = false;
	}

	set_color(Color(1, 1, 1, 1));
}

CPUParticles3D::~CPUParticles3D() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RS::get_singleton()->free_rid(multimesh);
}
