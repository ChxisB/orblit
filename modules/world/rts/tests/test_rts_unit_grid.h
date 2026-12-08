/**************************************************************************/
/*  test_rts_unit_grid.h                                                  */

#pragma once

#include "../rts_unit_grid.h"

#include "core/math/random_pcg.h"
#include "tests/test_macros.h"

namespace TestRtsUnitGrid {

constexpr uint32_t ANY_TEAM = 0xFFFFFFFFu;

static ObjectID oid(uint64_t in_value) {
	return ObjectID(in_value);
}

static bool accept_all(const ObjectID &, const Vector3 &) {
	return true;
}

TEST_CASE("[RtsUnitGrid] The nearest unit in range is found") {
	RtsUnitGrid grid(Rect2(-50, -50, 100, 100), 8.0f);
	grid.add(oid(1), Vector3(10, 0, 0), 0.0f, 1);
	grid.add(oid(2), Vector3(4, 0, 3), 0.0f, 1);
	grid.add(oid(3), Vector3(-30, 0, 0), 0.0f, 1);
	CHECK_EQ(grid.size(), 3);
	CHECK(grid.find_nearest(Vector3(), 20.0f, ANY_TEAM, accept_all) == oid(2));
	CHECK(grid.find_nearest(Vector3(), 5.1f, ANY_TEAM, accept_all) == oid(2));
	CHECK(grid.find_nearest(Vector3(), 4.9f, ANY_TEAM, accept_all).is_null());
	CHECK(grid.find_nearest(Vector3(), 4.0f, ANY_TEAM, accept_all).is_null());
	CHECK(grid.find_nearest(Vector3(-28, 0, 0), 5.0f, ANY_TEAM, accept_all) == oid(3));
}

TEST_CASE("[RtsUnitGrid] A unit exactly at the range counts") {
	RtsUnitGrid grid(Rect2(-50, -50, 100, 100), 8.0f);
	grid.add(oid(1), Vector3(8, 0, 0), 0.0f, 0);
	CHECK(grid.find_nearest(Vector3(), 8.0f, ANY_TEAM, accept_all) == oid(1));
	CHECK(grid.find_nearest(Vector3(), 7.99f, ANY_TEAM, accept_all).is_null());
}

TEST_CASE("[RtsUnitGrid] The extent of a body shortens its reach") {
	RtsUnitGrid grid(Rect2(-50, -50, 100, 100), 8.0f);
	grid.add(oid(1), Vector3(12, 0, 0), 5.0f, 0);
	grid.add(oid(2), Vector3(9, 0, 0), 0.0f, 0);
	CHECK(grid.find_nearest(Vector3(), 20.0f, ANY_TEAM, accept_all) == oid(1));
	CHECK(grid.find_nearest(Vector3(), 7.0f, ANY_TEAM, accept_all) == oid(1));
	CHECK(grid.find_nearest(Vector3(), 6.9f, ANY_TEAM, accept_all).is_null());
}

TEST_CASE("[RtsUnitGrid] A search reaches a body whose middle is outside the range but whose edge is inside") {
	RtsUnitGrid grid(Rect2(-100, -100, 200, 200), 4.0f);
	grid.add(oid(1), Vector3(30, 0, 0), 25.0f, 0);
	CHECK(grid.find_nearest(Vector3(), 6.0f, ANY_TEAM, accept_all) == oid(1));
}

TEST_CASE("[RtsUnitGrid] Units of equal reach go to the one that joined later") {
	RtsUnitGrid grid(Rect2(-50, -50, 100, 100), 8.0f);
	grid.add(oid(10), Vector3(5, 0, 0), 0.0f, 0);
	grid.add(oid(20), Vector3(-5, 0, 0), 0.0f, 0);
	grid.add(oid(30), Vector3(0, 0, 5), 0.0f, 0);
	CHECK(grid.find_nearest(Vector3(), 10.0f, ANY_TEAM, accept_all) == oid(30));
	grid.remove(oid(30));
	CHECK(grid.find_nearest(Vector3(), 10.0f, ANY_TEAM, accept_all) == oid(20));
}

TEST_CASE("[RtsUnitGrid] Only teams in the mask are found") {
	RtsUnitGrid grid(Rect2(-50, -50, 100, 100), 8.0f);
	grid.add(oid(1), Vector3(2, 0, 0), 0.0f, 0);
	grid.add(oid(2), Vector3(6, 0, 0), 0.0f, 1);
	grid.add(oid(3), Vector3(9, 0, 0), 0.0f, 2);
	CHECK(grid.find_nearest(Vector3(), 20.0f, 0b110u, accept_all) == oid(2));
	CHECK(grid.find_nearest(Vector3(), 20.0f, 0b100u, accept_all) == oid(3));
	CHECK(grid.find_nearest(Vector3(), 20.0f, 0u, accept_all).is_null());
	CHECK_EQ(grid.get_team(oid(3)), 2);
	CHECK_EQ(grid.get_team(oid(99)), -1);
}

TEST_CASE("[RtsUnitGrid] A unit the caller refuses is skipped for the next nearest") {
	RtsUnitGrid grid(Rect2(-50, -50, 100, 100), 8.0f);
	grid.add(oid(1), Vector3(2, 0, 0), 0.0f, 0);
	grid.add(oid(2), Vector3(6, 0, 0), 0.0f, 0);
	const ObjectID found = grid.find_nearest(Vector3(), 20.0f, ANY_TEAM, [](const ObjectID &in_id_arg, const Vector3 &) {
		return in_id_arg != oid(1);
	});
	CHECK(found == oid(2));
	CHECK(grid.find_nearest(Vector3(), 20.0f, ANY_TEAM, [](const ObjectID &, const Vector3 &) { return false; }).is_null());
}

TEST_CASE("[RtsUnitGrid] A moved unit is found where it is now") {
	RtsUnitGrid grid(Rect2(-50, -50, 100, 100), 8.0f);
	grid.add(oid(1), Vector3(40, 0, 40), 0.0f, 0);
	CHECK(grid.find_nearest(Vector3(), 10.0f, ANY_TEAM, accept_all).is_null());
	grid.move(oid(1), Vector3(3, 0, 3));
	CHECK(grid.find_nearest(Vector3(), 10.0f, ANY_TEAM, accept_all) == oid(1));
	CHECK(grid.find_nearest(Vector3(40, 0, 40), 10.0f, ANY_TEAM, accept_all).is_null());
	grid.move(oid(1), Vector3(3.5f, 0, 3));
	CHECK(grid.find_nearest(Vector3(), 10.0f, ANY_TEAM, accept_all) == oid(1));
	grid.move(oid(77), Vector3());
	CHECK_EQ(grid.size(), 1);
}

TEST_CASE("[RtsUnitGrid] A removed unit is gone and its place is reused") {
	RtsUnitGrid grid(Rect2(-50, -50, 100, 100), 8.0f);
	grid.add(oid(1), Vector3(2, 0, 0), 0.0f, 0);
	grid.add(oid(2), Vector3(3, 0, 0), 0.0f, 0);
	grid.remove(oid(1));
	grid.remove(oid(1));
	CHECK_EQ(grid.size(), 1);
	CHECK_FALSE(grid.has(oid(1)));
	CHECK(grid.find_nearest(Vector3(), 20.0f, ANY_TEAM, accept_all) == oid(2));
	CHECK(grid.add(oid(3), Vector3(1, 0, 0), 0.0f, 0));
	CHECK(grid.find_nearest(Vector3(), 20.0f, ANY_TEAM, accept_all) == oid(3));
	CHECK_FALSE(grid.add(oid(3), Vector3(), 0.0f, 0));
	CHECK_FALSE(grid.add(ObjectID(), Vector3(), 0.0f, 0));
	CHECK_FALSE(grid.add(oid(4), Vector3(), 0.0f, -1));
	CHECK_FALSE(grid.add(oid(4), Vector3(), 0.0f, RtsUnitGrid::MAX_TEAMS));
}

TEST_CASE("[RtsUnitGrid] A unit off the map is still found") {
	RtsUnitGrid grid(Rect2(-10, -10, 20, 20), 4.0f);
	grid.add(oid(1), Vector3(-500, 0, 0), 0.0f, 0);
	grid.add(oid(2), Vector3(0, 0, 900), 0.0f, 0);
	CHECK(grid.find_nearest(Vector3(-498, 0, 0), 5.0f, ANY_TEAM, accept_all) == oid(1));
	CHECK(grid.find_nearest(Vector3(0, 0, 899), 5.0f, ANY_TEAM, accept_all) == oid(2));
	CHECK(grid.find_nearest(Vector3(0, 0, 0), 5.0f, ANY_TEAM, accept_all).is_null());
}

TEST_CASE("[RtsUnitGrid] Numbers that are not finite give no unit and no crash") {
	RtsUnitGrid grid(Rect2(-50, -50, 100, 100), 8.0f);
	grid.add(oid(1), Vector3(float(Math::NaN), 0, 0), 0.0f, 0);
	grid.add(oid(2), Vector3(3, 0, 3), float(Math::INF), 0);
	grid.add(oid(3), Vector3(6, 0, 6), float(Math::NaN), 0);
	CHECK(grid.find_nearest(Vector3(float(Math::NaN), 0, 0), 10.0f, ANY_TEAM, accept_all).is_null());
	CHECK(grid.find_nearest(Vector3(), float(Math::NaN), ANY_TEAM, accept_all).is_null());
	CHECK(grid.find_nearest(Vector3(), -1.0f, ANY_TEAM, accept_all).is_null());
	CHECK(grid.find_nearest(Vector3(), float(Math::INF), ANY_TEAM, accept_all) == oid(2));
	grid.move(oid(3), Vector3(float(Math::INF), 0, 0));
	CHECK_EQ(grid.size(), 3);
}

TEST_CASE("[RtsUnitGrid] A big map gets bigger buckets and stays inside the side cap") {
	const RtsUnitGrid grid(Rect2(0, 0, 100000, 100000), 1.0f);
	CHECK(grid.get_bucket_size() >= 100000.0f / RtsUnitGrid::MAX_SIDE);
	const RtsUnitGrid tiny(Rect2(0, 0, 10, 10), 0.0f);
	CHECK(tiny.get_bucket_size() >= 0.25f);
}

// The brute-force answer, written the way the match scanned its roster before it had a grid.
struct Body {
	ObjectID id;
	Vector3 at;
	float extent = 0.0f;
	int team = 0;
	uint32_t serial = 0;
};

static ObjectID scan(const LocalVector<Body> &in_bodies, const Vector3 &in_from, float in_range_arg, uint32_t in_mask_arg) {
	const Body *nearest = nullptr;
	float best = in_range_arg;
	for (const Body &body : in_bodies) {
		if (((in_mask_arg >> body.team) & 1u) == 0) {
			continue;
		}
		const float reach = RtsSteering::get_flat_distance(in_from, body.at) - body.extent;
		if (reach <= best && (nearest == nullptr || reach < best || body.serial > nearest->serial)) {
			best = reach;
			nearest = &body;
		}
	}
	return nearest != nullptr ? nearest->id : ObjectID();
}

TEST_CASE("[RtsUnitGrid] A grid under churn answers like a scan of every unit") {
	RandomPCG random(42);
	RtsUnitGrid grid(Rect2(-80, -80, 160, 160), 8.0f);
	LocalVector<Body> bodies;
	uint32_t serial = 0;
	uint64_t next_id = 1;
	for (int round = 0; round < 400; round++) {
		const int action = int(random.random(0, 9));
		if (action < 4 || bodies.is_empty()) {
			Body body;
			body.id = oid(next_id++);
			body.at = Vector3(random.random(-90.0f, 90.0f), 0.0f, random.random(-90.0f, 90.0f));
			body.extent = action == 0 ? random.random(0.0f, 6.0f) : 0.5f;
			body.team = int(random.random(0, 3));
			body.serial = serial++;
			bodies.push_back(body);
			grid.add(body.id, body.at, body.extent, body.team);
		} else if (action < 7) {
			Body &body = bodies[uint32_t(random.random(0, int(bodies.size()) - 1))];
			body.at = Vector3(random.random(-90.0f, 90.0f), 0.0f, random.random(-90.0f, 90.0f));
			grid.move(body.id, body.at);
		} else {
			const uint32_t index = uint32_t(random.random(0, int(bodies.size()) - 1));
			grid.remove(bodies[index].id);
			bodies.remove_at(index);
		}
		for (int probe = 0; probe < 5; probe++) {
			const Vector3 from(random.random(-100.0f, 100.0f), 0.0f, random.random(-100.0f, 100.0f));
			const float range = random.random(0.0f, 40.0f);
			const uint32_t mask = uint32_t(random.random(0, 15));
			const ObjectID expected = scan(bodies, from, range, mask);
			const ObjectID found = grid.find_nearest(from, range, mask, accept_all);
			REQUIRE_MESSAGE(found == expected, vformat("round %d probe %d", round, probe));
		}
	}
	CHECK_EQ(grid.size(), int(bodies.size()));
}

} // namespace TestRtsUnitGrid
