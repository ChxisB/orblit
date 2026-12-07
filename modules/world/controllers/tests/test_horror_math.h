/**************************************************************************/
/*  test_horror_math.h                                                    */

#pragma once

#include "../camera_trauma.h"
#include "../noise_model.h"
#include "../stamina_pool.h"

#include "tests/test_macros.h"

namespace TestHorrorMath {

static constexpr float STEP = 1.0f / 60.0f;

TEST_CASE("[CameraTrauma] Trauma adds up, stops at one and ignores a negative amount") {
	TraumaState state = CameraTrauma::add(TraumaState(), 0.4f);
	CHECK(state.trauma == doctest::Approx(0.4f));
	state = CameraTrauma::add(state, 0.4f);
	CHECK(state.trauma == doctest::Approx(0.8f));
	CHECK(CameraTrauma::add(state, 5.0f).trauma == 1.0f);
	CHECK(CameraTrauma::add(state, -3.0f).trauma == doctest::Approx(0.8f));
}

TEST_CASE("[CameraTrauma] Trauma decays to zero and the clock stops with it") {
	TraumaState state = CameraTrauma::add(TraumaState(), 1.0f);
	state = CameraTrauma::step(state, 0.5f);
	CHECK(state.trauma == doctest::Approx(0.5f));
	CHECK(state.time == doctest::Approx(0.5f));

	state = CameraTrauma::step(state, 2.0f);
	CHECK(state.trauma == 0.0f);
	CHECK(state.time == 0.0f);
}

TEST_CASE("[CameraTrauma] The decay does not depend on the frame rate") {
	TraumaState at_30 = CameraTrauma::add(TraumaState(), 1.0f);
	TraumaState at_144 = at_30;
	for (int i = 0; i < 15; i++) {
		at_30 = CameraTrauma::step(at_30, 1.0f / 30.0f);
	}
	for (int i = 0; i < 72; i++) {
		at_144 = CameraTrauma::step(at_144, 1.0f / 144.0f);
	}
	CHECK(at_30.trauma == doctest::Approx(at_144.trauma));
}

TEST_CASE("[CameraTrauma] The shake is zero at rest, within the angle and grows faster than the trauma") {
	CHECK(CameraTrauma::shake(0.1f, TraumaState()) == Vector3());
	TraumaState full = CameraTrauma::add(TraumaState(), 1.0f);
	CHECK(CameraTrauma::shake(0.0f, full) == Vector3());

	float widest_full = 0.0f;
	float widest_half = 0.0f;
	TraumaState half = CameraTrauma::add(TraumaState(), 0.5f);
	for (int i = 0; i < 600; i++) {
		full.trauma = 1.0f;
		half.trauma = 0.5f;
		full.time = half.time = i * STEP;
		const Vector3 hard = CameraTrauma::shake(0.1f, full);
		const Vector3 soft = CameraTrauma::shake(0.1f, half);
		widest_full = MAX(widest_full, MAX(Math::abs(hard.x), MAX(Math::abs(hard.y), Math::abs(hard.z))));
		widest_half = MAX(widest_half, MAX(Math::abs(soft.x), MAX(Math::abs(soft.y), Math::abs(soft.z))));
	}
	CHECK(widest_full <= 0.1f);
	CHECK(widest_full > 0.05f);
	CHECK(widest_half <= 0.1f * 0.25f);
	CHECK(widest_half < widest_full * 0.5f);
}

TEST_CASE("[CameraTrauma] The shake moves smoothly from one step to the next") {
	TraumaState state = CameraTrauma::add(TraumaState(), 1.0f);
	Vector3 before = CameraTrauma::shake(0.1f, state);
	for (int i = 0; i < 120; i++) {
		state = CameraTrauma::step(state, STEP);
		state.trauma = 1.0f;
		const Vector3 now = CameraTrauma::shake(0.1f, state);
		// A shake that jumped each frame would move by a share of the whole angle.
		CHECK((now - before).length() < 0.05f);
		before = now;
	}
}

TEST_CASE("[StaminaPool] A pool with no length never drains and never blocks") {
	const StaminaSettings settings;
	StaminaState state;
	for (int i = 0; i < 600; i++) {
		state = StaminaPool::step(settings, state, true, STEP);
	}
	CHECK(state.amount == 1.0f);
	CHECK_FALSE(state.exhausted);
}

TEST_CASE("[StaminaPool] Sprinting drains the pool and standing still does not") {
	StaminaSettings settings;
	settings.sprint_seconds = 4.0f;
	StaminaState state;
	for (int i = 0; i < 60; i++) {
		state = StaminaPool::step(settings, state, true, STEP);
	}
	CHECK(state.amount == doctest::Approx(0.75f).epsilon(0.01));

	StaminaState idle;
	for (int i = 0; i < 600; i++) {
		idle = StaminaPool::step(settings, idle, false, STEP);
	}
	CHECK(idle.amount == 1.0f);
}

TEST_CASE("[StaminaPool] Turning the limit off while spent reports that sprint is back") {
	StaminaSettings settings;
	settings.sprint_seconds = 1.0f;
	StaminaState state;
	for (int i = 0; i < 600 && !state.exhausted; i++) {
		state = StaminaPool::step(settings, state, true, STEP);
	}
	REQUIRE(state.exhausted);

	settings.sprint_seconds = 0.0f;
	state = StaminaPool::step(settings, state, true, STEP);
	CHECK(state.recovered);
	CHECK_FALSE(state.exhausted);

	state = StaminaPool::step(settings, state, true, STEP);
	CHECK_FALSE(state.recovered);
}

TEST_CASE("[StaminaPool] The pool waits, then refills over the refill time") {
	StaminaSettings settings;
	settings.sprint_seconds = 4.0f;
	settings.refill_seconds = 2.0f;
	StaminaState state;
	for (int i = 0; i < 120; i++) {
		state = StaminaPool::step(settings, state, true, STEP);
	}
	const float drained = state.amount;
	CHECK(drained == doctest::Approx(0.5f).epsilon(0.01));

	const int wait_ticks = int(StaminaPool::REFILL_DELAY / STEP) - 2;
	for (int i = 0; i < wait_ticks; i++) {
		state = StaminaPool::step(settings, state, false, STEP);
	}
	CHECK(state.amount == drained);

	for (int i = 0; i < 60 + 4; i++) {
		state = StaminaPool::step(settings, state, false, STEP);
	}
	CHECK(state.amount == doctest::Approx(drained + 0.5f).epsilon(0.05));
	for (int i = 0; i < 600; i++) {
		state = StaminaPool::step(settings, state, false, STEP);
	}
	CHECK(state.amount == 1.0f);
}

TEST_CASE("[StaminaPool] An empty pool blocks sprint until it passes the recovery level") {
	StaminaSettings settings;
	settings.sprint_seconds = 1.0f;
	settings.refill_seconds = 4.0f;
	StaminaState state;
	int exhausted_edges = 0;
	for (int i = 0; i < 90; i++) {
		state = StaminaPool::step(settings, state, true, STEP);
		exhausted_edges += state.became_exhausted ? 1 : 0;
	}
	CHECK(exhausted_edges == 1);
	CHECK(state.exhausted);
	CHECK(state.amount == 0.0f);

	// Holding the button gives nothing back and does not hold the refill off.
	bool stayed_blocked = true;
	int ticks = 0;
	while (!state.recovered && ticks < 600) {
		state = StaminaPool::step(settings, state, true, STEP);
		stayed_blocked = stayed_blocked && (state.recovered || state.exhausted);
		ticks++;
	}
	CHECK(stayed_blocked);
	CHECK(state.recovered);
	CHECK_FALSE(state.exhausted);
	CHECK(state.amount >= StaminaPool::RECOVERY_LEVEL);
	CHECK(state.amount < StaminaPool::RECOVERY_LEVEL + 0.01f);
	CHECK(ticks < 150);

	state = StaminaPool::step(settings, state, true, STEP);
	CHECK_FALSE(state.recovered);
}

TEST_CASE("[NoiseModel] A still body is silent and the radius grows with speed") {
	CHECK(NoiseModel::radius(8.0f, 0.0f, false, false) == 0.0f);
	CHECK(NoiseModel::radius(8.0f, 1.0f, false, false) == doctest::Approx(8.0f));
	CHECK(NoiseModel::radius(8.0f, 0.5f, false, false) == doctest::Approx(4.0f));
	CHECK(NoiseModel::radius(8.0f, -1.0f, false, false) == 0.0f);
}

TEST_CASE("[NoiseModel] A sprint is louder and a crouch is quieter than the speed alone says") {
	const float walking = NoiseModel::radius(8.0f, 1.0f, false, false);
	CHECK(NoiseModel::radius(8.0f, 1.0f, true, false) > walking);
	CHECK(NoiseModel::radius(8.0f, 1.0f, false, true) < walking);
}

TEST_CASE("[NoiseModel] No walk radius means no noise") {
	CHECK(NoiseModel::radius(0.0f, 1.6f, true, false) == 0.0f);
}

} // namespace TestHorrorMath
