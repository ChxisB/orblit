/**************************************************************************/
/*  test_random_number_generator.cpp                                      */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_random_number_generator)

#include "core/math/random_number_generator.h"
#include "core/math/random_pcg.h"

namespace TestRandomNumberGenerator {

constexpr int kDraws = 1000;

Ref<RandomNumberGenerator> make_seeded_generator(uint64_t in_seed) {
	Ref<RandomNumberGenerator> generator = heap_new(RandomNumberGenerator);
	generator->set_seed(in_seed);
	return generator;
}

// Draws `kDraws` values from `in_draw` and checks each one lies in [in_low, in_high].
template <typename Draw>
void expect_draws_within(Draw in_draw, double in_low, double in_high, const char *in_what) {
	for (int i = 0; i < kDraws; i++) {
		const double value = in_draw();
		CHECK_MESSAGE(value >= in_low, vformat("%s: draw %d was %s, below %s.", in_what, i, value, in_low));
		CHECK_MESSAGE(value <= in_high, vformat("%s: draw %d was %s, above %s.", in_what, i, value, in_high));
	}
}

TEST_CASE("[RandomNumberGenerator] A seed gives the same numbers in every release") {
	RandomPCG generator;
	CHECK(generator.get_state() == 12114003972236794897ULL);

	CHECK(generator.rand() == 3161026589U);
	CHECK(generator.rand() == 2668139190U);
	CHECK(generator.rand() == 4134715227U);
	CHECK(generator.rand() == 4204663500U);

	CHECK(generator.rand(2U) == 1U);
	CHECK(generator.rand(10U) == 2U);
	CHECK(generator.rand(1000U) == 278U);
	// Almost half of all draws are rejected at this bound.
	CHECK(generator.rand(2147483649U) == 1813204929U);
	CHECK(generator.get_state() == 10433900622584062532ULL);
}

TEST_CASE("[RandomNumberGenerator] Floats stay between 0 and 1") {
	Ref<RandomNumberGenerator> generator = make_seeded_generator(0);
	expect_draws_within([&] { return generator->randf(); }, 0.0, 1.0, "randf");
}

TEST_CASE("[RandomNumberGenerator] Integers reduced modulo 100 stay below 100") {
	Ref<RandomNumberGenerator> generator = make_seeded_generator(0);
	expect_draws_within([&] { return generator->randi() % 100; }, 0, 99, "randi modulo 100");
}

TEST_CASE_MAY_FAIL("[RandomNumberGenerator] Integers reach the upper part of the 32 bit range") {
	// Seed 0 is known to reach the top of the range. Pick another seed if that stops being true.
	Ref<RandomNumberGenerator> generator = make_seeded_generator(0);

	int draws_taken = 0;
	bool reached_high_value = false;
	while (draws_taken < kDraws && !reached_high_value) {
		reached_high_value = generator->randi() > 0x0fff'ffff;
		draws_taken++;
	}
	CHECK_MESSAGE(reached_high_value, vformat("Seed %s gave no integer above 0x0fff'ffff in %d draws.", generator->get_seed(), draws_taken));
}

TEST_CASE("[RandomNumberGenerator] Ranges hold after the stream is disturbed") {
	Ref<RandomNumberGenerator> generator = make_seeded_generator(0);
	const uint64_t first_state = generator->get_state();
	const uint64_t first_seed = generator->get_seed();

	expect_draws_within([&] { return generator->randf_range(-100.0, 100.0); }, -100, 100, "first float range");

	generator->randomize();
	expect_draws_within([&] { return generator->randf_range(-75.0, 75.0); }, -75, 75, "float range after randomize");

	generator->set_state(first_state);
	expect_draws_within([&] { return generator->randi_range(-50, 50); }, -50, 50, "integer range after set_state");

	generator->set_seed(first_seed);
	expect_draws_within([&] { return generator->randi_range(-25, 25); }, -25, 25, "integer range after set_seed");

	generator->randf();
	generator->randf();
	expect_draws_within([&] { return generator->randf_range(-10.0, 10.0); }, -10, 10, "float range after randf draws");

	generator->randi();
	generator->randi();
	expect_draws_within([&] { return generator->randf_range(-5, 5); }, -5, 5, "float range after randi draws");
}

// A normal draw lands within five deviations of its mean about 99.99994 percent of the time,
// so a failure in the cases below means the seed should change or the distribution is wrong.
void expect_normal_draws_near(RandomNumberGenerator &in_generator, double in_mean, double in_deviation) {
	constexpr int kNormalDraws = 100;
	for (int i = 0; i < kNormalDraws; i++) {
		const double value = in_generator.randfn(in_mean, in_deviation);
		CHECK_MESSAGE(value >= in_mean - 5 * in_deviation, vformat("Draw %d was %s, mean %s and deviation %s.", i, value, in_mean, in_deviation));
		CHECK_MESSAGE(value <= in_mean + 5 * in_deviation, vformat("Draw %d was %s, mean %s and deviation %s.", i, value, in_mean, in_deviation));
	}
}

TEST_CASE_MAY_FAIL("[RandomNumberGenerator] Normal draws stay within five deviations") {
	Ref<RandomNumberGenerator> generator = make_seeded_generator(1);
	expect_normal_draws_near(**generator, 0, 1);

	// Other draws made in between must not change the spread.
	generator->randf();
	generator->randi();
	expect_normal_draws_near(**generator, 0, 1);

	expect_normal_draws_near(**generator, 5, 10);

	generator->randomize();
	expect_normal_draws_near(**generator, 3, 3);
}

TEST_CASE("[RandomNumberGenerator] The first integer after seeding is not zero") {
	for (uint64_t seed : { 0, 1 }) {
		Ref<RandomNumberGenerator> generator = make_seeded_generator(seed);
		const uint32_t first = generator->randi();
		CHECK_MESSAGE(first != 0, vformat("Seed %s started with zero.", seed));
	}
}

TEST_CASE("[RandomNumberGenerator] Restoring the state repeats the sequence") {
	Ref<RandomNumberGenerator> generator = heap_new(RandomNumberGenerator);
	generator->randomize();
	const uint64_t seed = generator->get_seed();

	generator->randi();
	generator->randi();
	CHECK_MESSAGE(generator->get_seed() == seed, "Drawing numbers must not change the seed.");

	const uint64_t saved_state = generator->get_state();
	const real_t first_before = generator->randf();
	const real_t second_before = generator->randf();

	generator->set_state(saved_state);
	CHECK_MESSAGE(generator->randf() == first_before, "The first float after restoring should match.");
	CHECK_MESSAGE(generator->randf() == second_before, "The second float after restoring should match.");
}

TEST_CASE("[RandomNumberGenerator] Seeding again repeats the sequence") {
	Ref<RandomNumberGenerator> generator = make_seeded_generator(0);
	const uint32_t first_before = generator->randi();
	const uint32_t second_before = generator->randi();

	generator->set_seed(9000);
	generator->randi();

	generator->set_seed(0);
	CHECK_MESSAGE(generator->randi() == first_before, "The first integer after reseeding should match.");
	CHECK_MESSAGE(generator->randi() == second_before, "The second integer after reseeding should match.");
}

TEST_CASE_MAY_FAIL("[RandomNumberGenerator] randi_range has no visible bias") {
	Ref<RandomNumberGenerator> generator = heap_new(RandomNumberGenerator);

	int zeros = 0;
	int ones = 0;
	for (int i = 0; i < 10000; i++) {
		if (generator->randi_range(0, 1) == 0) {
			zeros++;
		} else {
			ones++;
		}
	}
	CHECK_MESSAGE(Math::abs(zeros / double(ones) - 1.0) < 0.1, vformat("Got %d zeros and %d ones.", zeros, ones));

	constexpr int kSamples = 1000000;
	int counts[10] = {};
	for (int i = 0; i < kSamples; i++) {
		counts[generator->randi_range(0, 9)]++;
	}
	for (int value = 0; value < 10; value++) {
		const double share = counts[value] / double(kSamples);
		CHECK_MESSAGE(Math::abs(share - 0.1) < 0.01, vformat("Value %d came up %s of the time, expected about 0.1.", value, share));
	}
}

} // namespace TestRandomNumberGenerator
