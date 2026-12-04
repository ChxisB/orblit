/**************************************************************************/
/*  scene_rpc_interface.h                                                 */

#pragma once

#include "core/object/ref_counted.h"
#include "scene/stage/multiplayer_api.h"

class SceneMultiplayer;
class SceneCacheInterface;
class SceneReplicationInterface;
class Entity;

class SceneRPCInterface : public RefCounted {
	ORBLIT_CLASS(SceneRPCInterface, RefCounted);

private:
	struct RPCConfig {
		StringName name;
		MultiplayerAPI::RPCMode rpc_mode = MultiplayerAPI::RPC_MODE_DISABLED;
		bool call_local = false;
		MultiplayerPeer::TransferMode transfer_mode = MultiplayerPeer::TRANSFER_MODE_RELIABLE;
		int channel = 0;

		bool operator==(const RPCConfig &in_other) const {
			return name == in_other.name;
		}
	};

	struct RPCConfigCache {
		HashMap<uint16_t, RPCConfig> configs;
		HashMap<StringName, uint16_t> ids;
	};

	struct SortRPCConfig {
		StringName::AlphCompare compare;
		bool operator()(const RPCConfig &in_a_arg, const RPCConfig &in_b_arg) const {
			return compare(in_a_arg.name, in_b_arg.name);
		}
	};

	enum NetworkNodeIdCompression {
		NETWORK_NODE_ID_COMPRESSION_8 = 0,
		NETWORK_NODE_ID_COMPRESSION_16,
		NETWORK_NODE_ID_COMPRESSION_32,
	};

	enum NetworkNameIdCompression {
		NETWORK_NAME_ID_COMPRESSION_8 = 0,
		NETWORK_NAME_ID_COMPRESSION_16,
	};

	SceneMultiplayer *multiplayer = nullptr;
	SceneCacheInterface *multiplayer_cache = nullptr;
	SceneReplicationInterface *multiplayer_replicator = nullptr;

	Vector<uint8_t> packet_cache;

	HashMap<ObjectID, RPCConfigCache> rpc_cache;

#ifdef DEBUG_ENABLED
	_FORCE_INLINE_ void _profile_node_data(const String &in_what, ObjectID in_id_arg, int in_size_arg);
#endif

protected:
	void _process_rpc(Entity *in_node_arg, const uint16_t in_rpc_method_id, int in_from, const uint8_t *in_packet, int in_packet_len, int in_offset_arg);

	void _send_rpc(Entity *in_from, int in_to, uint16_t in_rpc_id, const RPCConfig &in_config, const StringName &in_name_arg, const Variant **in_arg, int in_argcount);
	Entity *_process_get_node(int in_from, const uint8_t *in_packet, uint32_t in_node_target, int in_packet_len);

	void _parse_rpc_config(const Variant &in_config, bool in_for_node, RPCConfigCache &out_cache);
	const RPCConfigCache &_get_node_config(const Entity *in_node_arg);

public:
	Error rpcp(Object *in_obj, int in_peer_id, const StringName &in_method, const Variant **in_arg, int in_argcount);
	void process_rpc(int in_from, const uint8_t *in_packet, int in_packet_len);
	String get_rpc_md5(const Object *in_obj);

	SceneRPCInterface(SceneMultiplayer *in_multiplayer, SceneCacheInterface *in_cache, SceneReplicationInterface *in_replicator) {
		multiplayer = in_multiplayer;
		multiplayer_cache = in_cache;
		multiplayer_replicator = in_replicator;
	}
};
