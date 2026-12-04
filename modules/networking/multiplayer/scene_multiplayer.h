/**************************************************************************/
/*  scene_multiplayer.h                                                   */

#pragma once

#include "scene_cache_interface.h"
#include "scene_replication_interface.h"
#include "scene_rpc_interface.h"

#include "scene/stage/multiplayer_api.h"

class OfflineMultiplayerPeer : public MultiplayerPeer {
	ORBLIT_CLASS(OfflineMultiplayerPeer, MultiplayerPeer);

public:
	virtual int get_available_packet_count() const override { return 0; }
	virtual Error get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size) override {
		*out_buffer_arg = nullptr;
		out_buffer_size = 0;
		return OK;
	}
	virtual Error put_packet(const uint8_t *in_buffer_arg, int in_buffer_size) override { return OK; }
	virtual int get_max_packet_size() const override { return 0; }

	virtual void set_target_peer(int in_peer_id) override {}
	virtual int get_packet_peer() const override { return 0; }
	virtual TransferMode get_packet_mode() const override { return TRANSFER_MODE_RELIABLE; }
	virtual int get_packet_channel() const override { return 0; }
	virtual void disconnect_peer(int in_peer, bool in_force = false) override {}
	virtual bool is_server() const override { return true; }
	virtual void poll() override {}
	virtual void close() override {}
	virtual int get_unique_id() const override { return TARGET_PEER_SERVER; }
	virtual ConnectionStatus get_connection_status() const override { return CONNECTION_CONNECTED; }
};

class SceneMultiplayer : public MultiplayerAPI {
	ORBLIT_CLASS(SceneMultiplayer, MultiplayerAPI);

public:
	enum NetworkCommands {
		NETWORK_COMMAND_REMOTE_CALL = 0,
		NETWORK_COMMAND_SIMPLIFY_PATH,
		NETWORK_COMMAND_CONFIRM_PATH,
		NETWORK_COMMAND_RAW,
		NETWORK_COMMAND_SPAWN,
		NETWORK_COMMAND_DESPAWN,
		NETWORK_COMMAND_SYNC,
		NETWORK_COMMAND_SYS,
	};

	enum SysCommands {
		SYS_COMMAND_AUTH,
		SYS_COMMAND_ADD_PEER,
		SYS_COMMAND_DEL_PEER,
		SYS_COMMAND_RELAY,
	};

	enum {
		SYS_CMD_SIZE = 6, // Command + sys command + peer_id (+ optional payload).
	};

	// For each command, the 4 MSB can contain custom flags, as defined by subsystems.
	enum {
		CMD_FLAG_0_SHIFT = 4,
		CMD_FLAG_1_SHIFT = 5,
		CMD_FLAG_2_SHIFT = 6,
		CMD_FLAG_3_SHIFT = 7,
	};

	// This is the mask that will be used to extract the command.
	enum {
		CMD_MASK = 7, // 0x7 -> 0b00000111
	};

private:
	struct PendingPeer {
		bool local = false;
		bool remote = false;
		uint64_t time = 0;
	};

	Ref<MultiplayerPeer> multiplayer_peer;
	MultiplayerPeer::ConnectionStatus last_connection_status = MultiplayerPeer::CONNECTION_DISCONNECTED;
	HashMap<int, PendingPeer> pending_peers; // true if locally finalized.
	Callable auth_callback;
	uint64_t auth_timeout = 3000;
	HashSet<int> connected_peers;
	int remote_sender_id = 0;
	int remote_sender_override = 0;

	Vector<uint8_t> packet_cache;

	EntityPath root_path;
	bool allow_object_decoding = false;
	bool server_relay = true;
	Ref<StreamPeerBuffer> relay_buffer;

	Ref<SceneCacheInterface> cache;
	Ref<SceneReplicationInterface> replicator;
	Ref<SceneRPCInterface> rpc;

#ifdef DEBUG_ENABLED
	_FORCE_INLINE_ void _profile_bandwidth(const String &in_what, int in_value);
	_FORCE_INLINE_ Error _send(const uint8_t *in_packet, int in_packet_len); // Also profiles.
#else
	_FORCE_INLINE_ Error _send(const uint8_t *in_packet, int in_packet_len) {
		return multiplayer_peer->put_packet(in_packet, in_packet_len);
	}
#endif

protected:
	static void register_members();

	void _process_packet(int in_from, const uint8_t *in_packet, int in_packet_len);
	void _process_raw(int in_from, const uint8_t *in_packet, int in_packet_len);
	void _process_sys(int in_from, const uint8_t *in_packet, int in_packet_len, MultiplayerPeer::TransferMode in_mode, int in_channel);

	void _add_peer(int in_id_arg);
	void _admit_peer(int in_id_arg);
	void _del_peer(int in_id_arg);
	void _update_status();

public:
	virtual void set_multiplayer_peer(const Ref<MultiplayerPeer> &in_peer) override;
	virtual Ref<MultiplayerPeer> get_multiplayer_peer() override;

	virtual Error poll() override;
	virtual int get_unique_id() override;
	virtual Vector<int> get_peer_ids() override;
	virtual int get_remote_sender_id() override { return remote_sender_override ? remote_sender_override : remote_sender_id; }

	virtual Error rpcp(Object *in_obj, int in_peer_id, const StringName &in_method, const Variant **in_arg, int in_argcount) override;

	virtual Error object_configuration_add(Object *in_obj, Variant in_config) override;
	virtual Error object_configuration_remove(Object *in_obj, Variant in_config) override;

	void clear();

	// Usually from object_configuration_add/remove
	void set_root_path(const EntityPath &in_path);
	EntityPath get_root_path() const;

	void disconnect_peer(int in_id_arg);

	Error send_auth(int in_to, Vector<uint8_t> in_bytes_arg);
	Error complete_auth(int in_peer);
	void set_auth_callback(Callable in_callback);
	Callable get_auth_callback() const;
	void set_auth_timeout(double in_timeout);
	double get_auth_timeout() const;
	Vector<int> get_authenticating_peer_ids();

	Error send_command(int in_to, const uint8_t *in_packet, int in_packet_len); // Used internally to relay packets when needed.
	Error send_bytes(Vector<uint8_t> in_data_arg, int in_to = MultiplayerPeer::TARGET_PEER_BROADCAST, MultiplayerPeer::TransferMode in_mode = MultiplayerPeer::TRANSFER_MODE_RELIABLE, int in_channel = 0);
	String get_rpc_md5(const Object *in_obj);

	const HashSet<int> get_connected_peers() const { return HashSet<int>(connected_peers); }

	void set_remote_sender_override(int in_id_arg) { remote_sender_override = in_id_arg; }
	void set_refuse_new_connections(bool in_refuse);
	bool is_refusing_new_connections() const;

	void set_allow_object_decoding(bool in_enable);
	bool is_object_decoding_allowed() const;

	void set_server_relay_enabled(bool in_enabled);
	bool is_server_relay_enabled() const;

	void set_max_sync_packet_size(int in_size_arg);
	int get_max_sync_packet_size() const;

	void set_max_delta_packet_size(int in_size_arg);
	int get_max_delta_packet_size() const;

	SceneMultiplayer();
	~SceneMultiplayer();
};
