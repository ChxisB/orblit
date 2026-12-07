/**************************************************************************/
/*  test_eye_motion.h                                                     */

#pragma once

#include "../eye_motion.h"

#include "tests/test_macros.h"

namespace TestEyeMotion {

static EyeSettings full_settings() {
	EyeSettings settings;
	settings.bob_amount = 0.05f;
	settings.landing_dip = 0.2f;
	settings.tilt_angle = 0.04f;
	settings.lean_angle = 0.2f;
	settings.lean_distance = 0.3f;
	settings.sprint_fov = 10.0f;
	return settings;
}

static EyeFrame walking(float in_delta_arg, float in_speed_ratio = 1.0f) {
	EyeFrame frame;
	frame.speed_ratio = in_speed_ratio;
	frame.delta = in_delta_arg;
	return frame;
}

static EyeState run(const EyeSettings &in_settings, EyeState in_state_arg, const EyeFrame &in_frame_arg, float in_seconds, int *out_footsteps = nullptr) {
	const int ticks = int(Math::round(in_seconds / in_frame_arg.delta));
	for (int i = 0; i < ticks; i++) {
		in_state_arg = EyeMotion::step(in_settings, in_state_arg, in_frame_arg);
		if (out_footsteps != nullptr && in_state_arg.stepped) {
			(*out_footsteps)++;
		}
	}
	return in_state_arg;
}

TEST_CASE("[EyeMotion] Default amounts leave the eye where it was") {
	const EyeSettings settings;
	EyeFrame frame = walking(1.0f / 60.0f, 1.5f);
	frame.side_ratio = 1.0f;
	frame.lean = 1.0f;
	frame.sprinting = true;
	EyeState state = EyeMotion::land(EyeState(), 12.0f);
	state = run(settings, state, frame, 2.0f);

	const EyePose pose = EyeMotion::pose(settings, state);
	CHECK(pose.offset == Vector3());
	CHECK(pose.roll == 0.0f);
	CHECK(pose.fov == 0.0f);
}

TEST_CASE("[EyeMotion] The bob is still at rest and swings only down from the rest height") {
	const EyeSettings settings = full_settings();
	CHECK(EyeMotion::pose(settings, run(settings, EyeState(), walking(1.0f / 60.0f, 0.0f), 1.0f)).offset == Vector3());

	EyeState state = run(settings, EyeState(), walking(1.0f / 60.0f), 1.0f);
	float lowest = 0.0f;
	float highest = -1.0f;
	for (int i = 0; i < 120; i++) {
		state = EyeMotion::step(settings, state, walking(1.0f / 60.0f));
		const float y = EyeMotion::pose(settings, state).offset.y;
		lowest = MIN(lowest, y);
		highest = MAX(highest, y);
	}
	CHECK(lowest == doctest::Approx(-settings.bob_amount).epsilon(0.02));
	CHECK(highest <= 0.0f);
	CHECK(highest > -0.002f);
}

TEST_CASE("[EyeMotion] The bob eases out when the body stops or leaves the ground") {
	const EyeSettings settings = full_settings();
	const EyeState moving = run(settings, EyeState(), walking(1.0f / 60.0f), 1.0f);
	CHECK(moving.bob_level == doctest::Approx(1.0f).epsilon(0.01));

	CHECK(run(settings, moving, walking(1.0f / 60.0f, 0.0f), 1.0f).bob_level < 0.001f);

	EyeFrame airborne = walking(1.0f / 60.0f);
	airborne.grounded = false;
	CHECK(run(settings, moving, airborne, 1.0f).bob_level < 0.001f);
}

TEST_CASE("[EyeMotion] A sprint swings the bob wider, up to one and a half times") {
	const EyeSettings settings = full_settings();
	CHECK(run(settings, EyeState(), walking(1.0f / 60.0f, 1.6f), 1.0f).bob_level == doctest::Approx(1.5f).epsilon(0.01));
}

TEST_CASE("[EyeMotion] Each footstep fires once and the rate follows the speed") {
	const EyeSettings settings;
	int footsteps = 0;
	run(settings, EyeState(), walking(1.0f / 60.0f), 3.25f, &footsteps);
	CHECK(footsteps == int(3.25f * settings.step_rate));

	footsteps = 0;
	run(settings, EyeState(), walking(1.0f / 60.0f, 2.0f), 3.25f, &footsteps);
	CHECK(footsteps == int(3.25f * settings.step_rate * 2.0f));

	footsteps = 0;
	run(settings, EyeState(), walking(1.0f / 60.0f, 0.0f), 3.25f, &footsteps);
	CHECK(footsteps == 0);

	EyeFrame airborne = walking(1.0f / 60.0f);
	airborne.grounded = false;
	run(settings, EyeState(), airborne, 3.25f, &footsteps);
	CHECK(footsteps == 0);
}

TEST_CASE("[EyeMotion] The footstep flag lasts one step") {
	const EyeSettings settings;
	EyeState state;
	int run_of_flags = 0;
	int longest = 0;
	for (int i = 0; i < 200; i++) {
		state = EyeMotion::step(settings, state, walking(1.0f / 60.0f));
		run_of_flags = state.stepped ? run_of_flags + 1 : 0;
		longest = MAX(longest, run_of_flags);
	}
	CHECK(longest == 1);
}

TEST_CASE("[EyeMotion] A hard landing dips the eye and it recovers") {
	const EyeSettings settings = full_settings();
	const EyeState landed = EyeMotion::land(EyeState(), 12.0f);

	EyeState state = landed;
	float lowest = 0.0f;
	for (int i = 0; i < 60; i++) {
		state = EyeMotion::step(settings, state, walking(1.0f / 60.0f, 0.0f));
		lowest = MIN(lowest, EyeMotion::pose(settings, state).offset.y);
	}
	CHECK(lowest < -0.7f * settings.landing_dip);
	CHECK(lowest >= -settings.landing_dip);

	state = run(settings, state, walking(1.0f / 60.0f, 0.0f), 2.0f);
	CHECK(Math::abs(EyeMotion::pose(settings, state).offset.y) < 0.002f);
}

TEST_CASE("[EyeMotion] A small drop does not dip and a longer fall dips deeper") {
	const EyeSettings settings = full_settings();
	CHECK(EyeMotion::land(EyeState(), 1.0f).dip_goal == 0.0f);

	const float shallow = EyeMotion::land(EyeState(), 5.0f).dip_goal;
	const float deep = EyeMotion::land(EyeState(), 9.0f).dip_goal;
	CHECK(shallow > 0.0f);
	CHECK(deep > shallow);
	CHECK(EyeMotion::land(EyeState(), 100.0f).dip_goal == 1.0f);
}

TEST_CASE("[EyeMotion] Moving right rolls the head right and moving left rolls it left") {
	const EyeSettings settings = full_settings();
	EyeFrame frame = walking(1.0f / 60.0f);

	frame.side_ratio = 1.0f;
	EyeState state = run(settings, EyeState(), frame, 1.0f);
	CHECK(EyeMotion::pose(settings, state).roll == doctest::Approx(-settings.tilt_angle).epsilon(0.01));

	frame.side_ratio = -0.5f;
	state = run(settings, state, frame, 1.0f);
	CHECK(EyeMotion::pose(settings, state).roll == doctest::Approx(0.5f * settings.tilt_angle).epsilon(0.01));

	frame.side_ratio = 0.0f;
	state = run(settings, state, frame, 1.0f);
	CHECK(Math::abs(EyeMotion::pose(settings, state).roll) < 0.001f * settings.tilt_angle);
}

TEST_CASE("[EyeMotion] A lean shifts the eye to the side and rolls it the same way") {
	const EyeSettings settings = full_settings();
	EyeFrame frame = walking(1.0f / 60.0f, 0.0f);

	frame.lean = 1.0f;
	EyeState state = run(settings, EyeState(), frame, 1.0f);
	EyePose pose = EyeMotion::pose(settings, state);
	CHECK(pose.offset.x == doctest::Approx(settings.lean_distance).epsilon(0.01));
	CHECK(pose.roll == doctest::Approx(-settings.lean_angle).epsilon(0.01));

	frame.lean = -1.0f;
	state = run(settings, state, frame, 1.0f);
	pose = EyeMotion::pose(settings, state);
	CHECK(pose.offset.x == doctest::Approx(-settings.lean_distance).epsilon(0.01));
	CHECK(pose.roll == doctest::Approx(settings.lean_angle).epsilon(0.01));

	frame.lean = 3.0f;
	state = run(settings, state, frame, 1.0f);
	CHECK(EyeMotion::pose(settings, state).offset.x == doctest::Approx(settings.lean_distance).epsilon(0.01));
}

TEST_CASE("[EyeMotion] A sprint widens the view and letting go brings it back") {
	const EyeSettings settings = full_settings();
	EyeFrame frame = walking(1.0f / 60.0f, 1.6f);

	frame.sprinting = true;
	EyeState state = run(settings, EyeState(), frame, 2.0f);
	CHECK(EyeMotion::pose(settings, state).fov == doctest::Approx(settings.sprint_fov).epsilon(0.01));

	frame.sprinting = false;
	state = run(settings, state, frame, 2.0f);
	CHECK(Math::abs(EyeMotion::pose(settings, state).fov) < 0.01f);
}

TEST_CASE("[EyeMotion] The frame rate does not change where the eye ends up") {
	const EyeSettings settings = full_settings();
	EyeFrame slow = walking(1.0f / 30.0f);
	slow.side_ratio = 0.7f;
	slow.lean = 1.0f;
	slow.sprinting = true;
	EyeFrame fast = slow;
	fast.delta = 1.0f / 144.0f;

	const EyeState at_30 = run(settings, EyeMotion::land(EyeState(), 9.0f), slow, 0.5f);
	const EyeState at_144 = run(settings, EyeMotion::land(EyeState(), 9.0f), fast, 0.5f);

	CHECK(at_30.bob_phase == doctest::Approx(at_144.bob_phase).epsilon(0.001));
	CHECK(at_30.bob_level == doctest::Approx(at_144.bob_level).epsilon(0.001));
	CHECK(at_30.tilt == doctest::Approx(at_144.tilt).epsilon(0.001));
	CHECK(at_30.lean == doctest::Approx(at_144.lean).epsilon(0.001));
	CHECK(at_30.sprint == doctest::Approx(at_144.sprint).epsilon(0.001));
	// The dip chases a goal that is also falling, so two rates agree only roughly.
	CHECK(Math::abs(at_30.dip - at_144.dip) < 0.02f);
}

} // namespace TestEyeMotion
