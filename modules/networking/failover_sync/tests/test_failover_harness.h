/**************************************************************************/
/*  test_failover_harness.h                                               */

#pragma once

#include "../failover_session.h"
#include "test_failover_game.h"

#include "core/containers/hash_map.h"
#include "tests/test_macros.h"

#include "modules/networking/network_tools/network_condition.h"

#include <memory>

namespace TestFailoverHarness {

using TestFailoverGame::SLOT_COUNT;
using TestFailoverGame::ToyGame;

// What a seat presses on a frame. It changes every 20 frames, a little differently for each seat.
int64_t slow_input(int p_seat, int64_t p_frame) {
	return (p_frame / 20 * 7 + p_seat * 13) % 5 - 2;
}

// A match of peers on a simulated link, run one frame at a time. A frame
// gives every peer its due packets and then one `advance`. No clock is read:
// time is a count of frames.
class Match {
public:
	static constexpr int MAX = 4;
	using InputRule = int64_t (*)(int p_seat, int64_t p_frame);

	// What a watched run ahead looked like at one tick.
	struct Mark {
		int64_t tick = 0;
		uint64_t hash = 0;
	};

	struct Verdict {
		int compared = 0;
		int wrong = 0;
	};

	InputRule input_rule = slow_input;
	int64_t now_ms = 0;
	int64_t frame = 0;
	// The packets each seat gave to the link, whether or not they arrived.
	int sent[MAX] = {};

private:
	class Port final : public RollbackLink {
	public:
		Match *match = nullptr;
		int from = 0;

		virtual void send(int p_to, const uint8_t *p_data, int p_size) override { match->deliver(from, p_to, p_data, p_size); }
	};

	FailoverConfig config;
	ToyGame games[MAX];
	Port ports[MAX];
	NetworkCondition inboxes[MAX];
	std::unique_ptr<FailoverSession> sessions[MAX];
	bool crashed[MAX] = {};
	bool blocked[MAX][MAX] = {};
	// The state hash of each tick, as the host of that moment made it.
	HashMap<int64_t, uint64_t> host_hashes;
	int watched = -1;
	LocalVector<Mark> marks;

	void deliver(int p_from, int p_to, const uint8_t *p_data, int p_size) {
		sent[p_from]++;
		if (crashed[p_from] || crashed[p_to] || blocked[p_from][p_to]) {
			return;
		}
		NetworkCondition::Packet packet;
		packet.from = p_from;
		packet.mode = MultiplayerPeer::TRANSFER_MODE_UNRELIABLE;
		packet.data.resize(p_size);
		memcpy(packet.data.ptrw(), p_data, size_t(p_size));
		inboxes[p_to].submit(uint64_t(now_ms) * 1000, packet);
	}

	void drain(int p_seat) {
		const uint64_t now_us = uint64_t(now_ms) * 1000;
		while (const NetworkCondition::Packet *packet = inboxes[p_seat].peek(now_us)) {
			sessions[p_seat]->receive(packet->from, packet->data.ptr(), packet->data.size(), now_ms);
			inboxes[p_seat].pop();
		}
	}

	void record(int p_seat) {
		const FailoverSession &session = *sessions[p_seat];
		if (session.get_role() == FailoverSession::Role::HOST) {
			host_hashes[session.get_confirmed_tick()] = session.get_confirmed_hash();
		}
		if (p_seat == watched && session.has_state()) {
			marks.push_back({ session.get_tick(), session.get_hash() });
		}
	}

public:
	explicit Match(int p_players, const NetworkConditionConfig &p_net = NetworkConditionConfig()) {
		config.players = p_players;
		config.slots = SLOT_COUNT;
		for (int seat = 0; seat < p_players; seat++) {
			games[seat].players = p_players;
			ports[seat].match = this;
			ports[seat].from = seat;
			inboxes[seat].set_config(p_net);
			inboxes[seat].set_seed(uint64_t(seat) + 1);
			FailoverConfig seat_config = config;
			seat_config.local_player = seat;
			sessions[seat] = std::make_unique<FailoverSession>(seat_config, games[seat], ports[seat]);
		}
	}

	FailoverSession &get(int p_seat) { return *sessions[p_seat]; }
	ToyGame &get_game(int p_seat) { return games[p_seat]; }
	const FailoverConfig &get_config() const { return config; }

	void crash(int p_seat) { crashed[p_seat] = true; }
	void block(int p_from, int p_to) { blocked[p_from][p_to] = true; }
	void unblock(int p_from, int p_to) { blocked[p_from][p_to] = false; }
	void watch(int p_seat) { watched = p_seat; }

	void step_frame() {
		for (int seat = 0; seat < config.players; seat++) {
			if (crashed[seat]) {
				continue;
			}
			drain(seat);
			sessions[seat]->advance(now_ms, input_rule(seat, frame));
			record(seat);
		}
		now_ms += config.tick_ms;
		frame++;
	}

	void run(int p_frames) {
		for (int i = 0; i < p_frames; i++) {
			step_frame();
		}
	}

	// Whether the newest state a peer holds from the host is the state the host made.
	bool matches_host(int p_seat) const {
		const FailoverSession &session = *sessions[p_seat];
		const uint64_t *truth = host_hashes.getptr(session.get_confirmed_tick());
		return truth != nullptr && *truth == session.get_confirmed_hash();
	}

	// Compares what the watched peer showed with what the host made for that
	// tick, once the host got there. The first `p_skip` marks are not counted.
	Verdict judge_marks(int p_skip) const {
		Verdict verdict;
		for (uint32_t i = p_skip; i < marks.size(); i++) {
			const uint64_t *truth = host_hashes.getptr(marks[i].tick);
			if (truth != nullptr) {
				verdict.compared++;
				verdict.wrong += *truth != marks[i].hash ? 1 : 0;
			}
		}
		return verdict;
	}
};

NetworkConditionConfig link_of(int p_latency_ms, int p_jitter_ms = 0, float p_loss_percent = 0) {
	NetworkConditionConfig net;
	net.latency_ms = p_latency_ms;
	net.jitter_ms = p_jitter_ms;
	net.loss_percent = p_loss_percent;
	return net;
}

} // namespace TestFailoverHarness
