/**************************************************************************/
/*  network_condition.h                                                   */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/error/error_list.h"
#include "core/math/random_pcg.h"
#include "core/typedefs.h"
#include "scene/stage/multiplayer_peer.h"

// How a simulated link treats each packet it receives.
struct NetworkConditionConfig {
	static constexpr int MAX_LATENCY_MS = 5000;
	static constexpr int MAX_JITTER_MS = 5000;

	// Every packet waits this long.
	int latency_ms = 0;
	// A packet waits up to this much longer, chosen at random.
	int jitter_ms = 0;
	// The share of unreliable packets that never arrive, from 0 to 100.
	float loss_percent = 0;

	static Error validate(const NetworkConditionConfig &in_config);
};

// Holds packets back, and drops some, the way a bad link would. It reads no
// clock. The caller gives the time of each call in microseconds, so a test
// can run a minute of traffic in no time. Reliable packets are delayed and
// never lost, as a real reliable channel hides loss as delay. A reliable or
// ordered packet never overtakes an earlier one from the same sender. An
// unreliable packet can, when the jitter is larger than the gap between them.
// The queue holds at most `MAX_HELD` packets and drops a new one beyond that.
class NetworkCondition final {
public:
	static constexpr int MAX_HELD = 4096;

	struct Packet {
		uint64_t due = 0;
		int from = 0;
		int channel = 0;
		MultiplayerPeer::TransferMode mode = MultiplayerPeer::TRANSFER_MODE_RELIABLE;
		Vector<uint8_t> data;
	};

private:
	NetworkConditionConfig config;
	RandomPCG random;
	// In order of due time. Packets with the same time stay in arrival order.
	LocalVector<Packet> held;
	// The latest due time given to a packet that must keep its order, by sender.
	HashMap<int, uint64_t> ordered_due;
	int64_t dropped_count = 0;
	int64_t overflow_count = 0;

	uint64_t pick_due(uint64_t in_now, int in_from, MultiplayerPeer::TransferMode in_mode);

public:
	// `in_config` must pass `NetworkConditionConfig::validate`.
	explicit NetworkCondition(uint64_t in_seed = 1);

	void set_config(const NetworkConditionConfig &in_config) { config = in_config; }
	void set_seed(uint64_t in_seed) { random.seed(in_seed); }

	// Takes a packet that arrived at `in_now`. Its `due` is set here.
	void submit(uint64_t in_now, const Packet &in_packet);
	// The first packet that is due at `in_now`, or null.
	const Packet *peek(uint64_t in_now) const;
	// Removes the first packet. Call it only after `peek` gave one.
	void pop();
	void clear();

	int get_due_count(uint64_t in_now) const;
	int get_held_count() const { return int(held.size()); }
	int64_t get_dropped_count() const { return dropped_count; }
	int64_t get_overflow_count() const { return overflow_count; }
};
