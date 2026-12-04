/**************************************************************************/
/*  test_curve_spatial.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_curve_spatial)

#include "core/math/math_funcs.h"
#include "scene/resources/curve.h"

namespace TestCurve3D {

struct TessellationExpectation {
	int max_stages;
	real_t tolerance_degrees;
	bool has_more_points;
};

// A bend in 3D. It leaves the origin heading along +x and arrives at
// (0, 50, 0) with its incoming handle pointing back along -x and -z.
static Ref<Curve3D> make_bend() {
	Ref<Curve3D> curve = heap_new(Curve3D);
	curve->add_point(Vector3(0, 0, 0), Vector3(), Vector3(50, 0, 0));
	curve->add_point(Vector3(0, 50, 0), Vector3(-50, 0, -50), Vector3());
	return curve;
}

// The straight segments below keep the expected values easy to read.
static Ref<Curve3D> make_vertical_line() {
	Ref<Curve3D> curve = heap_new(Curve3D);
	curve->add_point(Vector3());
	curve->add_point(Vector3(0, 50, 0));
	return curve;
}

static real_t offset_at_height(const Ref<Curve3D> &in_line, real_t in_height) {
	return in_line->get_closest_offset(Vector3(0, in_height, 0));
}

TEST_CASE("[Curve3D] A new curve has no points") {
	const Ref<Curve3D> curve = heap_new(Curve3D);
	CHECK(curve->get_point_count() == 0);
}

TEST_CASE("[Curve3D] Points can be added, removed and edited") {
	Ref<Curve3D> curve = heap_new(Curve3D);

	SUBCASE("Count follows every change") {
		curve->set_point_count(2);
		CHECK(curve->get_point_count() == 2);

		curve->remove_point(0);
		CHECK(curve->get_point_count() == 1);

		curve->add_point(Vector3());
		CHECK(curve->get_point_count() == 2);

		curve->clear_points();
		CHECK(curve->get_point_count() == 0);
	}

	SUBCASE("Each point property can be set on its own") {
		const Vector3 changed = Vector3(1, 1, 1);
		const real_t changed_tilt = 1;
		curve->add_point(Vector3());

		CHECK(curve->get_point_in(0) != changed);
		curve->set_point_in(0, changed);
		CHECK(curve->get_point_in(0) == changed);

		CHECK(curve->get_point_out(0) != changed);
		curve->set_point_out(0, changed);
		CHECK(curve->get_point_out(0) == changed);

		CHECK(curve->get_point_position(0) != changed);
		curve->set_point_position(0, changed);
		CHECK(curve->get_point_position(0) == changed);

		CHECK(curve->get_point_tilt(0) != changed_tilt);
		curve->set_point_tilt(0, changed_tilt);
		CHECK(curve->get_point_tilt(0) == changed_tilt);
	}
}

TEST_CASE("[Curve3D] Baked data follows the curve") {
	Ref<Curve3D> curve = heap_new(Curve3D);

	SUBCASE("One point has no length") {
		curve->add_point(Vector3());

		CHECK(curve->get_baked_length() == 0);
		CHECK(curve->get_baked_points().size() == 1);
		CHECK(curve->get_baked_tilts().size() == 1);
		CHECK(curve->get_baked_up_vectors().size() == 1);
	}

	SUBCASE("A straight line bakes to its length") {
		curve = make_vertical_line();

		CHECK(Math::is_equal_approx(curve->get_baked_length(), 50));
		CHECK(curve->get_baked_points().size() == 369);
		CHECK(curve->get_baked_tilts().size() == 369);
		CHECK(curve->get_baked_up_vectors().size() == 369);
	}

	SUBCASE("A bend is longer than the chord between its ends") {
		curve = make_bend();
		const real_t length = curve->get_baked_length();
		const int point_count = curve->get_baked_points().size();
		CHECK(length > 50);

		// A coarser bake interval drops points and cuts corners.
		curve->set_bake_interval(10.0);
		CHECK(curve->get_bake_interval() == 10.0);
		CHECK(curve->get_baked_length() < length);
		CHECK(curve->get_baked_points().size() < point_count);
		CHECK(curve->get_baked_tilts().size() < point_count);
		CHECK(curve->get_baked_up_vectors().size() < point_count);
	}

	SUBCASE("Up vectors can be switched off") {
		curve = make_bend();
		curve->set_up_vector_enabled(false);

		CHECK(curve->is_up_vector_enabled() == false);
		CHECK(curve->get_baked_up_vectors().size() == 0);
	}
}

TEST_CASE("[Curve3D] Exact sampling on a straight line") {
	const Ref<Curve3D> curve = make_vertical_line();
	const real_t fractions[] = { 0, 0.5, 1 };

	for (const real_t fraction : fractions) {
		const Vector3 expected = Vector3(0, 50 * fraction, 0);
		CHECK_MESSAGE(curve->sample(0, fraction) == expected, vformat("sample at %s", fraction));
		CHECK_MESSAGE(curve->samplef(fraction) == expected, vformat("samplef at %s", fraction));
	}
}

TEST_CASE("[Curve3D] Baked sampling on a straight line") {
	const Ref<Curve3D> curve = make_vertical_line();
	// A line along +y heads along the basis x axis. The up vector is +x.
	const Basis heading_along_y = Basis(Vector3(0, 0, -1), Vector3(1, 0, 0), Vector3(0, -1, 0));

	for (const real_t height : { 0, 25, 50 }) {
		const real_t offset = offset_at_height(curve, height);
		const Vector3 on_line = Vector3(0, height, 0);

		for (const bool cubic : { false, true }) {
			CHECK_MESSAGE(curve->sample_baked(offset, cubic) == on_line, vformat("position at height %s, cubic %s", height, cubic));

			for (const bool apply_tilt : { false, true }) {
				const Transform3D sampled = curve->sample_baked_with_rotation(offset, cubic, apply_tilt);
				CHECK_MESSAGE(sampled == Transform3D(heading_along_y, on_line), vformat("rotation at height %s, cubic %s, tilt %s", height, cubic, apply_tilt));
			}
		}
	}
}

TEST_CASE("[Curve3D] Baked tilt and up vector on a straight line") {
	const Ref<Curve3D> curve = make_vertical_line();

	for (const real_t height : { 0, 25, 50 }) {
		const real_t offset = offset_at_height(curve, height);

		CHECK_MESSAGE(curve->sample_baked_tilt(offset) == 0, vformat("tilt at height %s", height));
		for (const bool apply_tilt : { false, true }) {
			CHECK_MESSAGE(curve->sample_baked_up_vector(offset, apply_tilt) == Vector3(1, 0, 0), vformat("up vector at height %s, tilt %s", height, apply_tilt));
		}
	}
}

TEST_CASE("[Curve3D] The up vector turns away from a leaning line") {
	Ref<Curve3D> curve = heap_new(Curve3D);
	curve->add_point(Vector3());
	curve->add_point(Vector3(0, 0.1, 1));

	const Vector3 up = curve->sample_baked_up_vector(curve->get_closest_offset(Vector3(0, 0, 0.9)));
	CHECK_LT((up - Vector3(0, 0.995037, -0.099504)).length(), 0.01);
}

TEST_CASE("[Curve3D] Handles that point at the other end still give a heading") {
	// Each handle points through the far point of its segment. The z
	// components are 2 so no handle is a zero vector by accident.
	Ref<Curve3D> curve = heap_new(Curve3D);
	curve->add_point(Vector3(), Vector3(-1, 0, 2), Vector3(1, 0, 0));
	curve->add_point(Vector3(1, 0, 0), Vector3(-1, 0, 0), Vector3(1, 0, 2));
	CHECK(curve->get_baked_points().size() >= 3);

	const Transform3D sampled = curve->sample_baked_with_rotation(curve->get_closest_offset(Vector3(0.5, 0, 0)));
	const Basis expected_basis = Basis(Vector3(0, 0, 1), Vector3(0, 1, 0), Vector3(-1, 0, 0));
	CHECK(sampled.is_equal_approx(Transform3D(expected_basis, Vector3(0.5, 0, 0))));
}

TEST_CASE("[Curve3D] Closest point stays on the segment") {
	const Ref<Curve3D> curve = make_vertical_line();

	const Vector3 queries_and_answers[][2] = {
		{ Vector3(0, 0, 0), Vector3(0, 0, 0) },
		{ Vector3(0, 25, 0), Vector3(0, 25, 0) },
		{ Vector3(50, 25, 0), Vector3(0, 25, 0) },
		{ Vector3(0, 50, 0), Vector3(0, 50, 0) },
		{ Vector3(50, 50, 0), Vector3(0, 50, 0) },
		{ Vector3(0, 100, 0), Vector3(0, 50, 0) },
	};
	for (const auto &pair : queries_and_answers) {
		CHECK_MESSAGE(curve->get_closest_point(pair[0]) == pair[1], vformat("closest to %s", pair[0]));
	}
}

TEST_CASE("[Curve3D] Tessellation") {
	Ref<Curve3D> curve = make_bend();
	const int default_size = curve->tessellate().size();

	SUBCASE("Stages and tolerance trade points for accuracy") {
		const TessellationExpectation expectations[] = {
			{ 6, 4, true },
			{ 4, 4, false },
			{ 5, 5, false },
			{ 5, 3, true },
		};
		for (const TessellationExpectation &expected : expectations) {
			const int size = curve->tessellate(expected.max_stages, expected.tolerance_degrees).size();
			CHECK_MESSAGE((size > default_size) == expected.has_more_points, vformat("stages %d, tolerance %s", expected.max_stages, expected.tolerance_degrees));
		}
	}

	SUBCASE("A straight segment adds only its end point") {
		curve->add_point(Vector3(0, 100, 0));

		const PackedVector3Array points = curve->tessellate();
		CHECK(points.size() == default_size + 1);
		CHECK(points[points.size() - 1] == Vector3(0, 100, 0));
		CHECK(points[points.size() - 2] == Vector3(0, 50, 0));
	}
}

TEST_CASE("[Curve3D] Even length tessellation splits straight segments too") {
	Ref<Curve3D> curve = make_bend();
	const int bend_size = curve->tessellate_even_length().size();

	// The default tolerance length is 20. A 100 unit straight run should
	// be cut into pieces of about that length. Plain tessellation would
	// only add the end point.
	curve->add_point(Vector3(0, 150, 0));
	CHECK(curve->tessellate_even_length().size() > bend_size + 5);
}

TEST_CASE("[Curve3D] A repeated point adds one tessellation point") {
	Ref<Curve3D> corner = heap_new(Curve3D);
	corner->add_point(Vector3(0, 0, 0));
	corner->add_point(Vector3(100, 0, 0));
	corner->add_point(Vector3(100, 100, 0));

	Ref<Curve3D> repeated = heap_new(Curve3D);
	repeated->add_point(Vector3(0, 0, 0));
	repeated->add_point(Vector3(100, 0, 0));
	repeated->add_point(Vector3(100, 0, 0));
	repeated->add_point(Vector3(100, 100, 0));

	CHECK(repeated->tessellate().size() == corner->tessellate().size() + 1);
}

} // namespace TestCurve3D
