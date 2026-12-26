/**************************************************************************/
/*  test_wind_3d.cpp                                                      */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_wind_3d)

#ifndef SPATIAL_DISABLED

#include "scene/resources/world_wind.h"
#include "scene/spatial/wind_3d.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace TestWind3D {

// Added to the root of the stage. It blows along -Z at 10 m/s with no gusts.
Wind3D *steady_wind() {
	Wind3D *wind = heap_new(Wind3D);
	wind->set_speed(10.0);
	wind->set_gustiness(0.0);
	Stage::get_singleton()->get_root()->add_child(wind);
	return wind;
}

TEST_CASE("[Stage][Wind3D] The world is still without a Wind3D") {
	CHECK(WorldWind::velocity_at(Vector3(3, 0, 4)) == Vector3());
}

TEST_CASE("[Stage][Wind3D] A wind blows along its -Z axis and stops when it leaves") {
	Wind3D *wind = steady_wind();
	CHECK(wind->get_wind_at(Vector3(3, 0, 4)).is_equal_approx(Vector3(0, 0, -10)));

	wind->set_rotation(Vector3(0, Math::PI / 2.0, 0));
	// A running game sends this once a frame.
	wind->force_update_transform();
	CHECK(wind->get_wind_at(Vector3()).is_equal_approx(Vector3(-10, 0, 0)));

	heap_delete(wind);
	CHECK(WorldWind::velocity_at(Vector3()) == Vector3());
}

TEST_CASE("[Stage][Wind3D] Gusts stay between still and twice the speed") {
	Wind3D *wind = steady_wind();
	wind->set_gustiness(1.0);
	real_t slowest = 100.0;
	real_t fastest = 0.0;
	for (int i = 0; i < 200; i++) {
		const real_t speed = wind->get_wind_at(Vector3(i * 0.37, 0, i * -0.91)).length();
		slowest = MIN(slowest, speed);
		fastest = MAX(fastest, speed);
	}
	CHECK(slowest >= 0.0);
	CHECK(fastest <= 20.0);
	CHECK(fastest - slowest > 5.0);
	heap_delete(wind);
}

TEST_CASE("[Stage][Wind3D] Gusts travel downwind and wrap without a jump") {
	Wind3D *wind = steady_wind();
	wind->set_gustiness(1.0);
	wind->set_gust_size(12.0);
	const Vector3 point(5, 0, 7);
	const Vector3 before = wind->get_wind_at(point);

	// 1.5 seconds at 10 m/s carries a gust 15 m, past the 12 m at which the phase wraps.
	Stage::get_singleton()->process(1.5);
	CHECK(wind->get_wind_at(point + Vector3(0, 0, -15)).is_equal_approx(before));
	CHECK_FALSE(wind->get_wind_at(point).is_equal_approx(before));
	heap_delete(wind);
}

TEST_CASE("[Stage][Wind3D] Only the first wind blows and the next takes over") {
	Wind3D *first = steady_wind();
	Wind3D *second = steady_wind();
	second->set_speed(3.0);
	CHECK(WorldWind::get_state().velocity.length() == doctest::Approx(10.0));
	CHECK(second->get_configuration_warnings().size() == 1);

	heap_delete(first);
	CHECK(WorldWind::get_state().velocity.length() == doctest::Approx(3.0));
	heap_delete(second);
}

} // namespace TestWind3D

#endif // SPATIAL_DISABLED
