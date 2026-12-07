/**************************************************************************/
/*  test_rts_placement.h                                                  */

#pragma once

#include "../rts_placement.h"

#include "tests/test_macros.h"

namespace TestRtsPlacement {

TEST_CASE("[RtsPlacement] A single cell snaps to the center of the cell under the spot") {
	const RtsPlacement placement(10, 10, 2.0f, Vector2());
	const Vector2i footprint(1, 1);
	const Vector2i cell = placement.get_origin_cell(Vector3(5.3f, 4.0f, 2.1f), footprint);
	CHECK(cell == Vector2i(2, 1));
	CHECK(placement.get_center(cell, footprint) == Vector3(5, 0, 3));
	CHECK(placement.get_origin_cell(Vector3(0.0f, 0, 0.0f), footprint) == Vector2i(0, 0));
	CHECK(placement.get_origin_cell(Vector3(-0.2f, 0, -0.2f), footprint) == Vector2i(-1, -1));
}

TEST_CASE("[RtsPlacement] A footprint is centered on the spot and lands on cell edges when it is even") {
	const RtsPlacement placement(10, 10, 1.0f, Vector2(100, 100));
	const Vector2i footprint(2, 2);
	const Vector2i cell = placement.get_origin_cell(Vector3(103.1f, 0, 104.9f), footprint);
	CHECK(cell == Vector2i(2, 4));
	CHECK(placement.get_center(cell, footprint) == Vector3(103, 0, 105));
}

TEST_CASE("[RtsPlacement] An overlap is not valid and touching edges is") {
	RtsPlacement placement(10, 10, 1.0f, Vector2());
	placement.occupy(Vector2i(2, 2), Vector2i(3, 3));
	CHECK_FALSE(placement.fits(Vector2i(4, 4), Vector2i(2, 2)));
	CHECK_FALSE(placement.fits(Vector2i(0, 0), Vector2i(3, 3)));
	CHECK(placement.fits(Vector2i(5, 2), Vector2i(2, 2)));
	CHECK(placement.fits(Vector2i(0, 2), Vector2i(2, 2)));
	CHECK(placement.fits(Vector2i(2, 5), Vector2i(3, 1)));
}

TEST_CASE("[RtsPlacement] A footprint past the bounds is not valid") {
	const RtsPlacement placement(10, 10, 1.0f, Vector2());
	CHECK(placement.fits(Vector2i(8, 8), Vector2i(2, 2)));
	CHECK_FALSE(placement.fits(Vector2i(9, 9), Vector2i(2, 2)));
	CHECK_FALSE(placement.fits(Vector2i(-1, 0), Vector2i(2, 2)));
	CHECK_FALSE(placement.fits(Vector2i(0, 0), Vector2i(11, 1)));
	CHECK_FALSE(placement.fits(Vector2i(0, 0), Vector2i(0, 3)));
}

TEST_CASE("[RtsPlacement] A slope past the limit is not valid") {
	const RtsPlacement placement(10, 10, 1.0f, Vector2());
	// The ground rises half a meter for each meter along z.
	const auto ramp = [](float, float in_z) { return in_z * 0.5f; };
	CHECK_FALSE(placement.is_level(Vector2i(1, 1), Vector2i(2, 2), ramp, Math::deg_to_rad(20.0f)));
	CHECK(placement.is_level(Vector2i(1, 1), Vector2i(2, 2), ramp, Math::deg_to_rad(30.0f)));
	const auto flat = [](float, float) { return 3.0f; };
	CHECK(placement.is_level(Vector2i(1, 1), Vector2i(2, 2), flat, 0.0f));
}

TEST_CASE("[RtsPlacement] Removing a footprint frees its cells") {
	RtsPlacement placement(10, 10, 1.0f, Vector2());
	placement.occupy(Vector2i(2, 2), Vector2i(2, 2));
	CHECK_FALSE(placement.fits(Vector2i(2, 2), Vector2i(1, 1)));
	placement.release(Vector2i(2, 2), Vector2i(2, 2));
	CHECK(placement.fits(Vector2i(2, 2), Vector2i(2, 2)));
}

TEST_CASE("[RtsPlacement] Cells off the grid are skipped when a footprint is taken") {
	RtsPlacement placement(4, 4, 1.0f, Vector2());
	placement.occupy(Vector2i(3, 3), Vector2i(5, 5));
	CHECK_FALSE(placement.fits(Vector2i(3, 3), Vector2i(1, 1)));
	CHECK(placement.fits(Vector2i(2, 2), Vector2i(1, 1)));
	placement.occupy(Vector2i(-10, -10), Vector2i(2, 2));
	CHECK(placement.fits(Vector2i(0, 0), Vector2i(1, 1)));
}

} // namespace TestRtsPlacement
