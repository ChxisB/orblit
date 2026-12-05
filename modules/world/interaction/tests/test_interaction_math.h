/**************************************************************************/
/*  test_interaction_math.h                                               */

#pragma once

#include "../interaction_math.h"

#include "tests/test_macros.h"

namespace TestInteractionMath {

static InteractionCandidate candidate(float in_distance, int in_rank = 0) {
	InteractionCandidate result;
	result.distance = in_distance;
	result.rank = in_rank;
	return result;
}

TEST_CASE("[InteractionMath] Nothing found picks nothing") {
	LocalVector<InteractionCandidate> none;
	CHECK(pick_interaction(none, -1.0f) == -1);
}

TEST_CASE("[InteractionMath] The nearer candidate wins at equal rank") {
	LocalVector<InteractionCandidate> found;
	found.push_back(candidate(3.0f));
	found.push_back(candidate(1.0f));
	found.push_back(candidate(2.0f));
	CHECK(pick_interaction(found, -1.0f) == 1);
}

TEST_CASE("[InteractionMath] A higher rank beats a nearer candidate") {
	LocalVector<InteractionCandidate> found;
	found.push_back(candidate(1.0f, 0));
	found.push_back(candidate(4.0f, 2));
	found.push_back(candidate(2.0f, 1));
	CHECK(pick_interaction(found, -1.0f) == 1);
}

TEST_CASE("[InteractionMath] A candidate outside the view cone is skipped") {
	LocalVector<InteractionCandidate> found;
	InteractionCandidate behind = candidate(0.5f);
	behind.facing = -0.5f;
	found.push_back(behind);
	found.push_back(candidate(3.0f));
	// A cone of 120 degrees accepts a facing of cos 60 degrees, which is 0.5.
	CHECK(pick_interaction(found, 0.5f) == 1);
	// Accepting all round takes the near one behind.
	CHECK(pick_interaction(found, -1.0f) == 0);

	LocalVector<InteractionCandidate> only_behind;
	only_behind.push_back(behind);
	CHECK(pick_interaction(only_behind, 0.5f) == -1);
}

TEST_CASE("[InteractionMath] A candidate past its own limit is skipped") {
	LocalVector<InteractionCandidate> found;
	InteractionCandidate small = candidate(2.0f);
	small.max_distance = 1.5f;
	found.push_back(small);
	CHECK(pick_interaction(found, -1.0f) == -1);

	found[0].distance = 1.5f;
	CHECK(pick_interaction(found, -1.0f) == 0);
}

TEST_CASE("[InteractionMath] The current target keeps focus against a rival that is only a little nearer") {
	LocalVector<InteractionCandidate> found;
	found.push_back(candidate(2.0f));
	found.push_back(candidate(1.9f));
	found[0].is_current = true;
	CHECK(pick_interaction(found, -1.0f) == 0);

	// A rival that is clearly nearer takes over.
	found[1].distance = 1.0f;
	CHECK(pick_interaction(found, -1.0f) == 1);
}

TEST_CASE("[InteractionMath] Stickiness does not lift a lower rank over a higher one") {
	LocalVector<InteractionCandidate> found;
	found.push_back(candidate(2.0f, 0));
	found.push_back(candidate(2.0f, 1));
	found[0].is_current = true;
	CHECK(pick_interaction(found, -1.0f) == 1);
}

TEST_CASE("[HoldTracker] A press with no hold time fires at once") {
	HoldTracker hold;
	hold.press(0.0f);
	CHECK(hold.get_outcome() == HoldTracker::FIRED);
	CHECK_FALSE(hold.is_active());
}

TEST_CASE("[HoldTracker] A hold reports progress and fires when the time is up") {
	HoldTracker hold;
	hold.press(1.0f);
	CHECK(hold.is_active());
	CHECK(hold.get_outcome() == HoldTracker::PROGRESS);
	CHECK(hold.get_fraction(1.0f) == doctest::Approx(0.0f));

	hold.step(0.25f, 1.0f);
	CHECK(hold.get_outcome() == HoldTracker::PROGRESS);
	CHECK(hold.get_fraction(1.0f) == doctest::Approx(0.25f));

	hold.step(0.5f, 1.0f);
	CHECK(hold.get_fraction(1.0f) == doctest::Approx(0.75f));

	hold.step(0.25f, 1.0f);
	CHECK(hold.get_outcome() == HoldTracker::FIRED);
	CHECK_FALSE(hold.is_active());
	CHECK(hold.get_fraction(1.0f) == doctest::Approx(0.0f));
}

TEST_CASE("[HoldTracker] Letting go cancels a hold once, and an idle cancel does nothing") {
	HoldTracker hold;
	hold.press(1.0f);
	hold.step(0.5f, 1.0f);
	hold.cancel();
	CHECK(hold.get_outcome() == HoldTracker::CANCELLED);
	CHECK_FALSE(hold.is_active());

	hold.cancel();
	CHECK(hold.get_outcome() == HoldTracker::NONE);
}

TEST_CASE("[HoldTracker] A step with no hold reports nothing") {
	HoldTracker hold;
	hold.step(1.0f, 1.0f);
	CHECK(hold.get_outcome() == HoldTracker::NONE);
}

TEST_CASE("[HoldTracker] A new press starts again from zero") {
	HoldTracker hold;
	hold.press(1.0f);
	hold.step(0.75f, 1.0f);
	hold.cancel();
	hold.press(1.0f);
	CHECK(hold.get_fraction(1.0f) == doctest::Approx(0.0f));
	hold.step(0.5f, 1.0f);
	CHECK(hold.get_fraction(1.0f) == doctest::Approx(0.5f));
}

} // namespace TestInteractionMath
