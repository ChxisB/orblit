/**************************************************************************/
/*  scene_cache_interface.h                                               */

#pragma once

#include "core/object/ref_counted.h"

class Entity;
class SceneMultiplayer;

class SceneCacheInterface : public RefCounted {
	ORBLIT_CLASS(SceneCacheInterface, RefCounted);

private:
	SceneMultiplayer *multiplayer = nullptr;

	//path sent caches
	struct NodeCache {
		int cache_id = 0;
		HashMap<int, int> recv_ids; // peer id, remote cache id
		HashMap<int, bool> confirmed_peers; // peer id, confirmed
	};

	struct RecvNode {
		ObjectID oid;
		EntityPath path;

		RecvNode(const ObjectID &in_oid_arg, const EntityPath &in_path) {
			oid = in_oid_arg;
			path = in_path;
		}
	};

	struct PeerInfo {
		HashMap<int, RecvNode> recv_nodes; // remote cache id, (ObjectID, EntityPath)
		HashSet<ObjectID> sent_nodes;
	};

	HashMap<ObjectID, NodeCache> nodes_cache;
	HashMap<int, ObjectID> assigned_ids;
	HashMap<int, PeerInfo> peers_info;
	int last_send_cache_id = 1;

	void _remove_node_cache(ObjectID in_oid_arg);
	NodeCache &_track(Entity *in_node_arg);

protected:
	Error _send_confirm_path(Entity *in_node_arg, NodeCache &in_cache, const List<int> &in_peers);

public:
	void clear();
	void on_peer_change(int in_id_arg, bool in_connected);
	void process_simplify_path(int in_from, const uint8_t *in_packet, int in_packet_len);
	void process_confirm_path(int in_from, const uint8_t *in_packet, int in_packet_len);

	// Returns true if all peers have cached path.
	bool send_object_cache(Object *in_obj, int in_target, int &in_id_arg);
	int make_object_cache(Object *in_obj);
	Object *get_cached_object(int in_from, uint32_t in_cache_id);
	bool is_cache_confirmed(Entity *in_path, int in_peer);

	SceneCacheInterface(SceneMultiplayer *in_multiplayer) { multiplayer = in_multiplayer; }
};
