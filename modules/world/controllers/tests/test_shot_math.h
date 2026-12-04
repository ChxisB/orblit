/**************************************************************************/
/*  test_shot_math.h                                                      */

#pragma once

#include "../shot_math.h"
#include "../smoothing.h"

#include "tests/test_macros.h"

namespace TestShotMath {

TEST_CASE("[ShotMath] Smoothing covers the whole distance at speed zero and none at delta zero") {
	CHECK(smooth_factor(0.0f, 1.0f / 60.0f) == 1.0f);
	CHECK(smooth_factor(-3.0f, 1.0f / 60.0f) == 1.0f);
	CHECK(smooth_factor(8.0f, 0.0f) == 0.0f);
}

TEST_CASE("[ShotMath] Two half frames smooth as far as one whole frame") {
	const float whole = smooth_factor(8.0f, 1.0f / 30.0f);
	const float half = smooth_factor(8.0f, 1.0f / 60.0f);
	// What is left after two half steps equals what is left after one whole step.
	CHECK((1.0f - half) * (1.0f - half) == doctest::Approx(1.0f - whole));
}

TEST_CASE("[ShotMath] Progress runs from zero to one and stops there") {
	CHECK(blend_progress(0.0f, 2.0f) == 0.0f);
	CHECK(blend_progress(1.0f, 2.0f) == doctest::Approx(0.5f));
	CHECK(blend_progress(5.0f, 2.0f) == 1.0f);
	CHECK(blend_progress(-1.0f, 2.0f) == 0.0f);
}

TEST_CASE("[ShotMath] A blend with no length is over at once") {
	CHECK(blend_progress(0.0f, 0.0f) == 1.0f);
	CHECK(blend_progress(0.0f, -1.0f) == 1.0f);
}

TEST_CASE("[ShotMath] The look goal faces the target") {
	const Vector3 forward(0, 0, -1);
	CHECK(look_goal(Basis(), Vector3(), Vector3(5, 0, 0)).xform(forward).is_equal_approx(Vector3(1, 0, 0)));
	CHECK(look_goal(Basis(), Vector3(1, 1, 1), Vector3(1, 1, -4)).xform(forward).is_equal_approx(Vector3(0, 0, -1)));
}

TEST_CASE("[ShotMath] A target on the camera keeps the current aim") {
	const Basis turned(Vector3(0, 1, 0), 1.0f);
	CHECK(look_goal(turned, Vector3(2, 2, 2), Vector3(2, 2, 2)).is_equal_approx(turned));
}

TEST_CASE("[ShotMath] A target straight above or below still gives a valid aim") {
	const Vector3 forward(0, 0, -1);
	const Basis above = look_goal(Basis(), Vector3(), Vector3(0, 5, 0));
	CHECK(above.is_rotation());
	CHECK(above.xform(forward).is_equal_approx(Vector3(0, 1, 0)));

	const Basis below = look_goal(Basis(), Vector3(), Vector3(0, -5, 0));
	CHECK(below.is_rotation());
	CHECK(below.xform(forward).is_equal_approx(Vector3(0, -1, 0)));
}

TEST_CASE("[ShotMath] A higher priority wins and a tie goes to the later stamp") {
	const ShotRank low{ 1, 10 };
	const ShotRank high{ 2, 5 };
	CHECK(outranks(high, low));
	CHECK_FALSE(outranks(low, high));

	const ShotRank early{ 3, 1 };
	const ShotRank late{ 3, 2 };
	CHECK(outranks(late, early));
	CHECK_FALSE(outranks(early, late));
}

TEST_CASE("[ShotMath] A blend starts at one pose, ends at the other and meets between") {
	const ShotPose from{ Transform3D(Basis(), Vector3(0, 0, 0)), 60.0f };
	const ShotPose to{ Transform3D(Basis(Vector3(0, 1, 0), Math::PI / 2.0f), Vector3(10, 0, 0)), 90.0f };

	const ShotPose start = blend_pose(from, to, 0.0f);
	CHECK(start.transform.origin.is_equal_approx(from.transform.origin));
	CHECK(start.fov == doctest::Approx(60.0f));

	const ShotPose end = blend_pose(from, to, 1.0f);
	CHECK(end.transform.origin.is_equal_approx(to.transform.origin));
	CHECK(end.transform.basis.is_equal_approx(to.transform.basis));
	CHECK(end.fov == doctest::Approx(90.0f));

	const ShotPose middle = blend_pose(from, to, 0.5f);
	CHECK(middle.transform.origin.is_equal_approx(Vector3(5, 0, 0)));
	CHECK(middle.fov == doctest::Approx(75.0f));
	CHECK(middle.transform.basis.is_equal_approx(Basis(Vector3(0, 1, 0), Math::PI / 4.0f)));
}

} // namespace TestShotMath
