/**************************************************************************/
/*  test_view_angles.h                                                    */

#pragma once

#include "../view_angles.h"

#include "tests/test_macros.h"

namespace TestViewAngles {

static constexpr float HALF_TURN = float(Math::PI);
static constexpr float QUARTER_TURN = float(Math::PI) * 0.5f;

TEST_CASE("[ViewAngles] Yaw past a half turn wraps") {
	const ViewAngles view(HALF_TURN + 0.5f, 0);
	CHECK(view.get_yaw() == doctest::Approx(-HALF_TURN + 0.5f));
}

TEST_CASE("[ViewAngles] Pitch past the limit clamps") {
	CHECK(ViewAngles(0, 2.0f).get_pitch() == doctest::Approx(ViewAngles::PITCH_LIMIT));
	CHECK(ViewAngles(0, -2.0f).get_pitch() == doctest::Approx(-ViewAngles::PITCH_LIMIT));
	CHECK(ViewAngles::PITCH_LIMIT < QUARTER_TURN);
}

TEST_CASE("[ViewAngles] A delta never flips the camera") {
	const ViewAngles view;
	CHECK(view.rotated(Vector2(0, 100), ViewAngles::PITCH_LIMIT).get_pitch() == doctest::Approx(ViewAngles::PITCH_LIMIT));
	CHECK(view.rotated(Vector2(0, -100), ViewAngles::PITCH_LIMIT).get_pitch() == doctest::Approx(-ViewAngles::PITCH_LIMIT));
}

TEST_CASE("[ViewAngles] A tighter pitch limit clamps first") {
	const ViewAngles view;
	CHECK(view.rotated(Vector2(0, 1), 0.5f).get_pitch() == doctest::Approx(0.5));
	CHECK(view.rotated(Vector2(0, 2), 100.0f).get_pitch() == doctest::Approx(ViewAngles::PITCH_LIMIT));
}

TEST_CASE("[ViewAngles] Rotated returns a new value and leaves the original") {
	const ViewAngles view(0.1f, 0.2f);
	const ViewAngles turned = view.rotated(Vector2(0.2f, 0.1f), ViewAngles::PITCH_LIMIT);
	CHECK(turned.get_yaw() == doctest::Approx(0.3));
	CHECK(turned.get_pitch() == doctest::Approx(0.3));
	CHECK(view.get_yaw() == doctest::Approx(0.1));
	CHECK(view.get_pitch() == doctest::Approx(0.2));
}

TEST_CASE("[ViewAngles] A move forward points down the negative Z axis") {
	const Vector2 forward(0, -1);
	CHECK(ViewAngles().get_flat_direction(forward).is_equal_approx(Vector3(0, 0, -1)));
	CHECK(ViewAngles(QUARTER_TURN, 0).get_flat_direction(forward).is_equal_approx(Vector3(-1, 0, 0)));
}

TEST_CASE("[ViewAngles] A move to the right points down the positive X axis") {
	CHECK(ViewAngles().get_flat_direction(Vector2(1, 0)).is_equal_approx(Vector3(1, 0, 0)));
}

TEST_CASE("[ViewAngles] The flat direction ignores pitch and keeps the move length") {
	const ViewAngles looking_up(0, 1.0f);
	CHECK(looking_up.get_flat_direction(Vector2(0, -0.5f)).is_equal_approx(Vector3(0, 0, -0.5f)));
}

TEST_CASE("[ViewAngles] The basis looks along the view") {
	CHECK(ViewAngles(QUARTER_TURN, 0).get_basis().xform(Vector3(0, 0, -1)).is_equal_approx(Vector3(-1, 0, 0)));
	CHECK(ViewAngles(0, 0.5f).get_basis().xform(Vector3(0, 0, -1)).y > 0);
}

} // namespace TestViewAngles
