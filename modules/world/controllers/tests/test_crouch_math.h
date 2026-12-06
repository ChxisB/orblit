/**************************************************************************/
/*  test_crouch_math.h                                                    */

#pragma once

#include "../crouch_math.h"

#include "tests/test_macros.h"

namespace TestCrouchMath {

static constexpr float STEP = 1.0f / 60.0f;

static ControlInput input_with(uint8_t in_held, uint8_t in_previous) {
	return ControlInput(Vector2(), in_held, in_previous);
}

TEST_CASE("[CrouchMath] Holding the button crouches and letting go stands") {
	const CrouchSettings settings;
	const uint8_t crouch = ControlInput::BUTTON_CROUCH;
	CHECK(CrouchMath::wants_crouch(settings, false, input_with(crouch, 0)));
	CHECK(CrouchMath::wants_crouch(settings, true, input_with(crouch, crouch)));
	CHECK_FALSE(CrouchMath::wants_crouch(settings, true, input_with(0, crouch)));
}

TEST_CASE("[CrouchMath] A toggle flips on a press and ignores a hold and a release") {
	CrouchSettings settings;
	settings.toggle = true;
	const uint8_t crouch = ControlInput::BUTTON_CROUCH;
	CHECK(CrouchMath::wants_crouch(settings, false, input_with(crouch, 0)));
	CHECK(CrouchMath::wants_crouch(settings, true, input_with(crouch, crouch)));
	CHECK(CrouchMath::wants_crouch(settings, true, input_with(0, crouch)));
	CHECK_FALSE(CrouchMath::wants_crouch(settings, true, input_with(crouch, 0)));
	CHECK_FALSE(CrouchMath::wants_crouch(settings, false, input_with(0, 0)));
}

TEST_CASE("[CrouchMath] The crouch moves at a fixed rate and stops at either end") {
	const CrouchSettings settings;
	CHECK(CrouchMath::advance(settings, 0.0f, true, STEP) == doctest::Approx(STEP / settings.transition_time));
	CHECK(CrouchMath::advance(settings, 1.0f, false, STEP) == doctest::Approx(1.0f - STEP / settings.transition_time));

	float amount = 0.0f;
	for (int i = 0; i < 60; i++) {
		amount = CrouchMath::advance(settings, amount, true, STEP);
		CHECK(amount <= 1.0f);
	}
	CHECK(amount == 1.0f);
	CHECK(CrouchMath::advance(settings, 0.0f, false, STEP) == 0.0f);
}

TEST_CASE("[CrouchMath] A zero transition time crouches and stands at once") {
	CrouchSettings settings;
	settings.transition_time = 0.0f;
	CHECK(CrouchMath::advance(settings, 0.0f, true, STEP) == 1.0f);
	CHECK(CrouchMath::advance(settings, 1.0f, false, STEP) == 0.0f);
}

TEST_CASE("[CrouchMath] The height runs from the standing height to its crouch share") {
	CrouchSettings settings;
	settings.height_scale = 0.5f;
	CHECK(CrouchMath::height_at(settings, 2.0f, 0.0f) == doctest::Approx(2.0f));
	CHECK(CrouchMath::height_at(settings, 2.0f, 0.5f) == doctest::Approx(1.5f));
	CHECK(CrouchMath::height_at(settings, 2.0f, 1.0f) == doctest::Approx(1.0f));
}

} // namespace TestCrouchMath
