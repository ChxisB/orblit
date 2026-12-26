/**************************************************************************/
/*  test_sky_lightning.h                                                */
/**************************************************************************/

#pragma once

#include "../sky_lightning.h"
#include "test_sky_helpers.h"

#include "core/object/callable_mp.h"
#include "scene/spatial/camera_spatial.h"
#include "tests/signal_watcher.h"

namespace TestSkyCycle {

static int strikes_counted = 0;

static void count_strike(const Vector3 &p_at) {
	strikes_counted++;
}

static int count_strikes(SkyCycle *p_sky, double p_seconds) {
	strikes_counted = 0;
	p_sky->connect("lightning_struck", static_callable(&count_strike));
	for (double t = 0.0; t < p_seconds; t += 0.1) {
		Stage::get_singleton()->process(0.1);
		Stage::get_singleton()->physics_process(0.016);
	}
	p_sky->disconnect("lightning_struck", static_callable(&count_strike));
	return strikes_counted;
}

static Camera3D *add_camera() {
	Camera3D *camera = heap_new(Camera3D);
	Stage::get_singleton()->get_root()->add_child(camera);
	camera->make_current();
	return camera;
}

TEST_CASE("[Sky][SkyLightning] A bolt runs from the cloud to the strike and branches") {
	const Vector3 from(20, 1500, -10);
	const Vector3 to(0, 3, 0);
	RandomPCG random;
	const LocalVector<SkyLightning::Segment> bolt = SkyLightning::make_bolt(from, to, random);

	Vector3 end = from;
	uint32_t branches = 0;
	for (const SkyLightning::Segment &segment : bolt) {
		if (segment.weight < 1.0) {
			branches++;
			continue;
		}
		CHECK(segment.from.is_equal_approx(end));
		end = segment.to;
	}
	CHECK(end.is_equal_approx(to));
	CHECK(branches > 0);
}

TEST_CASE("[Sky][SkyLightning] A flash starts bright, flickers and ends") {
	CHECK(SkyLightning::flash_at(-0.1) == doctest::Approx(0.0));
	CHECK(SkyLightning::flash_at(0.0) == doctest::Approx(1.0));
	CHECK(SkyLightning::flash_at(0.08) < SkyLightning::flash_at(0.09));
	CHECK(SkyLightning::flash_at(SkyLightning::FLASH_LENGTH) == doctest::Approx(0.0));
}

TEST_CASE("[Sky][SkyCycle][Stage] A strike flashes at once and its thunder follows at the speed of sound") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	Camera3D *camera = add_camera();
	SIGNAL_WATCH(sky, "lightning_struck");
	SIGNAL_WATCH(sky, "thunder");

	sky->strike_lightning(Vector3(343, 0, 0));

	SIGNAL_CHECK("lightning_struck", { { Vector3(343, 0, 0) } });
	const DirectionalLight3D *flash = Object::cast_to<DirectionalLight3D>(sky->find_child("Flash", true, false));
	REQUIRE(flash);
	CHECK(flash->is_visible());
	CHECK(flash->get_sky_mode() == DirectionalLight3D::SKY_MODE_LIGHT_ONLY);

	Stage::get_singleton()->process(0.9);
	CHECK_FALSE(flash->is_visible());
	SIGNAL_CHECK_FALSE("thunder");

	Stage::get_singleton()->process(0.2);
	SIGNAL_CHECK("thunder", { { real_t(343) } });

	SIGNAL_UNWATCH(sky, "lightning_struck");
	SIGNAL_UNWATCH(sky, "thunder");
	heap_delete(camera);
	leave_stage(sky);
}

TEST_CASE("[Sky][SkyCycle][Stage] Strikes come as often as the rate says, and never at none") {
	SkyCycle *sky = make_equinox_sky(12.0);
	enter_stage(sky);
	Camera3D *camera = add_camera();

	CHECK(count_strikes(sky, 30.0) == 0);

	sky->set_lightning(60.0);
	const int strikes = count_strikes(sky, 60.0);
	// The strikes are random. These are five spreads either side of 60.
	CHECK(strikes > 20);
	CHECK(strikes < 100);

	sky->set_lightning(0.0);
	CHECK(count_strikes(sky, 30.0) == 0);

	heap_delete(camera);
	leave_stage(sky);
}

} // namespace TestSkyCycle
