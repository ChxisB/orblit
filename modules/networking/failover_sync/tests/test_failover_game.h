/**************************************************************************/
/*  test_failover_game.h                                                  */

#pragma once

#include "modules/networking/rollback_sync/rollback_session.h"

namespace TestFailoverGame {

constexpr int SLOT_SUM = 0;
constexpr int SLOT_CHAIN = 1;
constexpr int SLOT_STEPS = 2;
constexpr int SLOT_COUNT = 3;

// A game whose state depends on every input and on the tick, so a wrong input
// at any tick changes the state from then on.
class ToyGame final : public RollbackGame {
public:
	// A tick at which the game adds a bonus that no input explains, to play a cheating host.
	int64_t cheat_tick = -1;
	int64_t cheat_slot = SLOT_SUM;
	int players = 3;
	// How many ticks this game ran, to see how many a peer runs in one frame.
	int64_t steps = 0;

	virtual void step(int64_t *in_state_arg, const int64_t *in_inputs, int64_t in_tick) override {
		steps++;
		int64_t weighted = 0;
		for (int seat = 0; seat < players; seat++) {
			in_state_arg[SLOT_SUM] += in_inputs[seat];
			weighted += (seat + 1) * in_inputs[seat];
		}
		in_state_arg[SLOT_CHAIN] = in_state_arg[SLOT_CHAIN] * 31 + weighted + in_tick;
		in_state_arg[SLOT_STEPS]++;
		if (in_tick == cheat_tick) {
			in_state_arg[cheat_slot] += 1000;
		}
	}
};

} // namespace TestFailoverGame
