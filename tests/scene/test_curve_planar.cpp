/**************************************************************************/
/*  test_curve_planar.cpp                                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_curve_planar)

#include "core/math/math_funcs.h"
#include "scene/resources/curve.h"

namespace TestCurve2D {

struct RotationExpectation {
	Vector2 end;
	Vector2 middle;
	real_t angle;
};

struct TessellationExpectation {
	int max_stages;
	real_t tolerance_degrees;
	bool has_more_points;
};

// A C-shaped bend. It leaves the origin heading right and arrives at
// (0, 50) with its incoming handle pointing left.
static Ref<Curve2D> make_c_bend() {
	Ref<Curve2D> curve = heap_new(Curve2D);
	curve->add_point(Vector2(0, 0), Vector2(), Vector2(50, 0));
	curve->add_point(Vector2(0, 50), Vector2(-50, 0), Vector2());
	return curve;
}

// The straight segments below keep the expected values easy to read.
static Ref<Curve2D> make_vertical_line() {
	Ref<Curve2D> curve = heap_new(Curve2D);
	curve->add_point(Vector2());
	curve->add_point(Vector2(0, 50));
	return curve;
}

// The middle of a segment from the origin must sample with the heading of
// that segment, whichever way it points.
static void check_segment_rotations(bool in_cubic) {
	const RotationExpectation expectations[] = {
		{ Vector2(50, 0), Vector2(25, 0), 0 },
		{ Vector2(0, 50), Vector2(0, 25), Math::PI / 2 },
		{ Vector2(-50, 0), Vector2(-25, 0), Math::PI },
		{ Vector2(0, -50), Vector2(0, -25), -Math::PI / 2 },
	};

	Ref<Curve2D> segment = heap_new(Curve2D);
	for (const RotationExpectation &expected : expectations) {
		segment->clear_points();
		segment->add_point(Vector2());
		segment->add_point(expected.end);

		const Transform2D sampled = segment->sample_baked_with_rotation(25, in_cubic);
		CHECK_MESSAGE(sampled.get_origin() == expected.middle, vformat("origin towards %s", expected.end));
		CHECK_MESSAGE(Math::is_equal_approx(sampled.get_rotation(), expected.angle), vformat("rotation towards %s", expected.end));
	}
}

TEST_CASE("[Curve2D] A new curve has no points") {
	const Ref<Curve2D> curve = heap_new(Curve2D);
	CHECK(curve->get_point_count() == 0);
}

TEST_CASE("[Curve2D] Points can be added, removed and edited") {
	Ref<Curve2D> curve = heap_new(Curve2D);

	SUBCASE("Count follows every change") {
		curve->set_point_count(2);
		CHECK(curve->get_point_count() == 2);

		curve->remove_point(0);
		CHECK(curve->get_point_count() == 1);

		curve->add_point(Vector2());
		CHECK(curve->get_point_count() == 2);

		curve->clear_points();
		CHECK(curve->get_point_count() == 0);
	}

	SUBCASE("Each point property can be set on its own") {
		const Vector2 changed = Vector2(1, 1);
		curve->add_point(Vector2());

		CHECK(curve->get_point_in(0) != changed);
		curve->set_point_in(0, changed);
		CHECK(curve->get_point_in(0) == changed);

		CHECK(curve->get_point_out(0) != changed);
		curve->set_point_out(0, changed);
		CHECK(curve->get_point_out(0) == changed);

		CHECK(curve->get_point_position(0) != changed);
		curve->set_point_position(0, changed);
		CHECK(curve->get_point_position(0) == changed);
	}
}

TEST_CASE("[Curve2D] Baked data follows the curve") {
	Ref<Curve2D> curve = heap_new(Curve2D);

	SUBCASE("One point has no length") {
		curve->add_point(Vector2());

		CHECK(curve->get_baked_length() == 0);
		CHECK(curve->get_baked_points().size() == 1);
	}

	SUBCASE("A straight line bakes to its length") {
		curve = make_vertical_line();

		CHECK(Math::is_equal_approx(curve->get_baked_length(), 50));
		CHECK(curve->get_baked_points().size() == 15);
	}

	SUBCASE("A bend is longer than the chord between its ends") {
		curve = make_c_bend();
		const real_t length = curve->get_baked_length();
		const int point_count = curve->get_baked_points().size();
		CHECK(length > 50);

		// A coarser bake interval drops points and cuts corners.
		curve->set_bake_interval(10.0);
		CHECK(curve->get_baked_length() < length);
		CHECK(curve->get_baked_points().size() < point_count);
	}
}

TEST_CASE("[Curve2D] Exact sampling on a straight line") {
	const Ref<Curve2D> curve = make_vertical_line();
	const real_t fractions[] = { 0, 0.5, 1 };

	for (const real_t fraction : fractions) {
		const Vector2 expected = Vector2(0, 50 * fraction);
		CHECK_MESSAGE(curve->sample(0, fraction) == expected, vformat("sample at %s", fraction));
		CHECK_MESSAGE(curve->samplef(fraction) == expected, vformat("samplef at %s", fraction));
	}
}

TEST_CASE("[Curve2D] Baked sampling on a straight line") {
	const Ref<Curve2D> curve = make_vertical_line();

	for (const bool cubic : { false, true }) {
		for (const real_t y : { 0, 25, 50 }) {
			const Vector2 on_line = Vector2(0, y);
			const real_t offset = curve->get_closest_offset(on_line);
			CHECK_MESSAGE(curve->sample_baked(offset, cubic) == on_line, vformat("baked sample at y %s, cubic %s", y, cubic));
		}
	}
}

TEST_CASE("[Curve2D] Baked rotation follows each segment") {
	SUBCASE("Linear interpolation") {
		check_segment_rotations(false);
	}

	SUBCASE("Cubic interpolation") {
		check_segment_rotations(true);
	}
}

TEST_CASE("[Curve2D] Handles that point at the other end still give a heading") {
	// Each handle points through the far point of its segment. The other
	// components are 2 or -2 so no handle is a zero vector by accident.
	Ref<Curve2D> curve = heap_new(Curve2D);
	curve->set_bake_interval(0.5);
	curve->add_point(Vector2(), Vector2(-2, 0), Vector2(1, 0));
	curve->add_point(Vector2(1, 0), Vector2(-1, 0), Vector2(2, 0));
	CHECK(curve->get_baked_points().size() >= 3);

	const Transform2D sampled = curve->sample_baked_with_rotation(curve->get_closest_offset(Vector2(0.5, 0)));
	CHECK(sampled.is_equal_approx(Transform2D(Vector2(1, 0), Vector2(0, 1), Vector2(0.5, 0))));
}

TEST_CASE("[Curve2D] Closest point stays on the segment") {
	const Ref<Curve2D> curve = make_vertical_line();

	const Vector2 queries_and_answers[][2] = {
		{ Vector2(0, 0), Vector2(0, 0) },
		{ Vector2(0, 25), Vector2(0, 25) },
		{ Vector2(50, 25), Vector2(0, 25) },
		{ Vector2(0, 50), Vector2(0, 50) },
		{ Vector2(50, 50), Vector2(0, 50) },
		{ Vector2(0, 100), Vector2(0, 50) },
	};
	for (const auto &pair : queries_and_answers) {
		CHECK_MESSAGE(curve->get_closest_point(pair[0]) == pair[1], vformat("closest to %s", pair[0]));
	}
}

TEST_CASE("[Curve2D] Tessellation") {
	Ref<Curve2D> curve = make_c_bend();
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
		curve->add_point(Vector2(0, 100));

		const PackedVector2Array points = curve->tessellate();
		CHECK(points.size() == default_size + 1);
		CHECK(points[points.size() - 1] == Vector2(0, 100));
		CHECK(points[points.size() - 2] == Vector2(0, 50));
	}
}

TEST_CASE("[Curve2D] Even length tessellation splits straight segments too") {
	Ref<Curve2D> curve = make_c_bend();
	const int bend_size = curve->tessellate_even_length().size();

	// The default tolerance length is 20. A 100 unit straight run should
	// be cut into pieces of about that length. Plain tessellation would
	// only add the end point.
	curve->add_point(Vector2(0, 150));
	CHECK(curve->tessellate_even_length().size() > bend_size + 5);
}

TEST_CASE("[Curve2D] A repeated point adds one tessellation point") {
	Ref<Curve2D> corner = heap_new(Curve2D);
	corner->add_point(Vector2(0, 0));
	corner->add_point(Vector2(100, 0));
	corner->add_point(Vector2(100, 100));

	Ref<Curve2D> repeated = heap_new(Curve2D);
	repeated->add_point(Vector2(0, 0));
	repeated->add_point(Vector2(100, 0));
	repeated->add_point(Vector2(100, 0));
	repeated->add_point(Vector2(100, 100));

	CHECK(repeated->tessellate().size() == corner->tessellate().size() + 1);
}

} // namespace TestCurve2D
