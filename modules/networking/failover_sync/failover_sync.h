/**************************************************************************/
/*  failover_sync.h                                                       */

#pragma once

#include "failover_session.h"

#include "scene/stage/entity.h"

#include "modules/networking/multiplayer/scene_multiplayer.h"

#include <memory>

// Runs a fixed step game over a `SceneMultiplayer` so that it outlives its
// host. The first player hosts, the second shadows and the third stands by.
// When the host is gone the shadow takes over, and a peer never reloads. A game
// keeps everything the rules read in the state, a row of int64 values, and
// changes it only in a `step_requested` handler. The handler must give the
// same result on every peer, because the shadow replays it to check the host.
// A packet starts with a marker byte, so other raw packets on the same
// multiplayer are ignored. The entity never polls its multiplayer. Whoever
// owns it does. It steps once for each internal step of the stage, so every
// peer must run the same physics tick rate.
class FailoverSync : public Entity {
	ORBLIT_CLASS(FailoverSync, Entity);

public:
	// The same places as `FailoverSession::Role`, in the same order.
	enum Role {
		ROLE_HOST,
		ROLE_SHADOW,
		ROLE_STANDBY,
		ROLE_PLAYER,
	};

private:
	static_assert(int(ROLE_HOST) == int(FailoverSession::Role::HOST) && int(ROLE_SHADOW) == int(FailoverSession::Role::SHADOW) && int(ROLE_STANDBY) == int(FailoverSession::Role::STANDBY) && int(ROLE_PLAYER) == int(FailoverSession::Role::PLAYER));

	// Lets the session reach back into this entity without making it a game or a link.
	class Bridge final : public RollbackGame, public RollbackLink {
		FailoverSync &owner;

	public:
		explicit Bridge(FailoverSync &in_owner) :
				owner(in_owner) {}
		virtual void step(int64_t *in_state_arg, const int64_t *in_inputs, int64_t in_tick) override;
		virtual void send(int in_player, const uint8_t *in_data_arg, int in_size_arg) override;
	};

	// Marks a call into the session. A stop from a handler inside one waits until it returns.
	class SessionCall;

	Bridge bridge{ *this };
	Ref<SceneMultiplayer> multiplayer;
	PackedInt32Array players;
	int slot_count = 64;
	std::unique_ptr<FailoverSession> session;
	int calls_open = 0;
	bool stop_requested = false;

	int64_t local_input = 0;
	// Set only while a step runs, so the state is written nowhere else.
	int64_t *step_state = nullptr;
	const int64_t *step_inputs = nullptr;

	// What the last signal told, so each change is told once.
	Role reported_role = ROLE_HOST;
	int reported_epoch = 0;
	bool audit_reported = false;

	// The clock is read here and nowhere else, and handed to the session.
	static int64_t get_now_ms();
	bool has_valid_players() const;
	void on_packet(int in_from, const Vector<uint8_t> &in_bytes_arg);
	void run_tick();
	void report_changes();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_players(const PackedInt32Array &in_players);
	PackedInt32Array get_players() const { return players; }
	void set_slot_count(int in_count);
	int get_slot_count() const { return slot_count; }

	void use_multiplayer(const Ref<SceneMultiplayer> &in_multiplayer);

	Error start();
	void stop();
	bool is_running() const { return session != nullptr; }

	void set_local_input(int64_t in_input) { local_input = in_input; }
	int64_t get_state(int in_slot) const;
	void set_state(int in_slot, int64_t in_value);
	int64_t get_input(int in_player) const;

	Role get_role() const;
	int get_epoch() const;
	// The peer id this peer takes to be the host, or 0 when not running.
	int get_authority() const;
	bool has_state() const;
	int64_t get_tick() const;
	int64_t get_confirmed_tick() const;
	bool is_cut_off() const;
	// The tick of the first host state the shadow could not explain, or -1.
	int64_t get_audit_tick() const;
	// Where in the envelope that state differed, or -1.
	int get_audit_slot() const;

	// Gives the match to the shadow on purpose, and steps down.
	Error hand_off();

	FailoverSync();
	~FailoverSync();
};

DECLARE_VARIANT_ENUM(FailoverSync::Role);
