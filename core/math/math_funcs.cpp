/**************************************************************************/
/*  math_funcs.cpp                                                        */

#include "math_funcs.h"

#include "core/error/error_macros.h"
#include "core/math/random_pcg.h"

static RandomPCG default_rand;

uint32_t Math::rand_from_seed(uint64_t *in_seed) {
	RandomPCG rng = RandomPCG(*in_seed);
	uint32_t r = rng.rand();
	*in_seed = rng.get_seed();
	return r;
}

void Math::seed(uint64_t in_value) {
	default_rand.seed(in_value);
}

void Math::randomize() {
	default_rand.randomize();
}

uint32_t Math::rand() {
	return default_rand.rand();
}

double Math::randfn(double in_mean, double in_deviation) {
	return default_rand.randfn(in_mean, in_deviation);
}

// Finds the fewest decimals that write in_decs exactly, or -1 if there are none within maxn.
// The tolerance covers float32 rounding, and is capped so a long fraction is not taken as whole.
static int _exact_decimals(double in_decs, int in_maxn) {
	double scaled = in_decs;
	for (int i = 0; i < in_maxn; i++) {
		double tolerance = MIN(scaled * 1e-7, 1e-3);
		if (Math::abs(scaled - Math::round(scaled)) <= tolerance) {
			return i;
		}
		scaled *= 10.0;
	}
	return -1;
}

int Math::step_decimals(double in_step_arg) {
	static const int maxn = 10;
	static const double sd[maxn] = {
		0.9999, // somehow compensate for floating point error
		0.09999,
		0.009999,
		0.0009999,
		0.00009999,
		0.000009999,
		0.0000009999,
		0.00000009999,
		0.000000009999,
		0.0000000009999
	};

	double abs = Math::abs(in_step_arg);
	double decs = abs - (int)abs; // Strip away integer part
	int exact = _exact_decimals(decs, maxn);
	if (exact >= 0) {
		return exact;
	}
	for (int i = 0; i < maxn; i++) {
		if (decs >= sd[i]) {
			return i;
		}
	}

	return 0;
}

// Only meant for editor usage in float ranges, where a step of 0
// means that decimal digits should not be limited in String::num.
int Math::range_step_decimals(double in_step_arg) {
	if (in_step_arg < 0.0000000000001) {
		return 16; // Max value hardcoded in String::num
	}
	return step_decimals(in_step_arg);
}

double Math::ease(double in_x_arg, double in_c) {
	if (in_x_arg < 0) {
		in_x_arg = 0;
	} else if (in_x_arg > 1.0) {
		in_x_arg = 1.0;
	}
	if (in_c > 0) {
		if (in_c < 1.0) {
			return 1.0 - Math::pow(1.0 - in_x_arg, 1.0 / in_c);
		} else {
			return Math::pow(in_x_arg, in_c);
		}
	} else if (in_c < 0) {
		//inout ease

		if (in_x_arg < 0.5) {
			return Math::pow(in_x_arg * 2.0, -in_c) * 0.5;
		} else {
			return (1.0 - Math::pow(1.0 - (in_x_arg - 0.5) * 2.0, -in_c)) * 0.5 + 0.5;
		}
	} else {
		return 0; // no ease (raw)
	}
}

double Math::snapped(double in_value, double in_step_arg) {
	if (in_step_arg != 0) {
		in_value = Math::floor(in_value / in_step_arg + 0.5) * in_step_arg;
	}
	return in_value;
}

uint32_t Math::larger_prime(uint32_t in_val) {
	static const uint32_t primes[] = {
		5,
		13,
		23,
		47,
		97,
		193,
		389,
		769,
		1543,
		3079,
		6151,
		12289,
		24593,
		49157,
		98317,
		196613,
		393241,
		786433,
		1572869,
		3145739,
		6291469,
		12582917,
		25165843,
		50331653,
		100663319,
		201326611,
		402653189,
		805306457,
		1610612741,
		0,
	};

	int idx = 0;
	while (true) {
		RETURN_VALUE_IF(primes[idx] == 0, 0);
		if (primes[idx] > in_val) {
			return primes[idx];
		}
		idx++;
	}
}

double Math::random(double in_from, double in_to) {
	return default_rand.random(in_from, in_to);
}

float Math::random(float in_from, float in_to) {
	return default_rand.random(in_from, in_to);
}

int Math::random(int in_from, int in_to) {
	return default_rand.random(in_from, in_to);
}
