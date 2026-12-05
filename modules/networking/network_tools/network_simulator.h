/**************************************************************************/
/*  network_simulator.h                                                   */

#pragma once

#include "network_condition.h"

#include "scene/stage/multiplayer_peer.h"

// A multiplayer peer that wraps another one and makes the packets it receives
// arrive late, out of order or not at all. A game plays against it as if the
// link were bad, on one machine. The connection itself is not touched, so
// peers connect and leave at once. A packet is held in this peer when it is
// read from the wrapped one, so wrap both ends to delay both ways. Each held
// packet is a small allocation, which is fine for testing and not for a
// shipped game.
class NetworkSimulator : public MultiplayerPeer {
	ORBLIT_CLASS(NetworkSimulator, MultiplayerPeer);

	Ref<MultiplayerPeer> peer;
	NetworkConditionConfig config;
	uint64_t seed = 1;
	NetworkCondition condition;
	// Kept until the next `get_packet`, because the caller reads from it.
	NetworkCondition::Packet current;

	void drain_peer();
	void on_peer_connected(int p_id);
	void on_peer_disconnected(int p_id);
	void apply_config();
	static uint64_t get_now();

protected:
	static void register_members();

public:
	NetworkSimulator();
	~NetworkSimulator();

	void set_peer(const Ref<MultiplayerPeer> &p_peer);
	Ref<MultiplayerPeer> get_peer() const { return peer; }
	void set_latency_ms(int p_latency);
	int get_latency_ms() const { return config.latency_ms; }
	void set_jitter_ms(int p_jitter);
	int get_jitter_ms() const { return config.jitter_ms; }
	void set_loss_percent(float p_loss);
	float get_loss_percent() const { return config.loss_percent; }
	void set_seed(int64_t p_seed);
	int64_t get_seed() const { return int64_t(seed); }

	// Packets dropped on purpose, and packets held back right now.
	int64_t get_dropped_count() const { return condition.get_dropped_count(); }
	int get_held_count() const { return condition.get_held_count(); }

	virtual Error get_packet(const uint8_t **r_buffer, int &r_buffer_size) override;
	virtual Error put_packet(const uint8_t *p_buffer, int p_buffer_size) override;
	virtual int get_available_packet_count() const override;
	virtual int get_max_packet_size() const override;

	virtual void set_refuse_new_connections(bool p_enable) override;
	virtual bool is_refusing_new_connections() const override;
	virtual bool is_server_relay_supported() const override;
	virtual void set_target_peer(int p_peer_id) override;
	virtual int get_packet_peer() const override;
	virtual TransferMode get_packet_mode() const override;
	virtual int get_packet_channel() const override;
	virtual void disconnect_peer(int p_peer, bool p_force = false) override;
	virtual bool is_server() const override;
	virtual void poll() override;
	virtual void close() override;
	virtual int get_unique_id() const override;
	virtual ConnectionStatus get_connection_status() const override;
};
