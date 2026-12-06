/**************************************************************************/
/*  clock_sync.h                                                          */

#pragma once

#include "core/typedefs.h"

// The two packets a clock exchanges. A client sends a ping with the time it
// read from its own clock. The server answers with that time and its own.
// A packet starts with a marker byte, so other raw packets are ignored.
struct ClockMessage {
	static constexpr uint8_t MAGIC = 0xC1;
	static constexpr uint8_t PING = 0;
	static constexpr uint8_t PONG = 1;
	static constexpr int PING_SIZE = 10;
	static constexpr int PONG_SIZE = 18;

	uint8_t kind = PING;
	// The client's clock when it sent the ping.
	uint64_t sent = 0;
	// The server's clock when it answered. Zero in a ping.
	uint64_t server = 0;

	// Writes the message and gives its size. `out_buffer_arg` holds `PONG_SIZE` bytes.
	int write(uint8_t *out_buffer_arg) const;
	// False when the bytes are not a well formed message. `out_message` is then unchanged.
	static bool read(const uint8_t *in_data_arg, int in_size_arg, ClockMessage &out_message);
};

// Turns the times of a ping and its pong into the server's clock. Every time is
// in microseconds. The link may delay a packet more one way than the other,
// which this cannot tell apart from a clock that is off, so the estimate can
// be wrong by half the difference. A busy moment makes one trip slow, so the
// estimate comes from the quickest of the last few trips.
class ClockEstimator final {
public:
	static constexpr int SAMPLES = 8;
	static constexpr int MIN_SAMPLES = 3;

private:
	struct Sample {
		int64_t rtt = 0;
		int64_t offset = 0;
	};

	Sample samples[SAMPLES];
	int count = 0;
	int next = 0;

	const Sample *find_best() const;

public:
	// `in_sent` and `in_received` read the local clock. `in_server` is the server's
	// clock when it answered. A sample received before it was sent is dropped.
	void add_sample(uint64_t in_sent, uint64_t in_received, uint64_t in_server);
	void clear();

	bool is_synced() const { return count >= MIN_SAMPLES; }
	int get_sample_count() const { return count; }
	// The round trip of the quickest sample, in microseconds.
	int64_t get_rtt() const;
	// Add this to the local clock to read the server's clock, in microseconds.
	int64_t get_offset() const;
};
