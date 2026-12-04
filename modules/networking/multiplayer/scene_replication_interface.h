/**************************************************************************/
/*  scene_replication_interface.h                                         */

#pragma once

#include "multiplayer_spawner.h"
#include "multiplayer_synchronizer.h"

#include "core/containers/rb_set.h"
#include "core/object/ref_counted.h"

class SceneMultiplayer;
class SceneCacheInterface;

class SceneReplicationInterface : public RefCounted {
	ORBLIT_CLASS(SceneReplicationInterface, RefCounted);

private:
	struct TrackedNode {
		ObjectID id;
		uint32_t net_id = 0;
		uint32_t remote_peer = 0;
		ObjectID spawner;
		HashSet<ObjectID> synchronizers;

		bool operator==(const ObjectID &in_other) { return id == in_other; }

		TrackedNode() {}
		TrackedNode(const ObjectID &in_id_arg) { id = in_id_arg; }
		TrackedNode(const ObjectID &in_id_arg, uint32_t in_net_id) {
			id = in_id_arg;
			net_id = in_net_id;
		}
	};

	struct PeerInfo {
		HashSet<ObjectID> sync_nodes;
		HashSet<ObjectID> spawn_nodes;
		HashMap<ObjectID, uint64_t> last_watch_usecs;
		HashMap<uint32_t, ObjectID> recv_sync_ids;
		HashMap<uint32_t, ObjectID> recv_nodes;
		uint16_t last_sent_sync = 0;
	};

	// Replication state.
	HashMap<int, PeerInfo> peers_info;
	uint32_t last_net_id = 0;
	HashMap<ObjectID, TrackedNode> tracked_nodes;
	RBSet<ObjectID> spawned_nodes;
	HashSet<ObjectID> sync_nodes;

	// Pending local spawn information (handles spawning nested nodes during ready).
	HashSet<ObjectID> spawn_queue;

	// Pending remote spawn information.
	ObjectID pending_spawn;
	int pending_spawn_remote = 0;
	const uint8_t *pending_buffer = nullptr;
	int pending_buffer_size = 0;
	List<uint32_t> pending_sync_net_ids;

	// Replicator config.
	SceneMultiplayer *multiplayer = nullptr;
	SceneCacheInterface *multiplayer_cache = nullptr;
	PackedByteArray packet_cache;
	int sync_mtu = 1350; // Highly dependent on underlying protocol.
	int delta_mtu = 65535;

	TrackedNode &_track(const ObjectID &in_id_arg);
	void _untrack(const ObjectID &in_id_arg);
	void _node_ready(const ObjectID &in_oid_arg);

	bool _has_authority(const Entity *in_node_arg);
	bool _verify_synchronizer(int in_peer, MultiplayerSynchronizer *in_sync, uint32_t &out_net_id);
	MultiplayerSynchronizer *_find_synchronizer(int in_peer, uint32_t in_net_ida);

	void _send_sync(int in_peer, const HashSet<ObjectID> &in_synchronizers, uint16_t in_sync_net_time, uint64_t in_usec);
	void _send_delta(int in_peer, const HashSet<ObjectID> &in_synchronizers, uint64_t in_usec, const HashMap<ObjectID, uint64_t> &in_last_watch_usecs);
	Error _make_spawn_packet(Entity *in_node_arg, MultiplayerSpawner *in_spawner, int &out_len_arg);
	Error _make_despawn_packet(Entity *in_node_arg, int &out_len_arg);
	Error _send_raw(const uint8_t *in_buffer_arg, int in_size_arg, int in_peer, bool in_reliable);

	void _visibility_changed(int in_peer, ObjectID in_oid_arg);
	Error _update_sync_visibility(int in_peer, MultiplayerSynchronizer *in_sync);
	Error _update_spawn_visibility(int in_peer, const ObjectID &in_oid_arg);
	void _free_remotes(const PeerInfo &in_info);

	template <typename T>
	static T *get_id_as(const ObjectID &in_id_arg) {
		return in_id_arg.is_valid() ? ObjectRegistry::get_instance<T>(in_id_arg) : nullptr;
	}

#ifdef DEBUG_ENABLED
	_FORCE_INLINE_ void _profile_node_data(const String &in_what, ObjectID in_id_arg, int in_size_arg);
#endif

public:
	static void make_default();

	void on_reset();
	void on_peer_change(int in_id_arg, bool in_connected);

	Error on_spawn(Object *in_obj, Variant in_config);
	Error on_despawn(Object *in_obj, Variant in_config);
	Error on_replication_start(Object *in_obj, Variant in_config);
	Error on_replication_stop(Object *in_obj, Variant in_config);
	void on_network_process();

	Error on_spawn_receive(int in_from, const uint8_t *in_buffer_arg, int in_buffer_len);
	Error on_despawn_receive(int in_from, const uint8_t *in_buffer_arg, int in_buffer_len);
	Error on_sync_receive(int in_from, const uint8_t *in_buffer_arg, int in_buffer_len);
	Error on_delta_receive(int in_from, const uint8_t *in_buffer_arg, int in_buffer_len);

	bool is_rpc_visible(const ObjectID &in_oid_arg, int in_peer) const;

	void set_max_sync_packet_size(int in_size_arg);
	int get_max_sync_packet_size() const;

	void set_max_delta_packet_size(int in_size_arg);
	int get_max_delta_packet_size() const;

	SceneReplicationInterface(SceneMultiplayer *in_multiplayer, SceneCacheInterface *in_cache) {
		multiplayer = in_multiplayer;
		multiplayer_cache = in_cache;
	}
};
