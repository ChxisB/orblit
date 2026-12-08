/**************************************************************************/
/*  failover_history.h                                                    */

#pragma once

#include "core/containers/local_vector.h"

// The envelopes of recent ticks, kept so a delta can be made or applied
// against one of them. A tick takes the place of the one `DEPTH` ticks before
// it. All memory is made once.
class FailoverHistory final {
public:
	static constexpr int DEPTH = 64;

private:
	int length;
	LocalVector<int64_t> ticks;
	LocalVector<int64_t> values;

public:
	// Each entry holds `in_length_arg` values.
	explicit FailoverHistory(int in_length_arg);

	void put(int64_t in_tick, const int64_t *in_values_arg);
	// The values of a tick, or null when it was never put or was pushed out.
	const int64_t *find(int64_t in_tick) const;
	void clear();
};
