/**************************************************************************/
/*  test_curve.cpp                                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_curve)

#include "core/math/math_funcs.h"
#include "scene/resources/curve.h"

namespace TestCurve {

// Offsets in these tables are unit offsets. The helpers scale them into the
// curve's domain, so one table serves a unit curve and a shifted one.
struct SampleExpectation {
	double unit_offset;
	real_t value;
};

struct SampleOffsetExpectation {
	int index;
	int count;
	double offset;
};

static const SampleExpectation EMPTY_CURVE_SAMPLES[] = {
	{ 0, 0 },
	{ 0.5, 0 },
	{ 1, 0 },
};

static const SampleExpectation SAWTOOTH_FREE_SAMPLES[] = {
	{ -0.1, 0 },
	{ 0.1, 0.352 },
	{ 0.4, 0.352 },
	{ 0.7, 0.896 },
	{ 1, 1 },
	{ 2, 1 },
};

static const SampleExpectation SAWTOOTH_LINEAR_SAMPLES[] = {
	{ -0.1, 0 },
	{ 0.1, 0.4 },
	{ 0.4, 0.4 },
	{ 0.7, 0.8 },
	{ 1, 1 },
	{ 2, 1 },
};

// Checks the exact sampler and the baked sampler at one unit offset.
static void check_sample_at(const Ref<Curve> &in_curve, double in_unit_offset, real_t in_value) {
	const real_t offset = (real_t)(in_unit_offset * in_curve->get_domain_range() + in_curve->get_min_domain());
	CHECK_MESSAGE(in_curve->sample(offset) == doctest::Approx(in_value), vformat("sample at unit offset %s", in_unit_offset));
	CHECK_MESSAGE(in_curve->sample_baked(offset) == doctest::Approx(in_value), vformat("baked sample at unit offset %s", in_unit_offset));
}

template <size_t N>
static void check_samples(const Ref<Curve> &in_curve, const SampleExpectation (&in_table)[N]) {
	for (const SampleExpectation &row : in_table) {
		check_sample_at(in_curve, row.unit_offset, row.value);
	}
}

static void check_point_tangents(const Ref<Curve> &in_curve, int in_index, real_t in_left_slope, Curve::TangentMode in_mode) {
	CHECK_MESSAGE(in_curve->get_point_left_tangent(in_index) == doctest::Approx(in_left_slope), "left tangent");
	CHECK_MESSAGE(Math::is_zero_approx(in_curve->get_point_right_tangent(in_index)), "right tangent");
	CHECK_MESSAGE(in_curve->get_point_left_mode(in_index) == in_mode, "left mode");
	CHECK_MESSAGE(in_curve->get_point_right_mode(in_index) == in_mode, "right mode");
}

// Four points on a zig-zag. It rises to 1 at a quarter of the domain, falls
// to 0 at half and rises again at three quarters. The end stays open.
static Ref<Curve> make_sawtooth(real_t in_min, real_t in_max, Curve::TangentMode in_mode) {
	Ref<Curve> curve = heap_new(Curve);
	curve->set_min_domain(in_min);
	curve->set_max_domain(in_max);

	const real_t heights[] = { 0, 1, 0, 1 };
	const real_t quarter = (in_max - in_min) * 0.25f;
	for (int i = 0; i < 4; i++) {
		curve->add_point(Vector2(in_min + quarter * i, heights[i]), 0, 0, in_mode, in_mode);
	}
	return curve;
}

static void check_free_sawtooth(real_t in_min, real_t in_max) {
	Ref<Curve> curve = make_sawtooth(in_min, in_max, Curve::TangentMode::TANGENT_FREE);
	curve->set_bake_resolution(11);

	check_point_tangents(curve, 0, 0, Curve::TangentMode::TANGENT_FREE);
	CHECK(curve->get_point_count() == 4);
	check_samples(curve, SAWTOOTH_FREE_SAMPLES);

	// Without the first peak the curve stays flat up to the second one.
	curve->remove_point(1);
	check_sample_at(curve, 0.1, 0);

	curve->clear_points();
	check_sample_at(curve, 0.6, 0);
}

static void check_linear_sawtooth(real_t in_min, real_t in_max, real_t in_left_slope_at_end) {
	Ref<Curve> curve = make_sawtooth(in_min, in_max, Curve::TangentMode::TANGENT_LINEAR);

	check_point_tangents(curve, 3, in_left_slope_at_end, Curve::TangentMode::TANGENT_LINEAR);

	MUTE_ERROR_PRINTING;
	CHECK_MESSAGE(Math::is_zero_approx(curve->get_point_right_tangent(300)), "a bad index gives a flat tangent");
	CHECK_MESSAGE(curve->get_point_left_mode(-12345) == Curve::TangentMode::TANGENT_FREE, "a bad index gives the free mode");
	UNMUTE_ERROR_PRINTING;

	CHECK(curve->get_point_count() == 4);
	check_samples(curve, SAWTOOTH_LINEAR_SAMPLES);

	MUTE_ERROR_PRINTING;
	curve->remove_point(10);
	UNMUTE_ERROR_PRINTING;
	CHECK_MESSAGE(curve->get_point_count() == 4, "removing a bad index keeps every point");
	check_sample_at(curve, 0.7, 0.8);
}

TEST_CASE("[Curve] An empty curve samples as zero") {
	const Ref<Curve> curve = heap_new(Curve);

	CHECK(curve->get_point_count() == 0);
	check_samples(curve, EMPTY_CURVE_SAMPLES);
}

TEST_CASE("[Curve] Sample offsets span the whole domain") {
	const Ref<Curve> curve = heap_new(Curve);

	const SampleOffsetExpectation unit_domain[] = {
		{ 0, 5, 0.0 },
		{ 4, 5, 1.0 },
	};
	for (const SampleOffsetExpectation &row : unit_domain) {
		CHECK(curve->get_sample_offset(row.index, row.count) == doctest::Approx(row.offset));
	}

	curve->set_max_domain(6);
	curve->set_min_domain(2);
	const SampleOffsetExpectation shifted_domain[] = {
		{ 0, 5, 2.0 },
		{ 2, 5, 4.0 },
		{ 4, 5, 6.0 },
		// One sample has no span to cover.
		{ 0, 1, 2.0 },
	};
	for (const SampleOffsetExpectation &row : shifted_domain) {
		CHECK(curve->get_sample_offset(row.index, row.count) == doctest::Approx(row.offset));
	}
}

TEST_CASE("[Curve] Sawtooth with free tangents on the unit domain") {
	check_free_sawtooth(0, 1);
}

TEST_CASE("[Curve] Sawtooth with free tangents on a shifted domain") {
	check_free_sawtooth(-100, 100);
}

TEST_CASE("[Curve] Sawtooth with linear tangents on the unit domain") {
	check_linear_sawtooth(0, 1, 4);
}

TEST_CASE("[Curve] Sawtooth with linear tangents on a shifted domain") {
	check_linear_sawtooth(-100, 100, 1.f / 50);
}

TEST_CASE("[Curve] Baked samples keep rising to the end of a straight line") {
	Ref<Curve> curve = heap_new(Curve);
	curve->add_point(Vector2(0, 0));
	curve->add_point(Vector2(1, 1));

	const real_t half_step_before_end = 1.0 - (0.5 / curve->get_bake_resolution());
	CHECK(curve->sample_baked(half_step_before_end) != curve->sample_baked(1));
}

TEST_CASE("[Curve2D] A straight bake samples exactly along the line") {
	Ref<Curve2D> curve = heap_new(Curve2D);
	const real_t length = 2048.0;
	curve->add_point(Vector2(0, 0));
	curve->add_point(Vector2(length, 0));

	CHECK(curve->get_baked_length() == length);
	for (int offset = 0; offset < length; offset++) {
		CHECK_MESSAGE(Math::is_equal_approx(curve->sample_baked(offset).x, offset), vformat("baked x at offset %d", offset));
	}
}

TEST_CASE("[Curve3D] A straight bake samples exactly along the line") {
	Ref<Curve3D> curve = heap_new(Curve3D);
	const real_t length = 2048.0;
	curve->add_point(Vector3(0, 0, 0));
	curve->add_point(Vector3(length, 0, 0));

	CHECK(curve->get_baked_length() == length);
	for (int offset = 0; offset < length; offset++) {
		CHECK_MESSAGE(Math::is_equal_approx(curve->sample_baked(offset).x, offset), vformat("baked x at offset %d", offset));
	}
}

} // namespace TestCurve
