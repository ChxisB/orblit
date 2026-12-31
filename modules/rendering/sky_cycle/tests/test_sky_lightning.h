/**************************************************************************/
/*  test_sky_lightning.h                                                */
/**************************************************************************/

#pragma once

#include "../sky_lightning.h"
#include "test_sky_helpers.h"

#include "core/object/callable_mp.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "tests/signal_watcher.h"

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#endif

namespace TestSkyCycle {

static int strikes_counted = 0;
static Vector3 last_strike;

static void count_strike(const Vector3 &p_at) {
	strikes_counted++;
	last_strike = p_at;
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

TEST_CASE("[Sky][SkyCycle][Stage] Above the clouds a bolt still runs from the cloud base to the land") {
	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_cloud_altitude(1500.0);
	enter_stage(sky);
	Camera3D *camera = add_camera();
	camera->set_position(Vector3(0, 4000, 0));

	sky->strike_lightning(Vector3(300, 0, 0));
	const MeshInstance3D *bolt = Object::cast_to<MeshInstance3D>(sky->find_child("Bolt", true, false));
	REQUIRE(bolt);
	const AABB drawn = bolt->get_mesh()->get_aabb();
	// The jagged path and its branches stray a little past the two ends.
	CHECK(drawn.get_end().y >= 1500.0);
	CHECK(drawn.get_end().y < 1600.0);
	CHECK(drawn.position.y <= 0.0);
	CHECK(drawn.position.y > -100.0);

	// With no ground to hit, the rate strikes the land and not the air beside the camera.
	sky->set_lightning(60.0);
	REQUIRE(count_strikes(sky, 30.0) > 0);
	CHECK(last_strike.y == doctest::Approx(0.0));

	heap_delete(camera);
	leave_stage(sky);
}

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

// The height of the last strike on a floor at `in_top` that covers all the rate can reach.
static real_t strike_on_floor(real_t in_camera_height, real_t in_top) {
	StaticBody3D *ground = heap_new(StaticBody3D);
	CollisionShape3D *shape = heap_new(CollisionShape3D);
	Ref<BoxShape3D> box;
	box.instantiate();
	box->set_size(Vector3(8000, 2, 8000));
	shape->set_shape(box);
	ground->add_child(shape);
	ground->set_position(Vector3(0, in_top - 1, 0));
	Stage::get_singleton()->get_root()->add_child(ground);
	Camera3D *camera = add_camera();
	camera->set_position(Vector3(0, in_camera_height, 0));
	SkyCycle *sky = make_equinox_sky(12.0);
	sky->set_cloud_altitude(1500.0);
	enter_stage(sky);
	PhysicsSystem3D *physics = PhysicsSystem3D::get_singleton();
	Stage::get_singleton()->flush_transform_notifications();
	physics->step(1.0 / 60.0);
	physics->flush_queries();

	last_strike = Vector3();
	sky->set_lightning(60.0);
	CHECK(count_strikes(sky, 30.0) > 0);

	leave_stage(sky);
	heap_delete(camera);
	heap_delete(ground);
	return last_strike.y;
}

TEST_CASE("[Sky][SkyCycle][Stage][Physics] A camera above the clouds still strikes the ground under them") {
	CHECK(strike_on_floor(4000, 41) == doctest::Approx(41.0));
}

TEST_CASE("[Sky][SkyCycle][Stage][Physics] A peak that stands up into the cloud takes the strike") {
	CHECK(strike_on_floor(100, 2500) == doctest::Approx(2500.0));
}

#endif // MODULE_PHYSICS_SPATIAL_ENABLED

} // namespace TestSkyCycle
