/**************************************************************************/
/*  sky_cycle.cpp                                                         */

#include "sky_cycle.h"

#include "sky_scatter.h"
#include "sky_shader.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/resources/environment.h"
#include "scene/resources/shader.h"
#include "scene/resources/sky.h"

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

void SkyCycle::build_sky() {
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(SkyShader::get_code());
	sky_material.instantiate();
	sky_material->set_shader(shader);

	Ref<Sky> built_sky;
	built_sky.instantiate();
	built_sky->set_material(sky_material);

	Ref<Environment> environment = get_environment();
	if (environment.is_null()) {
		environment.instantiate();
		own_environment = environment;
		set_environment(environment);
	}
	environment->set_background(Environment::BG_SKY);
	environment->set_sky(built_sky);
	environment->set_ambient_source(Environment::AMBIENT_SOURCE_SKY);

	uniforms = SkyUniforms(sky_material);
	update_sky();
}

void SkyCycle::update_sky() {
	if (sky_material.is_null()) {
		return;
	}
	SkyScatterOptions options;
	options.air_thickness = air_thickness;
	options.haze = haze;
	const SkyScatterState state = SkyScatter::solve(solution.sun.y, options);

	// The glow of the moon needs the moon up and the sun gone.
	const real_t moon_glow = solution.moon_illumination * state.night_amount * Math::smoothstep(real_t(0), real_t(0.1), solution.moon.y);

	uniforms.set(SNAME("sun_direction"), solution.sun);
	uniforms.set(SNAME("moon_direction"), solution.moon);
	uniforms.set(SNAME("rayleigh"), state.rayleigh);
	uniforms.set(SNAME("mie"), state.mie);
	uniforms.set(SNAME("light_low"), state.light_low);
	uniforms.set(SNAME("light_high"), state.light_high);
	uniforms.set(SNAME("sun_color"), state.sun_color);
	uniforms.set(SNAME("horizon_color"), state.horizon_color);
	uniforms.set(SNAME("moon_color"), state.moon_color);
	uniforms.set(SNAME("night_sky"), state.night_sky);
	uniforms.set(SNAME("moon_glow"), moon_glow);
	uniforms.set(SNAME("sun_disk_cos"), Math::cos(Math::deg_to_rad(sun_disk_size * 0.5)));
	uniforms.set(SNAME("moon_disk_cos"), Math::cos(Math::deg_to_rad(moon_disk_size * 0.5)));
	uniforms.set(SNAME("ground_color"), ground_color);
	uniforms.set(SNAME("moon_texture"), moon_texture);
}

bool SkyCycle::is_clock_running() const {
	return day_length > 0.0 && !Engine::get_singleton()->is_editor_hint();
}

void SkyCycle::update_clock_processing() {
	set_internal_frame_enabled(is_clock_running());
}

void SkyCycle::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_STAGE: {
			update_clock_processing();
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
	update_clock_processing();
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

void SkyCycle::advance_clock(double p_seconds) {
	if (day_length <= 0.0) {
		return;
	}
	const uint32_t before = calendar.get_revision();
	calendar.advance(p_seconds * 24.0 / day_length);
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
}

SkyCycle::SkyCycle() {
	solve();
}
