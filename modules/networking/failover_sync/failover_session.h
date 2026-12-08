/**************************************************************************/
/*  failover_session.h                                                    */

#pragma once

#include "failover_audit.h"
#include "failover_detector.h"
#include "failover_history.h"
#include "failover_roster.h"
#include "failover_runner.h"
#include "failover_wire.h"

// One peer of a match that has a host. The host steps the match and sends its
// state to every player. A player sends its inputs to the host, runs ahead of
// the host on its own inputs, and goes back to the host's state when the two
// differ. A packet is believed for the seat of the link it came on, and never
// for the seat it says.
// The shadow keeps a warm copy of the match from the host's states and checks
// each one against the inputs the host says it applied. When the host goes
// quiet, a majority of the players agree and the shadow takes over without a
// reload. With two seats left it needs no vote, because nobody else can give one. The standby does the same when the host and the shadow are both gone.
// The session owns no clock, socket or random source. Every call that needs
// time takes it in milliseconds, and every packet goes out through the link.
class FailoverSession final {
public:
	// What this peer does, by its place in the roster.
	enum class Role : uint8_t {
		HOST,
		SHADOW,
		STANDBY,
		PLAYER,
	};

	// What the session did with the packets it got.
	struct Counters {
		// Could not be read.
		int64_t bad_packets = 0;
		// Said to come from a seat or an authority it did not.
		int64_t forged = 0;
		// Read but of no use now: old, not for this peer, or against a state it no longer holds.
		int64_t ignored = 0;
		// An input for a tick too far ahead.
		int64_t rejected_inputs = 0;
		int64_t states_applied = 0;
		// A state that differed from what the player had run for that tick.
		int64_t predictions_missed = 0;
		// A player started again from the host's tick.
		int64_t syncs = 0;
		// This peer became the host of a new epoch.
		int64_t takeovers = 0;
	};

private:
	// A player steps twice, or not at all, on one frame in this many.
	static constexpr int STEER_PERIOD = 4;
	// A player slows down when its slack is this much over `slack_ticks`.
	static constexpr int SLACK_BAND = 2;
	// A shadow or standby runs its own copy once the host has been quiet this many ticks.
	static constexpr int TRAIL_TICKS = 2;
	// The host repeats the roster this often, so a peer that lost one gets it again.
	static constexpr int ROSTER_PERIOD_MS = 1000;

	FailoverConfig config;
	RollbackLink &link;
	FailoverRoster roster;
	// The roster before the newest takeover. Two claims for one epoch are both
	// judged against it, so every peer ends with the same roster.
	FailoverRoster previous;
	FailoverDetector detector;
	// The match on the host. On the shadow and the standby, a copy of the host's newest state.
	FailoverRunner core;
	// What a player shows: the host's state with its own inputs run on top.
	FailoverRunner view;
	FailoverAudit audit;
	// The states the host sent, to make a delta against.
	FailoverHistory sent_states;
	// The states a player got, to apply a delta to.
	FailoverHistory received_states;
	// The input of this peer for each tick it ran.
	FailoverHistory own_inputs;
	// The hash of what the player had run at each tick.
	FailoverHistory predicted_hashes;
	// The inputs the host applied at each tick, for the shadow to check.
	FailoverHistory applied_inputs;
	LocalVector<int64_t> zeros;
	LocalVector<int64_t> incoming;
	// For each seat, the newest state it said it holds, and the newest input tick the host holds from it.
	int64_t acked_tick[FailoverConfig::MAX_PLAYERS];
	int64_t latest_input[FailoverConfig::MAX_PLAYERS];
	// The newest state that came from the host, or that the host made.
	int64_t confirmed_tick = -1;
	uint64_t confirmed_hash = 0;
	// What the host said it holds of this player's inputs when it made the confirmed state.
	int64_t host_latest = -1;
	// The first tick this player holds an input for since it last synced.
	int64_t own_first = 0;
	int64_t last_input = 0;
	int64_t frames = 0;
	bool synced = false;
	Counters counters;

	FailoverHeader make_header(FailoverMessageType in_type_arg) const;
	void send_packet(int in_seat, const FailoverWriter &in_writer);

	void advance_host(int64_t in_now_ms);
	void step_core();
	void send_states();
	void send_state_to(int in_seat);
	void fill_applied(FailoverStatePacket &out_packet) const;
	void advance_follower(int64_t in_now_ms);
	void trail(int64_t in_now_ms);
	int get_steer_steps() const;
	void step_view();
	void send_input(int64_t in_now_ms);
	bool is_input_recipient(int in_position, int64_t in_now_ms) const;
	void fill_inputs(FailoverInputPacket &out_packet) const;
	int get_silence_ms(int in_seat, int64_t in_now_ms) const;
	bool is_successor() const;

	void handle_input(const FailoverHeader &in_header, FailoverReader &out_reader, int64_t in_now_ms);
	void take_ack(int in_seat, int64_t in_ack_tick);
	void hold_inputs(int in_seat, const FailoverInputPacket &in_packet);
	void handle_state(const FailoverHeader &in_header, FailoverReader &out_reader, int64_t in_now_ms);
	void adopt_state(const FailoverStatePacket &in_packet, int64_t in_now_ms);
	bool is_credible_claim(const FailoverHeader &in_header, int64_t in_now_ms) const;
	bool is_newer_authority(const FailoverHeader &in_header, int64_t in_now_ms) const;
	void record_foreign(const FailoverHeader &in_header, int64_t in_now_ms);
	bool rebuild_envelope(const FailoverStatePacket &in_packet);
	void sync_view(int64_t in_tick, const int64_t *in_envelope);
	void replay_view(int64_t in_tick, const int64_t *in_envelope, int64_t in_target);
	void resync_view(int64_t in_tick, const int64_t *in_envelope);

	void handle_roster(const FailoverHeader &in_header, FailoverReader &out_reader);
	void send_roster();
	void tidy_roster(int64_t in_now_ms);
	bool is_shadow_gone(int64_t in_silence_ms, int64_t in_now_ms) const;
	void handle_handoff(const FailoverHeader &in_header, FailoverReader &out_reader, int64_t in_now_ms);
	bool is_takeover_due(int64_t in_now_ms) const;
	bool is_standby_due(int64_t in_host_silence_ms, int64_t in_now_ms) const;
	void take_over(int64_t in_now_ms);
	void catch_up(int64_t in_now_ms);
	void follow(int in_seat, int in_epoch_arg);
	void set_authority(int in_seat, int in_epoch_arg);

public:
	// `in_config` must pass `FailoverConfig::validate`, or the program stops.
	FailoverSession(const FailoverConfig &in_config, RollbackGame &in_game, RollbackLink &in_link);

	// Sets a slot of the first state. Every peer must set the same values,
	// before its first `advance`. ERR_UNAVAILABLE after that.
	Error set_start_value(int in_slot, int64_t in_value);
	// Runs one frame with the input of this peer, and sends what the role sends.
	void advance(int64_t in_now_ms, int64_t in_input);
	// Takes a packet that came from seat `in_from` on the link. A packet that
	// is broken, forged or no use is counted and changes nothing.
	void receive(int in_from, const uint8_t *in_data_arg, int in_size_arg, int64_t in_now_ms);

	Role get_role() const;
	int get_epoch() const { return roster.get_epoch(); }
	// The seat this peer takes to be the host.
	int get_authority() const { return roster.get_host(); }
	// Whether this peer has a state to show. A host always has. A player has once the host's first state came.
	bool has_state() const { return get_role() == Role::HOST || synced; }
	int64_t get_tick() const;
	// What to show: the match on the host, and the player's run ahead on a player.
	const int64_t *get_state() const;
	uint64_t get_hash() const;
	// The newest state that came from the host, and its hash. On the host, its own newest.
	int64_t get_confirmed_tick() const { return confirmed_tick; }
	uint64_t get_confirmed_hash() const { return confirmed_hash; }
	// True when the host has heard no player for so long that it stopped sending.
	bool is_cut_off(int64_t in_now_ms) const;
	// Gives the match to the shadow on purpose, and steps down. ERR_UNAVAILABLE
	// unless this peer is the host and has another seat to give it to.
	Error hand_off();
	const FailoverRoster &get_roster() const { return roster; }
	// What the shadow found when it checked the host.
	const FailoverAudit &get_audit() const { return audit; }
	const Counters &get_counters() const { return counters; }
};
