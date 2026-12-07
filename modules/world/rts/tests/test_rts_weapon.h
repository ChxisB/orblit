/**************************************************************************/
/*  test_rts_weapon.h                                                     */

#pragma once

#include "../rts_steering.h"
#include "../rts_weapon.h"

#include "tests/test_macros.h"

namespace TestRtsWeapon {

TEST_CASE("[RtsWeapon] A weapon with no range or no damage is unarmed and never fires") {
	CHECK_FALSE(RtsWeapon().is_armed());
	CHECK_FALSE(RtsWeapon(0.0f, 5.0f, 1.0f).is_armed());
	CHECK_FALSE(RtsWeapon(5.0f, 0.0f, 1.0f).is_armed());
	CHECK(RtsWeapon(5.0f, 5.0f, 1.0f).can_reach(0.0f));
	RtsWeapon unarmed(0.0f, 5.0f, 1.0f);
	CHECK_FALSE(unarmed.can_reach(0.0f));
	CHECK_FALSE(unarmed.is_ready());
}

TEST_CASE("[RtsWeapon] A value that is not a number or below zero becomes zero") {
	const RtsWeapon weapon(Math::NaN, -3.0f, Math::INF);
	CHECK(weapon.get_range() == 0.0f);
	CHECK(weapon.get_damage() == 0.0f);
	CHECK_FALSE(weapon.is_armed());
}

TEST_CASE("[RtsWeapon] The cooldown starts when it fires and runs down with time") {
	RtsWeapon weapon(5.0f, 7.0f, 1.0f);
	CHECK(weapon.is_ready());
	weapon.fire();
	CHECK_FALSE(weapon.is_ready());
	weapon.tick(0.6f);
	CHECK_FALSE(weapon.is_ready());
	weapon.tick(0.5f);
	CHECK(weapon.is_ready());
}

TEST_CASE("[RtsWeapon] Firing while it is not ready does not restart the cooldown") {
	RtsWeapon weapon(5.0f, 7.0f, 1.0f);
	weapon.fire();
	weapon.tick(0.8f);
	weapon.fire();
	weapon.tick(0.3f);
	CHECK(weapon.is_ready());
}

TEST_CASE("[RtsWeapon] Time that is not a positive number leaves the cooldown alone") {
	RtsWeapon weapon(5.0f, 7.0f, 1.0f);
	weapon.fire();
	weapon.tick(-5.0f);
	weapon.tick(Math::NaN);
	weapon.tick(0.0f);
	CHECK_FALSE(weapon.is_ready());
}

TEST_CASE("[RtsWeapon] Reach is inside or on the range") {
	const RtsWeapon weapon(5.0f, 7.0f, 1.0f);
	CHECK(weapon.can_reach(5.0f));
	CHECK(weapon.can_reach(-1.0f));
	CHECK_FALSE(weapon.can_reach(5.01f));
}

TEST_CASE("[RtsSteering] A step moves toward the point and keeps the height") {
	const Vector3 spot = RtsSteering::get_step(Vector3(0, 2, 0), Vector3(10, 9, 0), 4.0f, 0.5f, 0.0f);
	CHECK(spot.is_equal_approx(Vector3(2, 2, 0)));
}

TEST_CASE("[RtsSteering] A step never passes the point or the stop distance") {
	const Vector3 from(0, 0, 0);
	const Vector3 to(0, 0, 10);
	CHECK(RtsSteering::get_step(from, to, 100.0f, 1.0f, 0.0f).is_equal_approx(to));
	CHECK(RtsSteering::get_step(from, to, 100.0f, 1.0f, 3.0f).is_equal_approx(Vector3(0, 0, 7)));
	CHECK(RtsSteering::get_step(Vector3(0, 0, 8), to, 100.0f, 1.0f, 3.0f).is_equal_approx(Vector3(0, 0, 8)));
}

TEST_CASE("[RtsSteering] A point that is not finite or a speed that is not finite does not move the mover") {
	const Vector3 from(1, 2, 3);
	CHECK(RtsSteering::get_step(from, Vector3(Math::NaN, 0, 0), 4.0f, 1.0f, 0.0f) == from);
	CHECK(RtsSteering::get_step(from, Vector3(9, 0, 9), Math::NaN, 1.0f, 0.0f) == from);
	CHECK(RtsSteering::get_step(from, Vector3(9, 0, 9), 4.0f, -1.0f, 0.0f) == from);
	CHECK(RtsSteering::get_step(from, from, 4.0f, 1.0f, 0.0f) == from);
}

} // namespace TestRtsWeapon
