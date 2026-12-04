/**************************************************************************/
/*  random_pcg.cpp                                                        */

#include "random_pcg.h"

#include "core/containers/vector.h"
#include "core/os/os.h"

RandomPCG::RandomPCG(uint64_t in_seed, uint64_t in_inc) :
		pcg(),
		current_inc(in_inc) {
	seed(in_seed);
}

void RandomPCG::randomize() {
	seed(((uint64_t)OS::get_singleton()->get_unix_time() + OS::get_singleton()->get_ticks_usec()) * pcg.state + PCG_DEFAULT_INC_64);
}

int64_t RandomPCG::rand_weighted(const Vector<float> &in_weights) {
	RETURN_VALUE_IF_MSG(in_weights.is_empty(), -1, "Weights array is empty.");
	int64_t weights_size = in_weights.size();
	const float *weights = in_weights.ptr();
	float weights_sum = 0.0;
	for (int64_t i = 0; i < weights_size; ++i) {
		RETURN_VALUE_IF_MSG(weights[i] < 0.0, -1, vformat("Weight array contains the negative value %f at index %d.", weights[i], i));
		weights_sum += weights[i];
	}

	float remaining_distance = randf() * weights_sum;
	for (int64_t i = 0; i < weights_size; ++i) {
		remaining_distance -= weights[i];
		if (remaining_distance < 0) {
			return i;
		}
	}

	for (int64_t i = weights_size - 1; i >= 0; --i) {
		if (weights[i] > 0) {
			return i;
		}
	}
	return -1;
}

double RandomPCG::random(double in_from, double in_to) {
	return randd() * (in_to - in_from) + in_from;
}

float RandomPCG::random(float in_from, float in_to) {
	return randf() * (in_to - in_from) + in_from;
}

int RandomPCG::random(int in_from, int in_to) {
	if (in_from == in_to) {
		return in_from;
	}

	int64_t min = MIN(in_from, in_to);
	int64_t max = MAX(in_from, in_to);
	uint32_t diff = static_cast<uint32_t>(max - min);

	if (diff == UINT32_MAX) {
		// Can't add 1 to max uint32_t value for inclusive range, so call rand without passing bounds.
		return static_cast<int64_t>(rand()) + min;
	}

	return static_cast<int64_t>(rand(diff + 1U)) + min;
}
