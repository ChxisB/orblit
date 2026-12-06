/**************************************************************************/
/*  rollback_session.h                                                    */

#pragma once

#include "rollback_history.h"

#include "core/containers/local_vector.h"
#include "core/error/error_list.h"
#include "core/typedefs.h"

#include <memory>

// One tick of a game's rules. It reads the inputs and changes the state and
// nothing else, and it gives the same state for the same state and inputs on
// every machine and on every call. The session calls it again for a tick it
// has to replay.
class RollbackGame {
public:
	virtual ~RollbackGame() = default;
	virtual void step(int64_t *in_state_arg, const int64_t *in_inputs, int64_t in_tick) = 0;
};

// Where the messages of a session go. The session never reads a clock or opens
// a socket, so a test can put a simulated link here.
class RollbackLink {
public:
	virtual ~RollbackLink() = default;
	virtual void send(int in_player, const uint8_t *in_data_arg, int in_size_arg) = 0;
};

struct RollbackConfig {
	static constexpr int MAX_PLAYERS = 8;
	static constexpr int MAX_SLOTS = 65536;
	static constexpr int MIN_WINDOW = 4;
	static constexpr int MAX_WINDOW = 64;
	static constexpr int MAX_DELAY = 8;

	int players = 2;
	int local_player = 0;
	// The state is this many int64 values.
	int slots = 1;
	// Ticks the session can replay. It stops advancing when a peer is `window - 1` ticks behind.
	int window = 32;
	// A local input takes effect this many ticks later, which spares most replays.
	// Every peer must use the same value.
	int input_delay = 2;
	// Zero keeps a full copy of the state for every tick of the window. Above
	// zero the session keeps only the slots each tick changed, and this is the
	// most it can keep for one tick. A tick that changes more stops the session.
	int delta_limit = 0;
	// Bit n is set when seat n is filled at the start. A seat that is not filled
	// takes the input 0, and nothing waits for it, until `open_seat` fills it.
	// Bits at `players` and above are ignored.
	uint32_t occupied_seats = UINT32_MAX;

	static Error validate(const RollbackConfig &in_config);
};

// Rollback for a fixed step game. Each `advance` runs one tick with the inputs
// it knows. A remote input that has not come is the last one that did. When a
// late input differs from the guess, the session loads the saved state of that
// tick and runs forward to the present. Peers swap their inputs, with every
// input a peer has not yet confirmed repeated in each message, so a lost
// message costs a delay and not a gap. Peers also swap a hash of each state
// all inputs have settled, and a difference reports the first tick that
// differs.
// The state, the saved history and every input live in buffers made once at
// construction, so a tick allocates nothing. The state is a row of int64
// values, so it saves and loads with a copy and hashes the same everywhere.
// The history is full copies or only the changed slots, by `delta_limit`, and
// both give the same states and the same hashes.
// A seat that starts empty can be filled later, which is a late join. Every
// peer that is playing calls `open_seat` with the same seat and the same join
// tick. Once that tick has settled they all hold the same state, and one of
// them hands it to the joiner, whose session begins with `start_at`. From the
// join tick on, the joiner plays like any other peer.
// A tick count past `MAX_TICK` stops the session, because the wire holds 32 bits.
class RollbackSession final {
public:
	enum AdvanceResult {
		ADVANCED,
		STALLED,
	};

	static constexpr uint8_t MAGIC = 0xB7;
	static constexpr int HEADER_SIZE = 22;
	static constexpr int MAX_BATCH = RollbackConfig::MAX_WINDOW + RollbackConfig::MAX_DELAY;
	static constexpr int MAX_MESSAGE_SIZE = HEADER_SIZE + 8 * MAX_BATCH;
	static constexpr int64_t MAX_TICK = INT32_MAX - 1024;
	// The first tick of a seat that is empty.
	static constexpr int64_t EMPTY_SEAT = INT64_MAX;

private:
	// An input is valid for its slot when its tick matches the tick asked for.
	struct HeldInput {
		int64_t tick = -1;
		int64_t value = 0;
	};

	struct HashEntry {
		int64_t tick = -1;
		uint64_t hash = 0;
	};

	RollbackConfig config;
	RollbackGame &game;
	RollbackLink &link;
	int input_cap = 0;

	int64_t tick = 0;
	bool rollback_pending = false;
	int64_t rollback_to = 0;
	// The first tick with no hash yet.
	int64_t final_to = 0;
	int64_t desync_tick = -1;
	int desync_player = -1;
	int64_t rollback_count = 0;
	int64_t resimulated_count = 0;

	// The join state is the settled state at `join_tick`, kept for a joiner.
	int64_t join_tick = -1;
	bool join_pending = false;
	LocalVector<int64_t> join_state;

	// Set when the history could not keep a tick. The session then only sends.
	bool faulted = false;

	LocalVector<int64_t> state;
	std::unique_ptr<RollbackHistory> history;
	LocalVector<HeldInput> held;
	// The input each tick of the window ran with, guessed or not.
	LocalVector<int64_t> used;
	LocalVector<HashEntry> finals;
	LocalVector<HashEntry> remote_hashes;
	LocalVector<int64_t> inputs_now;
	LocalVector<uint8_t> message;
	// The first tick of each player's input this session has not got.
	LocalVector<int64_t> known;
	// The first tick of this session's input each player has not got.
	LocalVector<int64_t> acked;
	// The first tick a seat takes real inputs. Before it the seat's input is 0.
	LocalVector<int64_t> seat_from;

	int input_index(int in_player, int64_t in_tick) const;
	int hash_index(int64_t in_tick) const;
	bool is_seated(int in_player) const { return seat_from[in_player] != EMPTY_SEAT; }
	int64_t get_least_acked() const;
	bool is_stalled() const;
	int64_t get_input_for(int in_player, int64_t in_tick) const;

	void hold_input(int in_player, int64_t in_tick, int64_t in_value);
	void simulate(int64_t in_tick);
	bool run_tick(int64_t in_tick);
	void fault(const char *in_reason);
	void resolve_rollback();
	void finalize_hashes();
	void capture_join_state(int64_t in_tick, const int64_t *in_settled);
	void accept_input(int in_player, int64_t in_tick, int64_t in_value);
	void accept_hash(int in_player, int64_t in_tick, uint64_t in_hash);
	void check_hash(int in_player, int64_t in_tick);
	void report_desync(int in_player, int64_t in_tick);
	int write_message(int in_player);
	void send_all();

public:
	// `in_config` must pass `RollbackConfig::validate`.
	RollbackSession(const RollbackConfig &in_config, RollbackGame &in_game, RollbackLink &in_link);

	// The same hash on every machine for the same values.
	static uint64_t hash_state(const int64_t *in_state_arg, int in_count);

	// Runs one tick, or gives STALLED when a peer is too far behind. Either way
	// the messages go out, so a stalled pair still swaps what it needs.
	AdvanceResult advance(int64_t in_local_input);
	// Reads one message. A message that is not well formed is dropped.
	void receive(int in_from, const uint8_t *in_data_arg, int in_size_arg);
	// Sets a start value. Only before the first tick, and ERR_UNAVAILABLE after.
	Error set_start_value(int in_slot, int64_t in_value);
	// Begins a joiner at `in_tick` from the state the other peers settled there.
	// The state is `slots` values. Only before the first tick, and ERR_UNAVAILABLE after.
	Error start_at(int64_t in_tick, const int64_t *in_state_arg);
	// Fills an empty seat from `in_tick` on, and keeps the state at that tick for
	// the joiner until the next call replaces it. Every playing peer must give
	// the same seat and tick, and each must still be at or before it. The seat
	// is guessed as 0 until the joiner's inputs arrive, and a peer that never
	// arrives stalls the others, as a peer that leaves does. ERR_INVALID_PARAMETER for a seat or
	// tick out of range, ERR_ALREADY_IN_USE for a seat that is filled,
	// ERR_UNAVAILABLE when this session ran past the tick, and ERR_BUSY while
	// the state of an earlier join has not settled yet.
	Error open_seat(int in_player, int64_t in_tick);
	// True once the join tick has settled and `get_join_state` holds the state at it.
	bool has_join_state() const { return join_tick >= 0 && !join_pending; }
	int64_t get_join_tick() const { return join_tick; }
	const int64_t *get_join_state() const { return join_state.ptr(); }

	// True once a tick changed more than `delta_limit` slots. The state is not
	// to be used after that, and `advance` gives STALLED.
	bool is_faulted() const { return faulted; }
	// The memory the history holds, which is the same for the whole session.
	int64_t get_history_bytes() const { return history->get_byte_count(); }
	// The most slots one tick changed, or 0 when the session keeps full copies.
	int get_peak_changes() const { return history->get_peak_changes(); }

	// The next tick to run.
	int64_t get_tick() const { return tick; }
	// Every input before this tick is known, so the state at it is settled.
	int64_t get_confirmed_tick() const;
	// The first tick with no hash yet. Every earlier tick has one.
	int64_t get_final_tick() const { return final_to; }
	bool has_hash(int64_t in_tick) const;
	uint64_t get_hash(int64_t in_tick) const;
	const int64_t *get_state() const { return state.ptr(); }
	// The first tick where a peer's hash differed, or -1.
	int64_t get_desync_tick() const { return desync_tick; }
	int get_desync_player() const { return desync_player; }
	int64_t get_rollback_count() const { return rollback_count; }
	int64_t get_resimulated_count() const { return resimulated_count; }
};
