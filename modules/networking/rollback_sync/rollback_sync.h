/**************************************************************************/
/*  rollback_sync.h                                                       */

#pragma once

#include "rollback_pool.h"
#include "rollback_session.h"

#include "core/io/file_access.h"
#include "scene/stage/entity.h"

#include "modules/networking/multiplayer/scene_multiplayer.h"

#include <memory>

// Runs a fixed step game with rollback over a `SceneMultiplayer`. A game keeps
// everything the rules read in the state, a row of int64 values, and changes it
// only in a `step_requested` handler. Peers send their inputs in unreliable
// packets, each repeating what the peer has not yet confirmed. A packet starts
// with a marker byte, so other raw packets on the same multiplayer are ignored.
// The entity never polls its multiplayer. Whoever owns it does.
// A peer id of 0 in `players` is a seat nobody has taken. It plays 0 and nobody
// waits for it. A late joiner takes it in four steps. Every playing peer calls
// `open_seat` with the same seat, peer and tick. Once `has_join_state` is true,
// one of them sends `get_join_tick` and `get_join_state` to the joiner over any
// channel. The joiner lists every seat in `players`, calls `start`, then
// `join_from` with what it was sent.
class RollbackSync : public Entity {
	ORBLIT_CLASS(RollbackSync, Entity);

	// Lets the session reach back into this entity without making it a game or a link.
	class Bridge final : public RollbackGame, public RollbackLink {
		RollbackSync &owner;

	public:
		explicit Bridge(RollbackSync &p_owner) :
				owner(p_owner) {}
		virtual void step(int64_t *p_state, const int64_t *p_inputs, int64_t p_tick) override;
		virtual void send(int p_player, const uint8_t *p_data, int p_size) override;
	};

	Bridge bridge{ *this };
	Ref<SceneMultiplayer> multiplayer;
	PackedInt32Array players;
	int slot_count = 64;
	int window = 32;
	int input_delay = 2;
	int delta_limit = 0;
	Vector<RollbackPool> pools;
	std::unique_ptr<RollbackSession> session;

	int64_t local_input = 0;
	// Set only while a step runs, so the state is written nowhere else.
	int64_t *step_state = nullptr;
	const int64_t *step_inputs = nullptr;

	bool desync_reported = false;
	Ref<FileAccess> log;
	String log_path;
	int64_t logged_to = 0;

	int find_player(int p_peer) const;
	const RollbackPool *find_pool(int p_pool) const;
	void on_packet(int p_from, const Vector<uint8_t> &p_bytes);
	void run_tick();
	void write_log();

protected:
	void _notification(int p_what);
	static void register_members();

public:
	void set_players(const PackedInt32Array &p_players);
	PackedInt32Array get_players() const { return players; }
	void set_slot_count(int p_count);
	int get_slot_count() const { return slot_count; }
	void set_rollback_window(int p_window);
	int get_rollback_window() const { return window; }
	void set_input_delay(int p_delay);
	int get_input_delay() const { return input_delay; }
	void set_delta_limit(int p_limit);
	int get_delta_limit() const { return delta_limit; }

	// Returns the pool number, or -1 for a pool that does not fit.
	int add_pool(int p_base, int p_capacity, int p_fields);
	void use_multiplayer(const Ref<SceneMultiplayer> &p_multiplayer);
	Error set_log_path(const String &p_path);
	static int64_t first_difference(const String &p_first, const String &p_second);

	Error start();
	void stop();
	bool is_running() const { return session != nullptr; }

	void set_local_input(int64_t p_input) { local_input = p_input; }
	int64_t get_state(int p_slot) const;
	void set_state(int p_slot, int64_t p_value);
	int64_t get_input(int p_player) const;
	int64_t next_random(int p_slot);
	int64_t next_random_below(int p_slot, int64_t p_bound);
	bool step_timer(int p_slot);
	int spawn(int p_pool);
	void despawn(int p_pool, int p_index);
	bool is_alive(int p_pool, int p_index) const;
	int get_pool_slot(int p_pool, int p_index, int p_field) const;

	int64_t get_tick() const;
	int64_t get_confirmed_tick() const;
	int64_t get_desync_tick() const;
	int64_t get_rollback_count() const;
	int64_t get_resimulated_ticks() const;
	bool is_faulted() const;
	int64_t get_history_bytes() const;
	int get_peak_changes() const;

	// Gives an empty seat to `p_peer` from `p_tick` on.
	Error open_seat(int p_seat, int p_peer, int64_t p_tick);
	bool has_join_state() const;
	int64_t get_join_tick() const;
	PackedInt64Array get_join_state() const;
	// Starts a joiner at `p_tick` from the state the other peers settled there.
	Error join_from(int64_t p_tick, const PackedInt64Array &p_state);

	RollbackSync();
	~RollbackSync();
};
