/**************************************************************************/
/*  test_sky_cycle.h                                                      */

#pragma once

#include "../sky_cycle.h"

#include "core/config/engine.h"
#include "scene/resources/prefab.h"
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

} // namespace TestSkyCycle
