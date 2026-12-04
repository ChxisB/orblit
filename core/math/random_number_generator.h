/**************************************************************************/
/*  random_number_generator.h                                             */

#pragma once

#include "core/math/random_pcg.h"
#include "core/object/ref_counted.h"

class RandomNumberGenerator : public RefCounted {
	ORBLIT_CLASS(RandomNumberGenerator, RefCounted);

protected:
	RandomPCG randbase;

	static void register_members();

public:
	_FORCE_INLINE_ void set_seed(uint64_t in_seed) { randbase.seed(in_seed); }
	_FORCE_INLINE_ uint64_t get_seed() { return randbase.get_seed(); }

	_FORCE_INLINE_ void set_state(uint64_t in_state_arg) { randbase.set_state(in_state_arg); }
	_FORCE_INLINE_ uint64_t get_state() const { return randbase.get_state(); }

	_FORCE_INLINE_ void randomize() { randbase.randomize(); }

	_FORCE_INLINE_ uint32_t randi() { return randbase.rand(); }
	_FORCE_INLINE_ real_t randf() { return randbase.randf(); }
	_FORCE_INLINE_ real_t randf_range(real_t in_from, real_t in_to) { return randbase.random(in_from, in_to); }
	_FORCE_INLINE_ real_t randfn(real_t in_mean = 0.0, real_t in_deviation = 1.0) { return randbase.randfn(in_mean, in_deviation); }
	_FORCE_INLINE_ int randi_range(int in_from, int in_to) { return randbase.random(in_from, in_to); }

	_FORCE_INLINE_ int64_t rand_weighted(const Vector<float> &in_weights) { return randbase.rand_weighted(in_weights); }

	RandomNumberGenerator() { randbase.randomize(); }
};
