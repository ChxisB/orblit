/**************************************************************************/
/*  scene_cache_interface.cpp                                             */

#include "scene_cache_interface.h"

#include "scene_multiplayer.h"

#include "core/io/marshalls.h"
#include "core/object/callable_mp.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

SceneCacheInterface::NodeCache &SceneCacheInterface::_track(Entity *in_node_arg) {
	const ObjectID oid = in_node_arg->get_instance_id();
	NodeCache *nc = nodes_cache.getptr(oid);
	if (!nc) {
		nodes_cache[oid] = NodeCache();
		in_node_arg->connect(SCENE_NAME(stage_exited), member_callable(this, &SceneCacheInterface::_remove_node_cache).bind(oid), Object::CONNECT_ONE_SHOT);
	}
	return nodes_cache[oid];
}

void SceneCacheInterface::_remove_node_cache(ObjectID in_oid_arg) {
	NodeCache *nc = nodes_cache.getptr(in_oid_arg);
	if (!nc) {
		return;
	}
	if (nc->cache_id) {
		assigned_ids.erase(nc->cache_id);
	}
#if 0
	// TODO: Find a way to cleanup recv_nodes without breaking visibility and RPCs interactions.
	for (KeyValue<int, int> &E : nc->recv_ids) {
		PeerInfo *pinfo = peers_info.getptr(E.key);
		CONTINUE_IF(!pinfo);
		pinfo->recv_nodes.erase(E.value);
	}
#endif
	for (KeyValue<int, bool> &E : nc->confirmed_peers) {
		PeerInfo *pinfo = peers_info.getptr(E.key);
		CONTINUE_IF(!pinfo);
		pinfo->sent_nodes.erase(in_oid_arg);
	}
	nodes_cache.erase(in_oid_arg);
}

void SceneCacheInterface::on_peer_change(int in_id_arg, bool in_connected) {
	if (in_connected) {
		peers_info.insert(in_id_arg, PeerInfo());
	} else {
		PeerInfo *pinfo = peers_info.getptr(in_id_arg);
		RETURN_IF_NULL(pinfo); // Bug.
		for (KeyValue<int, RecvNode> E : pinfo->recv_nodes) {
			NodeCache *nc = nodes_cache.getptr(E.value.oid);
			if (!nc) {
				// Entity might have already been deleted locally.
				continue;
			}
			nc->recv_ids.erase(in_id_arg);
		}
		for (const ObjectID &oid : pinfo->sent_nodes) {
			NodeCache *nc = nodes_cache.getptr(oid);
			CONTINUE_IF(!nc);
			nc->confirmed_peers.erase(in_id_arg);
		}
		peers_info.erase(in_id_arg);
	}
}

void SceneCacheInterface::process_simplify_path(int in_from, const uint8_t *in_packet, int in_packet_len) {
	RETURN_IF(!peers_info.has(in_from)); // Bug.
	RETURN_IF_MSG(in_packet_len < 38, "Invalid packet received. Size too small.");
	Entity *root_node = Stage::get_singleton()->get_root()->get_entity(multiplayer->get_root_path());
	RETURN_IF_NULL(root_node);
	int ofs = 1;

	String methods_md5 = String::utf8((const char *)(in_packet + ofs), 32);
	ofs += 33;

	int id = decode_uint32(&in_packet[ofs]);
	ofs += 4;

	RETURN_IF_MSG(peers_info[in_from].recv_nodes.has(id), vformat("Duplicate remote cache ID %d for peer %d", id, in_from));

	String paths = String::utf8((const char *)(in_packet + ofs), in_packet_len - ofs);

	const EntityPath path = paths;

	Entity *node = root_node->get_entity(path);
	RETURN_IF_NULL(node);
	const bool valid_rpc_checksum = multiplayer->get_rpc_md5(node) == methods_md5;
	if (valid_rpc_checksum == false) {
		PRINT_ERROR("The rpc node checksum failed. Make sure to have the same methods on both nodes. Entity path: " + String(path));
	}

	peers_info[in_from].recv_nodes.insert(id, RecvNode(node->get_instance_id(), path));
	NodeCache &cache = _track(node);
	cache.recv_ids.insert(in_from, id);

	// Send ack.
	Vector<uint8_t> packet;
	packet.resize(1 + 1 + 4);
	packet.write[0] = SceneMultiplayer::NETWORK_COMMAND_CONFIRM_PATH;
	packet.write[1] = valid_rpc_checksum;
	encode_uint32(id, &packet.write[2]);

	Ref<MultiplayerPeer> multiplayer_peer = multiplayer->get_multiplayer_peer();
	RETURN_IF(multiplayer_peer.is_null());

	multiplayer_peer->set_transfer_channel(0);
	multiplayer_peer->set_transfer_mode(MultiplayerPeer::TRANSFER_MODE_RELIABLE);
	multiplayer->send_command(in_from, packet.ptr(), packet.size());
}

void SceneCacheInterface::process_confirm_path(int in_from, const uint8_t *in_packet, int in_packet_len) {
	RETURN_IF_MSG(in_packet_len != 6, "Invalid packet received. Size too small.");
	Entity *root_node = Stage::get_singleton()->get_root()->get_entity(multiplayer->get_root_path());
	RETURN_IF_NULL(root_node);

	const bool valid_rpc_checksum = in_packet[1];
	int id = decode_uint32(&in_packet[2]);

	const ObjectID *oid = assigned_ids.getptr(id);
	if (oid == nullptr) {
		return; // May be trying to confirm a node that was removed.
	}

	if (valid_rpc_checksum == false) {
		const Entity *node = ObjectRegistry::get_instance<Entity>(*oid);
		RETURN_IF_NULL(node); // Bug.
		PRINT_ERROR("The rpc node checksum failed. Make sure to have the same methods on both nodes. Entity path: " + String(node->get_path()));
	}

	NodeCache *cache = nodes_cache.getptr(*oid);
	RETURN_IF_NULL(cache); // Bug.

	bool *confirmed = cache->confirmed_peers.getptr(in_from);
	RETURN_IF_NULL_MSG(confirmed, "Invalid packet received. Tries to confirm a node which was not requested.");
	*confirmed = true;
}

Error SceneCacheInterface::_send_confirm_path(Entity *in_node_arg, NodeCache &in_cache, const List<int> &in_peers) {
	// Encode function name.
	const CharString path = String(multiplayer->get_root_path().rel_path_to(in_node_arg->get_path())).utf8();
	const int path_len = encode_cstring(path.get_data(), nullptr);

	// Extract MD5 from rpc methods list.
	const String methods_md5 = multiplayer->get_rpc_md5(in_node_arg);
	const int methods_md5_len = 33; // 32 + 1 for the `0` that is added by the encoder.

	Vector<uint8_t> packet;
	packet.resize(1 + 4 + path_len + methods_md5_len);
	int ofs = 0;

	packet.write[ofs] = SceneMultiplayer::NETWORK_COMMAND_SIMPLIFY_PATH;
	ofs += 1;

	ofs += encode_cstring(methods_md5.utf8().get_data(), &packet.write[ofs]);

	ofs += encode_uint32(in_cache.cache_id, &packet.write[ofs]);

	ofs += encode_cstring(path.get_data(), &packet.write[ofs]);

	Ref<MultiplayerPeer> multiplayer_peer = multiplayer->get_multiplayer_peer();
	RETURN_VALUE_IF(multiplayer_peer.is_null(), ERR_BUG);

	Error err = OK;
	for (int peer_id : in_peers) {
		multiplayer_peer->set_transfer_channel(0);
		multiplayer_peer->set_transfer_mode(MultiplayerPeer::TRANSFER_MODE_RELIABLE);
		err = multiplayer->send_command(peer_id, packet.ptr(), packet.size());
		RETURN_VALUE_IF(err != OK, err);
		// Insert into confirmed, but as false since it was not confirmed.
		in_cache.confirmed_peers.insert(peer_id, false);
		CONTINUE_IF(!peers_info.has(peer_id));
		peers_info[peer_id].sent_nodes.insert(in_node_arg->get_instance_id());
	}
	return err;
}

bool SceneCacheInterface::is_cache_confirmed(Entity *in_node_arg, int in_peer) {
	RETURN_VALUE_IF_NULL(in_node_arg, false);
	const ObjectID oid = in_node_arg->get_instance_id();
	NodeCache *cache = nodes_cache.getptr(oid);
	bool *confirmed = cache ? cache->confirmed_peers.getptr(in_peer) : nullptr;
	return confirmed && *confirmed;
}

int SceneCacheInterface::make_object_cache(Object *in_obj) {
	Entity *node = Object::cast_to<Entity>(in_obj);
	RETURN_VALUE_IF_NULL(node, -1);
	NodeCache &cache = _track(node);
	if (cache.cache_id == 0) {
		cache.cache_id = last_send_cache_id++;
		assigned_ids[cache.cache_id] = in_obj->get_instance_id();
	}
	return cache.cache_id;
}

bool SceneCacheInterface::send_object_cache(Object *in_obj, int in_peer_id, int &out_id) {
	Entity *node = Object::cast_to<Entity>(in_obj);
	RETURN_VALUE_IF_NULL(node, false);
	// See if the path is cached.
	NodeCache &cache = _track(node);
	if (cache.cache_id == 0) {
		cache.cache_id = last_send_cache_id++;
		assigned_ids[cache.cache_id] = in_obj->get_instance_id();
	}
	out_id = cache.cache_id;

	bool has_all_peers = true;
	List<int> peers_to_add; // If one is missing, take note to add it.

	if (in_peer_id > 0) {
		// Fast single peer check.
		RETURN_VALUE_IF_MSG(!peers_info.has(in_peer_id), false, "Peer doesn't exist: " + itos(in_peer_id));

		bool *confirmed = cache.confirmed_peers.getptr(in_peer_id);
		if (!confirmed) {
			peers_to_add.push_back(in_peer_id); // Need to also be notified.
			has_all_peers = false;
		} else if (!(*confirmed)) {
			has_all_peers = false;
		}
	} else {
		// Long and painful.
		for (KeyValue<int, PeerInfo> &E : peers_info) {
			if (in_peer_id < 0 && E.key == -in_peer_id) {
				continue; // Continue, excluded.
			}

			bool *confirmed = cache.confirmed_peers.getptr(E.key);
			if (!confirmed) {
				peers_to_add.push_back(E.key); // Need to also be notified.
				has_all_peers = false;
			} else if (!(*confirmed)) {
				has_all_peers = false;
			}
		}
	}

	if (peers_to_add.size()) {
		_send_confirm_path(node, cache, peers_to_add);
	}

	return has_all_peers;
}

Object *SceneCacheInterface::get_cached_object(int in_from, uint32_t in_cache_id) {
	PeerInfo *pinfo = peers_info.getptr(in_from);
	RETURN_VALUE_IF_NULL(pinfo, nullptr);

	RecvNode *recv_node = pinfo->recv_nodes.getptr(in_cache_id);
	RETURN_VALUE_IF_NULL_MSG(recv_node, nullptr, vformat("ID %d not found in cache of peer %d.", in_cache_id, in_from));
	Entity *node = ObjectRegistry::get_instance<Entity>(recv_node->oid);
	if (!node) {
		// Fallback to path lookup.
		Entity *root_node = Stage::get_singleton()->get_root()->get_entity(multiplayer->get_root_path());
		RETURN_VALUE_IF_NULL(root_node, nullptr);
		node = root_node->get_entity(recv_node->path);
		if (node) {
			recv_node->oid = node->get_instance_id();
		}
	}
	RETURN_VALUE_IF_NULL_MSG(node, nullptr, vformat("Failed to get cached node from peer %d with cache ID %d.", in_from, in_cache_id));
	return node;
}

void SceneCacheInterface::clear() {
	for (KeyValue<ObjectID, NodeCache> &E : nodes_cache) {
		Object *obj = ObjectRegistry::get_instance(E.key);
		CONTINUE_IF(!obj);
		obj->disconnect(SCENE_NAME(stage_exited), member_callable(this, &SceneCacheInterface::_remove_node_cache));
	}
	peers_info.clear();
	nodes_cache.clear();
	assigned_ids.clear();
	last_send_cache_id = 1;
}
