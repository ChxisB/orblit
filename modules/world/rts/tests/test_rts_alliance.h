/**************************************************************************/
/*  test_rts_alliance.h                                                   */

#pragma once

#include "test_rts_unit.h"

namespace TestRtsAlliance {

using TestRtsUnit::make_fighter;
using TestRtsUnit::make_peasant;
using TestRtsUnit::Rig;

TEST_CASE("[Stage][RtsAlliance] Teams are enemies until allied, and an alliance runs both ways") {
	Rig rig;
	rig.match->set_team_count(3);
	CHECK(rig.match->is_enemy(0, 1));
	CHECK_FALSE(rig.match->are_allied(0, 1));

	rig.match->set_allied(0, 1, true);
	CHECK(rig.match->are_allied(0, 1));
	CHECK(rig.match->are_allied(1, 0));
	CHECK_FALSE(rig.match->is_enemy(1, 0));
	CHECK(rig.match->is_enemy(0, 2));
	CHECK(rig.match->is_enemy(1, 2));

	rig.match->set_allied(1, 0, false);
	CHECK_FALSE(rig.match->are_allied(0, 1));
	CHECK(rig.match->is_enemy(0, 1));
}

TEST_CASE("[Stage][RtsAlliance] A team is its own ally and a team that does not exist is nobody's") {
	Rig rig;
	CHECK(rig.match->are_allied(0, 0));
	CHECK_FALSE(rig.match->is_enemy(0, 0));
	rig.match->set_allied(0, 0, false);
	CHECK(rig.match->are_allied(0, 0));

	CHECK_FALSE(rig.match->are_allied(0, 5));
	CHECK_FALSE(rig.match->are_allied(-1, 0));
	CHECK_FALSE(rig.match->is_enemy(0, 5));
	CHECK_FALSE(rig.match->is_enemy(-1, 0));
	rig.match->set_allied(0, 5, true);
	rig.match->set_allied(-1, 0, true);
	CHECK(rig.match->get_alliances().is_empty());
}

TEST_CASE("[Stage][RtsAlliance] Allies are not enemies for targeting and for orders") {
	Rig rig;
	rig.match->set_team_count(3);
	rig.match->set_allied(0, 1, true);
	RtsUnit3D *unit = rig.spawn(make_fighter(), 0, Vector3());
	RtsUnit3D *ally = rig.spawn(make_fighter(), 1, Vector3(4, 0, 0));
	RtsUnit3D *enemy = rig.spawn(make_fighter(), 2, Vector3(8, 0, 0));
	rig.match->refresh_vision();

	CHECK(rig.match->get_nearest_enemy(0, Vector3(4, 0, 0), 20.0f) == enemy);
	unit->attack(ally);
	CHECK(unit->get_order_count() == 0);
	unit->attack(enemy);
	CHECK(unit->get_order_count() == 1);

	unit->stop();
	rig.run(3.0f);
	CHECK(ally->get_health() == doctest::Approx(100.0f));

	rig.match->set_allied(0, 1, false);
	CHECK(rig.match->get_nearest_enemy(0, Vector3(4, 0, 0), 20.0f) == ally);
}

TEST_CASE("[Stage][RtsAlliance] Allies share what they see") {
	Rig rig;
	rig.match->set_team_count(3);
	rig.spawn(make_fighter(), 0, Vector3(-30, 0, 0));
	rig.spawn(make_fighter(), 1, Vector3(30, 0, 0));
	rig.match->refresh_vision();
	CHECK_FALSE(rig.match->is_visible(0, Vector3(30, 0, 0)));

	rig.match->set_allied(0, 1, true);
	rig.match->refresh_vision();
	CHECK(rig.match->is_visible(0, Vector3(30, 0, 0)));
	CHECK(rig.match->is_visible(1, Vector3(-30, 0, 0)));
	CHECK_FALSE(rig.match->is_visible(2, Vector3(30, 0, 0)));

	rig.match->set_allied(0, 1, false);
	rig.match->refresh_vision();
	CHECK_FALSE(rig.match->is_visible(0, Vector3(30, 0, 0)));
	CHECK(rig.match->is_explored(0, Vector3(30, 0, 0)));
}

TEST_CASE("[Stage][RtsAlliance] A team is defeated with its own last unit while an ally stands") {
	Rig rig;
	rig.match->set_allied(0, 1, true);
	RtsUnit3D *unit = rig.spawn(make_peasant(10.0f), 0, Vector3());
	rig.spawn(make_peasant(), 1, Vector3(4, 0, 0));
	unit->take_damage(50.0f);
	CHECK(rig.match->is_team_defeated(0));
	CHECK_FALSE(rig.match->is_team_defeated(1));
}

TEST_CASE("[Stage][RtsAlliance] The alliances property reads and writes pairs and skips bad ones") {
	Rig rig;
	rig.match->set_team_count(4);
	Array pairs;
	pairs.push_back(Vector2i(2, 0));
	pairs.push_back(Vector2i(1, 3));
	pairs.push_back(Vector2i(1, 1));
	pairs.push_back(Vector2i(0, 9));
	pairs.push_back("junk");
	rig.match->set_alliances(pairs);
	CHECK(rig.match->are_allied(0, 2));
	CHECK(rig.match->are_allied(3, 1));
	CHECK_FALSE(rig.match->are_allied(0, 1));

	const Array read = rig.match->get_alliances();
	REQUIRE(read.size() == 2);
	CHECK(Vector2i(read[0]) == Vector2i(0, 2));
	CHECK(Vector2i(read[1]) == Vector2i(1, 3));

	rig.match->set_alliances(Array());
	CHECK(rig.match->get_alliances().is_empty());
}

TEST_CASE("[Stage][RtsAlliance] A team that is removed takes its alliances with it") {
	Rig rig;
	rig.match->set_team_count(3);
	rig.match->set_allied(0, 2, true);
	rig.match->set_allied(0, 1, true);
	rig.match->set_team_count(2);
	CHECK_FALSE(rig.match->are_allied(0, 2));
	CHECK(rig.match->are_allied(0, 1));
	rig.match->set_team_count(3);
	CHECK_FALSE(rig.match->are_allied(0, 2));
	CHECK(rig.match->is_enemy(0, 2));
}

} // namespace TestRtsAlliance
