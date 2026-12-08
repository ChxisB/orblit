/**************************************************************************/
/*  failover_config.h                                                     */

#pragma once

#include "core/error/error_list.h"
#include "core/typedefs.h"

// The settings of one match. Every time is in milliseconds. Every peer must
// use the same values, apart from `local_player`.
struct FailoverConfig {
	static constexpr int MAX_PLAYERS = 16;
	// A full state is one message, so the state is kept small.
	static constexpr int MAX_SLOTS = 8192;
	// The most ticks ahead of its own tick that a runner keeps an input for.
	static constexpr int MAX_LEAD = 240;
	// A peer that jumps more epochs than this is never believed.
	static constexpr int MAX_EPOCH_JUMP = 8;
	static constexpr int MAX_EPOCH = 65000;
	// A player that is out of line with the host goes back at most this many
	// ticks to replay its own inputs. Past that, it stays that far behind the
	// host's tick and the steering closes the gap.
	static constexpr int MAX_RESIM = 60;

	int players = 3;
	// The seat of this peer. Seat 0 hosts first, seat 1 shadows and seat 2 stands by.
	int local_player = 0;
	// The state is this many int64 values.
	int slots = 1;
	// Length of one tick.
	int tick_ms = 16;
	// A player starts this many ticks ahead of the host's first state.
	int lead_ticks = 8;
	// The host should hold each player's input this many ticks before it needs
	// it. A player that holds it less steps faster, and a player that holds
	// it more than two ticks over steps slower.
	int slack_ticks = 3;
	// The authority is dead after this much silence, when players agree.
	int detect_ms = 170;
	// The host stops sending state this long before `detect_ms`, so it never speaks after the shadow decided.
	int cutoff_margin_ms = 60;
	// A report from a player older than this says nothing about now.
	int report_fresh_ms = 80;
	// Nothing is decided unless the newest report is this fresh.
	int hearing_ms = 40;
	// A player tells the standby about a quiet host after this long.
	int report_early_ms = 100;
	// The standby takes over after both are silent this much longer than `detect_ms`, if nobody hears them.
	int standby_slow_ms = 500;
	// The standby waits this much longer when the shadow went quiet first.
	int standby_extra_ms = 100;
	// The host moves a shadow silent this long to the end of the line.
	int shadow_swap_ms = 400;
	// The host drops a player silent this long.
	int player_timeout_ms = 2000;

	static Error validate(const FailoverConfig &in_config);
};
