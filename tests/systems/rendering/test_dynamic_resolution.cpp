/**************************************************************************/
/*  test_dynamic_resolution.cpp                                           */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_dynamic_resolution)

#include "core/containers/local_vector.h"
#include "systems/rendering/dynamic_resolution.h"

namespace TestDynamicResolution {

static void feed(DynamicResolution &out_resolution, double in_ms, int in_frames, const DynamicResolution::Limits &in_limits) {
	for (int i = 0; i < in_frames; i++) {
		out_resolution.add_frame(in_ms, in_limits);
	}
}

TEST_CASE("[DynamicResolution] Slow frames shrink the image and fast ones restore it") {
	const DynamicResolution::Limits limits;
	DynamicResolution resolution;

	feed(resolution, 40.0, 500, limits);
	CHECK(resolution.get_scale() == doctest::Approx(limits.min_scale));

	feed(resolution, 5.0, 1000, limits);
	CHECK(resolution.get_scale() == doctest::Approx(limits.max_scale));

	// A pause or a load is not a slow frame.
	feed(resolution, 2000.0, 100, limits);
	CHECK(resolution.get_scale() == doctest::Approx(limits.max_scale));
}

TEST_CASE("[DynamicResolution] It settles where the cost fits and stays there") {
	const DynamicResolution::Limits limits;
	DynamicResolution resolution;
	int changes = 0;
	for (int i = 0; i < 2000; i++) {
		const double ms = 30.0 * resolution.get_scale() * resolution.get_scale();
		const float before = resolution.get_scale();
		resolution.add_frame(ms, limits);
		changes += resolution.get_scale() != before && i > 200;
	}
	CHECK(changes == 0);
	CHECK(30.0 * resolution.get_scale() * resolution.get_scale() <= limits.budget_ms);
	CHECK(resolution.get_scale() > limits.min_scale);
}

TEST_CASE("[DynamicResolution] A raise that fails makes the next one wait longer") {
	DynamicResolution::Limits limits;
	limits.gpu_time = false;
	DynamicResolution resolution;
	resolution.reset(0.7);

	LocalVector<int> raises;
	for (int i = 0; i < 3000; i++) {
		// With vsync, a frame fits the budget or takes two.
		const float before = resolution.get_scale();
		resolution.add_frame(before > 0.71 ? 33.3 : 16.6, limits);
		if (resolution.get_scale() > before) {
			raises.push_back(i);
		}
	}
	REQUIRE(raises.size() >= 3);
	CHECK(raises[2] - raises[1] > raises[1] - raises[0]);
}

TEST_CASE("[DynamicResolution] A raise that lasts resets the wait") {
	DynamicResolution::Limits limits;
	limits.gpu_time = false;
	DynamicResolution resolution;
	resolution.reset(0.7);

	// Three failed raises, then the scene gets light.
	for (int i = 0; i < 3000; i++) {
		resolution.add_frame(resolution.get_scale() > 0.71 ? 33.3 : 16.6, limits);
	}
	int light_frames = 0;
	while (resolution.get_scale() < limits.max_scale && light_frames < 10000) {
		resolution.add_frame(16.6, limits);
		light_frames++;
	}
	// The first raise waits out the old patience. The other five do not.
	CHECK(light_frames < 3000);
}

} // namespace TestDynamicResolution
