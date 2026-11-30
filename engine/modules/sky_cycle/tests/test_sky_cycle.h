/**************************************************************************/
/*  test_sky_cycle.h                                                      */

#pragma once

#include "../sky_cycle.h"

#include "core/config/engine.h"
#include "core/io/image.h"
#include "scene/resources/environment.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/material.h"
#include "scene/resources/prefab.h"
#include "scene/resources/shader.h"
#include "scene/resources/sky.h"
#include "scene/stage/stage.h"
#include "tests/test_macros.h"

namespace TestSkyCycle {

// A sky at the equator on the March equinox, with its clock stopped.
static SkyCycle *make_equinox_sky(double p_hours) {
	SkyCycle *sky = memnew(SkyCycle);
	sky->set_day_length(0.0);
	sky->set_year(2000);
	sky->set_month(3);
	sky->set_day(20);
	sky->set_time_of_day(p_hours);
	sky->set_latitude(0.0);
	sky->set_longitude(0.0);
	return sky;
}

static void enter_stage(SkyCycle *p_sky) {
	Stage::get_singleton()->get_root()->add_child(p_sky);
}

static void leave_stage(SkyCycle *p_sky) {
	Stage::get_singleton()->get_root()->remove_child(p_sky);
	memdelete(p_sky);
}

static Ref<ShaderMaterial> get_sky_material(const SkyCycle *p_sky) {
	Ref<Environment> environment = p_sky->get_environment();
	REQUIRE(environment.is_valid());
	REQUIRE(environment->get_sky().is_valid());
	return environment->get_sky()->get_material();
}

TEST_CASE("[Sky][SkyCycle] Properties round trip and clamp") {
	SkyCycle *sky = memnew(SkyCycle);
	sky->set_year(2031);
	sky->set_month(2);
	sky->set_day(30);
	sky->set_time_of_day(7.5);
	sky->set_day_length(120.0);
	sky->set_utc_offset(2.0);
	sky->set_latitude(120.0);
	sky->set_longitude(190.0);
	sky->set_north_offset(15.0);

	CHECK(sky->get_year() == 2031);
	CHECK(sky->get_month() == 2);
	CHECK(sky->get_day() == 28);
	CHECK(sky->get_time_of_day() == doctest::Approx(7.5));
	CHECK(sky->get_day_length() == doctest::Approx(120.0));
	CHECK(sky->get_utc_offset() == doctest::Approx(2.0));
	CHECK(sky->get_latitude() == doctest::Approx(90.0));
	CHECK(sky->get_longitude() == doctest::Approx(-170.0));
	CHECK(sky->get_north_offset() == doctest::Approx(15.0));

	sky->set_day_length(-5.0);
	CHECK(sky->get_day_length() == doctest::Approx(0.0));
	memdelete(sky);
}

TEST_CASE("[Sky][SkyCycle] A prefab keeps the time, date, place and speed") {
	SkyCycle *sky = memnew(SkyCycle);
	// Properties save in this order, so a day is checked against its own month.
	sky->set_year(2028);
	sky->set_month(12);
	sky->set_day(31);
	sky->set_time_of_day(18.25);
	sky->set_day_length(300.0);
	sky->set_utc_offset(-5.0);
	sky->set_latitude(-33.9);
	sky->set_longitude(151.2);
	sky->set_north_offset(30.0);

	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(sky) == OK);
	memdelete(sky);

	SkyCycle *copy = Object::cast_to<SkyCycle>(prefab->instantiate(Prefab::GEN_EDIT_STATE_DISABLED));
	REQUIRE(copy != nullptr);
	CHECK(copy->get_year() == 2028);
	CHECK(copy->get_month() == 12);
	CHECK(copy->get_day() == 31);
	CHECK(copy->get_time_of_day() == doctest::Approx(18.25));
	CHECK(copy->get_day_length() == doctest::Approx(300.0));
	CHECK(copy->get_utc_offset() == doctest::Approx(-5.0));
	CHECK(copy->get_latitude() == doctest::Approx(-33.9));
	CHECK(copy->get_longitude() == doctest::Approx(151.2));
	CHECK(copy->get_north_offset() == doctest::Approx(30.0));
	memdelete(copy);
}

TEST_CASE("[Sky][SkyCycle] The sun is overhead at noon and gone at midnight") {
	SkyCycle *noon = make_equinox_sky(12.0);
	CHECK(noon->is_day());
	CHECK(noon->get_sun_direction().y > 0.99);
	memdelete(noon);

	SkyCycle *midnight = make_equinox_sky(0.0);
	CHECK_FALSE(midnight->is_day());
	CHECK(midnight->get_sun_direction().y < -0.99);
	memdelete(midnight);
}

TEST_CASE("[Sky][SkyCycle] The utc offset moves the clock against the sun") {
	SkyCycle *sky = make_equinox_sky(14.0);
	sky->set_utc_offset(2.0);
	CHECK(sky->get_sun_direction().y > 0.99);
	memdelete(sky);
}

TEST_CASE("[Sky][SkyCycle] Directions are unit vectors and the moon shows a phase") {
	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_year(2024);
	sky->set_month(1);
	sky->set_day(25);
	CHECK(sky->get_sun_direction().length() == doctest::Approx(1.0));
	CHECK(sky->get_moon_direction().length() == doctest::Approx(1.0));
	CHECK(sky->get_moon_illumination() > 0.9);
	memdelete(sky);
}

TEST_CASE("[Sky][SkyCycle] North offset turns the directions about the up axis") {
	SkyCycle *sky = make_equinox_sky(9.0);
	const Vector3 before = sky->get_sun_direction();
	REQUIRE(before.y > 0.2);
	REQUIRE(before.y < 0.95);

	sky->set_north_offset(90.0);
	const Vector3 expected = Basis(Vector3(0, 1, 0), Math::PI / 2.0).xform(before);
	CHECK(sky->get_sun_direction().is_equal_approx(expected));
	memdelete(sky);
}

TEST_CASE("[Sky][SkyCycle] The sky solves once for a change and never while paused") {
	SkyCycle *sky = make_equinox_sky(6.0);
	const uint32_t start = sky->get_solve_count();

	sky->set_time_of_day(7.0);
	CHECK(sky->get_solve_count() == start + 1);
	sky->set_time_of_day(7.0);
	CHECK(sky->get_solve_count() == start + 1);

	sky->advance_clock(1000.0);
	CHECK(sky->get_solve_count() == start + 1);
	CHECK(sky->get_time_of_day() == doctest::Approx(7.0));

	sky->set_day_length(24.0);
	sky->advance_clock(2.0);
	CHECK(sky->get_solve_count() == start + 2);
	CHECK(sky->get_time_of_day() == doctest::Approx(9.0));
	memdelete(sky);
}

TEST_CASE("[Sky][SkyCycle] A running clock rolls into the next day") {
	SkyCycle *sky = make_equinox_sky(23.0);
	sky->set_day_length(24.0);
	sky->advance_clock(2.0);
	CHECK(sky->get_day() == 21);
	CHECK(sky->get_time_of_day() == doctest::Approx(1.0));
	memdelete(sky);
}

TEST_CASE("[Sky][SkyCycle] The clock runs only in a game, and only when a day has a length") {
	SkyCycle *sky = memnew(SkyCycle);
	sky->set_day_length(0.0);
	CHECK_FALSE(sky->is_internal_frame_enabled());
	sky->set_day_length(60.0);
	CHECK(sky->is_internal_frame_enabled());
	sky->set_day_length(0.0);
	CHECK_FALSE(sky->is_internal_frame_enabled());
	memdelete(sky);

	Engine::get_singleton()->set_editor_hint(true);
	SkyCycle *editor_sky = memnew(SkyCycle);
	editor_sky->set_day_length(60.0);
	CHECK_FALSE(editor_sky->is_internal_frame_enabled());
	memdelete(editor_sky);
	Engine::get_singleton()->set_editor_hint(false);
}

TEST_CASE("[Sky][SkyCycle] The look properties round trip and clamp") {
	SkyCycle *sky = memnew(SkyCycle);
	sky->set_air_thickness(-1.0);
	CHECK(sky->get_air_thickness() == doctest::Approx(0.0));
	sky->set_air_thickness(1.5);
	sky->set_haze(-3.0);
	CHECK(sky->get_haze() == doctest::Approx(0.0));
	sky->set_haze(2.5);
	sky->set_ground_color(Color(0.1, 0.2, 0.3));
	sky->set_sun_disk_size(500.0);
	CHECK(sky->get_sun_disk_size() == doctest::Approx(90.0));
	sky->set_sun_disk_size(2.5);
	sky->set_moon_disk_size(-1.0);
	CHECK(sky->get_moon_disk_size() == doctest::Approx(0.0));
	sky->set_moon_disk_size(4.0);

	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(sky) == OK);
	memdelete(sky);

	SkyCycle *copy = Object::cast_to<SkyCycle>(prefab->instantiate(Prefab::GEN_EDIT_STATE_DISABLED));
	REQUIRE(copy != nullptr);
	CHECK(copy->get_air_thickness() == doctest::Approx(1.5));
	CHECK(copy->get_haze() == doctest::Approx(2.5));
	CHECK(copy->get_ground_color().is_equal_approx(Color(0.1, 0.2, 0.3)));
	CHECK(copy->get_sun_disk_size() == doctest::Approx(2.5));
	CHECK(copy->get_moon_disk_size() == doctest::Approx(4.0));
	memdelete(copy);
}

TEST_CASE("[Sky][SkyCycle][Stage] A ready entity builds a sky, a shader material and a sky environment") {
	SkyCycle *sky = make_equinox_sky(12.0);
	CHECK(sky->get_environment().is_null());
	enter_stage(sky);

	Ref<Environment> environment = sky->get_environment();
	REQUIRE(environment.is_valid());
	CHECK(environment->get_background() == Environment::BG_SKY);
	CHECK(environment->get_ambient_source() == Environment::AMBIENT_SOURCE_SKY);

	Ref<ShaderMaterial> material = get_sky_material(sky);
	REQUIRE(material.is_valid());
	REQUIRE(material->get_shader().is_valid());
	CHECK(Vector3(material->get_shader_parameter("sun_direction")).is_equal_approx(sky->get_sun_direction()));

	// A shader that fails to compile lists no uniforms.
	List<PropertyInfo> uniforms;
	material->get_shader()->get_shader_uniform_list(&uniforms);
	CHECK(uniforms.size() == 15);
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] The environment an author set is kept and the one it made is not stored") {
	SkyCycle *own = make_equinox_sky(12.0);
	enter_stage(own);
	bool found = false;
	List<PropertyInfo> properties;
	own->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if (property.name == "environment") {
			found = true;
			CHECK((property.usage & PROPERTY_USAGE_STORAGE) == 0);
		}
	}
	CHECK(found);
	leave_stage(own);

	Ref<Environment> mine;
	mine.instantiate();
	SkyCycle *authored = make_equinox_sky(12.0);
	authored->set_environment(mine);
	enter_stage(authored);
	CHECK(authored->get_environment() == mine);
	CHECK(mine->get_background() == Environment::BG_SKY);
	CHECK(mine->get_sky().is_valid());
	properties.clear();
	authored->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if (property.name == "environment") {
			CHECK((property.usage & PROPERTY_USAGE_STORAGE) != 0);
		}
	}
	leave_stage(authored);
}

TEST_CASE("[Sky][SkyCycle][Stage] A second sky in the same scene warns") {
	SkyCycle *first = make_equinox_sky(12.0);
	SkyCycle *second = make_equinox_sky(12.0);
	enter_stage(first);
	enter_stage(second);
	CHECK(first->get_configuration_warnings().is_empty());
	CHECK_FALSE(second->get_configuration_warnings().is_empty());
	leave_stage(second);
	leave_stage(first);
}

TEST_CASE("[Sky][SkyCycle][Stage] A paused sky writes no uniform and a change writes only what moved") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	const uint32_t start = sky->get_uniform_write_count();
	CHECK(start > 0);

	sky->advance_clock(1000.0);
	sky->set_time_of_day(12.0);
	sky->set_haze(sky->get_haze());
	CHECK(sky->get_uniform_write_count() == start);

	sky->set_time_of_day(15.0);
	const uint32_t after_time = sky->get_uniform_write_count();
	CHECK(after_time > start);
	CHECK(after_time < start + 8);

	sky->set_haze(2.0);
	CHECK(sky->get_uniform_write_count() > after_time);
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] The moon texture and the ground colour reach the material") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	Ref<ShaderMaterial> material = get_sky_material(sky);

	Ref<ImageTexture> texture = ImageTexture::create_from_image(Image::create_empty(4, 4, false, Image::FORMAT_RGBA8));
	sky->set_moon_texture(texture);
	CHECK(Ref<Texture2D>(material->get_shader_parameter("moon_texture")) == Ref<Texture2D>(texture));

	sky->set_ground_color(Color(0.2, 0.4, 0.6));
	CHECK(Color(material->get_shader_parameter("ground_color")).is_equal_approx(Color(0.2, 0.4, 0.6)));
	leave_stage(sky);
}

} // namespace TestSkyCycle
