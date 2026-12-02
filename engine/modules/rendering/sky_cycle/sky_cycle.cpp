/**************************************************************************/
/*  sky_cycle.cpp                                                         */

#include "sky_cycle.h"

#include "sky_lighting.h"
#include "sky_noise.h"
#include "sky_scatter.h"
#include "sky_shader.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/resources/environment.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/shader.h"
#include "scene/resources/sky.h"
#include "scene/spatial/light_spatial.h"

namespace {

// The ambient light of a night with no moon, in sRGB. It is a cool blue.
const Color NIGHT_AMBIENT_COLOR(0.35, 0.45, 0.7);

// A full moon high in the sky leaves this share of the stars out.
constexpr real_t STAR_MOON_WASH = 0.7;

// The twinkle phase turns this fast, in radians a second. The shader gives each
// star a whole number of turns, so the phase can wrap at one turn.
constexpr double TWINKLE_RATE = Math::PI;

// The cloud noise is one picture for every sky, so its seed is fixed. The
// cloud pattern is the same from one run to the next.
constexpr int CLOUD_NOISE_SIZE = 256;
constexpr uint32_t CLOUD_NOISE_SEED = 2024;
constexpr real_t CLOUD_ALTITUDE_MIN = 100.0;
constexpr real_t CLOUD_ALTITUDE_MAX = 6000.0;

// A light shines along its -Z axis, so +Z points at the body that lights.
Basis face_toward(const Vector3 &p_direction) {
	const Vector3 up = Math::abs(p_direction.y) > 0.99 ? Vector3(0, 0, 1) : Vector3(0, 1, 0);
	return Basis::looking_at(-p_direction, up);
}

// The solver works in linear color. Light and fog colors are sRGB.
void apply_light(DirectionalLight3D *p_light, const Vector3 &p_toward, const Color &p_color, real_t p_energy) {
	p_light->set_transform(Transform3D(face_toward(p_toward), Vector3()));
	p_light->set_color(p_color.linear_to_srgb());
	p_light->set_param(Light3D::PARAM_ENERGY, p_energy);
	p_light->set_visible(p_energy > 0.0);
}

} // namespace

void SkyCycle::set_date(int p_year, int p_month, int p_day, double p_hours) {
	const uint32_t before = calendar.get_revision();
	calendar.reset(p_year, p_month, p_day, p_hours);
	if (calendar.get_revision() != before) {
		solve();
	}
}

void SkyCycle::set_place(double p_latitude, double p_longitude) {
	ERR_FAIL_COND(!Math::is_finite(p_latitude) || !Math::is_finite(p_longitude));
	const SkyPlace next(p_latitude, p_longitude);
	if (next.get_latitude() == place.get_latitude() && next.get_longitude() == place.get_longitude()) {
		return;
	}
	place = next;
	solve();
}

void SkyCycle::solve() {
	const double ut_hours = calendar.get_hours() - utc_offset;
	const double days = SkyEphemeris::day_number(calendar.get_year(), calendar.get_month(), calendar.get_day(), ut_hours);
	solution = SkyEphemeris::solve(days, place);

	const Basis turn(Vector3(0, 1, 0), Math::deg_to_rad(north_offset));
	solution.sun = turn.xform(solution.sun);
	solution.moon = turn.xform(solution.moon);
	solution.sky_rotation = turn * solution.sky_rotation;
	solve_count++;
	update_sky();
}

DirectionalLight3D *SkyCycle::add_light(const StringName &p_name) {
	DirectionalLight3D *light = memnew(DirectionalLight3D);
	light->set_name(p_name);
	// The shader draws the discs, so the lights must not draw them again.
	light->set_sky_mode(DirectionalLight3D::SKY_MODE_LIGHT_ONLY);
	add_child(light, false, INTERNAL_MODE_FRONT);
	return light;
}

void SkyCycle::build_sky() {
	sun_light = add_light(SNAME("SunLight"));
	moon_light = add_light(SNAME("MoonLight"));

	sky_shader.instantiate();
	sky_shader->set_code(SkyShader::get_code(clouds_enabled));
	sky_material.instantiate();
	sky_material->set_shader(sky_shader);

	uniforms = SkyUniforms(sky_material);
	update_sky();
}

void SkyCycle::attach_environment() {
	Ref<Environment> active_environment = get_environment();
	if (active_environment.is_null()) {
		active_environment.instantiate();
		own_environment = active_environment;
		set_environment(active_environment);
	}
	// The author can set another Environment at any time, so each update checks that the sky is in it.
	const Ref<Sky> current = active_environment->get_sky();
	if (current.is_valid() && current->get_material().ptr() == sky_material.ptr()) {
		return;
	}
	Ref<Sky> built_sky;
	built_sky.instantiate();
	built_sky->set_material(sky_material);
	active_environment->set_background(Environment::BG_SKY);
	active_environment->set_sky(built_sky);
	active_environment->set_ambient_source(Environment::AMBIENT_SOURCE_SKY);
}

void SkyCycle::update_sky() {
	if (sky_material.is_null()) {
		return;
	}
	attach_environment();
	SkyScatterOptions options;
	options.air_thickness = air_thickness;
	options.haze = haze;
	const SkyScatterState state = SkyScatter::solve(solution.sun.y, options);
	write_uniforms(state);
	write_lighting(state);
}

void SkyCycle::write_uniforms(const SkyScatterState &p_state) {
	// The glow of the moon needs the moon up and the sun gone.
	const real_t moon_glow = solution.moon_illumination * p_state.night_amount * Math::smoothstep(real_t(0), real_t(0.1), solution.moon.y);

	uniforms.set(SNAME("sun_direction"), solution.sun);
	uniforms.set(SNAME("moon_direction"), solution.moon);
	uniforms.set(SNAME("rayleigh"), p_state.rayleigh);
	uniforms.set(SNAME("mie"), p_state.mie);
	uniforms.set(SNAME("light_low"), p_state.light_low);
	uniforms.set(SNAME("light_high"), p_state.light_high);
	uniforms.set(SNAME("sun_color"), p_state.sun_color);
	uniforms.set(SNAME("horizon_color"), p_state.horizon_color);
	uniforms.set(SNAME("moon_color"), p_state.moon_color);
	uniforms.set(SNAME("night_sky"), p_state.night_sky);
	uniforms.set(SNAME("moon_glow"), moon_glow);
	uniforms.set(SNAME("sun_disk_cos"), Math::cos(Math::deg_to_rad(sun_disk_size * 0.5)));
	uniforms.set(SNAME("moon_disk_cos"), Math::cos(Math::deg_to_rad(moon_disk_size * 0.5)));
	uniforms.set(SNAME("ground_color"), ground_color);
	uniforms.set(SNAME("moon_texture"), moon_texture);
	write_stars(p_state, moon_glow);
	write_clouds();
}

void SkyCycle::write_stars(const SkyScatterState &p_state, real_t p_moon_glow) {
	const real_t dark = p_state.night_amount * (1.0 - STAR_MOON_WASH * p_moon_glow);
	const real_t level = stars_enabled ? star_brightness * dark : 0.0;
	const real_t map_level = star_map.is_valid() ? star_map_energy * dark : 0.0;
	uniforms.set(SNAME("star_level"), level);
	uniforms.set(SNAME("star_map_level"), map_level);
	// By day the shader skips the stars, so nothing about them is written.
	if (level <= 0.0 && map_level <= 0.0) {
		return;
	}
	uniforms.set(SNAME("star_rotation"), solution.sky_rotation.transposed());
	uniforms.set(SNAME("star_twinkle"), twinkle_phase);
	uniforms.set(SNAME("star_map"), star_map);
}

void SkyCycle::write_lighting(const SkyScatterState &p_state) {
	SkyLightingOptions options;
	options.sun_energy = sun_energy;
	options.moon_energy = moon_energy;
	options.haze = haze;
	const SkyLightingState lighting = SkyLighting::solve(p_state, solution, options);

	apply_light(sun_light, solution.sun, lighting.sun_color, lighting.sun_energy);
	sun_light->set_shadow(sun_shadows);
	apply_light(moon_light, solution.moon, lighting.moon_color, lighting.moon_energy);

	const Ref<Environment> active_environment = get_environment();
	active_environment->set_ambient_light_color(NIGHT_AMBIENT_COLOR);
	active_environment->set_ambient_light_energy(night_ambient);
	active_environment->set_ambient_light_sky_contribution(lighting.ambient_sky_contribution);
	active_environment->set_tonemap_exposure(lighting.exposure);

	// The shader draws the haze in the sky itself, so the fog leaves the sky alone.
	active_environment->set_fog_enabled(fog_enabled);
	active_environment->set_fog_light_color(lighting.fog_color.linear_to_srgb());
	active_environment->set_fog_density(fog_density);
	active_environment->set_fog_sun_scatter(lighting.fog_sun_scatter);
	active_environment->set_fog_aerial_perspective(lighting.fog_aerial_perspective);
	active_environment->set_fog_sky_affect(0.0);
}

void SkyCycle::write_clouds() {
	if (!clouds_enabled) {
		return;
	}
	if (cloud_noise.is_null()) {
		cloud_noise = ImageTexture::create_from_image(SkyNoise::bake(CLOUD_NOISE_SIZE, CLOUD_NOISE_SEED));
	}
	uniforms.set(SNAME("cloud_noise"), cloud_noise);
	uniforms.set(SNAME("cloud_coverage"), cloud_coverage);
	uniforms.set(SNAME("cloud_density"), cloud_density);
	uniforms.set(SNAME("cloud_altitude"), cloud_altitude);
	uniforms.set(SNAME("cirrus_coverage"), cirrus_coverage);
	uniforms.set(SNAME("cloud_offset"), cloud_offset);
}

void SkyCycle::drift_clouds(double p_seconds) {
	if (!clouds_enabled || sky_material.is_null()) {
		return;
	}
	// The noise at a point of the sky moves against the offset, so the offset runs backwards to carry the clouds with the wind.
	const Vector2 step = cloud_wind * real_t(p_seconds / SkyShader::CLOUD_TILE);
	cloud_offset = Vector2(Math::fposmod(cloud_offset.x - step.x, real_t(1)), Math::fposmod(cloud_offset.y - step.y, real_t(1)));
	uniforms.set(SNAME("cloud_offset"), cloud_offset);
}

bool SkyCycle::needs_frame() const {
	const bool drifting = clouds_enabled && cloud_wind != Vector2();
	return (day_length > 0.0 || drifting) && !Engine::get_singleton()->is_editor_hint();
}

void SkyCycle::update_frame_processing() {
	set_internal_frame_enabled(needs_frame());
}

void SkyCycle::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_STAGE: {
			update_frame_processing();
		} break;

		case NOTIFICATION_START: {
			if (sky_material.is_null()) {
				build_sky();
			}
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			advance_clock(get_frame_delta());
		} break;
	}
}

void SkyCycle::_validate_property(PropertyInfo &p_property) const {
	// The sky this entity makes is built again on each ready, so a scene never stores it.
	if (p_property.name == "environment" && own_environment.is_valid() && get_environment() == own_environment) {
		p_property.usage &= ~PROPERTY_USAGE_STORAGE;
	}
}

void SkyCycle::set_year(int p_year) {
	set_date(p_year, calendar.get_month(), calendar.get_day(), calendar.get_hours());
}

int SkyCycle::get_year() const {
	return calendar.get_year();
}

void SkyCycle::set_month(int p_month) {
	set_date(calendar.get_year(), p_month, calendar.get_day(), calendar.get_hours());
}

int SkyCycle::get_month() const {
	return calendar.get_month();
}

void SkyCycle::set_day(int p_day) {
	set_date(calendar.get_year(), calendar.get_month(), p_day, calendar.get_hours());
}

int SkyCycle::get_day() const {
	return calendar.get_day();
}

void SkyCycle::set_time_of_day(double p_hours) {
	set_date(calendar.get_year(), calendar.get_month(), calendar.get_day(), p_hours);
}

double SkyCycle::get_time_of_day() const {
	return calendar.get_hours();
}

void SkyCycle::set_day_length(double p_seconds) {
	ERR_FAIL_COND(!Math::is_finite(p_seconds));
	day_length = MAX(p_seconds, 0.0);
	update_frame_processing();
}

double SkyCycle::get_day_length() const {
	return day_length;
}

void SkyCycle::set_utc_offset(double p_hours) {
	ERR_FAIL_COND(!Math::is_finite(p_hours));
	const double next = CLAMP(p_hours, -14.0, 14.0);
	if (next == utc_offset) {
		return;
	}
	utc_offset = next;
	solve();
}

double SkyCycle::get_utc_offset() const {
	return utc_offset;
}

void SkyCycle::set_latitude(double p_degrees) {
	set_place(p_degrees, place.get_longitude());
}

double SkyCycle::get_latitude() const {
	return place.get_latitude();
}

void SkyCycle::set_longitude(double p_degrees) {
	set_place(place.get_latitude(), p_degrees);
}

double SkyCycle::get_longitude() const {
	return place.get_longitude();
}

void SkyCycle::set_north_offset(double p_degrees) {
	ERR_FAIL_COND(!Math::is_finite(p_degrees));
	if (p_degrees == north_offset) {
		return;
	}
	north_offset = p_degrees;
	solve();
}

double SkyCycle::get_north_offset() const {
	return north_offset;
}

void SkyCycle::set_air_thickness(real_t p_thickness) {
	ERR_FAIL_COND(!Math::is_finite(p_thickness));
	air_thickness = MAX(p_thickness, real_t(0));
	update_sky();
}

real_t SkyCycle::get_air_thickness() const {
	return air_thickness;
}

void SkyCycle::set_haze(real_t p_haze) {
	ERR_FAIL_COND(!Math::is_finite(p_haze));
	haze = MAX(p_haze, real_t(0));
	update_sky();
}

real_t SkyCycle::get_haze() const {
	return haze;
}

void SkyCycle::set_ground_color(const Color &p_color) {
	ground_color = p_color;
	update_sky();
}

Color SkyCycle::get_ground_color() const {
	return ground_color;
}

void SkyCycle::set_sun_disk_size(real_t p_degrees) {
	ERR_FAIL_COND(!Math::is_finite(p_degrees));
	sun_disk_size = CLAMP(p_degrees, real_t(0), real_t(90));
	update_sky();
}

real_t SkyCycle::get_sun_disk_size() const {
	return sun_disk_size;
}

void SkyCycle::set_moon_disk_size(real_t p_degrees) {
	ERR_FAIL_COND(!Math::is_finite(p_degrees));
	moon_disk_size = CLAMP(p_degrees, real_t(0), real_t(90));
	update_sky();
}

real_t SkyCycle::get_moon_disk_size() const {
	return moon_disk_size;
}

void SkyCycle::set_moon_texture(const Ref<Texture2D> &p_texture) {
	moon_texture = p_texture;
	update_sky();
}

Ref<Texture2D> SkyCycle::get_moon_texture() const {
	return moon_texture;
}

void SkyCycle::set_sun_energy(real_t p_energy) {
	ERR_FAIL_COND(!Math::is_finite(p_energy));
	sun_energy = MAX(p_energy, real_t(0));
	update_sky();
}

real_t SkyCycle::get_sun_energy() const {
	return sun_energy;
}

void SkyCycle::set_moon_energy(real_t p_energy) {
	ERR_FAIL_COND(!Math::is_finite(p_energy));
	moon_energy = MAX(p_energy, real_t(0));
	update_sky();
}

real_t SkyCycle::get_moon_energy() const {
	return moon_energy;
}

void SkyCycle::set_sun_shadows(bool p_enabled) {
	sun_shadows = p_enabled;
	update_sky();
}

bool SkyCycle::has_sun_shadows() const {
	return sun_shadows;
}

void SkyCycle::set_night_ambient(real_t p_energy) {
	ERR_FAIL_COND(!Math::is_finite(p_energy));
	night_ambient = MAX(p_energy, real_t(0));
	update_sky();
}

real_t SkyCycle::get_night_ambient() const {
	return night_ambient;
}

void SkyCycle::set_fog_enabled(bool p_enabled) {
	fog_enabled = p_enabled;
	update_sky();
}

bool SkyCycle::is_fog_enabled() const {
	return fog_enabled;
}

void SkyCycle::set_fog_density(real_t p_density) {
	ERR_FAIL_COND(!Math::is_finite(p_density));
	fog_density = MAX(p_density, real_t(0));
	update_sky();
}

real_t SkyCycle::get_fog_density() const {
	return fog_density;
}

void SkyCycle::set_stars_enabled(bool p_enabled) {
	stars_enabled = p_enabled;
	update_sky();
}

bool SkyCycle::is_stars_enabled() const {
	return stars_enabled;
}

void SkyCycle::set_star_brightness(real_t p_brightness) {
	ERR_FAIL_COND(!Math::is_finite(p_brightness));
	star_brightness = MAX(p_brightness, real_t(0));
	update_sky();
}

real_t SkyCycle::get_star_brightness() const {
	return star_brightness;
}

void SkyCycle::set_star_map(const Ref<Texture2D> &p_texture) {
	star_map = p_texture;
	update_sky();
}

Ref<Texture2D> SkyCycle::get_star_map() const {
	return star_map;
}

void SkyCycle::set_star_map_energy(real_t p_energy) {
	ERR_FAIL_COND(!Math::is_finite(p_energy));
	star_map_energy = MAX(p_energy, real_t(0));
	update_sky();
}

real_t SkyCycle::get_star_map_energy() const {
	return star_map_energy;
}

void SkyCycle::set_clouds_enabled(bool p_enabled) {
	if (p_enabled == clouds_enabled) {
		return;
	}
	clouds_enabled = p_enabled;
	// The shader without clouds has no half resolution pass, so the code is swapped, not only switched.
	if (sky_shader.is_valid()) {
		sky_shader->set_code(SkyShader::get_code(clouds_enabled));
	}
	update_frame_processing();
	update_sky();
}

bool SkyCycle::is_clouds_enabled() const {
	return clouds_enabled;
}

void SkyCycle::set_cloud_coverage(real_t p_coverage) {
	ERR_FAIL_COND(!Math::is_finite(p_coverage));
	cloud_coverage = CLAMP(p_coverage, real_t(0), real_t(1));
	update_sky();
}

real_t SkyCycle::get_cloud_coverage() const {
	return cloud_coverage;
}

void SkyCycle::set_cloud_density(real_t p_density) {
	ERR_FAIL_COND(!Math::is_finite(p_density));
	cloud_density = MAX(p_density, real_t(0));
	update_sky();
}

real_t SkyCycle::get_cloud_density() const {
	return cloud_density;
}

void SkyCycle::set_cloud_altitude(real_t p_meters) {
	ERR_FAIL_COND(!Math::is_finite(p_meters));
	cloud_altitude = CLAMP(p_meters, CLOUD_ALTITUDE_MIN, CLOUD_ALTITUDE_MAX);
	update_sky();
}

real_t SkyCycle::get_cloud_altitude() const {
	return cloud_altitude;
}

void SkyCycle::set_cloud_wind(const Vector2 &p_meters_per_second) {
	ERR_FAIL_COND(!p_meters_per_second.is_finite());
	cloud_wind = p_meters_per_second;
	update_frame_processing();
}

Vector2 SkyCycle::get_cloud_wind() const {
	return cloud_wind;
}

void SkyCycle::set_cirrus_coverage(real_t p_coverage) {
	ERR_FAIL_COND(!Math::is_finite(p_coverage));
	cirrus_coverage = CLAMP(p_coverage, real_t(0), real_t(1));
	update_sky();
}

real_t SkyCycle::get_cirrus_coverage() const {
	return cirrus_coverage;
}

void SkyCycle::advance_clock(double p_seconds) {
	if (!Math::is_finite(p_seconds)) {
		return;
	}
	pending_seconds += p_seconds;
	if (Math::abs(pending_seconds) < WRITE_STEP) {
		return;
	}
	const double seconds = pending_seconds;
	pending_seconds = 0.0;

	drift_clouds(seconds);
	if (day_length <= 0.0) {
		return;
	}
	twinkle_phase = Math::fmod(twinkle_phase + seconds * TWINKLE_RATE, Math::TAU);
	const uint32_t before = calendar.get_revision();
	calendar.advance(seconds * 24.0 / day_length);
	if (calendar.get_revision() != before) {
		solve();
	}
}

Vector3 SkyCycle::get_sun_direction() const {
	return solution.sun;
}

Vector3 SkyCycle::get_moon_direction() const {
	return solution.moon;
}

real_t SkyCycle::get_moon_illumination() const {
	return solution.moon_illumination;
}

bool SkyCycle::is_day() const {
	return solution.sun.y > 0.0;
}

uint32_t SkyCycle::get_solve_count() const {
	return solve_count;
}

uint32_t SkyCycle::get_uniform_write_count() const {
	return uniforms.get_write_count();
}

void SkyCycle::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_year", "year"), &SkyCycle::set_year);
	ClassRegistry::bind_method(D_METHOD("get_year"), &SkyCycle::get_year);
	ClassRegistry::bind_method(D_METHOD("set_month", "month"), &SkyCycle::set_month);
	ClassRegistry::bind_method(D_METHOD("get_month"), &SkyCycle::get_month);
	ClassRegistry::bind_method(D_METHOD("set_day", "day"), &SkyCycle::set_day);
	ClassRegistry::bind_method(D_METHOD("get_day"), &SkyCycle::get_day);
	ClassRegistry::bind_method(D_METHOD("set_time_of_day", "hours"), &SkyCycle::set_time_of_day);
	ClassRegistry::bind_method(D_METHOD("get_time_of_day"), &SkyCycle::get_time_of_day);
	ClassRegistry::bind_method(D_METHOD("set_day_length", "seconds"), &SkyCycle::set_day_length);
	ClassRegistry::bind_method(D_METHOD("get_day_length"), &SkyCycle::get_day_length);
	ClassRegistry::bind_method(D_METHOD("set_utc_offset", "hours"), &SkyCycle::set_utc_offset);
	ClassRegistry::bind_method(D_METHOD("get_utc_offset"), &SkyCycle::get_utc_offset);
	ClassRegistry::bind_method(D_METHOD("set_latitude", "degrees"), &SkyCycle::set_latitude);
	ClassRegistry::bind_method(D_METHOD("get_latitude"), &SkyCycle::get_latitude);
	ClassRegistry::bind_method(D_METHOD("set_longitude", "degrees"), &SkyCycle::set_longitude);
	ClassRegistry::bind_method(D_METHOD("get_longitude"), &SkyCycle::get_longitude);
	ClassRegistry::bind_method(D_METHOD("set_north_offset", "degrees"), &SkyCycle::set_north_offset);
	ClassRegistry::bind_method(D_METHOD("get_north_offset"), &SkyCycle::get_north_offset);

	ClassRegistry::bind_method(D_METHOD("set_air_thickness", "thickness"), &SkyCycle::set_air_thickness);
	ClassRegistry::bind_method(D_METHOD("get_air_thickness"), &SkyCycle::get_air_thickness);
	ClassRegistry::bind_method(D_METHOD("set_haze", "haze"), &SkyCycle::set_haze);
	ClassRegistry::bind_method(D_METHOD("get_haze"), &SkyCycle::get_haze);
	ClassRegistry::bind_method(D_METHOD("set_ground_color", "color"), &SkyCycle::set_ground_color);
	ClassRegistry::bind_method(D_METHOD("get_ground_color"), &SkyCycle::get_ground_color);
	ClassRegistry::bind_method(D_METHOD("set_sun_disk_size", "degrees"), &SkyCycle::set_sun_disk_size);
	ClassRegistry::bind_method(D_METHOD("get_sun_disk_size"), &SkyCycle::get_sun_disk_size);
	ClassRegistry::bind_method(D_METHOD("set_moon_disk_size", "degrees"), &SkyCycle::set_moon_disk_size);
	ClassRegistry::bind_method(D_METHOD("get_moon_disk_size"), &SkyCycle::get_moon_disk_size);
	ClassRegistry::bind_method(D_METHOD("set_moon_texture", "texture"), &SkyCycle::set_moon_texture);
	ClassRegistry::bind_method(D_METHOD("get_moon_texture"), &SkyCycle::get_moon_texture);

	ClassRegistry::bind_method(D_METHOD("set_sun_energy", "energy"), &SkyCycle::set_sun_energy);
	ClassRegistry::bind_method(D_METHOD("get_sun_energy"), &SkyCycle::get_sun_energy);
	ClassRegistry::bind_method(D_METHOD("set_moon_energy", "energy"), &SkyCycle::set_moon_energy);
	ClassRegistry::bind_method(D_METHOD("get_moon_energy"), &SkyCycle::get_moon_energy);
	ClassRegistry::bind_method(D_METHOD("set_sun_shadows", "enabled"), &SkyCycle::set_sun_shadows);
	ClassRegistry::bind_method(D_METHOD("has_sun_shadows"), &SkyCycle::has_sun_shadows);
	ClassRegistry::bind_method(D_METHOD("set_night_ambient", "energy"), &SkyCycle::set_night_ambient);
	ClassRegistry::bind_method(D_METHOD("get_night_ambient"), &SkyCycle::get_night_ambient);
	ClassRegistry::bind_method(D_METHOD("set_fog_enabled", "enabled"), &SkyCycle::set_fog_enabled);
	ClassRegistry::bind_method(D_METHOD("is_fog_enabled"), &SkyCycle::is_fog_enabled);
	ClassRegistry::bind_method(D_METHOD("set_fog_density", "density"), &SkyCycle::set_fog_density);
	ClassRegistry::bind_method(D_METHOD("get_fog_density"), &SkyCycle::get_fog_density);

	ClassRegistry::bind_method(D_METHOD("set_stars_enabled", "enabled"), &SkyCycle::set_stars_enabled);
	ClassRegistry::bind_method(D_METHOD("is_stars_enabled"), &SkyCycle::is_stars_enabled);
	ClassRegistry::bind_method(D_METHOD("set_star_brightness", "brightness"), &SkyCycle::set_star_brightness);
	ClassRegistry::bind_method(D_METHOD("get_star_brightness"), &SkyCycle::get_star_brightness);
	ClassRegistry::bind_method(D_METHOD("set_star_map", "texture"), &SkyCycle::set_star_map);
	ClassRegistry::bind_method(D_METHOD("get_star_map"), &SkyCycle::get_star_map);
	ClassRegistry::bind_method(D_METHOD("set_star_map_energy", "energy"), &SkyCycle::set_star_map_energy);
	ClassRegistry::bind_method(D_METHOD("get_star_map_energy"), &SkyCycle::get_star_map_energy);

	ClassRegistry::bind_method(D_METHOD("set_clouds_enabled", "enabled"), &SkyCycle::set_clouds_enabled);
	ClassRegistry::bind_method(D_METHOD("is_clouds_enabled"), &SkyCycle::is_clouds_enabled);
	ClassRegistry::bind_method(D_METHOD("set_cloud_coverage", "coverage"), &SkyCycle::set_cloud_coverage);
	ClassRegistry::bind_method(D_METHOD("get_cloud_coverage"), &SkyCycle::get_cloud_coverage);
	ClassRegistry::bind_method(D_METHOD("set_cloud_density", "density"), &SkyCycle::set_cloud_density);
	ClassRegistry::bind_method(D_METHOD("get_cloud_density"), &SkyCycle::get_cloud_density);
	ClassRegistry::bind_method(D_METHOD("set_cloud_altitude", "meters"), &SkyCycle::set_cloud_altitude);
	ClassRegistry::bind_method(D_METHOD("get_cloud_altitude"), &SkyCycle::get_cloud_altitude);
	ClassRegistry::bind_method(D_METHOD("set_cloud_wind", "meters_per_second"), &SkyCycle::set_cloud_wind);
	ClassRegistry::bind_method(D_METHOD("get_cloud_wind"), &SkyCycle::get_cloud_wind);
	ClassRegistry::bind_method(D_METHOD("set_cirrus_coverage", "coverage"), &SkyCycle::set_cirrus_coverage);
	ClassRegistry::bind_method(D_METHOD("get_cirrus_coverage"), &SkyCycle::get_cirrus_coverage);

	ClassRegistry::bind_method(D_METHOD("advance_clock", "seconds"), &SkyCycle::advance_clock);
	ClassRegistry::bind_method(D_METHOD("get_sun_direction"), &SkyCycle::get_sun_direction);
	ClassRegistry::bind_method(D_METHOD("get_moon_direction"), &SkyCycle::get_moon_direction);
	ClassRegistry::bind_method(D_METHOD("get_moon_illumination"), &SkyCycle::get_moon_illumination);
	ClassRegistry::bind_method(D_METHOD("is_day"), &SkyCycle::is_day);

	// The date properties come in the order a date is checked in.
	ADD_GROUP("Time", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "year", PROPERTY_HINT_RANGE, "1,9999,1"), "set_year", "get_year");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "month", PROPERTY_HINT_RANGE, "1,12,1"), "set_month", "get_month");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "day", PROPERTY_HINT_RANGE, "1,31,1"), "set_day", "get_day");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time_of_day", PROPERTY_HINT_RANGE, "0,24,0.01,suffix:h"), "set_time_of_day", "get_time_of_day");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "day_length", PROPERTY_HINT_RANGE, "0,86400,0.1,or_greater,suffix:s"), "set_day_length", "get_day_length");

	ADD_GROUP("Place", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "utc_offset", PROPERTY_HINT_RANGE, "-14,14,0.25,suffix:h"), "set_utc_offset", "get_utc_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "latitude", PROPERTY_HINT_RANGE, "-90,90,0.001,degrees"), "set_latitude", "get_latitude");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "longitude", PROPERTY_HINT_RANGE, "-180,180,0.001,degrees"), "set_longitude", "get_longitude");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "north_offset", PROPERTY_HINT_RANGE, "-360,360,0.1,degrees"), "set_north_offset", "get_north_offset");

	ADD_GROUP("Atmosphere", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "air_thickness", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater"), "set_air_thickness", "get_air_thickness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "haze", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater"), "set_haze", "get_haze");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "ground_color"), "set_ground_color", "get_ground_color");

	ADD_GROUP("Discs", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sun_disk_size", PROPERTY_HINT_RANGE, "0,90,0.01,degrees"), "set_sun_disk_size", "get_sun_disk_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "moon_disk_size", PROPERTY_HINT_RANGE, "0,90,0.01,degrees"), "set_moon_disk_size", "get_moon_disk_size");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "moon_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_moon_texture", "get_moon_texture");

	ADD_GROUP("Stars", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "stars_enabled"), "set_stars_enabled", "is_stars_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "star_brightness", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater"), "set_star_brightness", "get_star_brightness");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "star_map", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_star_map", "get_star_map");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "star_map_energy", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater"), "set_star_map_energy", "get_star_map_energy");

	ADD_GROUP("Clouds", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "clouds_enabled"), "set_clouds_enabled", "is_clouds_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cloud_coverage", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_cloud_coverage", "get_cloud_coverage");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cloud_density", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_cloud_density", "get_cloud_density");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cloud_altitude", PROPERTY_HINT_RANGE, "100,6000,1,suffix:m"), "set_cloud_altitude", "get_cloud_altitude");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "cloud_wind", PROPERTY_HINT_NONE, "suffix:m/s"), "set_cloud_wind", "get_cloud_wind");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cirrus_coverage", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_cirrus_coverage", "get_cirrus_coverage");

	ADD_GROUP("Lighting", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sun_energy", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"), "set_sun_energy", "get_sun_energy");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "moon_energy", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"), "set_moon_energy", "get_moon_energy");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sun_shadows"), "set_sun_shadows", "has_sun_shadows");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "night_ambient", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_night_ambient", "get_night_ambient");

	ADD_GROUP("Fog", "fog_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "fog_enabled"), "set_fog_enabled", "is_fog_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fog_density", PROPERTY_HINT_RANGE, "0,1,0.0001,or_greater"), "set_fog_density", "get_fog_density");
}

SkyCycle::SkyCycle() {
	solve();
}
