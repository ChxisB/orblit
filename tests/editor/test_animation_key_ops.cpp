/**************************************************************************/
/*  test_animation_key_ops.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_key_ops)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_key_ops.h"

namespace TestAnimationKeyOps {

using namespace AnimationKeyOps;

KeyScale make_scale(float in_factor, float in_pivot) {
	KeyScale scale;
	scale.from = 2;
	scale.length = 4;
	scale.pivot = in_pivot;
	scale.factor = in_factor;
	return scale;
}

TEST_CASE("[Editor] Scaling about the first key keeps that key in place") {
	const KeyScale scale = make_scale(2, 2);
	CHECK(get_scaled_time(2, scale) == doctest::Approx(2));
	CHECK(get_scaled_time(4, scale) == doctest::Approx(6));
	CHECK(get_scaled_time(6, scale) == doctest::Approx(10));
}

TEST_CASE("[Editor] Scaling about the cursor moves every key away from it") {
	const KeyScale scale = make_scale(0.5, 10);
	CHECK(get_scaled_time(2, scale) == doctest::Approx(6));
	CHECK(get_scaled_time(6, scale) == doctest::Approx(8));
}

TEST_CASE("[Editor] A negative factor mirrors the selection") {
	const KeyScale scale = make_scale(-1, 2);
	// The first key lands on the last one and the other way round.
	CHECK(get_scaled_time(2, scale) == doctest::Approx(6));
	CHECK(get_scaled_time(6, scale) == doctest::Approx(2));
	CHECK(get_scaled_time(4, scale) == doctest::Approx(4));
}

TEST_CASE("[Editor] The overlap probe ignores the pivot and the flip") {
	const KeyScale scale = make_scale(-1, 10);
	CHECK(get_overlap_probe_time(6, scale) == doctest::Approx(-2));
	CHECK(get_scaled_time(6, scale) == doctest::Approx(2));
}

TEST_CASE("[Editor] Easing adds keys between two neighbours") {
	EaseSettings settings;
	settings.step = 0.25;

	Vector<TimedValue> keys;
	append_easing_keys(1, 2, 0.0, 10.0, settings, keys);

	REQUIRE(keys.size() == 3);
	CHECK(keys[0].time == doctest::Approx(1.25));
	CHECK(keys[1].time == doctest::Approx(1.5));
	CHECK(keys[2].time == doctest::Approx(1.75));
	CHECK(real_t(keys[1].value) == doctest::Approx(5));
}

TEST_CASE("[Editor] Easing leaves a gap before the next key") {
	EaseSettings settings;
	settings.step = 0.5;

	Vector<TimedValue> keys;
	// A key at 1.5 would sit on the next key, so it is left out.
	append_easing_keys(1, 2, 0.0, 10.0, settings, keys);
	CHECK(keys.size() == 1);

	keys.clear();
	append_easing_keys(1, 1.4, 0.0, 10.0, settings, keys);
	CHECK(keys.is_empty());
}

TEST_CASE("[Editor] Angle easing takes the short way round") {
	EaseSettings settings;
	settings.step = 0.5;
	settings.angles = true;

	Vector<TimedValue> keys;
	// 350 and 10 degrees are 20 degrees apart, so the middle is 0 and not 180.
	append_easing_keys(0, 1, Math::deg_to_rad(350.0), Math::deg_to_rad(10.0), settings, keys);

	REQUIRE(keys.size() == 1);
	CHECK(Math::abs(Math::sin(real_t(keys[0].value))) < 0.01);
	CHECK(Math::cos(real_t(keys[0].value)) > 0.99);
}

TEST_CASE("[Editor] Only the angle interpolation modes use angles") {
	CHECK(is_angle_interpolation(Animation::INTERPOLATION_LINEAR_ANGLE));
	CHECK(is_angle_interpolation(Animation::INTERPOLATION_CUBIC_ANGLE));
	CHECK(is_angle_interpolation(Animation::INTERPOLATION_MAKIMA_ANGLE));
	CHECK_FALSE(is_angle_interpolation(Animation::INTERPOLATION_LINEAR));
	CHECK_FALSE(is_angle_interpolation(Animation::INTERPOLATION_NEAREST));
}

TEST_CASE("[Editor] Bake times may include the end") {
	const Vector<double> inclusive = get_bake_times(1.0, 0.5, true);
	REQUIRE(inclusive.size() == 3);
	CHECK(inclusive[2] == doctest::Approx(1.0));

	const Vector<double> exclusive = get_bake_times(1.0, 0.5, false);
	CHECK(exclusive.size() == 2);
}

TEST_CASE("[Editor] A start offset moves the key to the cursor") {
	// A 10 s stream, no end offset, a key at 3 s and the cursor at 5 s.
	const OffsetChange change = get_start_offset_change(10, 0, 0, 3, 5);
	CHECK(change.fits);
	CHECK(change.offset == doctest::Approx(2));
	CHECK(change.time == doctest::Approx(5));
}

TEST_CASE("[Editor] A cursor before the key pulls the key back to the cursor") {
	const OffsetChange change = get_start_offset_change(10, 0, 0, 3, 1);
	CHECK(change.offset == doctest::Approx(-2));
	CHECK(change.time == doctest::Approx(3));
}

TEST_CASE("[Editor] A start offset past the stream does not fit") {
	CHECK_FALSE(get_start_offset_change(10, 0, 0, 0, 12).fits);
	CHECK_FALSE(get_start_offset_change(10, 4, 0, 0, 6).fits);
}

TEST_CASE("[Editor] An end offset counts back from the stream end") {
	// The stream would end at 3 + 10 = 13 s, and the cursor sits at 8 s.
	const OffsetChange change = get_end_offset_change(10, 0, 3, 8);
	CHECK(change.fits);
	CHECK(change.offset == doctest::Approx(5));
	CHECK(change.time == doctest::Approx(3));

	CHECK_FALSE(get_end_offset_change(10, 0, 3, 3).fits);
}

} //namespace TestAnimationKeyOps

#endif
