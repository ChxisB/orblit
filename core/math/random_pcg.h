/**************************************************************************/
/*  random_pcg.h                                                          */

#pragma once

#include "core/math/math_funcs.h"

#include <cmath> // ldexp

#if defined(__GNUC__)
#define CLZ32(m_x) __builtin_clz(m_x)
#elif defined(_MSC_VER)
#include <intrin.h>
static int __bsr_clz32(uint32_t in_x_arg) {
	unsigned long index;
	_BitScanReverse(&index, in_x_arg);
	return 31 - index;
}
#define CLZ32(m_x) __bsr_clz32(m_x)
#endif

template <typename T>
class Vector;

class RandomPCG {
	// The generator is PCG32 in its XSH RR form. Projects count on a seed giving
	// the same numbers in every release, so the constants must never change.
	static constexpr uint64_t MULTIPLIER = 6364136223846793005U;

	uint64_t state = 0;
	uint64_t stream = 1; // Added at each step. Always odd, for the full period.
	uint64_t current_seed = 0; // The seed the current generator state started from.
	uint64_t current_inc = 0;

public:
	static const uint64_t DEFAULT_SEED = 12047754176567800795U;
	static const uint64_t DEFAULT_INC = 1442695040888963407U;

	RandomPCG(uint64_t in_seed = DEFAULT_SEED, uint64_t in_inc = DEFAULT_INC);

	_FORCE_INLINE_ void seed(uint64_t in_seed) {
		current_seed = in_seed;
		stream = (current_inc << 1) | 1;
		state = 0;
		rand();
		state += current_seed;
		rand();
	}
	_FORCE_INLINE_ uint64_t get_seed() { return current_seed; }

	_FORCE_INLINE_ void set_state(uint64_t in_state_arg) { state = in_state_arg; }
	_FORCE_INLINE_ uint64_t get_state() const { return state; }

	void randomize();
	_FORCE_INLINE_ uint32_t rand() {
		const uint64_t previous = state;
		state = previous * MULTIPLIER + stream;
		// The output mixes the old state, so the CPU can run both lines at once.
		const uint32_t mixed = uint32_t(((previous >> 18) ^ previous) >> 27);
		const uint32_t turn = uint32_t(previous >> 59);
		return (mixed >> turn) | (mixed << ((32 - turn) & 31));
	}
	// Returns a number below the bound, which must not be zero.
	_FORCE_INLINE_ uint32_t rand(uint32_t in_bounds_arg) {
		// Numbers under this would make small results more likely than large ones.
		const uint32_t threshold = (0U - in_bounds_arg) % in_bounds_arg;
		uint32_t number = rand();
		while (number < threshold) {
			number = rand();
		}
		return number % in_bounds_arg;
	}

	int64_t rand_weighted(const Vector<float> &in_weights);

	// Obtaining floating point numbers in [0, 1] range with "good enough" uniformity.
	// These functions sample the output of rand() as the fraction part of an infinite binary number,
	// with some tricks applied to reduce ops and branching:
	// 1. Instead of shifting to the first 1 and connecting random bits, we simply set the MSB and LSB to 1.
	//    Provided that the RNG is actually uniform bit by bit, this should have the exact same effect.
	// 2. In order to compensate for exponent info loss, we count zeros from another random number,
	//    and just add that to the initial offset.
	//    This has the same probability as counting and shifting an actual bit stream: 2^-n for n zeroes.
	// For all numbers above 2^-96 (2^-64 for floats), the functions should be uniform.
	// However, all numbers below that threshold are floored to 0.
	// The thresholds are chosen to minimize rand() calls while keeping the numbers within a totally subjective quality standard.
	// If clz or ldexp isn't available, fall back to bit truncation for performance, sacrificing uniformity.
	_FORCE_INLINE_ double randd() {
#if defined(CLZ32)
		uint32_t proto_exp_offset = rand();
		if (unlikely(proto_exp_offset == 0)) {
			return 0;
		}
		uint64_t significand = (((uint64_t)rand()) << 32) | rand() | 0x8000000000000001U;
		return std::ldexp((double)significand, -64 - CLZ32(proto_exp_offset));
#else
#pragma message("RandomPCG::randd - intrinsic clz is not available, falling back to bit truncation")
		return (double)(((((uint64_t)rand()) << 32) | rand()) & 0x1FFFFFFFFFFFFFU) / (double)0x1FFFFFFFFFFFFFU;
#endif
	}
	_FORCE_INLINE_ float randf() {
#if defined(CLZ32)
		uint32_t proto_exp_offset = rand();
		if (unlikely(proto_exp_offset == 0)) {
			return 0;
		}
		return std::ldexp((float)(rand() | 0x80000001), -32 - CLZ32(proto_exp_offset));
#else
#pragma message("RandomPCG::randf - intrinsic clz is not available, falling back to bit truncation")
		return (float)(rand() & 0xFFFFFF) / (float)0xFFFFFF;
#endif
	}

	_FORCE_INLINE_ double randfn(double in_mean, double in_deviation) {
		double temp = randd();
		if (temp < CMP_EPSILON) {
			temp += CMP_EPSILON; // To prevent generating of INF value in log function, resulting to return NaN value from this function.
		}
		return in_mean + in_deviation * (Math::cos(Math::TAU * randd()) * Math::sqrt(-2.0 * Math::log(temp))); // Box-Muller transform.
	}
	_FORCE_INLINE_ float randfn(float in_mean, float in_deviation) {
		float temp = randf();
		if (temp < CMP_EPSILON) {
			temp += CMP_EPSILON; // To prevent generating of INF value in log function, resulting to return NaN value from this function.
		}
		return in_mean + in_deviation * (Math::cos((float)Math::TAU * randf()) * Math::sqrt(-2.0 * Math::log(temp))); // Box-Muller transform.
	}

	double random(double in_from, double in_to);
	float random(float in_from, float in_to);
	int random(int in_from, int in_to);
};
