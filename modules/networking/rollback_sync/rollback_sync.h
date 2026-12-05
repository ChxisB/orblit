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
class RollbackSync : public Entity {
	ORBLIT_CLASS(RollbackSync, Entity);

	// Lets the session reach back into this entity without making it a game or a link.
	class Bridge final : public RollbackGame, public RollbackLink {
		RollbackSync &owner;

	public:
		explicit Bridge(RollbackSync &in_owner) :
				owner(in_owner) {}
		virtual void step(int64_t *in_state_arg, const int64_t *in_inputs, int64_t in_tick) override;
		virtual void send(int in_player, const uint8_t *in_data_arg, int in_size_arg) override;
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

	int find_player(int in_peer) const;
	const RollbackPool *find_pool(int in_pool) const;
	void on_packet(int in_from, const Vector<uint8_t> &in_bytes_arg);
	void run_tick();
	void write_log();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_players(const PackedInt32Array &in_players);
	PackedInt32Array get_players() const { return players; }
	void set_slot_count(int in_count);
	int get_slot_count() const { return slot_count; }
	void set_rollback_window(int in_window_arg);
	int get_rollback_window() const { return window; }
	void set_input_delay(int in_delay);
	int get_input_delay() const { return input_delay; }
	void set_delta_limit(int in_limit);
	int get_delta_limit() const { return delta_limit; }

	// Returns the pool number, or -1 for a pool that does not fit.
	int add_pool(int in_base, int in_capacity, int in_fields);
	void use_multiplayer(const Ref<SceneMultiplayer> &in_multiplayer);
	Error set_log_path(const String &in_path);
	static int64_t first_difference(const String &in_first, const String &in_second);

	Error start();
	void stop();
	bool is_running() const { return session != nullptr; }

	void set_local_input(int64_t in_input) { local_input = in_input; }
	int64_t get_state(int in_slot) const;
	void set_state(int in_slot, int64_t in_value);
	int64_t get_input(int in_player) const;
	int64_t next_random(int in_slot);
	int64_t next_random_below(int in_slot, int64_t in_bound);
	bool step_timer(int in_slot);
	int spawn(int in_pool);
	void despawn(int in_pool, int in_index);
	bool is_alive(int in_pool, int in_index) const;
	int get_pool_slot(int in_pool, int in_index, int in_field) const;

	int64_t get_tick() const;
	int64_t get_confirmed_tick() const;
	int64_t get_desync_tick() const;
	int64_t get_rollback_count() const;
	int64_t get_resimulated_ticks() const;
	bool is_faulted() const;
	int64_t get_history_bytes() const;
	int get_peak_changes() const;

	RollbackSync();
	~RollbackSync();
};
