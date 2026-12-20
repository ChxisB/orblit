/**************************************************************************/
/*  test_contour_edges.h                                                  */

#pragma once

#include "../contour_edges.h"

#include "core/math/math_funcs.h"
#include "tests/test_macros.h"

namespace TestContourEdges {

using Join = ContourEdges::Join;

// Floor, right wall, ceiling and left wall, in that order.
static ContourEdges::Options make_walls(bool in_closed) {
	ContourEdges::Options options;
	options.ranges.push_back({ -45.0f, 45.0f });
	options.ranges.push_back({ 45.0f, 135.0f });
	options.ranges.push_back({ 135.0f, -135.0f });
	options.ranges.push_back({ -135.0f, -45.0f });
	options.closed = in_closed;
	return options;
}

static PackedVector2Array make_outline(std::initializer_list<Vector2> in_vertices) {
	PackedVector2Array outline;
	for (const Vector2 &vertex : in_vertices) {
		outline.push_back(vertex);
	}
	return outline;
}

// Clockwise on a screen with y down, ending on its first vertex.
static PackedVector2Array make_square() {
	return make_outline({ Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1), Vector2(0, 0) });
}

// A circle sampled every 5 degrees from the top, clockwise on screen.
static PackedVector2Array make_circle() {
	PackedVector2Array outline;
	for (int i = 0; i < 72; i++) {
		const float angle = Math::deg_to_rad(i * 5.0f);
		outline.push_back(Vector2(Math::sin(angle), -Math::cos(angle)) * 100.0f);
	}
	outline.push_back(outline[0]);
	return outline;
}

TEST_CASE("[Contour][Edges] A range holds its ends and wraps past 180") {
	const ContourEdges::Range floor = { -45.0f, 45.0f };
	CHECK(floor.contains(0.0f));
	CHECK(floor.contains(45.0f));
	CHECK(floor.contains(-45.0f));
	CHECK_FALSE(floor.contains(45.5f));
	CHECK_FALSE(floor.contains(180.0f));

	const ContourEdges::Range ceiling = { 135.0f, -135.0f };
	CHECK(ceiling.contains(180.0f));
	CHECK(ceiling.contains(-170.0f));
	CHECK(ceiling.contains(135.0f));
	CHECK_FALSE(ceiling.contains(90.0f));
	CHECK_FALSE(ceiling.contains(0.0f));

	const ContourEdges::Range everything = { -180.0f, 180.0f };
	CHECK(everything.contains(0.0f));
	CHECK(everything.contains(179.0f));
	CHECK(everything.contains(-179.0f));
}

TEST_CASE("[Contour][Edges] An open line is one run with two caps") {
	const PackedVector2Array outline = make_outline({ Vector2(0, 0), Vector2(1, 0), Vector2(2, 0) });
	const Vector<ContourEdges::Run> runs = ContourEdges::find_runs(outline, make_walls(false));

	REQUIRE(runs.size() == 1);
	CHECK(runs[0].range == 0);
	CHECK(runs[0].first == 0);
	CHECK(runs[0].count == 2);
	CHECK_FALSE(runs[0].loop);
	CHECK(runs[0].start == ContourEdges::JOIN_CAP);
	CHECK(runs[0].end == ContourEdges::JOIN_CAP);
}

TEST_CASE("[Contour][Edges] Nothing to split gives no runs") {
	CHECK(ContourEdges::find_runs(PackedVector2Array(), make_walls(false)).is_empty());
	CHECK(ContourEdges::find_runs(PackedVector2Array(), make_walls(true)).is_empty());
	CHECK(ContourEdges::find_runs(make_outline({ Vector2(3, 3) }), make_walls(false)).is_empty());
	CHECK(ContourEdges::find_runs(make_square(), ContourEdges::Options()).is_empty());

	// Two equal vertices have no direction, so the segment is not styled.
	const PackedVector2Array point = make_outline({ Vector2(1, 1), Vector2(1, 1) });
	CHECK(ContourEdges::find_runs(point, make_walls(false)).is_empty());
}

TEST_CASE("[Contour][Edges] A square has four runs with outer corners") {
	const Vector<ContourEdges::Run> runs = ContourEdges::find_runs(make_square(), make_walls(true));

	REQUIRE(runs.size() == 4);
	for (int i = 0; i < 4; i++) {
		CHECK(runs[i].range == i);
		CHECK(runs[i].first == i);
		CHECK(runs[i].count == 1);
		CHECK_FALSE(runs[i].loop);
		CHECK(runs[i].start == ContourEdges::JOIN_OUTER);
		CHECK(runs[i].end == ContourEdges::JOIN_OUTER);
	}
}

TEST_CASE("[Contour][Edges] The direction of the points does not pick the outside") {
	// The same square, counter-clockwise from the top left corner.
	const PackedVector2Array outline = make_outline({ Vector2(0, 0), Vector2(0, 1), Vector2(1, 1), Vector2(1, 0), Vector2(0, 0) });
	const Vector<ContourEdges::Run> runs = ContourEdges::find_runs(outline, make_walls(true));

	REQUIRE(runs.size() == 4);
	// Segment 0 is the left wall, 1 the ceiling, 2 the right wall, 3 the floor.
	CHECK(runs[0].range == 3);
	CHECK(runs[1].range == 2);
	CHECK(runs[2].range == 1);
	CHECK(runs[3].range == 0);
	for (const ContourEdges::Run &run : runs) {
		CHECK(run.start == ContourEdges::JOIN_OUTER);
		CHECK(run.end == ContourEdges::JOIN_OUTER);
	}
}

TEST_CASE("[Contour][Edges] An L shape has an inner corner at its bend") {
	const PackedVector2Array outline = make_outline({ Vector2(0, 0), Vector2(2, 0), Vector2(2, 1), Vector2(1, 1), Vector2(1, 2), Vector2(0, 2), Vector2(0, 0) });
	const Vector<ContourEdges::Run> runs = ContourEdges::find_runs(outline, make_walls(true));

	REQUIRE(runs.size() == 6);
	// The bend is the vertex between segments 2 and 3.
	CHECK(runs[2].end == ContourEdges::JOIN_INNER);
	CHECK(runs[3].start == ContourEdges::JOIN_INNER);
	CHECK(runs[1].end == ContourEdges::JOIN_OUTER);
	CHECK(runs[2].start == ContourEdges::JOIN_OUTER);
	CHECK(runs[3].end == ContourEdges::JOIN_OUTER);
	CHECK(runs[5].end == ContourEdges::JOIN_OUTER);
	CHECK(runs[0].start == ContourEdges::JOIN_OUTER);
}

TEST_CASE("[Contour][Edges] A smooth curve changes range with caps, and a run can wrap") {
	const Vector<ContourEdges::Run> runs = ContourEdges::find_runs(make_circle(), make_walls(true));

	// Segment k has its normal at 5k + 2.5 degrees. The floor holds the last
	// nine segments and the first nine, so the run that holds segment 0 starts
	// at 63 and wraps.
	REQUIRE(runs.size() == 4);
	CHECK(runs[0].range == 1);
	CHECK(runs[0].first == 9);
	CHECK(runs[1].range == 2);
	CHECK(runs[1].first == 27);
	CHECK(runs[2].range == 3);
	CHECK(runs[2].first == 45);
	CHECK(runs[3].range == 0);
	CHECK(runs[3].first == 63);
	for (const ContourEdges::Run &run : runs) {
		CHECK(run.count == 18);
		CHECK_FALSE(run.loop);
		CHECK(run.start == ContourEdges::JOIN_CAP);
		CHECK(run.end == ContourEdges::JOIN_CAP);
	}
}

TEST_CASE("[Contour][Edges] One range with no sharp corner is a loop") {
	ContourEdges::Options options;
	options.ranges.push_back({ -180.0f, 180.0f });
	options.closed = true;
	const Vector<ContourEdges::Run> runs = ContourEdges::find_runs(make_circle(), options);

	REQUIRE(runs.size() == 1);
	CHECK(runs[0].loop);
	CHECK(runs[0].first == 0);
	CHECK(runs[0].count == 72);
}

TEST_CASE("[Contour][Edges] A sharp bend inside one range splits it") {
	ContourEdges::Options options;
	options.ranges.push_back({ -60.0f, 60.0f });
	// A valley. Both slopes are in the range and the bend is 90 degrees.
	const PackedVector2Array outline = make_outline({ Vector2(0, 0), Vector2(1, 1), Vector2(2, 0) });
	Vector<ContourEdges::Run> runs = ContourEdges::find_runs(outline, options);

	REQUIRE(runs.size() == 2);
	CHECK(runs[0].start == ContourEdges::JOIN_CAP);
	CHECK(runs[0].end == ContourEdges::JOIN_INNER);
	CHECK(runs[1].start == ContourEdges::JOIN_INNER);
	CHECK(runs[1].end == ContourEdges::JOIN_CAP);

	// A bend below the corner angle stays in one run.
	options.corner_degrees = 100.0f;
	runs = ContourEdges::find_runs(outline, options);
	REQUIRE(runs.size() == 1);
	CHECK(runs[0].count == 2);
}

TEST_CASE("[Contour][Edges] A peak is an outer corner") {
	ContourEdges::Options options;
	options.ranges.push_back({ -60.0f, 60.0f });
	const PackedVector2Array outline = make_outline({ Vector2(0, 0), Vector2(1, -1), Vector2(2, 0) });
	const Vector<ContourEdges::Run> runs = ContourEdges::find_runs(outline, options);

	REQUIRE(runs.size() == 2);
	CHECK(runs[0].end == ContourEdges::JOIN_OUTER);
	CHECK(runs[1].start == ContourEdges::JOIN_OUTER);
}

TEST_CASE("[Contour][Edges] An unstyled segment ends a run with a cap, even at a sharp turn") {
	ContourEdges::Options options;
	options.ranges.push_back({ -45.0f, 45.0f });
	// Floor, a drop that matches no range, then floor.
	const PackedVector2Array outline = make_outline({ Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(2, 1) });
	const Vector<ContourEdges::Run> runs = ContourEdges::find_runs(outline, options);

	REQUIRE(runs.size() == 2);
	CHECK(runs[0].first == 0);
	CHECK(runs[0].end == ContourEdges::JOIN_CAP);
	CHECK(runs[1].first == 2);
	CHECK(runs[1].start == ContourEdges::JOIN_CAP);
}

TEST_CASE("[Contour][Edges] The first range that holds a normal wins") {
	ContourEdges::Options options;
	options.ranges.push_back({ -90.0f, 90.0f });
	options.ranges.push_back({ -45.0f, 45.0f });
	const PackedVector2Array outline = make_outline({ Vector2(0, 0), Vector2(1, 0) });
	const Vector<ContourEdges::Run> runs = ContourEdges::find_runs(outline, options);

	REQUIRE(runs.size() == 1);
	CHECK(runs[0].range == 0);
}

TEST_CASE("[Contour][Edges] An open outline does not join its last vertex to its first") {
	const PackedVector2Array outline = make_outline({ Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1) });
	const Vector<ContourEdges::Run> runs = ContourEdges::find_runs(outline, make_walls(false));

	REQUIRE(runs.size() == 3);
	CHECK(runs[0].start == ContourEdges::JOIN_CAP);
	CHECK(runs[2].end == ContourEdges::JOIN_CAP);
	CHECK(runs[0].end == ContourEdges::JOIN_OUTER);
}

TEST_CASE("[Contour][Edges] A corner reports the size of its turn") {
	const PackedVector2Array outline = make_outline({ Vector2(0, 0), Vector2(2, 0), Vector2(2, 1), Vector2(1, 1), Vector2(1, 2), Vector2(0, 2), Vector2(0, 0) });
	const Vector<ContourEdges::Run> runs = ContourEdges::find_runs(outline, make_walls(true));

	REQUIRE(runs.size() == 6);
	CHECK(runs[2].end_turn_degrees == doctest::Approx(90.0f));
	CHECK(runs[3].start_turn_degrees == doctest::Approx(90.0f));
	CHECK(runs[0].start_turn_degrees == doctest::Approx(90.0f));
}

TEST_CASE("[Contour][Edges] A cap reports no turn") {
	const PackedVector2Array outline = make_outline({ Vector2(0, 0), Vector2(1, 0), Vector2(2, 0) });
	const Vector<ContourEdges::Run> runs = ContourEdges::find_runs(outline, make_walls(false));

	REQUIRE(runs.size() == 1);
	CHECK(runs[0].start_turn_degrees == 0.0f);
	CHECK(runs[0].end_turn_degrees == 0.0f);
}

TEST_CASE("[Contour][Edges] A closed outline drops the vertex that repeats the first") {
	CHECK(ContourEdges::get_vertex_count(make_square(), true) == 4);
	CHECK(ContourEdges::get_vertex_count(make_square(), false) == 5);
	CHECK(ContourEdges::get_vertex_count(PackedVector2Array(), true) == 0);
	CHECK(ContourEdges::get_vertex_count(make_outline({ Vector2(1, 1) }), true) == 1);
}

TEST_CASE("[Contour][Edges] The orientation says which side is outside") {
	const PackedVector2Array counter_clockwise = make_outline({ Vector2(0, 0), Vector2(0, 1), Vector2(1, 1), Vector2(1, 0), Vector2(0, 0) });
	CHECK(ContourEdges::get_orientation(make_square(), true) == 1.0f);
	CHECK(ContourEdges::get_orientation(counter_clockwise, true) == -1.0f);
	CHECK(ContourEdges::get_orientation(counter_clockwise, false) == 1.0f);
}

} // namespace TestContourEdges
