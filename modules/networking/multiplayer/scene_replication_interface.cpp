/**************************************************************************/
/*  scene_replication_interface.cpp                                       */

#include "scene_replication_interface.h"

#include "scene_multiplayer.h"

#include "core/debugger/engine_debugger.h"
#include "core/io/marshalls.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "scene/stage/entity.h"

#define MAKE_ROOM(m_amount) \
	if (packet_cache.size() < m_amount) \
		packet_cache.resize(m_amount);

#ifdef DEBUG_ENABLED
_FORCE_INLINE_ void SceneReplicationInterface::_profile_node_data(const String &in_what, ObjectID in_id_arg, int in_size_arg) {
	if (EngineDebugger::is_profiling("multiplayer:replication")) {
		Array values = { in_what, in_id_arg, in_size_arg };
		EngineDebugger::profiler_add_frame_data("multiplayer:replication", values);
	}
}
#endif

SceneReplicationInterface::TrackedNode &SceneReplicationInterface::_track(const ObjectID &in_id_arg) {
	if (!tracked_nodes.has(in_id_arg)) {
		tracked_nodes[in_id_arg] = TrackedNode(in_id_arg);
		Entity *node = get_id_as<Entity>(in_id_arg);
		node->connect(SCENE_NAME(stage_exited), member_callable(this, &SceneReplicationInterface::_untrack).bind(in_id_arg), Entity::CONNECT_ONE_SHOT);
	}
	return tracked_nodes[in_id_arg];
}

void SceneReplicationInterface::_untrack(const ObjectID &in_id_arg) {
	if (!tracked_nodes.has(in_id_arg)) {
		return;
	}
	uint32_t net_id = tracked_nodes[in_id_arg].net_id;
	uint32_t peer = tracked_nodes[in_id_arg].remote_peer;
	tracked_nodes.erase(in_id_arg);
	// If it was spawned by a remote, remove it from the received nodes.
	if (peer && peers_info.has(peer)) {
		peers_info[peer].recv_nodes.erase(net_id);
	}
	// If we spawned or synced it, we need to remove it from any peer it was sent to.
	if (net_id || peer == 0) {
		for (KeyValue<int, PeerInfo> &E : peers_info) {
			E.value.spawn_nodes.erase(in_id_arg);
		}
	}
}

void SceneReplicationInterface::_free_remotes(const PeerInfo &in_info) {
	for (const KeyValue<uint32_t, ObjectID> &E : in_info.recv_nodes) {
		Entity *node = tracked_nodes.has(E.value) ? get_id_as<Entity>(E.value) : nullptr;
		CONTINUE_IF(!node);
		node->queue_destroy();
	}
}

bool SceneReplicationInterface::_has_authority(const Entity *in_node_arg) {
	return multiplayer->has_multiplayer_peer() && in_node_arg->get_multiplayer_authority() == multiplayer->get_unique_id();
}

void SceneReplicationInterface::on_peer_change(int in_id_arg, bool in_connected) {
	if (in_connected) {
		peers_info[in_id_arg] = PeerInfo();
		for (const ObjectID &oid : spawned_nodes) {
			_update_spawn_visibility(in_id_arg, oid);
		}
		for (const ObjectID &oid : sync_nodes) {
			_update_sync_visibility(in_id_arg, get_id_as<MultiplayerSynchronizer>(oid));
		}
	} else {
		RETURN_IF(!peers_info.has(in_id_arg));
		_free_remotes(peers_info[in_id_arg]);
		peers_info.erase(in_id_arg);
	}
}

void SceneReplicationInterface::on_reset() {
	for (const KeyValue<int, PeerInfo> &E : peers_info) {
		_free_remotes(E.value);
	}
	peers_info.clear();
	// Tracked nodes are cleared on deletion, here we only reset the ids so they can be later re-assigned.
	for (KeyValue<ObjectID, TrackedNode> &E : tracked_nodes) {
		TrackedNode &tobj = E.value;
		tobj.net_id = 0;
		tobj.remote_peer = 0;
	}
	for (const ObjectID &oid : sync_nodes) {
		MultiplayerSynchronizer *sync = get_id_as<MultiplayerSynchronizer>(oid);
		CONTINUE_IF(!sync);
		sync->reset();
	}
	last_net_id = 0;
}

void SceneReplicationInterface::on_network_process() {
	// Prevent endless stalling in case of unforeseen spawn errors.
	if (spawn_queue.size()) {
		PRINT_ERROR("An error happened during last spawn, this usually means the 'ready' signal was not emitted by the spawned node.");
		for (const ObjectID &oid : spawn_queue) {
			Entity *node = get_id_as<Entity>(oid);
			CONTINUE_IF(!node);
			if (node->is_connected(SCENE_NAME(started), member_callable(this, &SceneReplicationInterface::_node_ready))) {
				node->disconnect(SCENE_NAME(started), member_callable(this, &SceneReplicationInterface::_node_ready));
			}
		}
		spawn_queue.clear();
	}

	// Process syncs.
	uint64_t usec = OS::get_singleton()->get_ticks_usec();
	for (KeyValue<int, PeerInfo> &E : peers_info) {
		const HashSet<ObjectID> to_sync(E.value.sync_nodes);
		if (to_sync.is_empty()) {
			continue; // Nothing to sync
		}
		uint16_t sync_net_time = ++E.value.last_sent_sync;
		_send_sync(E.key, to_sync, sync_net_time, usec);
		_send_delta(E.key, to_sync, usec, E.value.last_watch_usecs);
	}
}

Error SceneReplicationInterface::on_spawn(Object *in_obj, Variant in_config) {
	Entity *node = Object::cast_to<Entity>(in_obj);
	RETURN_VALUE_IF(!node || in_config.get_type() != Variant::OBJECT, ERR_INVALID_PARAMETER);
	MultiplayerSpawner *spawner = Object::cast_to<MultiplayerSpawner>(in_config.get_validated_object());
	RETURN_VALUE_IF_NULL(spawner, ERR_INVALID_PARAMETER);
	// Track node.
	const ObjectID oid = node->get_instance_id();
	TrackedNode &tobj = _track(oid);

	// Spawn state needs to be callected after "started", but the spawn order follows "enter_tree".
	RETURN_VALUE_IF(tobj.spawner != ObjectID(), ERR_ALREADY_IN_USE);
	tobj.spawner = spawner->get_instance_id();
	spawn_queue.insert(oid);
	node->connect(SCENE_NAME(started), member_callable(this, &SceneReplicationInterface::_node_ready).bind(oid), Entity::CONNECT_ONE_SHOT);
	return OK;
}

void SceneReplicationInterface::_node_ready(const ObjectID &in_oid_arg) {
	RETURN_IF(!spawn_queue.has(in_oid_arg)); // Bug.

	// If we are a nested spawn, we need to wait until the parent is ready.
	if (in_oid_arg != *(spawn_queue.begin())) {
		return;
	}

	for (const ObjectID &oid : spawn_queue) {
		CONTINUE_IF(!tracked_nodes.has(oid));

		TrackedNode &tobj = tracked_nodes[oid];
		MultiplayerSpawner *spawner = get_id_as<MultiplayerSpawner>(tobj.spawner);
		CONTINUE_IF(!spawner);

		spawned_nodes.insert(oid);
		if (_has_authority(spawner)) {
			_update_spawn_visibility(0, oid);
		}
	}
	spawn_queue.clear();
}

Error SceneReplicationInterface::on_despawn(Object *in_obj, Variant in_config) {
	Entity *node = Object::cast_to<Entity>(in_obj);
	RETURN_VALUE_IF(!node || in_config.get_type() != Variant::OBJECT, ERR_INVALID_PARAMETER);
	MultiplayerSpawner *spawner = Object::cast_to<MultiplayerSpawner>(in_config.get_validated_object());
	RETURN_VALUE_IF(!in_obj || !spawner, ERR_INVALID_PARAMETER);
	// Forcibly despawn to all peers that knowns me.
	int len = 0;
	Error err = _make_despawn_packet(node, len);
	RETURN_VALUE_IF(err != OK, ERR_BUG);
	const ObjectID oid = in_obj->get_instance_id();
	for (const KeyValue<int, PeerInfo> &E : peers_info) {
		if (!E.value.spawn_nodes.has(oid)) {
			continue;
		}
		_send_raw(packet_cache.ptr(), len, E.key, true);
	}
	// Also remove spawner tracking from the replication state.
	RETURN_VALUE_IF(!tracked_nodes.has(oid), ERR_INVALID_PARAMETER);
	TrackedNode &tobj = _track(oid);
	RETURN_VALUE_IF(tobj.spawner != spawner->get_instance_id(), ERR_INVALID_PARAMETER);
	tobj.spawner = ObjectID();
	spawned_nodes.erase(oid);
	for (KeyValue<int, PeerInfo> &E : peers_info) {
		E.value.spawn_nodes.erase(oid);
	}
	return OK;
}

Error SceneReplicationInterface::on_replication_start(Object *in_obj, Variant in_config) {
	Entity *node = Object::cast_to<Entity>(in_obj);
	RETURN_VALUE_IF(!node || in_config.get_type() != Variant::OBJECT, ERR_INVALID_PARAMETER);
	MultiplayerSynchronizer *sync = Object::cast_to<MultiplayerSynchronizer>(in_config.get_validated_object());
	RETURN_VALUE_IF_NULL(sync, ERR_INVALID_PARAMETER);

	// Add to synchronizer list.
	TrackedNode &tobj = _track(in_obj->get_instance_id());
	const ObjectID sid = sync->get_instance_id();
	tobj.synchronizers.insert(sid);
	sync_nodes.insert(sid);

	// Update visibility.
	sync->connect(SCENE_NAME(visibility_changed), member_callable(this, &SceneReplicationInterface::_visibility_changed).bind(sync->get_instance_id()));
	_update_sync_visibility(0, sync);

	if (pending_spawn == in_obj->get_instance_id() && sync->get_multiplayer_authority() == pending_spawn_remote) {
		// Try to apply synchronizer Net ID
		RETURN_VALUE_IF_MSG(pending_sync_net_ids.is_empty(), ERR_INVALID_DATA, vformat("The MultiplayerSynchronizer at path \"%s\" is unable to process the pending spawn since it has no network ID. This might happen when changing the multiplayer authority during the \"_start\" callback. Make sure to only change the authority of multiplayer synchronizers during the \"_enter_stage\" callback of their multiplayer spawner.", sync->get_path()));
		RETURN_VALUE_IF(!peers_info.has(pending_spawn_remote), ERR_INVALID_DATA);
		uint32_t net_id = pending_sync_net_ids.front()->get();
		pending_sync_net_ids.pop_front();
		peers_info[pending_spawn_remote].recv_sync_ids[net_id] = sync->get_instance_id();
		sync->set_net_id(net_id);

		// Try to apply spawn state (before ready).
		if (pending_buffer_size > 0) {
			RETURN_VALUE_IF(!node || !sync->get_replication_config_ptr(), ERR_UNCONFIGURED);
			int consumed = 0;
			const List<EntityPath> props(sync->get_replication_config_ptr()->get_spawn_properties());
			Vector<Variant> vars;
			vars.resize(props.size());
			Error err = MultiplayerAPI::decode_and_decompress_variants(vars, pending_buffer, pending_buffer_size, consumed);
			RETURN_VALUE_IF(err, err);
			if (consumed > 0) {
				pending_buffer += consumed;
				pending_buffer_size -= consumed;
				err = MultiplayerSynchronizer::set_state(props, node, vars);
				RETURN_VALUE_IF(err, err);
			}
		}
	}
	return OK;
}

Error SceneReplicationInterface::on_replication_stop(Object *in_obj, Variant in_config) {
	Entity *node = Object::cast_to<Entity>(in_obj);
	RETURN_VALUE_IF(!node || in_config.get_type() != Variant::OBJECT, ERR_INVALID_PARAMETER);
	MultiplayerSynchronizer *sync = Object::cast_to<MultiplayerSynchronizer>(in_config.get_validated_object());
	RETURN_VALUE_IF_NULL(sync, ERR_INVALID_PARAMETER);
	sync->disconnect(SCENE_NAME(visibility_changed), member_callable(this, &SceneReplicationInterface::_visibility_changed));
	// Untrack synchronizer.
	const ObjectID oid = node->get_instance_id();
	const ObjectID sid = sync->get_instance_id();
	RETURN_VALUE_IF(!tracked_nodes.has(oid), ERR_INVALID_PARAMETER);
	TrackedNode &tobj = _track(oid);
	tobj.synchronizers.erase(sid);
	sync_nodes.erase(sid);
	for (KeyValue<int, PeerInfo> &E : peers_info) {
		E.value.sync_nodes.erase(sid);
		E.value.last_watch_usecs.erase(sid);
		if (sync->get_net_id() && uint32_t(E.key) == tobj.remote_peer) {
			E.value.recv_sync_ids.erase(sync->get_net_id());
		}
	}
	return OK;
}

void SceneReplicationInterface::_visibility_changed(int in_peer, ObjectID in_sid) {
	MultiplayerSynchronizer *sync = get_id_as<MultiplayerSynchronizer>(in_sid);
	RETURN_IF_NULL(sync); // Bug.
	Entity *node = sync->get_root_node();
	RETURN_IF_NULL(node); // Bug.
	const ObjectID oid = node->get_instance_id();
	if (spawned_nodes.has(oid) && in_peer != multiplayer->get_unique_id()) {
		_update_spawn_visibility(in_peer, oid);
	}
	_update_sync_visibility(in_peer, sync);
}

bool SceneReplicationInterface::is_rpc_visible(const ObjectID &in_oid_arg, int in_peer) const {
	if (!tracked_nodes.has(in_oid_arg)) {
		return true; // Untracked nodes are always visible to RPCs.
	}
	RETURN_VALUE_IF(in_peer < 0, false);
	const TrackedNode &tnode = tracked_nodes[in_oid_arg];
	if (tnode.synchronizers.is_empty()) {
		return true; // No synchronizers means no visibility restrictions.
	}
	if (tnode.remote_peer && uint32_t(in_peer) == tnode.remote_peer) {
		return true; // RPCs on spawned nodes are always visible to spawner.
	} else if (spawned_nodes.has(in_oid_arg)) {
		// It's a spawned node we control, this can be fast.
		if (in_peer) {
			return peers_info.has(in_peer) && peers_info[in_peer].spawn_nodes.has(in_oid_arg);
		} else {
			for (const KeyValue<int, PeerInfo> &E : peers_info) {
				if (!E.value.spawn_nodes.has(in_oid_arg)) {
					return false; // Not public.
				}
			}
			return true; // All peers have this node.
		}
	} else {
		// Cycle object synchronizers to check visibility.
		for (const ObjectID &sid : tnode.synchronizers) {
			MultiplayerSynchronizer *sync = get_id_as<MultiplayerSynchronizer>(sid);
			CONTINUE_IF(!sync);
			// RPC visibility is composed using OR when multiple synchronizers are present.
			// Note that we don't really care about authority here which may lead to unexpected
			// results when using multiple synchronizers to control the same node.
			if (sync->is_visible_to(in_peer)) {
				return true;
			}
		}
		return false; // Not visible.
	}
}

Error SceneReplicationInterface::_update_sync_visibility(int in_peer, MultiplayerSynchronizer *in_sync) {
	RETURN_VALUE_IF_NULL(in_sync, ERR_BUG);
	if (!_has_authority(in_sync) || in_peer == multiplayer->get_unique_id()) {
		return OK;
	}

	const ObjectID &sid = in_sync->get_instance_id();
	bool is_visible = in_sync->is_visible_to(in_peer);
	if (in_peer == 0) {
		for (KeyValue<int, PeerInfo> &E : peers_info) {
			// Might be visible to this specific peer.
			bool is_visible_to_peer = is_visible || in_sync->is_visible_to(E.key);
			if (is_visible_to_peer == E.value.sync_nodes.has(sid)) {
				continue;
			}
			if (is_visible_to_peer) {
				E.value.sync_nodes.insert(sid);
			} else {
				E.value.sync_nodes.erase(sid);
				E.value.last_watch_usecs.erase(sid);
			}
		}
		return OK;
	} else {
		RETURN_VALUE_IF(!peers_info.has(in_peer), ERR_INVALID_PARAMETER);
		if (is_visible == peers_info[in_peer].sync_nodes.has(sid)) {
			return OK;
		}
		if (is_visible) {
			peers_info[in_peer].sync_nodes.insert(sid);
		} else {
			peers_info[in_peer].sync_nodes.erase(sid);
			peers_info[in_peer].last_watch_usecs.erase(sid);
		}
		return OK;
	}
}

Error SceneReplicationInterface::_update_spawn_visibility(int in_peer, const ObjectID &in_oid_arg) {
	const TrackedNode *tnode = tracked_nodes.getptr(in_oid_arg);
	RETURN_VALUE_IF_NULL(tnode, ERR_BUG);
	MultiplayerSpawner *spawner = get_id_as<MultiplayerSpawner>(tnode->spawner);
	Entity *node = get_id_as<Entity>(in_oid_arg);
	RETURN_VALUE_IF_NULL(node, ERR_BUG);
	RETURN_VALUE_IF_NULL(spawner, ERR_BUG);
	RETURN_VALUE_IF(!_has_authority(spawner), ERR_BUG);
	RETURN_VALUE_IF(!tracked_nodes.has(in_oid_arg), ERR_BUG);
	const HashSet<ObjectID> synchronizers(tracked_nodes[in_oid_arg].synchronizers);
	bool is_visible = true;
	for (const ObjectID &sid : synchronizers) {
		MultiplayerSynchronizer *sync = get_id_as<MultiplayerSynchronizer>(sid);
		CONTINUE_IF(!sync);
		if (!_has_authority(sync)) {
			continue;
		}
		// Spawn visibility is composed using OR when multiple synchronizers are present.
		if (sync->is_visible_to(in_peer)) {
			is_visible = true;
			break;
		}
		is_visible = false;
	}
	// Spawn (and despawn) when needed.
	HashSet<int> to_spawn;
	HashSet<int> to_despawn;
	if (in_peer) {
		RETURN_VALUE_IF(!peers_info.has(in_peer), ERR_INVALID_PARAMETER);
		if (is_visible == peers_info[in_peer].spawn_nodes.has(in_oid_arg)) {
			return OK;
		}
		if (is_visible) {
			to_spawn.insert(in_peer);
		} else {
			to_despawn.insert(in_peer);
		}
	} else {
		// Check visibility for each peers.
		for (const KeyValue<int, PeerInfo> &E : peers_info) {
			if (is_visible) {
				// This is fast, since the object is visible to everyone, we don't need to check each peer.
				if (E.value.spawn_nodes.has(in_oid_arg)) {
					// Already spawned.
					continue;
				}
				to_spawn.insert(E.key);
			} else {
				// Need to check visibility for each peer.
				_update_spawn_visibility(E.key, in_oid_arg);
			}
		}
	}
	if (to_spawn.size()) {
		int len = 0;
		_make_spawn_packet(node, spawner, len);
		for (int pid : to_spawn) {
			CONTINUE_IF(!peers_info.has(pid));
			int path_id;
			multiplayer_cache->send_object_cache(spawner, pid, path_id);
			_send_raw(packet_cache.ptr(), len, pid, true);
			peers_info[pid].spawn_nodes.insert(in_oid_arg);
		}
	}
	if (to_despawn.size()) {
		int len = 0;
		_make_despawn_packet(node, len);
		for (int pid : to_despawn) {
			CONTINUE_IF(!peers_info.has(pid));
			peers_info[pid].spawn_nodes.erase(in_oid_arg);
			_send_raw(packet_cache.ptr(), len, pid, true);
		}
	}
	return OK;
}

Error SceneReplicationInterface::_send_raw(const uint8_t *in_buffer_arg, int in_size_arg, int in_peer, bool in_reliable) {
	RETURN_VALUE_IF(!in_buffer_arg || in_size_arg < 1, ERR_INVALID_PARAMETER);

	Ref<MultiplayerPeer> peer = multiplayer->get_multiplayer_peer();
	RETURN_VALUE_IF(peer.is_null(), ERR_UNCONFIGURED);
	peer->set_transfer_channel(0);
	peer->set_transfer_mode(in_reliable ? MultiplayerPeer::TRANSFER_MODE_RELIABLE : MultiplayerPeer::TRANSFER_MODE_UNRELIABLE);
	return multiplayer->send_command(in_peer, in_buffer_arg, in_size_arg);
}

Error SceneReplicationInterface::_make_spawn_packet(Entity *in_node_arg, MultiplayerSpawner *in_spawner, int &out_len_arg) {
	RETURN_VALUE_IF(!multiplayer || !in_node_arg || !in_spawner, ERR_BUG);

	const ObjectID oid = in_node_arg->get_instance_id();
	TrackedNode *tnode = tracked_nodes.getptr(oid);
	RETURN_VALUE_IF_NULL(tnode, ERR_INVALID_PARAMETER);

	if (tnode->net_id == 0) {
		// Ensure the node has an ID.
		tnode->net_id = ++last_net_id;
	}
	uint32_t nid = tnode->net_id;
	RETURN_VALUE_IF(!nid, ERR_UNCONFIGURED);

	// Prepare custom arg and scene_id
	uint8_t scene_id = in_spawner->find_spawnable_scene_index_from_object(oid);
	bool is_custom = scene_id == MultiplayerSpawner::INVALID_ID;
	Variant spawn_arg = in_spawner->get_spawn_argument(oid);
	int spawn_arg_size = 0;
	if (is_custom) {
		Error err = MultiplayerAPI::encode_and_compress_variant(spawn_arg, nullptr, spawn_arg_size, false);
		RETURN_VALUE_IF(err, err);
	}

	// Prepare spawn state.
	List<EntityPath> state_props;
	List<uint32_t> sync_ids;
	const HashSet<ObjectID> synchronizers(tnode->synchronizers);
	for (const ObjectID &sid : synchronizers) {
		MultiplayerSynchronizer *sync = get_id_as<MultiplayerSynchronizer>(sid);
		if (!_has_authority(sync)) {
			continue;
		}
		CONTINUE_IF(!sync);
		RETURN_VALUE_IF_NULL(sync->get_replication_config_ptr(), ERR_BUG);
		for (const EntityPath &prop : sync->get_replication_config_ptr()->get_spawn_properties()) {
			state_props.push_back(prop);
		}
		// Ensure the synchronizer has an ID.
		if (sync->get_net_id() == 0) {
			sync->set_net_id(++last_net_id);
		}
		sync_ids.push_back(sync->get_net_id());
	}
	int state_size = 0;
	Vector<Variant> state_vars;
	Vector<const Variant *> state_varp;
	if (state_props.size()) {
		Error err = MultiplayerSynchronizer::get_state(state_props, in_node_arg, state_vars, state_varp);
		RETURN_VALUE_IF_MSG(err != OK, err, "Unable to retrieve spawn state.");
		err = MultiplayerAPI::encode_and_compress_variants(state_varp.ptrw(), state_varp.size(), nullptr, state_size);
		RETURN_VALUE_IF_MSG(err != OK, err, "Unable to encode spawn state.");
	}

	// Encode scene ID, path ID, net ID, node name.
	int path_id = multiplayer_cache->make_object_cache(in_spawner);
	CharString cname = in_node_arg->get_name().string().utf8();
	int nlen = encode_cstring(cname.get_data(), nullptr);
	MAKE_ROOM(1 + 1 + 4 + 4 + 4 + 4 * sync_ids.size() + 4 + nlen + (is_custom ? 4 + spawn_arg_size : 0) + state_size);
	uint8_t *ptr = packet_cache.ptrw();
	ptr[0] = (uint8_t)SceneMultiplayer::NETWORK_COMMAND_SPAWN;
	ptr[1] = scene_id;
	int ofs = 2;
	ofs += encode_uint32(path_id, &ptr[ofs]);
	ofs += encode_uint32(nid, &ptr[ofs]);
	ofs += encode_uint32(sync_ids.size(), &ptr[ofs]);
	ofs += encode_uint32(nlen, &ptr[ofs]);
	for (uint32_t snid : sync_ids) {
		ofs += encode_uint32(snid, &ptr[ofs]);
	}
	ofs += encode_cstring(cname.get_data(), &ptr[ofs]);
	// Write args
	if (is_custom) {
		ofs += encode_uint32(spawn_arg_size, &ptr[ofs]);
		Error err = MultiplayerAPI::encode_and_compress_variant(spawn_arg, &ptr[ofs], spawn_arg_size, false);
		RETURN_VALUE_IF(err, err);
		ofs += spawn_arg_size;
	}
	// Write state.
	if (state_size) {
		Error err = MultiplayerAPI::encode_and_compress_variants(state_varp.ptrw(), state_varp.size(), &ptr[ofs], state_size);
		RETURN_VALUE_IF(err, err);
		ofs += state_size;
	}
	out_len_arg = ofs;
	return OK;
}

Error SceneReplicationInterface::_make_despawn_packet(Entity *in_node_arg, int &out_len_arg) {
	const ObjectID oid = in_node_arg->get_instance_id();
	const TrackedNode *tnode = tracked_nodes.getptr(oid);
	RETURN_VALUE_IF_NULL(tnode, ERR_INVALID_PARAMETER);
	MAKE_ROOM(5);
	uint8_t *ptr = packet_cache.ptrw();
	ptr[0] = (uint8_t)SceneMultiplayer::NETWORK_COMMAND_DESPAWN;
	int ofs = 1;
	uint32_t nid = tnode->net_id;
	ofs += encode_uint32(nid, &ptr[ofs]);
	out_len_arg = ofs;
	return OK;
}

Error SceneReplicationInterface::on_spawn_receive(int in_from, const uint8_t *in_buffer_arg, int in_buffer_len) {
	RETURN_VALUE_IF_MSG(in_buffer_len < 18, ERR_INVALID_DATA, "Invalid spawn packet received");
	int ofs = 1; // The spawn/despawn command.
	uint8_t scene_id = in_buffer_arg[ofs];
	ofs += 1;
	uint32_t node_target = decode_uint32(&in_buffer_arg[ofs]);
	ofs += 4;
	MultiplayerSpawner *spawner = Object::cast_to<MultiplayerSpawner>(multiplayer_cache->get_cached_object(in_from, node_target));
	RETURN_VALUE_IF_NULL(spawner, ERR_DOES_NOT_EXIST);
	RETURN_VALUE_IF(in_from != spawner->get_multiplayer_authority(), ERR_UNAUTHORIZED);

	uint32_t net_id = decode_uint32(&in_buffer_arg[ofs]);
	ofs += 4;
	uint32_t sync_len = decode_uint32(&in_buffer_arg[ofs]);
	ofs += 4;
	uint32_t name_len = decode_uint32(&in_buffer_arg[ofs]);
	ofs += 4;
	RETURN_VALUE_IF_MSG(name_len + (sync_len * 4) > uint32_t(in_buffer_len - ofs), ERR_INVALID_DATA, vformat("Invalid spawn packet size: %d, wants: %d", in_buffer_len, ofs + name_len + (sync_len * 4)));
	List<uint32_t> sync_ids;
	for (uint32_t i = 0; i < sync_len; i++) {
		sync_ids.push_back(decode_uint32(&in_buffer_arg[ofs]));
		ofs += 4;
	}
	RETURN_VALUE_IF_MSG(name_len < 1, ERR_INVALID_DATA, "Zero spawn name size.");

	// We need to make sure no trickery happens here, but we want to allow autogenerated ("@") node names.
	const String name = String::utf8((const char *)&in_buffer_arg[ofs], name_len);
	RETURN_VALUE_IF_MSG(name.validate_node_name() != name, ERR_INVALID_DATA, vformat("Invalid node name received: '%s'. Make sure to add nodes via 'add_child(node, true)' remotely.", name));
	ofs += name_len;

	// Check that we can spawn.
	Entity *parent = spawner->get_entity_or_null(spawner->get_spawn_path());
	RETURN_VALUE_IF_NULL(parent, ERR_UNCONFIGURED);
	RETURN_VALUE_IF(parent->has_entity(name), ERR_INVALID_DATA);

	Entity *node = nullptr;
	if (scene_id == MultiplayerSpawner::INVALID_ID) {
		// Custom spawn.
		RETURN_VALUE_IF(in_buffer_len - ofs < 4, ERR_INVALID_DATA);
		uint32_t arg_size = decode_uint32(&in_buffer_arg[ofs]);
		ofs += 4;
		RETURN_VALUE_IF(arg_size > uint32_t(in_buffer_len - ofs), ERR_INVALID_DATA);
		Variant v;
		Error err = MultiplayerAPI::decode_and_decompress_variant(v, &in_buffer_arg[ofs], arg_size, nullptr, false);
		RETURN_VALUE_IF(err != OK, err);
		ofs += arg_size;
		node = spawner->instantiate_custom(v);
	} else {
		// Scene based spawn.
		node = spawner->instantiate_scene(scene_id);
	}
	RETURN_VALUE_IF_NULL(node, ERR_UNAUTHORIZED);
	node->set_name(name);

	// Add and track remote
	RETURN_VALUE_IF(!peers_info.has(in_from), ERR_UNAVAILABLE);
	RETURN_VALUE_IF(peers_info[in_from].recv_nodes.has(net_id), ERR_ALREADY_IN_USE);
	ObjectID oid = node->get_instance_id();
	TrackedNode &tobj = _track(oid);
	tobj.spawner = spawner->get_instance_id();
	tobj.net_id = net_id;
	tobj.remote_peer = in_from;
	peers_info[in_from].recv_nodes[net_id] = oid;

	// The initial state will be applied during the sync config (i.e. before _start).
	pending_spawn = node->get_instance_id();
	pending_spawn_remote = in_from;
	pending_buffer_size = in_buffer_len - ofs;
	pending_buffer = pending_buffer_size > 0 ? &in_buffer_arg[ofs] : nullptr;
	pending_sync_net_ids = sync_ids;

	parent->add_child(node);
	spawner->emit_signal(CACHED_NAME("spawned"), node);

	pending_spawn = ObjectID();
	pending_spawn_remote = 0;
	pending_buffer = nullptr;
	pending_buffer_size = 0;
	if (pending_sync_net_ids.size()) {
		pending_sync_net_ids.clear();
		RETURN_VALUE_AFTER_ERROR(ERR_INVALID_DATA); // Should have been consumed.
	}
	return OK;
}

Error SceneReplicationInterface::on_despawn_receive(int in_from, const uint8_t *in_buffer_arg, int in_buffer_len) {
	RETURN_VALUE_IF_MSG(in_buffer_len < 5, ERR_INVALID_DATA, "Invalid spawn packet received");
	int ofs = 1; // The spawn/despawn command.
	uint32_t net_id = decode_uint32(&in_buffer_arg[ofs]);
	ofs += 4;

	// Untrack remote
	RETURN_VALUE_IF(!peers_info.has(in_from), ERR_UNAUTHORIZED);
	PeerInfo &pinfo = peers_info[in_from];
	RETURN_VALUE_IF(!pinfo.recv_nodes.has(net_id), ERR_UNAUTHORIZED);
	Entity *node = get_id_as<Entity>(pinfo.recv_nodes[net_id]);
	RETURN_VALUE_IF_NULL(node, ERR_BUG);
	pinfo.recv_nodes.erase(net_id);

	const ObjectID oid = node->get_instance_id();
	RETURN_VALUE_IF(!tracked_nodes.has(oid), ERR_BUG);
	MultiplayerSpawner *spawner = get_id_as<MultiplayerSpawner>(tracked_nodes[oid].spawner);
	RETURN_VALUE_IF_NULL(spawner, ERR_DOES_NOT_EXIST);
	RETURN_VALUE_IF(in_from != spawner->get_multiplayer_authority(), ERR_UNAUTHORIZED);

	if (node->get_parent() != nullptr) {
		node->get_parent()->remove_child(node);
	}
	node->queue_destroy();
	spawner->emit_signal(CACHED_NAME("despawned"), node);

	return OK;
}

bool SceneReplicationInterface::_verify_synchronizer(int in_peer, MultiplayerSynchronizer *in_sync, uint32_t &out_net_id) {
	out_net_id = in_sync->get_net_id();
	if (out_net_id == 0 || (out_net_id & 0x80000000)) {
		int path_id = 0;
		bool verified = multiplayer_cache->send_object_cache(in_sync, in_peer, path_id);
		RETURN_VALUE_IF_MSG(path_id < 0, false, "This should never happen!");
		if (out_net_id == 0) {
			// First time path based ID.
			out_net_id = path_id | 0x80000000;
			in_sync->set_net_id(out_net_id | 0x80000000);
		}
		return verified;
	}
	return true;
}

MultiplayerSynchronizer *SceneReplicationInterface::_find_synchronizer(int in_peer, uint32_t in_net_id) {
	MultiplayerSynchronizer *sync = nullptr;
	if (in_net_id & 0x80000000) {
		sync = Object::cast_to<MultiplayerSynchronizer>(multiplayer_cache->get_cached_object(in_peer, in_net_id & 0x7FFFFFFF));
	} else if (peers_info[in_peer].recv_sync_ids.has(in_net_id)) {
		const ObjectID &sid = peers_info[in_peer].recv_sync_ids[in_net_id];
		sync = get_id_as<MultiplayerSynchronizer>(sid);
	}
	return sync;
}

void SceneReplicationInterface::_send_delta(int in_peer, const HashSet<ObjectID> &in_synchronizers, uint64_t in_usec, const HashMap<ObjectID, uint64_t> &in_last_watch_usecs) {
	MAKE_ROOM(/* header */ 1 + /* element */ 4 + 8 + 4 + delta_mtu);
	uint8_t *ptr = packet_cache.ptrw();
	ptr[0] = SceneMultiplayer::NETWORK_COMMAND_SYNC | (1 << SceneMultiplayer::CMD_FLAG_0_SHIFT);
	int ofs = 1;
	for (const ObjectID &oid : in_synchronizers) {
		MultiplayerSynchronizer *sync = get_id_as<MultiplayerSynchronizer>(oid);
		CONTINUE_IF(!sync || !sync->get_replication_config_ptr() || !_has_authority(sync));
		uint32_t net_id;
		if (!_verify_synchronizer(in_peer, sync, net_id)) {
			continue;
		}
		uint64_t last_usec = in_last_watch_usecs.has(oid) ? in_last_watch_usecs[oid] : 0;
		uint64_t indexes;
		List<Variant> delta = sync->get_delta_state(in_usec, last_usec, indexes);

		if (!delta.size()) {
			continue; // Nothing to update.
		}

		Vector<const Variant *> varp;
		varp.resize(delta.size());
		const Variant **vptr = varp.ptrw();
		int i = 0;
		for (const Variant &v : delta) {
			vptr[i] = &v;
			i++;
		}
		int size;
		Error err = MultiplayerAPI::encode_and_compress_variants(vptr, varp.size(), nullptr, size);
		CONTINUE_IF_MSG(err != OK, "Unable to encode delta state.");

		CONTINUE_IF_MSG(size > delta_mtu, vformat("Synchronizer delta bigger than MTU will not be sent (%d > %d): %s", size, delta_mtu, sync->get_path()));

		if (ofs + 4 + 8 + 4 + size > delta_mtu) {
			// Send what we got, and reset write.
			_send_raw(packet_cache.ptr(), ofs, in_peer, true);
			ofs = 1;
		}
		if (size) {
			ofs += encode_uint32(sync->get_net_id(), &ptr[ofs]);
			ofs += encode_uint64(indexes, &ptr[ofs]);
			ofs += encode_uint32(size, &ptr[ofs]);
			MultiplayerAPI::encode_and_compress_variants(vptr, varp.size(), &ptr[ofs], size);
			ofs += size;
		}
#ifdef DEBUG_ENABLED
		_profile_node_data("delta_out", oid, size);
#endif
		peers_info[in_peer].last_watch_usecs[oid] = in_usec;
	}
	if (ofs > 1) {
		// Got some left over to send.
		_send_raw(packet_cache.ptr(), ofs, in_peer, true);
	}
}

Error SceneReplicationInterface::on_delta_receive(int in_from, const uint8_t *in_buffer_arg, int in_buffer_len) {
	int ofs = 1;
	while (ofs + 4 + 8 + 4 < in_buffer_len) {
		uint32_t net_id = decode_uint32(&in_buffer_arg[ofs]);
		ofs += 4;
		uint64_t indexes = decode_uint64(&in_buffer_arg[ofs]);
		ofs += 8;
		uint32_t size = decode_uint32(&in_buffer_arg[ofs]);
		ofs += 4;
		RETURN_VALUE_IF(size > uint32_t(in_buffer_len - ofs), ERR_INVALID_DATA);
		MultiplayerSynchronizer *sync = _find_synchronizer(in_from, net_id);
		Entity *node = sync ? sync->get_root_node() : nullptr;
		if (!sync || sync->get_multiplayer_authority() != in_from || !node) {
			ofs += size;
			CONTINUE_IF_MSG(true, "Ignoring delta for non-authority or invalid synchronizer.");
		}
		List<EntityPath> props = sync->get_delta_properties(indexes);
		RETURN_VALUE_IF(props.is_empty(), ERR_INVALID_DATA);
		Vector<Variant> vars;
		vars.resize(props.size());
		int consumed = 0;
		Error err = MultiplayerAPI::decode_and_decompress_variants(vars, in_buffer_arg + ofs, size, consumed);
		RETURN_VALUE_IF(err != OK, err);
		RETURN_VALUE_IF(uint32_t(consumed) != size, ERR_INVALID_DATA);
		err = MultiplayerSynchronizer::set_state(props, node, vars);
		RETURN_VALUE_IF(err != OK, err);
		ofs += size;
		sync->emit_signal(CACHED_NAME("delta_synchronized"));
#ifdef DEBUG_ENABLED
		_profile_node_data("delta_in", sync->get_instance_id(), size);
#endif
	}
	return OK;
}

void SceneReplicationInterface::_send_sync(int in_peer, const HashSet<ObjectID> &in_synchronizers, uint16_t in_sync_net_time, uint64_t in_usec) {
	MAKE_ROOM(/* header */ 3 + /* element */ 4 + 4 + sync_mtu);
	uint8_t *ptr = packet_cache.ptrw();
	ptr[0] = SceneMultiplayer::NETWORK_COMMAND_SYNC;
	int ofs = 1;
	ofs += encode_uint16(in_sync_net_time, &ptr[1]);
	// Can only send updates for already notified nodes.
	// This is a lazy implementation, we could optimize much more here with by grouping by replication config.
	for (const ObjectID &oid : in_synchronizers) {
		MultiplayerSynchronizer *sync = get_id_as<MultiplayerSynchronizer>(oid);
		CONTINUE_IF(!sync || !sync->get_replication_config_ptr() || !_has_authority(sync));
		if (!sync->update_outbound_sync_time(in_usec)) {
			continue; // nothing to sync.
		}

		Entity *node = sync->get_root_node();
		CONTINUE_IF(!node);
		uint32_t net_id = sync->get_net_id();
		if (!_verify_synchronizer(in_peer, sync, net_id)) {
			// The path based sync is not yet confirmed, skipping.
			continue;
		}
		int size;
		Vector<Variant> vars;
		Vector<const Variant *> varp;
		const List<EntityPath> props(sync->get_replication_config_ptr()->get_sync_properties());
		Error err = MultiplayerSynchronizer::get_state(props, node, vars, varp);
		CONTINUE_IF_MSG(err != OK, "Unable to retrieve sync state.");
		err = MultiplayerAPI::encode_and_compress_variants(varp.ptrw(), varp.size(), nullptr, size);
		CONTINUE_IF_MSG(err != OK, "Unable to encode sync state.");
		// TODO Handle single state above MTU.
		CONTINUE_IF_MSG(size > sync_mtu, vformat("Entity states bigger than MTU will not be sent (%d > %d): %s", size, sync_mtu, node->get_path()));
		if (ofs + 4 + 4 + size > sync_mtu) {
			// Send what we got, and reset write.
			_send_raw(packet_cache.ptr(), ofs, in_peer, false);
			ofs = 3;
		}
		if (size) {
			ofs += encode_uint32(sync->get_net_id(), &ptr[ofs]);
			ofs += encode_uint32(size, &ptr[ofs]);
			MultiplayerAPI::encode_and_compress_variants(varp.ptrw(), varp.size(), &ptr[ofs], size);
			ofs += size;
		}
#ifdef DEBUG_ENABLED
		_profile_node_data("sync_out", oid, size);
#endif
	}
	if (ofs > 3) {
		// Got some left over to send.
		_send_raw(packet_cache.ptr(), ofs, in_peer, false);
	}
}

Error SceneReplicationInterface::on_sync_receive(int in_from, const uint8_t *in_buffer_arg, int in_buffer_len) {
	RETURN_VALUE_IF_MSG(in_buffer_len < 11, ERR_INVALID_DATA, "Invalid sync packet received");
	bool is_delta = (in_buffer_arg[0] & (1 << SceneMultiplayer::CMD_FLAG_0_SHIFT)) != 0;
	if (is_delta) {
		return on_delta_receive(in_from, in_buffer_arg, in_buffer_len);
	}
	uint16_t time = decode_uint16(&in_buffer_arg[1]);
	int ofs = 3;
	while (ofs + 8 < in_buffer_len) {
		uint32_t net_id = decode_uint32(&in_buffer_arg[ofs]);
		ofs += 4;
		uint32_t size = decode_uint32(&in_buffer_arg[ofs]);
		ofs += 4;
		RETURN_VALUE_IF(size > uint32_t(in_buffer_len - ofs), ERR_INVALID_DATA);
		MultiplayerSynchronizer *sync = _find_synchronizer(in_from, net_id);
		if (!sync) {
			// Not received yet.
			ofs += size;
			continue;
		}
		Entity *node = sync->get_root_node();
		if (sync->get_multiplayer_authority() != in_from || !node) {
			// Not valid for me.
			ofs += size;
			CONTINUE_IF_MSG(true, "Ignoring sync data from non-authority or for missing node.");
		}
		if (!sync->update_inbound_sync_time(time)) {
			// State is too old.
			ofs += size;
			continue;
		}
		const List<EntityPath> props(sync->get_replication_config_ptr()->get_sync_properties());
		Vector<Variant> vars;
		vars.resize(props.size());
		int consumed;
		Error err = MultiplayerAPI::decode_and_decompress_variants(vars, &in_buffer_arg[ofs], size, consumed);
		RETURN_VALUE_IF(err, err);
		err = MultiplayerSynchronizer::set_state(props, node, vars);
		RETURN_VALUE_IF(err, err);
		ofs += size;
		sync->emit_signal(CACHED_NAME("synchronized"));
#ifdef DEBUG_ENABLED
		_profile_node_data("sync_in", sync->get_instance_id(), size);
#endif
	}
	return OK;
}

void SceneReplicationInterface::set_max_sync_packet_size(int in_size_arg) {
	RETURN_IF_MSG(in_size_arg < 128, "Sync maximum packet size must be at least 128 bytes.");
	sync_mtu = in_size_arg;
}

int SceneReplicationInterface::get_max_sync_packet_size() const {
	return sync_mtu;
}

void SceneReplicationInterface::set_max_delta_packet_size(int in_size_arg) {
	RETURN_IF_MSG(in_size_arg < 128, "Sync maximum packet size must be at least 128 bytes.");
	delta_mtu = in_size_arg;
}

int SceneReplicationInterface::get_max_delta_packet_size() const {
	return delta_mtu;
}
