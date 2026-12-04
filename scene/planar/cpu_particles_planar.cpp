/**************************************************************************/
/*  cpu_particles_planar.cpp                                              */

#include "cpu_particles_planar.h"

#include "core/config/engine.h"
#include "core/math/random_number_generator.h"
#include "core/math/transform_interpolator.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/planar/gpu_particles_planar.h"
#include "scene/resources/atlas_texture.h"
#include "scene/resources/canvas_item_material.h"
#include "scene/resources/curve_texture.h"
#include "scene/resources/gradient_texture.h"
#include "scene/resources/particle_process_material.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"

// Each instance is a 2x4 transform, then a color and four custom floats.
static constexpr int PARTICLE_2D_TRANSFORM_FLOATS = 8;
static constexpr int PARTICLE_2D_INSTANCE_FLOATS = PARTICLE_2D_TRANSFORM_FLOATS + 4 + 4;

void CPUParticles2D::set_emitting(bool in_emitting) {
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

void CPUParticles2D::_set_emitting() {
	active = true;
	set_internal_frame_enabled(true);
	_run_first_frame();
}

// The first frame runs at once, so emission does not lag a frame behind.
void CPUParticles2D::_run_first_frame() {
	if (emitting && time == 0) {
		_update_internal();
	}
}

void CPUParticles2D::set_amount(int in_amount) {
	RETURN_IF_MSG(in_amount < 1, "Amount of particles must be greater than 0.");

	particles.resize(in_amount);
	Particle *particle = particles.ptrw();
	for (int i = 0; i < in_amount; i++) {
		particle[i].active = false;
	}

	// Zeroed, because the buffer can be uploaded before the first step fills it.
	particle_data.resize_initialized(PARTICLE_2D_INSTANCE_FLOATS * in_amount);
	RS::get_singleton()->multimesh_allocate_data(multimesh, in_amount, RenderingSystemEnums::MULTIMESH_TRANSFORM_2D, true, true);

	particle_order.resize(in_amount);
}

void CPUParticles2D::set_lifetime(double in_lifetime) {
	RETURN_IF_MSG(in_lifetime <= 0, "Particles lifetime must be greater than 0.");
	lifetime = in_lifetime;
}

void CPUParticles2D::set_one_shot(bool in_one_shot) {
	one_shot = in_one_shot;
}

void CPUParticles2D::set_pre_process_time(double in_time) {
	pre_process_time = in_time;
}

void CPUParticles2D::set_explosiveness_ratio(real_t in_ratio) {
	explosiveness_ratio = in_ratio;
}

void CPUParticles2D::set_randomness_ratio(real_t in_ratio) {
	randomness_ratio = in_ratio;
}

void CPUParticles2D::set_lifetime_randomness(double in_random) {
	lifetime_randomness = in_random;
}

void CPUParticles2D::set_use_local_coordinates(bool in_enable) {
	local_coords = in_enable;

	// Prevent sending item transforms when using global coords,
	// and inform the RenderingSystem to use identity mode.
	set_canvas_item_use_identity_transform(!local_coords);

	// We only need NOTIFICATION_TRANSFORM_CHANGED
	// when following an interpolated target.

#ifdef TOOLS_ENABLED
	set_notify_transform(_interpolation_data.interpolated_follow || (Engine::get_singleton()->is_editor_hint() && !local_coords));
#else
	set_notify_transform(_interpolation_data.interpolated_follow);
#endif

	queue_redraw();
}

void CPUParticles2D::set_speed_scale(double in_scale) {
	speed_scale = in_scale;
}

bool CPUParticles2D::is_emitting() const {
	return emitting;
}

int CPUParticles2D::get_amount() const {
	return particles.size();
}

double CPUParticles2D::get_lifetime() const {
	return lifetime;
}

bool CPUParticles2D::get_one_shot() const {
	return one_shot;
}

double CPUParticles2D::get_pre_process_time() const {
	return pre_process_time;
}

real_t CPUParticles2D::get_explosiveness_ratio() const {
	return explosiveness_ratio;
}

real_t CPUParticles2D::get_randomness_ratio() const {
	return randomness_ratio;
}

double CPUParticles2D::get_lifetime_randomness() const {
	return lifetime_randomness;
}

bool CPUParticles2D::get_use_local_coordinates() const {
	return local_coords;
}

double CPUParticles2D::get_speed_scale() const {
	return speed_scale;
}

void CPUParticles2D::set_draw_order(DrawOrder in_order_arg) {
	draw_order = in_order_arg;
}

CPUParticles2D::DrawOrder CPUParticles2D::get_draw_order() const {
	return draw_order;
}

void CPUParticles2D::_update_mesh_texture() {
	Size2 tex_size;
	if (texture.is_valid()) {
		tex_size = texture->get_size();
	} else {
		tex_size = Size2(1, 1);
	}

	Vector<Vector2> vertices = {
		-tex_size * 0.5,
		-tex_size * 0.5 + Vector2(tex_size.x, 0),
		-tex_size * 0.5 + tex_size,
		-tex_size * 0.5 + Vector2(0, tex_size.y)
	};

	Vector<Vector2> uvs;
	AtlasTexture *atlas_texture = Object::cast_to<AtlasTexture>(*texture);
	if (atlas_texture && atlas_texture->get_atlas().is_valid()) {
		Rect2 region_rect = atlas_texture->get_region();
		Size2 atlas_size = atlas_texture->get_atlas()->get_size();
		uvs.push_back(Vector2(region_rect.position.x / atlas_size.x, region_rect.position.y / atlas_size.y));
		uvs.push_back(Vector2((region_rect.position.x + region_rect.size.x) / atlas_size.x, region_rect.position.y / atlas_size.y));
		uvs.push_back(Vector2((region_rect.position.x + region_rect.size.x) / atlas_size.x, (region_rect.position.y + region_rect.size.y) / atlas_size.y));
		uvs.push_back(Vector2(region_rect.position.x / atlas_size.x, (region_rect.position.y + region_rect.size.y) / atlas_size.y));
	} else {
		uvs.push_back(Vector2(0, 0));
		uvs.push_back(Vector2(1, 0));
		uvs.push_back(Vector2(1, 1));
		uvs.push_back(Vector2(0, 1));
	}

	Vector<Color> colors = {
		Color(1, 1, 1, 1),
		Color(1, 1, 1, 1),
		Color(1, 1, 1, 1),
		Color(1, 1, 1, 1)
	};

	Vector<int> indices = { 0, 1, 2, 2, 3, 0 };

	Array arr;
	arr.resize(RenderingSystemEnums::ARRAY_MAX);
	arr[RenderingSystemEnums::ARRAY_VERTEX] = vertices;
	arr[RenderingSystemEnums::ARRAY_TEX_UV] = uvs;
	arr[RenderingSystemEnums::ARRAY_COLOR] = colors;
	arr[RenderingSystemEnums::ARRAY_INDEX] = indices;

	RS::get_singleton()->mesh_clear(mesh);
	RS::get_singleton()->mesh_add_surface_from_arrays(mesh, RenderingSystemEnums::PRIMITIVE_TRIANGLES, arr);
}

void CPUParticles2D::set_texture(const Ref<Texture2D> &in_texture) {
	if (in_texture == texture) {
		return;
	}

	if (texture.is_valid()) {
		texture->disconnect_changed(member_callable(this, &CPUParticles2D::_texture_changed));
	}

	texture = in_texture;

	if (texture.is_valid()) {
		texture->connect_changed(member_callable(this, &CPUParticles2D::_texture_changed));
	}

	queue_redraw();
	_update_mesh_texture();
}

void CPUParticles2D::_texture_changed() {
	if (texture.is_valid()) {
		queue_redraw();
		_update_mesh_texture();
	}
}

void CPUParticles2D::_refresh_interpolation_state() {
	if (!is_inside_stage()) {
		return;
	}

	// The logic for whether to do an interpolated follow.
	// This is rather complex, but basically:
	// If project setting interpolation is ON and this particle system is in global mode,
	// we will follow the INTERPOLATED position rather than the actual position.
	// This is so that particles aren't generated AHEAD of the interpolated parent.
	bool follow = !local_coords && get_stage()->is_physics_interpolation_enabled();

	if (follow == _interpolation_data.interpolated_follow) {
		return;
	}

	_interpolation_data.interpolated_follow = follow;

	set_internal_step_enabled(_interpolation_data.interpolated_follow);
}

Ref<Texture2D> CPUParticles2D::get_texture() const {
	return texture;
}

void CPUParticles2D::set_fixed_fps(int in_count) {
	fixed_fps = in_count;
}

int CPUParticles2D::get_fixed_fps() const {
	return fixed_fps;
}

void CPUParticles2D::set_fractional_delta(bool in_enable) {
	fractional_delta = in_enable;
}

bool CPUParticles2D::get_fractional_delta() const {
	return fractional_delta;
}

PackedStringArray CPUParticles2D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity2D::get_configuration_warnings();

	const Ref<Material> shader_material = get_material();
	const CanvasItemMaterial *canvas = Object::cast_to<CanvasItemMaterial>(shader_material.ptr());
	// A shader material is trusted to play the frames itself.
	const bool animates = shader_material.is_valid() && (!canvas || canvas->get_particles_animation());
	const bool wants_animation = get_param_max(PARAM_ANIM_SPEED) != 0.0 || get_param_max(PARAM_ANIM_OFFSET) != 0.0 || curve_parameters[PARAM_ANIM_SPEED].is_valid() || curve_parameters[PARAM_ANIM_OFFSET].is_valid();
	if (wants_animation && !animates) {
		warnings.push_back(RTR("CPUParticles2D animation requires the usage of a CanvasItemMaterial with \"Particles Animation\" enabled."));
	}

	return warnings;
}

void CPUParticles2D::restart(bool in_keep_seed) {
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

void CPUParticles2D::set_direction(Vector2 in_direction) {
	direction = in_direction;
}

Vector2 CPUParticles2D::get_direction() const {
	return direction;
}

void CPUParticles2D::set_spread(real_t in_spread) {
	spread = in_spread;
}

real_t CPUParticles2D::get_spread() const {
	return spread;
}

void CPUParticles2D::set_param_min(Parameter in_param, real_t in_value) {
	RETURN_IF_BAD_INDEX(in_param, PARAM_MAX);

	parameters_min[in_param] = in_value;
	if (parameters_min[in_param] > parameters_max[in_param]) {
		set_param_max(in_param, in_value);
	}
}

real_t CPUParticles2D::get_param_min(Parameter in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PARAM_MAX, 0);

	return parameters_min[in_param];
}

void CPUParticles2D::set_param_max(Parameter in_param, real_t in_value) {
	RETURN_IF_BAD_INDEX(in_param, PARAM_MAX);

	parameters_max[in_param] = in_value;
	if (parameters_min[in_param] > parameters_max[in_param]) {
		set_param_min(in_param, in_value);
	}

	update_configuration_warnings();
}

real_t CPUParticles2D::get_param_max(Parameter in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PARAM_MAX, 0);

	return parameters_max[in_param];
}

// The range a new curve gets in the editor. Zero leaves the curve as it is.
static const Vector2 CURVE_RANGES[CPUParticles2D::PARAM_MAX] = {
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

void CPUParticles2D::set_param_curve(Parameter in_param, const Ref<Curve> &in_curve) {
	RETURN_IF_BAD_INDEX(in_param, PARAM_MAX);

	curve_parameters[in_param] = in_curve;

	const Vector2 range = CURVE_RANGES[in_param];
	if (in_curve.is_valid() && range != Vector2()) {
		in_curve->ensure_default_setup(range.x, range.y);
	}

	update_configuration_warnings();
}

Ref<Curve> CPUParticles2D::get_param_curve(Parameter in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PARAM_MAX, Ref<Curve>());

	return curve_parameters[in_param];
}

void CPUParticles2D::set_color(const Color &in_color) {
	color = in_color;
}

Color CPUParticles2D::get_color() const {
	return color;
}

void CPUParticles2D::set_color_ramp(const Ref<Gradient> &in_ramp) {
	color_ramp = in_ramp;
}

Ref<Gradient> CPUParticles2D::get_color_ramp() const {
	return color_ramp;
}

void CPUParticles2D::set_color_initial_ramp(const Ref<Gradient> &in_ramp) {
	color_initial_ramp = in_ramp;
}

Ref<Gradient> CPUParticles2D::get_color_initial_ramp() const {
	return color_initial_ramp;
}

void CPUParticles2D::set_particle_flag(ParticleFlags in_particle_flag, bool in_enable) {
	RETURN_IF_BAD_INDEX(in_particle_flag, PARTICLE_FLAG_MAX);
	particle_flags[in_particle_flag] = in_enable;
}

bool CPUParticles2D::get_particle_flag(ParticleFlags in_particle_flag) const {
	RETURN_VALUE_IF_BAD_INDEX(in_particle_flag, PARTICLE_FLAG_MAX, false);
	return particle_flags[in_particle_flag];
}

void CPUParticles2D::set_emission_shape(EmissionShape in_shape) {
	RETURN_IF_BAD_INDEX(in_shape, EMISSION_SHAPE_MAX);
	emission_shape = in_shape;
	notify_property_list_changed();
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		queue_redraw();
	}
#endif
}

void CPUParticles2D::set_emission_sphere_radius(real_t in_radius) {
	if (in_radius == emission_sphere_radius) {
		return;
	}
	emission_sphere_radius = in_radius;
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		queue_redraw();
	}
#endif
}

void CPUParticles2D::set_emission_rect_extents(Vector2 in_extents) {
	if (in_extents == emission_rect_extents) {
		return;
	}
	emission_rect_extents = in_extents;
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		queue_redraw();
	}
#endif
}

void CPUParticles2D::set_emission_points(const Vector<Vector2> &in_points_arg) {
	emission_points = in_points_arg;
}

void CPUParticles2D::set_emission_normals(const Vector<Vector2> &in_normals) {
	emission_normals = in_normals;
}

void CPUParticles2D::set_emission_colors(const Vector<Color> &in_colors) {
	emission_colors = in_colors;
}

void CPUParticles2D::set_emission_ring_inner_radius(real_t in_inner_radius) {
	emission_ring_inner_radius = in_inner_radius;
}

void CPUParticles2D::set_emission_ring_radius(real_t in_ring_radius) {
	emission_ring_radius = in_ring_radius;
}

real_t CPUParticles2D::get_emission_sphere_radius() const {
	return emission_sphere_radius;
}

Vector2 CPUParticles2D::get_emission_rect_extents() const {
	return emission_rect_extents;
}

Vector<Vector2> CPUParticles2D::get_emission_points() const {
	return emission_points;
}

Vector<Vector2> CPUParticles2D::get_emission_normals() const {
	return emission_normals;
}

Vector<Color> CPUParticles2D::get_emission_colors() const {
	return emission_colors;
}

real_t CPUParticles2D::get_emission_ring_inner_radius() const {
	return emission_ring_inner_radius;
}

real_t CPUParticles2D::get_emission_ring_radius() const {
	return emission_ring_radius;
}

CPUParticles2D::EmissionShape CPUParticles2D::get_emission_shape() const {
	return emission_shape;
}

void CPUParticles2D::set_gravity(const Vector2 &in_gravity) {
	gravity = in_gravity;
}

Vector2 CPUParticles2D::get_gravity() const {
	return gravity;
}

void CPUParticles2D::set_scale_curve_x(Ref<Curve> in_scale_curve) {
	scale_curve_x = in_scale_curve;
}

void CPUParticles2D::set_scale_curve_y(Ref<Curve> in_scale_curve) {
	scale_curve_y = in_scale_curve;
}

void CPUParticles2D::set_split_scale(bool in_split_scale) {
	split_scale = in_split_scale;
	notify_property_list_changed();
}

Ref<Curve> CPUParticles2D::get_scale_curve_x() const {
	return scale_curve_x;
}

Ref<Curve> CPUParticles2D::get_scale_curve_y() const {
	return scale_curve_y;
}

bool CPUParticles2D::get_split_scale() {
	return split_scale;
}

void CPUParticles2D::set_use_fixed_seed(bool in_use_fixed_seed) {
	if (in_use_fixed_seed == use_fixed_seed) {
		return;
	}
	use_fixed_seed = in_use_fixed_seed;
	notify_property_list_changed();
}

bool CPUParticles2D::get_use_fixed_seed() const {
	return use_fixed_seed;
}

void CPUParticles2D::set_seed(uint32_t in_seed) {
	seed = in_seed;
}

#ifdef TOOLS_ENABLED
void CPUParticles2D::set_show_gizmos(bool in_show_gizmos) {
	if (show_gizmos == in_show_gizmos) {
		return;
	}
	show_gizmos = in_show_gizmos;
	queue_redraw();
}
#endif

uint32_t CPUParticles2D::get_seed() const {
	return seed;
}

void CPUParticles2D::request_particles_process(real_t in_request_process_time, real_t in_request_process_time_residual) {
	_request_process_time = in_request_process_time;
	_request_process_time_residual = in_request_process_time_residual;
	_update_internal();
}

// Settings the current emission shape leaves unused stay out of the inspector.
bool CPUParticles2D::_is_property_shown(const String &in_name) const {
	if (in_name == "emission_sphere_radius") {
		return emission_shape == EMISSION_SHAPE_SPHERE || emission_shape == EMISSION_SHAPE_SPHERE_SURFACE;
	}
	if (in_name == "emission_rect_extents") {
		return emission_shape == EMISSION_SHAPE_RECTANGLE;
	}
	if (in_name == "emission_normals") {
		return emission_shape == EMISSION_SHAPE_DIRECTED_POINTS;
	}
	if (in_name == "emission_points" || in_name == "emission_colors") {
		return emission_shape == EMISSION_SHAPE_POINTS || emission_shape == EMISSION_SHAPE_DIRECTED_POINTS;
	}
	if (in_name.begins_with("emission_ring_")) {
		return emission_shape == EMISSION_SHAPE_RING;
	}
	if (in_name.begins_with("scale_curve_")) {
		return split_scale;
	}
	return in_name != "seed" || use_fixed_seed;
}

void CPUParticles2D::_validate_property(PropertyInfo &in_property) const {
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

static Vector2 _polar(real_t in_angle, real_t in_length) {
	return Vector2(Math::cos(in_angle), Math::sin(in_angle)) * in_length;
}

real_t CPUParticles2D::_param_between(Parameter in_param, real_t in_weight) const {
	return Math::lerp(parameters_min[in_param], parameters_max[in_param], in_weight);
}

double CPUParticles2D::_fixed_frame_time() const {
	return fixed_fps > 0 ? 1.0 / fixed_fps : 1.0 / 30.0;
}

void CPUParticles2D::_update_internal() {
	if (particles.is_empty() || !is_visible_in_stage()) {
		_set_do_redraw(false);
		return;
	}

	_refresh_interpolation_state();
	const double delta = get_frame_delta();
	if (!active && !emitting) {
		set_internal_frame_enabled(false);
		_set_do_redraw(false);
		time = 0;
		frame_remainder = 0;
		cycle = 0;
		return;
	}
	_set_do_redraw(true);

	_run_requested_time();
	_run_frame(delta);
	_update_particle_data_buffer();
}

// The preprocess time and any time asked for by request_particles_process().
void CPUParticles2D::_run_requested_time() {
	float longest = time == 0 ? pre_process_time : 0;
	longest = longest > _request_process_time ? longest : _request_process_time;
	longest = longest > _request_process_time_residual ? longest : _request_process_time_residual;

	if (longest > 0.0) {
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
}

void CPUParticles2D::_run_for(float in_duration) {
	const real_t frame_time = _fixed_frame_time();
	for (float left = in_duration; left > 0.0; left -= frame_time) {
		_particles_process(frame_time > left ? left : frame_time);
	}
}

// With a fixed frame rate, time is paid out in whole steps and the rest is carried over.
void CPUParticles2D::_run_frame(double in_delta) {
	if (fixed_fps <= 0) {
		_particles_process(in_delta);
		return;
	}

	const double frame_time = _fixed_frame_time();
	// A long frame is cut short, so a slow machine does not fall further behind.
	double left = frame_remainder + CLAMP(in_delta, 0.0, 0.1);
	while (left >= frame_time) {
		_particles_process(frame_time);
		left -= frame_time;
	}
	frame_remainder = left;
}

void CPUParticles2D::_advance_clock(double in_delta) {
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

void CPUParticles2D::_particles_process(double in_delta_arg) {
	Step step;
	step.delta = in_delta_arg * speed_scale;
	step.previous_time = time;
	_advance_clock(step.delta);
	if (!local_coords) {
		step.emission_transform = _current_emission_transform();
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
bool CPUParticles2D::_try_step_particle(Particle &io_particle, int in_index, const Step &in_step) {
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
	} else if (io_particle.time >= io_particle.lifetime) {
		io_particle.active = false;
		life_ratio = 1.0;
	} else {
		io_particle.time += delta;
		io_particle.custom[1] = io_particle.time / lifetime;
		life_ratio = io_particle.time / io_particle.lifetime;
		_move_particle(io_particle, life_ratio, delta, in_step.emission_transform.get_origin());
	}

	_color_particle(io_particle, life_ratio);
	_orient_particle(io_particle);
	_scale_particle(io_particle, life_ratio);
	io_particle.transform[2] += io_particle.velocity * delta;
	return true;
}

// The moment in each cycle when a particle is emitted again.
double CPUParticles2D::_restart_time(int in_index) const {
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
bool CPUParticles2D::_is_due_in_step(int in_index, const Step &in_step, double &out_since) const {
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

// Draws from the particle's own seed happen in a fixed order, which is part of how a
// saved seed looks.
void CPUParticles2D::_emit_particle(Particle &io_particle, int in_index, const Step &in_step) {
	io_particle.active = true;
	_draw_traits(io_particle, in_index);

	const real_t heading = direction.angle() + Math::deg_to_rad((rng->randf() * 2.0 - 1.0) * spread);
	io_particle.velocity = _polar(heading, _param_between(PARAM_INITIAL_LINEAR_VELOCITY, rng->randf()));

	const real_t angle_curve = _sample_or_default(curve_parameters[PARAM_ANGLE], 0.0);
	io_particle.rotation = Math::deg_to_rad(angle_curve * _param_between(PARAM_ANGLE, io_particle.angle_rand));
	io_particle.custom[0] = 0.0; // Unused.
	io_particle.custom[1] = 0.0; // Phase.
	io_particle.custom[2] = _sample_or_default(curve_parameters[PARAM_ANIM_OFFSET], 0.0) * _param_between(PARAM_ANIM_OFFSET, io_particle.anim_offset_rand);
	io_particle.custom[3] = (1.0 - rng->randf() * lifetime_randomness);
	io_particle.transform = Transform2D();
	io_particle.time = 0;
	io_particle.lifetime = lifetime * io_particle.custom[3];
	io_particle.base_color = Color(1, 1, 1, 1);

	_place_on_shape(io_particle);
	if (!local_coords) {
		io_particle.velocity = in_step.emission_transform.basis_xform(io_particle.velocity);
		io_particle.transform = in_step.emission_transform * io_particle.transform;
	}
}

// The index counts twice in the seed, unlike in 3D. Saved seeds depend on it.
void CPUParticles2D::_draw_traits(Particle &io_particle, int in_index) {
	io_particle.seed = seed + uint32_t(in_index) + in_index + cycle;
	rng->set_seed(io_particle.seed);
	io_particle.angle_rand = rng->randf();
	io_particle.scale_rand = rng->randf();
	io_particle.hue_rot_rand = rng->randf();
	io_particle.anim_offset_rand = rng->randf();
	io_particle.start_color_rand = color_initial_ramp.is_valid() ? color_initial_ramp->get_color_at_offset(rng->randf()) : Color(1, 1, 1, 1);
}

void CPUParticles2D::_place_on_shape(Particle &io_particle) {
	switch (emission_shape) {
		case EMISSION_SHAPE_SPHERE: {
			const real_t angle = Math::TAU * rng->randf();
			io_particle.transform[2] = _polar(angle, emission_sphere_radius * rng->randf());
		} break;
		case EMISSION_SHAPE_SPHERE_SURFACE: {
			const real_t height = rng->randf();
			const real_t angle = Math::TAU * rng->randf();
			io_particle.transform[2] = _polar(angle, emission_sphere_radius * Math::sqrt(1.0 - height * height));
		} break;
		case EMISSION_SHAPE_RECTANGLE: {
			io_particle.transform[2] = Vector2(rng->randf() * 2.0 - 1.0, rng->randf() * 2.0 - 1.0) * emission_rect_extents;
		} break;
		case EMISSION_SHAPE_POINTS:
		case EMISSION_SHAPE_DIRECTED_POINTS: {
			_place_on_points(io_particle);
		} break;
		case EMISSION_SHAPE_RING: {
			io_particle.transform[2] = _random_ring_point();
		} break;
		case EMISSION_SHAPE_POINT:
		case EMISSION_SHAPE_MAX:
			break;
	}
}

// The point is picked with the global generator, not the particle's own.
void CPUParticles2D::_place_on_points(Particle &io_particle) {
	const int count = emission_points.size();
	if (count == 0) {
		return;
	}

	const int picked = Math::rand() % count;
	io_particle.transform[2] = emission_points.get(picked);

	if (emission_shape == EMISSION_SHAPE_DIRECTED_POINTS && emission_normals.size() == count) {
		const Vector2 normal = emission_normals.get(picked);
		Transform2D facing;
		facing.columns[0] = normal;
		facing.columns[1] = normal.orthogonal();
		io_particle.velocity = facing.basis_xform(io_particle.velocity);
	}
	if (emission_colors.size() == count) {
		io_particle.base_color = emission_colors.get(picked);
	}
}

// Even over the ring's area. Uses the global generator.
Vector2 CPUParticles2D::_random_ring_point() const {
	const real_t angle = Math::TAU * Math::randf();
	const real_t outer_squared = emission_ring_radius * emission_ring_radius;
	const real_t inner_squared = emission_ring_inner_radius * emission_ring_inner_radius;
	const real_t radius = Math::sqrt(Math::randf() * (outer_squared - inner_squared) + inner_squared);
	return _polar(angle, radius);
}

/* Motion and looks. */

void CPUParticles2D::_move_particle(Particle &io_particle, float in_life_ratio, double in_delta, const Vector2 &in_emitter_origin) {
	const Vector2 from_emitter = io_particle.transform[2] - in_emitter_origin;

	uint32_t draws = io_particle.seed;
	io_particle.velocity += _force_on(io_particle, in_life_ratio, from_emitter, draws) * in_delta;

	const real_t turns = _sample_or_default(curve_parameters[PARAM_ORBIT_VELOCITY], in_life_ratio) * _param_between(PARAM_ORBIT_VELOCITY, _particle_random(draws));
	if (turns != 0.0) {
		// Clockwise, to match the GPU particle shader.
		const real_t angle = turns * in_delta * Math::TAU;
		io_particle.transform[2] -= from_emitter;
		io_particle.transform[2] += Transform2D(-angle, Vector2()).basis_xform(from_emitter);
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
Vector2 CPUParticles2D::_force_on(const Particle &in_particle, float in_life_ratio, const Vector2 &in_from_emitter, uint32_t &io_draws) const {
	Vector2 force = gravity;
	const Vector2 &velocity = in_particle.velocity;
	if (velocity.length() > 0.0f) {
		force += velocity.normalized() * _sample_or_default(curve_parameters[PARAM_LINEAR_ACCEL], in_life_ratio) * _param_between(PARAM_LINEAR_ACCEL, _particle_random(io_draws));
	}
	if (in_from_emitter.length() > 0.0f) {
		force += in_from_emitter.normalized() * _sample_or_default(curve_parameters[PARAM_RADIAL_ACCEL], in_life_ratio) * _param_between(PARAM_RADIAL_ACCEL, _particle_random(io_draws));
	}
	const Vector2 swapped(in_from_emitter.y, in_from_emitter.x);
	if (swapped.length() > 0.0f) {
		const real_t strength = _sample_or_default(curve_parameters[PARAM_TANGENTIAL_ACCEL], in_life_ratio) * _param_between(PARAM_TANGENTIAL_ACCEL, _particle_random(io_draws));
		force += (swapped * Vector2(-1.0f, 1.0f)).normalized() * strength;
	}
	return force;
}

void CPUParticles2D::_damp_velocity(Particle &io_particle, float in_life_ratio, double in_delta, uint32_t &io_draws) const {
	const real_t curve = _sample_or_default(curve_parameters[PARAM_DAMPING], in_life_ratio);
	if (parameters_max[PARAM_DAMPING] + curve > 0.0) {
		real_t speed = io_particle.velocity.length();
		const real_t damping = curve * _param_between(PARAM_DAMPING, _particle_random(io_draws));
		speed -= damping * in_delta;
		io_particle.velocity = speed < 0.0 ? Vector2() : io_particle.velocity.normalized() * speed;
	}
}

// The angle, and the animation offset that plays over the particle's life.
void CPUParticles2D::_spin_particle(Particle &io_particle, float in_life_ratio, uint32_t &io_draws) const {
	real_t angle = _sample_or_default(curve_parameters[PARAM_ANGLE], in_life_ratio) * _param_between(PARAM_ANGLE, io_particle.angle_rand);
	angle += io_particle.custom[1] * lifetime * _sample_or_default(curve_parameters[PARAM_ANGULAR_VELOCITY], in_life_ratio) * _param_between(PARAM_ANGULAR_VELOCITY, _particle_random(io_draws));
	io_particle.rotation = Math::deg_to_rad(angle);

	const real_t offset = _sample_or_default(curve_parameters[PARAM_ANIM_OFFSET], in_life_ratio) * _param_between(PARAM_ANIM_OFFSET, io_particle.anim_offset_rand);
	io_particle.custom[2] = offset + in_life_ratio * _sample_or_default(curve_parameters[PARAM_ANIM_SPEED], in_life_ratio) * _param_between(PARAM_ANIM_SPEED, _particle_random(io_draws));
}

void CPUParticles2D::_color_particle(Particle &io_particle, float in_life_ratio) const {
	const real_t hue = _sample_or_default(curve_parameters[PARAM_HUE_VARIATION], in_life_ratio, 0.0) * Math::TAU * _param_between(PARAM_HUE_VARIATION, io_particle.hue_rot_rand);
	const Color shade = color_ramp.is_valid() ? color_ramp->get_color_at_offset(in_life_ratio) * color : color;
	const Vector3 turned = _hue_rotation(hue).xform_inv(Vector3(shade.r, shade.g, shade.b));
	io_particle.color = Color(turned.x, turned.y, turned.z, shade.a) * (io_particle.base_color * io_particle.start_color_rand);
}

void CPUParticles2D::_orient_particle(Particle &io_particle) const {
	Transform2D &shown = io_particle.transform;
	if (particle_flags[PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY]) {
		if (io_particle.velocity.length() > 0.0f) {
			shown.columns[1] = io_particle.velocity;
		}
		shown.columns[1] = shown.columns[1].normalized();
		shown.columns[0] = shown.columns[1].orthogonal();
	} else {
		shown.columns[0] = Vector2(Math::cos(io_particle.rotation), -Math::sin(io_particle.rotation));
		shown.columns[1] = Vector2(Math::sin(io_particle.rotation), Math::cos(io_particle.rotation));
	}
}

Size2 CPUParticles2D::_scale_over_life(float in_life_ratio) const {
	if (split_scale) {
		return Size2(_sample_or_default(scale_curve_x, in_life_ratio), _sample_or_default(scale_curve_y, in_life_ratio));
	}
	const real_t uniform = _sample_or_default(curve_parameters[PARAM_SCALE], in_life_ratio);
	return Size2(uniform, uniform);
}

void CPUParticles2D::_scale_particle(Particle &io_particle, float in_life_ratio) const {
	Size2 scale_factor = _scale_over_life(in_life_ratio) * _param_between(PARAM_SCALE, io_particle.scale_rand);
	for (int axis = 0; axis < 2; axis++) {
		// A zero scale would leave a transform that cannot be inverted.
		if (scale_factor[axis] < 0.00001) {
			scale_factor[axis] = 0.00001;
		}
	}
	io_particle.transform.columns[0] *= scale_factor.x;
	io_particle.transform.columns[1] *= scale_factor.y;
}

/* Upload. */

// A dead particle gets a zero transform, which hides it.
void CPUParticles2D::_write_transform(const Particle &in_particle, float *out_floats) const {
	if (!in_particle.active) {
		memset(out_floats, 0, sizeof(float) * PARTICLE_2D_TRANSFORM_FLOATS);
		return;
	}

	const Transform2D &shown = in_particle.transform;
	for (int row = 0; row < 2; row++) {
		out_floats[row * 4 + 0] = shown.columns[0][row];
		out_floats[row * 4 + 1] = shown.columns[1][row];
		out_floats[row * 4 + 2] = 0;
		out_floats[row * 4 + 3] = shown.columns[2][row];
	}
}

void CPUParticles2D::_sort_draw_order() {
	int *order = particle_order.ptrw();
	const int count = particles.size();
	for (int i = 0; i < count; i++) {
		order[i] = i;
	}

	if (draw_order == DRAW_ORDER_LIFETIME) {
		SortArray<int, SortLifetime> sorter;
		sorter.compare.particles = particles.ptr();
		sorter.sort(order, count);
	}
}

void CPUParticles2D::_update_particle_data_buffer() {
	MutexLock lock(update_mutex);
	const int *order = nullptr;
	if (draw_order != DRAW_ORDER_INDEX) {
		_sort_draw_order();
		order = particle_order.ptr();
	}

	float *out = particle_data.ptrw();
	for (int i = 0; i < particles.size(); i++, out += PARTICLE_2D_INSTANCE_FLOATS) {
		const Particle &particle = particles[order ? order[i] : i];
		_write_transform(particle, out);

		float *tint = out + PARTICLE_2D_TRANSFORM_FLOATS;
		tint[0] = particle.color.r;
		tint[1] = particle.color.g;
		tint[2] = particle.color.b;
		tint[3] = particle.color.a;
		for (int c = 0; c < 4; c++) {
			tint[4 + c] = particle.custom[c];
		}
	}
}

void CPUParticles2D::_set_do_redraw(bool in_do_redraw) {
	if (do_redraw == in_do_redraw) {
		return;
	}
	do_redraw = in_do_redraw;

	{
		MutexLock lock(update_mutex);
		const Callable upload = member_callable(this, &CPUParticles2D::_update_render_thread);
		if (do_redraw) {
			RS::get_singleton()->connect("frame_pre_draw", upload);
		} else if (RS::get_singleton()->is_connected("frame_pre_draw", upload)) {
			RS::get_singleton()->disconnect("frame_pre_draw", upload);
		}
		RS::get_singleton()->canvas_item_set_update_when_visible(get_canvas_item(), do_redraw);
		RS::get_singleton()->multimesh_set_visible_instances(multimesh, do_redraw ? -1 : 0);
	}

	// The draw list gains or loses the particles.
	queue_redraw();
}

void CPUParticles2D::_update_render_thread() {
	MutexLock lock(update_mutex);
	RS::get_singleton()->multimesh_set_buffer(multimesh, particle_data);
}

// Following an interpolated parent draws from between its last two steps, so particles
// are not emitted ahead of where the parent is seen.
Transform2D CPUParticles2D::_current_emission_transform() const {
	if (!_interpolation_data.interpolated_follow) {
		return get_global_transform();
	}
	Transform2D blended;
	TransformInterpolator::interpolate_transform_2d(_interpolation_data.global_xform_prev, _interpolation_data.global_xform_curr, blended, Engine::get_singleton()->get_physics_interpolation_fraction());
	return blended;
}

void CPUParticles2D::_draw_particles() {
	const RID texture_rid = texture.is_valid() ? texture->get_rid() : RID();
	RS::get_singleton()->canvas_item_add_multimesh(get_canvas_item(), multimesh, texture_rid);

#ifdef TOOLS_ENABLED
	if (show_gizmos) {
		_draw_emission_gizmo();
	}
#endif
}

#ifdef TOOLS_ENABLED
// Outlines the emission area in the editor. Only the rectangle and sphere have one.
void CPUParticles2D::_draw_emission_gizmo() {
	const Color outline(0.8, 0.7, 0.4, 0.4);
	// World space particles are emitted around the global transform.
	draw_set_transform_matrix(local_coords ? Transform2D() : get_global_transform());

	switch (emission_shape) {
		case EMISSION_SHAPE_RECTANGLE:
			draw_rect(Rect2(-emission_rect_extents, emission_rect_extents * 2.0), outline, false);
			break;
		case EMISSION_SHAPE_SPHERE:
		case EMISSION_SHAPE_SPHERE_SURFACE:
			draw_circle(Vector2(), emission_sphere_radius, outline, false);
			break;
		default:
			break;
	}
}
#endif

void CPUParticles2D::_follow_transform() {
	// A change between physics steps still has to reach the followed target.
	if (_interpolation_data.interpolated_follow && Engine::get_singleton()->is_in_physics_frame()) {
		_interpolation_data.global_xform_curr = get_global_transform();
	}
#ifdef TOOLS_ENABLED
	if (!local_coords) {
		queue_redraw();
	}
#endif
}

void CPUParticles2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			set_internal_frame_enabled(emitting);
			_refresh_interpolation_state();
			// Canvas items do not count a follower as interpolated, so it resets itself.
			if (_interpolation_data.interpolated_follow) {
				notification(NOTIFICATION_RESET_PHYSICS_INTERPOLATION);
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_set_do_redraw(false);
		} break;

		case NOTIFICATION_DRAW: {
			_run_first_frame();
			if (do_redraw) {
				_draw_particles();
			}
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			_update_internal();
		} break;

		case NOTIFICATION_INTERNAL_STEP: {
			if (_interpolation_data.interpolated_follow) {
				_interpolation_data.global_xform_prev = _interpolation_data.global_xform_curr;
				_interpolation_data.global_xform_curr = get_global_transform();
			}
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			_follow_transform();
		} break;

		case NOTIFICATION_RESET_PHYSICS_INTERPOLATION: {
			_interpolation_data.global_xform_curr = get_global_transform_const();
			_interpolation_data.global_xform_prev = _interpolation_data.global_xform_curr;
		} break;
	}
}

void CPUParticles2D::_copy_param(const Ref<ParticleProcessMaterial> &in_material, Parameter in_param) {
	const ParticleProcessMaterial::Parameter source = ParticleProcessMaterial::Parameter(in_param);
	set_param_min(in_param, in_material->get_param_min(source));
	const Ref<CurveTexture> sprite_texture = in_material->get_param_texture(source);
	if (sprite_texture.is_valid()) {
		set_param_curve(in_param, sprite_texture->get_curve());
	}
	set_param_max(in_param, in_material->get_param_max(source));
}

void CPUParticles2D::_copy_looks(const Ref<ParticleProcessMaterial> &in_material) {
	set_color(in_material->get_color());
	const Ref<GradientTexture1D> over_life = in_material->get_color_ramp();
	if (over_life.is_valid()) {
		set_color_ramp(over_life->get_gradient());
	}
	const Ref<GradientTexture1D> at_start = in_material->get_color_initial_ramp();
	if (at_start.is_valid()) {
		set_color_initial_ramp(at_start->get_gradient());
	}
	set_particle_flag(PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY, in_material->get_particle_flag(ParticleProcessMaterial::PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY));
}

void CPUParticles2D::_copy_emission(const Ref<ParticleProcessMaterial> &in_material) {
	set_emission_shape(EmissionShape(in_material->get_emission_shape()));
	set_emission_sphere_radius(in_material->get_emission_sphere_radius());
	const Vector3 box = in_material->get_emission_box_extents();
	set_emission_rect_extents(Vector2(box.x, box.y));
	set_emission_ring_radius(in_material->get_emission_ring_radius());
	set_emission_ring_inner_radius(in_material->get_emission_ring_inner_radius());
}

void CPUParticles2D::_copy_material(const Ref<ParticleProcessMaterial> &in_material) {
	const Vector3 heading = in_material->get_direction();
	set_direction(Vector2(heading.x, heading.y));
	set_spread(in_material->get_spread());
	_copy_looks(in_material);
	_copy_emission(in_material);

	const Ref<CurveXYZTexture> per_axis = in_material->get_param_texture(ParticleProcessMaterial::PARAM_SCALE);
	if (per_axis.is_valid()) {
		split_scale = true;
		scale_curve_x = per_axis->get_curve_x();
		scale_curve_y = per_axis->get_curve_y();
	}

	const Vector3 pull = in_material->get_gravity();
	set_gravity(Vector2(pull.x, pull.y));
	set_lifetime_randomness(in_material->get_lifetime_randomness());

	// The process material lists the same parameters first, in the same order.
	static_assert(int(PARAM_ANIM_OFFSET) == int(ParticleProcessMaterial::PARAM_ANIM_OFFSET));
	for (int param = 0; param < PARAM_MAX; param++) {
		_copy_param(in_material, Parameter(param));
	}
}

void CPUParticles2D::convert_from_particles(Entity *in_particles) {
	GPUParticles2D *source = Object::cast_to<GPUParticles2D>(in_particles);
	RETURN_IF_NULL_MSG(source, "Only GPUParticles2D nodes can be converted to CPUParticles2D.");

	set_emitting(source->is_emitting());
	set_amount(source->get_amount());
	set_lifetime(source->get_lifetime());
	set_one_shot(source->get_one_shot());
	set_pre_process_time(source->get_pre_process_time());
	set_explosiveness_ratio(source->get_explosiveness_ratio());
	set_randomness_ratio(source->get_randomness_ratio());
	set_use_local_coordinates(source->get_use_local_coordinates());
	set_fixed_fps(source->get_fixed_fps());
	set_fractional_delta(source->get_fractional_delta());
	set_speed_scale(source->get_speed_scale());
	// Reverse lifetime order is not on the CPU list and becomes lifetime order.
	set_draw_order(DrawOrder(MIN(int(source->get_draw_order()), int(DRAW_ORDER_LIFETIME))));
	set_texture(source->get_texture());

	const Ref<Material> source_material = source->get_material();
	if (source_material.is_valid()) {
		set_material(source_material);
	}

	const Ref<ParticleProcessMaterial> shader_material = source->get_process_material();
	if (shader_material.is_valid()) {
		_copy_material(shader_material);
	}
}

void CPUParticles2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_emitting", "emitting"), &CPUParticles2D::set_emitting);
	ClassRegistry::bind_method(D_METHOD("set_amount", "amount"), &CPUParticles2D::set_amount);
	ClassRegistry::bind_method(D_METHOD("set_lifetime", "secs"), &CPUParticles2D::set_lifetime);
	ClassRegistry::bind_method(D_METHOD("set_one_shot", "enable"), &CPUParticles2D::set_one_shot);
	ClassRegistry::bind_method(D_METHOD("set_pre_process_time", "secs"), &CPUParticles2D::set_pre_process_time);
	ClassRegistry::bind_method(D_METHOD("set_explosiveness_ratio", "ratio"), &CPUParticles2D::set_explosiveness_ratio);
	ClassRegistry::bind_method(D_METHOD("set_randomness_ratio", "ratio"), &CPUParticles2D::set_randomness_ratio);
	ClassRegistry::bind_method(D_METHOD("set_lifetime_randomness", "random"), &CPUParticles2D::set_lifetime_randomness);
	ClassRegistry::bind_method(D_METHOD("set_use_local_coordinates", "enable"), &CPUParticles2D::set_use_local_coordinates);
	ClassRegistry::bind_method(D_METHOD("set_fixed_fps", "fps"), &CPUParticles2D::set_fixed_fps);
	ClassRegistry::bind_method(D_METHOD("set_fractional_delta", "enable"), &CPUParticles2D::set_fractional_delta);
	ClassRegistry::bind_method(D_METHOD("set_speed_scale", "scale"), &CPUParticles2D::set_speed_scale);
	ClassRegistry::bind_method(D_METHOD("request_particles_process", "process_time", "process_time_residual"), &CPUParticles2D::request_particles_process, DEFVAL(0.0));

	ClassRegistry::bind_method(D_METHOD("is_emitting"), &CPUParticles2D::is_emitting);
	ClassRegistry::bind_method(D_METHOD("get_amount"), &CPUParticles2D::get_amount);
	ClassRegistry::bind_method(D_METHOD("get_lifetime"), &CPUParticles2D::get_lifetime);
	ClassRegistry::bind_method(D_METHOD("get_one_shot"), &CPUParticles2D::get_one_shot);
	ClassRegistry::bind_method(D_METHOD("get_pre_process_time"), &CPUParticles2D::get_pre_process_time);
	ClassRegistry::bind_method(D_METHOD("get_explosiveness_ratio"), &CPUParticles2D::get_explosiveness_ratio);
	ClassRegistry::bind_method(D_METHOD("get_randomness_ratio"), &CPUParticles2D::get_randomness_ratio);
	ClassRegistry::bind_method(D_METHOD("get_lifetime_randomness"), &CPUParticles2D::get_lifetime_randomness);
	ClassRegistry::bind_method(D_METHOD("get_use_local_coordinates"), &CPUParticles2D::get_use_local_coordinates);
	ClassRegistry::bind_method(D_METHOD("get_fixed_fps"), &CPUParticles2D::get_fixed_fps);
	ClassRegistry::bind_method(D_METHOD("get_fractional_delta"), &CPUParticles2D::get_fractional_delta);
	ClassRegistry::bind_method(D_METHOD("get_speed_scale"), &CPUParticles2D::get_speed_scale);
	ClassRegistry::bind_method(D_METHOD("set_use_fixed_seed", "use_fixed_seed"), &CPUParticles2D::set_use_fixed_seed);
	ClassRegistry::bind_method(D_METHOD("get_use_fixed_seed"), &CPUParticles2D::get_use_fixed_seed);

	ClassRegistry::bind_method(D_METHOD("set_seed", "seed"), &CPUParticles2D::set_seed);
	ClassRegistry::bind_method(D_METHOD("get_seed"), &CPUParticles2D::get_seed);

	ClassRegistry::bind_method(D_METHOD("set_draw_order", "order"), &CPUParticles2D::set_draw_order);

	ClassRegistry::bind_method(D_METHOD("get_draw_order"), &CPUParticles2D::get_draw_order);

	ClassRegistry::bind_method(D_METHOD("set_texture", "texture"), &CPUParticles2D::set_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture"), &CPUParticles2D::get_texture);

	ClassRegistry::bind_method(D_METHOD("restart", "keep_seed"), &CPUParticles2D::restart, DEFVAL(false));

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "emitting", PROPERTY_HINT_ONESHOT), "set_emitting", "is_emitting");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "amount", PROPERTY_HINT_RANGE, "1,1000000,1,exp"), "set_amount", "get_amount"); // FIXME: Evaluate support for `exp` in integer properties, or remove this.
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture");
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
	// No visibility_rect property contrarily to Particles2D, it's updated automatically.
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "local_coords"), "set_use_local_coordinates", "get_use_local_coordinates");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "draw_order", PROPERTY_HINT_ENUM, "Index,Lifetime"), "set_draw_order", "get_draw_order");

	BIND_ENUM_VALUE(DRAW_ORDER_INDEX);
	BIND_ENUM_VALUE(DRAW_ORDER_LIFETIME);

	ADD_PROPERTY_DEFAULT("seed", 0);

	////////////////////////////////

	ClassRegistry::bind_method(D_METHOD("set_direction", "direction"), &CPUParticles2D::set_direction);
	ClassRegistry::bind_method(D_METHOD("get_direction"), &CPUParticles2D::get_direction);

	ClassRegistry::bind_method(D_METHOD("set_spread", "spread"), &CPUParticles2D::set_spread);
	ClassRegistry::bind_method(D_METHOD("get_spread"), &CPUParticles2D::get_spread);

	ClassRegistry::bind_method(D_METHOD("set_param_min", "param", "value"), &CPUParticles2D::set_param_min);
	ClassRegistry::bind_method(D_METHOD("get_param_min", "param"), &CPUParticles2D::get_param_min);

	ClassRegistry::bind_method(D_METHOD("set_param_max", "param", "value"), &CPUParticles2D::set_param_max);
	ClassRegistry::bind_method(D_METHOD("get_param_max", "param"), &CPUParticles2D::get_param_max);

	ClassRegistry::bind_method(D_METHOD("set_param_curve", "param", "curve"), &CPUParticles2D::set_param_curve);
	ClassRegistry::bind_method(D_METHOD("get_param_curve", "param"), &CPUParticles2D::get_param_curve);

	ClassRegistry::bind_method(D_METHOD("set_color", "color"), &CPUParticles2D::set_color);
	ClassRegistry::bind_method(D_METHOD("get_color"), &CPUParticles2D::get_color);

	ClassRegistry::bind_method(D_METHOD("set_color_ramp", "ramp"), &CPUParticles2D::set_color_ramp);
	ClassRegistry::bind_method(D_METHOD("get_color_ramp"), &CPUParticles2D::get_color_ramp);

	ClassRegistry::bind_method(D_METHOD("set_color_initial_ramp", "ramp"), &CPUParticles2D::set_color_initial_ramp);
	ClassRegistry::bind_method(D_METHOD("get_color_initial_ramp"), &CPUParticles2D::get_color_initial_ramp);

	ClassRegistry::bind_method(D_METHOD("set_particle_flag", "particle_flag", "enable"), &CPUParticles2D::set_particle_flag);
	ClassRegistry::bind_method(D_METHOD("get_particle_flag", "particle_flag"), &CPUParticles2D::get_particle_flag);

	ClassRegistry::bind_method(D_METHOD("set_emission_shape", "shape"), &CPUParticles2D::set_emission_shape);
	ClassRegistry::bind_method(D_METHOD("get_emission_shape"), &CPUParticles2D::get_emission_shape);

	ClassRegistry::bind_method(D_METHOD("set_emission_sphere_radius", "radius"), &CPUParticles2D::set_emission_sphere_radius);
	ClassRegistry::bind_method(D_METHOD("get_emission_sphere_radius"), &CPUParticles2D::get_emission_sphere_radius);

	ClassRegistry::bind_method(D_METHOD("set_emission_rect_extents", "extents"), &CPUParticles2D::set_emission_rect_extents);
	ClassRegistry::bind_method(D_METHOD("get_emission_rect_extents"), &CPUParticles2D::get_emission_rect_extents);

	ClassRegistry::bind_method(D_METHOD("set_emission_points", "array"), &CPUParticles2D::set_emission_points);
	ClassRegistry::bind_method(D_METHOD("get_emission_points"), &CPUParticles2D::get_emission_points);

	ClassRegistry::bind_method(D_METHOD("set_emission_normals", "array"), &CPUParticles2D::set_emission_normals);
	ClassRegistry::bind_method(D_METHOD("get_emission_normals"), &CPUParticles2D::get_emission_normals);

	ClassRegistry::bind_method(D_METHOD("set_emission_colors", "array"), &CPUParticles2D::set_emission_colors);
	ClassRegistry::bind_method(D_METHOD("get_emission_colors"), &CPUParticles2D::get_emission_colors);

	ClassRegistry::bind_method(D_METHOD("set_emission_ring_inner_radius", "inner_radius"), &CPUParticles2D::set_emission_ring_inner_radius);
	ClassRegistry::bind_method(D_METHOD("get_emission_ring_inner_radius"), &CPUParticles2D::get_emission_ring_inner_radius);

	ClassRegistry::bind_method(D_METHOD("set_emission_ring_radius", "radius"), &CPUParticles2D::set_emission_ring_radius);
	ClassRegistry::bind_method(D_METHOD("get_emission_ring_radius"), &CPUParticles2D::get_emission_ring_radius);

	ClassRegistry::bind_method(D_METHOD("get_gravity"), &CPUParticles2D::get_gravity);
	ClassRegistry::bind_method(D_METHOD("set_gravity", "accel_vec"), &CPUParticles2D::set_gravity);

	ClassRegistry::bind_method(D_METHOD("get_split_scale"), &CPUParticles2D::get_split_scale);
	ClassRegistry::bind_method(D_METHOD("set_split_scale", "split_scale"), &CPUParticles2D::set_split_scale);

	ClassRegistry::bind_method(D_METHOD("get_scale_curve_x"), &CPUParticles2D::get_scale_curve_x);
	ClassRegistry::bind_method(D_METHOD("set_scale_curve_x", "scale_curve"), &CPUParticles2D::set_scale_curve_x);

	ClassRegistry::bind_method(D_METHOD("get_scale_curve_y"), &CPUParticles2D::get_scale_curve_y);
	ClassRegistry::bind_method(D_METHOD("set_scale_curve_y", "scale_curve"), &CPUParticles2D::set_scale_curve_y);

	ClassRegistry::bind_method(D_METHOD("convert_from_particles", "particles"), &CPUParticles2D::convert_from_particles);

	ADD_SIGNAL(MethodInfo("finished"));

	ADD_GROUP("Emission Shape", "emission_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "emission_shape", PROPERTY_HINT_ENUM, "Point,Sphere,Sphere Surface,Rectangle,Points,Directed Points,Ring", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED), "set_emission_shape", "get_emission_shape");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_sphere_radius", PROPERTY_HINT_RANGE, "0.01,128,0.01,suffix:px"), "set_emission_sphere_radius", "get_emission_sphere_radius");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "emission_rect_extents", PROPERTY_HINT_NONE, "suffix:px"), "set_emission_rect_extents", "get_emission_rect_extents");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "emission_points"), "set_emission_points", "get_emission_points");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "emission_normals"), "set_emission_normals", "get_emission_normals");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_COLOR_ARRAY, "emission_colors"), "set_emission_colors", "get_emission_colors");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_ring_inner_radius"), "set_emission_ring_inner_radius", "get_emission_ring_inner_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_ring_radius"), "set_emission_ring_radius", "get_emission_ring_radius");
	ADD_GROUP("Particle Flags", "particle_flag_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "particle_flag_align_y"), "set_particle_flag", "get_particle_flag", PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY);
	ADD_GROUP("Direction", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "direction"), "set_direction", "get_direction");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "spread", PROPERTY_HINT_RANGE, "0,180,0.01"), "set_spread", "get_spread");
	ADD_GROUP("Gravity", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "gravity", PROPERTY_HINT_NONE, U"suffix:px/s\u00B2"), "set_gravity", "get_gravity");
	ADD_GROUP("Initial Velocity", "initial_");
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "initial_velocity_min", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater,suffix:px/s"), "set_param_min", "get_param_min", PARAM_INITIAL_LINEAR_VELOCITY);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "initial_velocity_max", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater,suffix:px/s"), "set_param_max", "get_param_max", PARAM_INITIAL_LINEAR_VELOCITY);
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
	BIND_ENUM_VALUE(PARTICLE_FLAG_ROTATE_Y); // Unused, but exposed for consistency with 3D.
	BIND_ENUM_VALUE(PARTICLE_FLAG_DISABLE_Z); // Unused, but exposed for consistency with 3D.
	BIND_ENUM_VALUE(PARTICLE_FLAG_MAX);

	BIND_ENUM_VALUE(EMISSION_SHAPE_POINT);
	BIND_ENUM_VALUE(EMISSION_SHAPE_SPHERE);
	BIND_ENUM_VALUE(EMISSION_SHAPE_SPHERE_SURFACE);
	BIND_ENUM_VALUE(EMISSION_SHAPE_RECTANGLE);
	BIND_ENUM_VALUE(EMISSION_SHAPE_POINTS);
	BIND_ENUM_VALUE(EMISSION_SHAPE_DIRECTED_POINTS);
	BIND_ENUM_VALUE(EMISSION_SHAPE_RING);
	BIND_ENUM_VALUE(EMISSION_SHAPE_MAX);
}

CPUParticles2D::CPUParticles2D() {
	mesh = RenderingSystem::get_singleton()->mesh_create();
	multimesh = RenderingSystem::get_singleton()->multimesh_create();
	RenderingSystem::get_singleton()->multimesh_set_mesh(multimesh, mesh);

	set_emitting(true);
	set_amount(8);
	set_use_local_coordinates(false);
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

	for (int i = 0; i < PARTICLE_FLAG_MAX; i++) {
		particle_flags[i] = false;
	}

	set_color(Color(1, 1, 1, 1));

	_update_mesh_texture();

	// CPUParticles2D defaults to interpolation off.
	// This is because the result often looks better when the particles are updated every frame.
	// Note that children will need to explicitly turn back on interpolation if they want to use it,
	// rather than relying on inherit mode.
	set_physics_interpolation_mode(Entity::PHYSICS_INTERPOLATION_MODE_OFF);
}

CPUParticles2D::~CPUParticles2D() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RS::get_singleton()->free_rid(multimesh);
	RS::get_singleton()->free_rid(mesh);
}
