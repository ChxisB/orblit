/**************************************************************************/
/*  network_clock.h                                                       */

#pragma once

#include "clock_sync.h"

#include "scene/stage/entity.h"

#include "modules/networking/multiplayer/scene_multiplayer.h"

// A clock every peer of a match agrees on. The server's clock is the one that
// counts, and it starts at zero when the server calls `start`. A client sends
// a ping every `sync_interval` seconds and works out the offset to the server
// from the answer. The time and the tick count before the first answer are
// zero. The entity never polls its multiplayer. Whoever owns it does.
class NetworkClock : public Entity {
	ORBLIT_CLASS(NetworkClock, Entity);

	Ref<SceneMultiplayer> multiplayer;
	int tick_rate = 60;
	double sync_interval = 0.5;
	bool running = false;
	bool synced_reported = false;
	ClockEstimator estimator;
	// The local clock when this entity started, which is the server's zero.
	uint64_t epoch = 0;
	uint64_t last_ping = 0;

	static uint64_t get_now();
	// The server's clock in microseconds, or -1 before a client has an estimate.
	int64_t get_server_usec() const;
	bool should_ping(uint64_t in_now) const;
	void send_ping(uint64_t in_now);
	void on_packet(int in_from, const Vector<uint8_t> &in_bytes_arg);
	void run_step();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_tick_rate(int in_rate);
	int get_tick_rate() const { return tick_rate; }
	void set_sync_interval(double in_seconds);
	double get_sync_interval() const { return sync_interval; }

	void use_multiplayer(const Ref<SceneMultiplayer> &in_multiplayer);
	Error start();
	void stop();
	bool is_running() const { return running; }

	// True on the server at once, and on a client once it has a few answers.
	bool is_synced() const;
	// Seconds on the server's clock, or 0 before the clock is synced.
	double get_time() const;
	// Whole ticks on the server's clock, or 0 before the clock is synced.
	int64_t get_tick() const;
	// The round trip of the quickest recent answer, or 0 on the server.
	double get_rtt_ms() const;
	int get_sample_count() const { return estimator.get_sample_count(); }

	NetworkClock();
	~NetworkClock();
};
