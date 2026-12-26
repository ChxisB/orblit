/**************************************************************************/
/*  scene_multiplayer.cpp                                                 */

#include "scene_multiplayer.h"

#include "core/debugger/engine_debugger.h"
#include "core/io/marshalls.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"

#ifdef DEBUG_ENABLED
_FORCE_INLINE_ void SceneMultiplayer::_profile_bandwidth(const String &in_what, int in_value) {
	if (EngineDebugger::is_profiling("multiplayer:bandwidth")) {
		Array values = {
			in_what,
			OS::get_singleton()->get_ticks_msec(),
			in_value
		};
		EngineDebugger::profiler_add_frame_data("multiplayer:bandwidth", values);
	}
}
#endif

void SceneMultiplayer::_update_status() {
	MultiplayerPeer::ConnectionStatus status = multiplayer_peer.is_valid() ? multiplayer_peer->get_connection_status() : MultiplayerPeer::CONNECTION_DISCONNECTED;
	if (last_connection_status != status) {
		if (status == MultiplayerPeer::CONNECTION_DISCONNECTED) {
			if (last_connection_status == MultiplayerPeer::CONNECTION_CONNECTING) {
				emit_signal(CACHED_NAME("connection_failed"));
			} else {
				emit_signal(CACHED_NAME("server_disconnected"));
			}
			clear();
		}
		last_connection_status = status;
	}
}

Error SceneMultiplayer::poll() {
	_update_status();
	if (last_connection_status == MultiplayerPeer::CONNECTION_DISCONNECTED) {
		return OK;
	}

	// A signal below can take the peer away, and the peer must outlive its own poll.
	const Ref<MultiplayerPeer> polled_peer = multiplayer_peer;
	polled_peer->poll();

	_update_status();
	if (last_connection_status != MultiplayerPeer::CONNECTION_CONNECTED) {
		// We might be still connecting, or polling might have resulted in a disconnection.
		return OK;
	}

	while (multiplayer_peer == polled_peer && multiplayer_peer->get_available_packet_count()) {
		int sender = multiplayer_peer->get_packet_peer();
		const uint8_t *packet;
		int len;

		int channel = multiplayer_peer->get_packet_channel();
		MultiplayerPeer::TransferMode mode = multiplayer_peer->get_packet_mode();

		Error err = multiplayer_peer->get_packet(&packet, len);
		RETURN_VALUE_IF_MSG(err != OK, err, vformat("Error getting packet! %d", err));

#ifdef DEBUG_ENABLED
		_profile_bandwidth("in", len);
#endif

		if (pending_peers.has(sender)) {
			CONTINUE_IF(len < 2 || (packet[0] & CMD_MASK) != NETWORK_COMMAND_SYS || packet[1] != SYS_COMMAND_AUTH);
			// Auth message.
			PackedByteArray pba;
			pba.resize(len - 2);
			if (pba.size()) {
				memcpy(pba.ptrw(), &packet[2], len - 2);
				// User callback
				const Variant sv = sender;
				const Variant pbav = pba;
				const Variant *argv[2] = { &sv, &pbav };
				Variant ret;
				Callable::CallError ce;
				auth_callback.callp(argv, 2, ret, ce);
				CONTINUE_IF_MSG(ce.error != Callable::CallError::CALL_OK, "Failed to call authentication callback");
			} else {
				// Remote complete notification.
				pending_peers[sender].remote = true;
				if (pending_peers[sender].local) {
					pending_peers.erase(sender);
					_admit_peer(sender);
				}
			}
			continue; // Auth in progress.
		}

		CONTINUE_IF(!connected_peers.has(sender));

		if (len && (packet[0] & CMD_MASK) == NETWORK_COMMAND_SYS) {
			// Sys messages are processed separately since they might call _process_packet themselves.
			if (len > 1 && packet[1] == SYS_COMMAND_AUTH) {
				CONTINUE_IF(len != 2);
				// If we are here, we already admitted the peer locally, and this is just a confirmation packet.
				continue;
			}

			_process_sys(sender, packet, len, mode, channel);
		} else {
			remote_sender_id = sender;
			_process_packet(sender, packet, len);
			remote_sender_id = 0;
		}

		_update_status();
		if (last_connection_status != MultiplayerPeer::CONNECTION_CONNECTED) { // It's possible that processing a packet might have resulted in a disconnection, so check here.
			return OK;
		}
	}
	if (pending_peers.size() && auth_timeout) {
		HashSet<int> to_drop;
		uint64_t time = OS::get_singleton()->get_ticks_msec();
		for (const KeyValue<int, PendingPeer> &pending : pending_peers) {
			if (pending.value.time + auth_timeout <= time) {
				multiplayer_peer->disconnect_peer(pending.key);
				to_drop.insert(pending.key);
			}
		}
		for (const int &P : to_drop) {
			// Each signal might trigger a disconnection.
			pending_peers.erase(P);
			emit_signal(CACHED_NAME("peer_authentication_failed"), P);
		}
	}

	_update_status();
	if (last_connection_status != MultiplayerPeer::CONNECTION_CONNECTED) { // Signals might have triggered disconnection.
		return OK;
	}

	replicator->on_network_process();
	return OK;
}

void SceneMultiplayer::clear() {
	last_connection_status = MultiplayerPeer::CONNECTION_DISCONNECTED;
	pending_peers.clear();
	connected_peers.clear();
	packet_cache.clear();
	replicator->on_reset();
	cache->clear();
	relay_buffer->clear();
}

void SceneMultiplayer::set_root_path(const EntityPath &in_path) {
	RETURN_IF_MSG(!in_path.is_absolute() && !in_path.is_empty(), "SceneMultiplayer root path must be absolute.");
	root_path = in_path;
}

EntityPath SceneMultiplayer::get_root_path() const {
	return root_path;
}

void SceneMultiplayer::set_multiplayer_peer(const Ref<MultiplayerPeer> &in_peer) {
	if (in_peer == multiplayer_peer) {
		return; // Nothing to do
	}

	RETURN_IF_MSG(in_peer.is_valid() && in_peer->get_connection_status() == MultiplayerPeer::CONNECTION_DISCONNECTED,
			"Supplied MultiplayerPeer must be connecting or connected.");

	if (multiplayer_peer.is_valid()) {
		multiplayer_peer->disconnect("peer_connected", member_callable(this, &SceneMultiplayer::_add_peer));
		multiplayer_peer->disconnect("peer_disconnected", member_callable(this, &SceneMultiplayer::_del_peer));
		clear();
	}

	multiplayer_peer = in_peer;

	if (multiplayer_peer.is_valid()) {
		multiplayer_peer->connect("peer_connected", member_callable(this, &SceneMultiplayer::_add_peer));
		multiplayer_peer->connect("peer_disconnected", member_callable(this, &SceneMultiplayer::_del_peer));
	}
	_update_status();
}

Ref<MultiplayerPeer> SceneMultiplayer::get_multiplayer_peer() {
	return multiplayer_peer;
}

void SceneMultiplayer::_process_packet(int in_from, const uint8_t *in_packet, int in_packet_len) {
	RETURN_IF_MSG(root_path.is_empty(), "Multiplayer root was not initialized. If you are using custom multiplayer, remember to set the root path via SceneMultiplayer.set_root_path before using it.");
	RETURN_IF_MSG(in_packet_len < 1, "Invalid packet received. Size too small.");

	// Extract the `packet_type` from the LSB three bits:
	uint8_t packet_type = in_packet[0] & CMD_MASK;

	switch (packet_type) {
		case NETWORK_COMMAND_SIMPLIFY_PATH: {
			cache->process_simplify_path(in_from, in_packet, in_packet_len);
		} break;

		case NETWORK_COMMAND_CONFIRM_PATH: {
			cache->process_confirm_path(in_from, in_packet, in_packet_len);
		} break;

		case NETWORK_COMMAND_REMOTE_CALL: {
			rpc->process_rpc(in_from, in_packet, in_packet_len);
		} break;

		case NETWORK_COMMAND_RAW: {
			_process_raw(in_from, in_packet, in_packet_len);
		} break;
		case NETWORK_COMMAND_SPAWN: {
			replicator->on_spawn_receive(in_from, in_packet, in_packet_len);
		} break;
		case NETWORK_COMMAND_DESPAWN: {
			replicator->on_despawn_receive(in_from, in_packet, in_packet_len);
		} break;
		case NETWORK_COMMAND_SYNC: {
			replicator->on_sync_receive(in_from, in_packet, in_packet_len);
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG("Invalid network command from " + itos(in_from));
		} break;
	}
}

#ifdef DEBUG_ENABLED
_FORCE_INLINE_ Error SceneMultiplayer::_send(const uint8_t *in_packet, int in_packet_len) {
	_profile_bandwidth("out", in_packet_len);
	return multiplayer_peer->put_packet(in_packet, in_packet_len);
}
#endif

Error SceneMultiplayer::send_command(int in_to, const uint8_t *in_packet, int in_packet_len) {
	if (server_relay && get_unique_id() != 1 && in_to != 1 && multiplayer_peer->is_server_relay_supported()) {
		// Send relay packet.
		relay_buffer->seek(0);
		relay_buffer->put_u8(NETWORK_COMMAND_SYS);
		relay_buffer->put_u8(SYS_COMMAND_RELAY);
		relay_buffer->put_32(in_to); // Set the destination.
		relay_buffer->put_data(in_packet, in_packet_len);
		multiplayer_peer->set_target_peer(1);
		const Vector<uint8_t> data = relay_buffer->get_data_array();
		return _send(data.ptr(), relay_buffer->get_position());
	}
	if (in_to > 0) {
		RETURN_VALUE_IF(!connected_peers.has(in_to), ERR_BUG);
		multiplayer_peer->set_target_peer(in_to);
		return _send(in_packet, in_packet_len);
	} else {
		for (const int &pid : connected_peers) {
			if (in_to && pid == -in_to) {
				continue;
			}
			multiplayer_peer->set_target_peer(pid);
			_send(in_packet, in_packet_len);
		}
		return OK;
	}
}

void SceneMultiplayer::_process_sys(int in_from, const uint8_t *in_packet, int in_packet_len, MultiplayerPeer::TransferMode in_mode, int in_channel) {
	RETURN_IF_MSG(in_packet_len < SYS_CMD_SIZE, "Invalid packet received. Size too small.");
	uint8_t sys_cmd_type = in_packet[1];
	int32_t peer = int32_t(decode_uint32(&in_packet[2]));
	switch (sys_cmd_type) {
		case SYS_COMMAND_ADD_PEER: {
			RETURN_IF(!server_relay || !multiplayer_peer->is_server_relay_supported() || get_unique_id() == 1 || in_from != 1);
			_admit_peer(peer); // Relayed peers are automatically accepted.
		} break;
		case SYS_COMMAND_DEL_PEER: {
			RETURN_IF(!server_relay || !multiplayer_peer->is_server_relay_supported() || get_unique_id() == 1 || in_from != 1);
			_del_peer(peer);
		} break;
		case SYS_COMMAND_RELAY: {
			RETURN_IF(!server_relay || !multiplayer_peer->is_server_relay_supported());
			RETURN_IF(in_packet_len < SYS_CMD_SIZE + 1);
			const uint8_t *packet = in_packet + SYS_CMD_SIZE;
			int len = in_packet_len - SYS_CMD_SIZE;
			bool should_process = false;
			if (get_unique_id() == 1) { // I am the server.
				// The requested target might have disconnected while the packet was in transit.
				if (unlikely(peer > 0 && !connected_peers.has(peer))) {
					return;
				}
				// Send relay packet.
				relay_buffer->seek(0);
				relay_buffer->put_u8(NETWORK_COMMAND_SYS);
				relay_buffer->put_u8(SYS_COMMAND_RELAY);
				relay_buffer->put_32(in_from); // Set the source.
				relay_buffer->put_data(packet, len);
				const Vector<uint8_t> data = relay_buffer->get_data_array();
				multiplayer_peer->set_transfer_mode(in_mode);
				multiplayer_peer->set_transfer_channel(in_channel);
				if (peer > 0) {
					// Single destination.
					multiplayer_peer->set_target_peer(peer);
					_send(data.ptr(), relay_buffer->get_position());
				} else {
					// Multiple destinations.
					for (const int &P : connected_peers) {
						// Not to sender, nor excluded.
						if (P == in_from || P == -peer) {
							continue;
						}
						multiplayer_peer->set_target_peer(P);
						_send(data.ptr(), relay_buffer->get_position());
					}
					if (peer != -1) {
						// The server is one of the targets, process the packet with sender as source.
						should_process = true;
						peer = in_from;
					}
				}
			} else {
				RETURN_IF(in_from != 1); // Bug.
				should_process = true;
			}
			if (should_process) {
				remote_sender_id = peer;
				_process_packet(peer, packet, len);
				remote_sender_id = 0;
			}
		} break;
		default: {
			RETURN_AFTER_ERROR();
		}
	}
}

void SceneMultiplayer::_add_peer(int in_id_arg) {
	if (auth_callback.is_valid()) {
		pending_peers[in_id_arg] = PendingPeer();
		pending_peers[in_id_arg].time = OS::get_singleton()->get_ticks_msec();
		emit_signal(CACHED_NAME("peer_authenticating"), in_id_arg);
		return;
	} else {
		_admit_peer(in_id_arg);
	}
}

void SceneMultiplayer::_admit_peer(int in_id_arg) {
	if (server_relay && get_unique_id() == 1 && multiplayer_peer->is_server_relay_supported()) {
		// Notify others of connection, and send connected peers to newly connected one.
		uint8_t buf[SYS_CMD_SIZE];
		buf[0] = NETWORK_COMMAND_SYS;
		buf[1] = SYS_COMMAND_ADD_PEER;
		multiplayer_peer->set_transfer_channel(0);
		multiplayer_peer->set_transfer_mode(MultiplayerPeer::TRANSFER_MODE_RELIABLE);
		for (const int &P : connected_peers) {
			// Send new peer to already connected.
			encode_uint32(in_id_arg, &buf[2]);
			multiplayer_peer->set_target_peer(P);
			_send(buf, sizeof(buf));
			// Send already connected to new peer.
			encode_uint32(P, &buf[2]);
			multiplayer_peer->set_target_peer(in_id_arg);
			_send(buf, sizeof(buf));
		}
	}

	connected_peers.insert(in_id_arg);
	cache->on_peer_change(in_id_arg, true);
	replicator->on_peer_change(in_id_arg, true);
	if (in_id_arg == 1) {
		emit_signal(CACHED_NAME("connected_to_server"));
	}
	emit_signal(CACHED_NAME("peer_connected"), in_id_arg);
}

void SceneMultiplayer::_del_peer(int in_id_arg) {
	if (pending_peers.has(in_id_arg)) {
		pending_peers.erase(in_id_arg);
		emit_signal(CACHED_NAME("peer_authentication_failed"), in_id_arg);
		return;
	} else if (!connected_peers.has(in_id_arg)) {
		return;
	}

	if (server_relay && get_unique_id() == 1 && multiplayer_peer->is_server_relay_supported()) {
		// Notify others of disconnection.
		uint8_t buf[SYS_CMD_SIZE];
		buf[0] = NETWORK_COMMAND_SYS;
		buf[1] = SYS_COMMAND_DEL_PEER;
		multiplayer_peer->set_transfer_channel(0);
		multiplayer_peer->set_transfer_mode(MultiplayerPeer::TRANSFER_MODE_RELIABLE);
		encode_uint32(in_id_arg, &buf[2]);
		for (const int &P : connected_peers) {
			if (P == in_id_arg) {
				continue;
			}
			multiplayer_peer->set_target_peer(P);
			_send(buf, sizeof(buf));
		}
	}

	replicator->on_peer_change(in_id_arg, false);
	cache->on_peer_change(in_id_arg, false);
	connected_peers.erase(in_id_arg);
	emit_signal(CACHED_NAME("peer_disconnected"), in_id_arg);
}

void SceneMultiplayer::disconnect_peer(int in_id_arg) {
	RETURN_IF(multiplayer_peer.is_null() || multiplayer_peer->get_connection_status() != MultiplayerPeer::CONNECTION_CONNECTED);
	// Block signals to avoid emitting peer_disconnected.
	bool blocking = is_blocking_signals();
	set_block_signals(true);
	_del_peer(in_id_arg);
	set_block_signals(blocking);
	multiplayer_peer->disconnect_peer(in_id_arg);
}

Error SceneMultiplayer::send_bytes(Vector<uint8_t> in_data_arg, int in_to, MultiplayerPeer::TransferMode in_mode, int in_channel) {
	RETURN_VALUE_IF_MSG(in_data_arg.is_empty(), ERR_INVALID_DATA, "Trying to send an empty raw packet.");
	RETURN_VALUE_IF_MSG(multiplayer_peer.is_null(), ERR_UNCONFIGURED, "Trying to send a raw packet while no multiplayer peer is active.");
	RETURN_VALUE_IF_MSG(multiplayer_peer->get_connection_status() != MultiplayerPeer::CONNECTION_CONNECTED, ERR_UNCONFIGURED, "Trying to send a raw packet via a multiplayer peer which is not connected.");

	if (packet_cache.size() < in_data_arg.size() + 1) {
		packet_cache.resize(in_data_arg.size() + 1);
	}

	const uint8_t *r = in_data_arg.ptr();
	packet_cache.write[0] = NETWORK_COMMAND_RAW;
	memcpy(&packet_cache.write[1], &r[0], in_data_arg.size());

	multiplayer_peer->set_transfer_channel(in_channel);
	multiplayer_peer->set_transfer_mode(in_mode);
	return send_command(in_to, packet_cache.ptr(), in_data_arg.size() + 1);
}

Error SceneMultiplayer::send_auth(int in_to, Vector<uint8_t> in_data_arg) {
	RETURN_VALUE_IF(multiplayer_peer.is_null() || multiplayer_peer->get_connection_status() != MultiplayerPeer::CONNECTION_CONNECTED, ERR_UNCONFIGURED);
	RETURN_VALUE_IF(!pending_peers.has(in_to), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(in_data_arg.is_empty(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_MSG(pending_peers[in_to].local, ERR_FILE_CANT_WRITE, "The authentication session was previously marked as completed, no more authentication data can be sent.");
	RETURN_VALUE_IF_MSG(pending_peers[in_to].remote, ERR_FILE_CANT_WRITE, "The remote peer notified that the authentication session was completed, no more authentication data can be sent.");

	if (packet_cache.size() < in_data_arg.size() + 2) {
		packet_cache.resize(in_data_arg.size() + 2);
	}

	packet_cache.write[0] = NETWORK_COMMAND_SYS;
	packet_cache.write[1] = SYS_COMMAND_AUTH;
	memcpy(&packet_cache.write[2], in_data_arg.ptr(), in_data_arg.size());

	multiplayer_peer->set_target_peer(in_to);
	multiplayer_peer->set_transfer_channel(0);
	multiplayer_peer->set_transfer_mode(MultiplayerPeer::TRANSFER_MODE_RELIABLE);
	return _send(packet_cache.ptr(), in_data_arg.size() + 2);
}

Error SceneMultiplayer::complete_auth(int in_peer) {
	RETURN_VALUE_IF(multiplayer_peer.is_null() || multiplayer_peer->get_connection_status() != MultiplayerPeer::CONNECTION_CONNECTED, ERR_UNCONFIGURED);
	RETURN_VALUE_IF(!pending_peers.has(in_peer), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_MSG(pending_peers[in_peer].local, ERR_FILE_CANT_WRITE, "The authentication session was already marked as completed.");
	pending_peers[in_peer].local = true;

	// Notify the remote peer that the authentication has completed.
	uint8_t buf[2] = { NETWORK_COMMAND_SYS, SYS_COMMAND_AUTH };
	multiplayer_peer->set_target_peer(in_peer);
	multiplayer_peer->set_transfer_channel(0);
	multiplayer_peer->set_transfer_mode(MultiplayerPeer::TRANSFER_MODE_RELIABLE);
	Error err = _send(buf, 2);

	// The remote peer already reported the authentication as completed, so admit the peer.
	// May generate new packets, so it must happen after sending confirmation.
	if (pending_peers[in_peer].remote) {
		pending_peers.erase(in_peer);
		_admit_peer(in_peer);
	}
	return err;
}

void SceneMultiplayer::set_auth_callback(Callable in_callback) {
	auth_callback = in_callback;
}

Callable SceneMultiplayer::get_auth_callback() const {
	return auth_callback;
}

void SceneMultiplayer::set_auth_timeout(double in_timeout) {
	RETURN_IF_MSG(in_timeout < 0, "Timeout must be greater or equal to 0 (where 0 means no timeout)");
	auth_timeout = uint64_t(in_timeout * 1000);
}

double SceneMultiplayer::get_auth_timeout() const {
	return double(auth_timeout) / 1000.0;
}

void SceneMultiplayer::_process_raw(int in_from, const uint8_t *in_packet, int in_packet_len) {
	RETURN_IF_MSG(in_packet_len < 2, "Invalid packet received. Size too small.");

	Vector<uint8_t> out;
	int len = in_packet_len - 1;
	out.resize(len);
	{
		uint8_t *w = out.ptrw();
		memcpy(&w[0], &in_packet[1], len);
	}
	emit_signal(CACHED_NAME("peer_packet"), in_from, out);
}

int SceneMultiplayer::get_unique_id() {
	RETURN_VALUE_IF_MSG(multiplayer_peer.is_null(), 0, "No multiplayer peer is assigned. Unable to get unique ID.");
	return multiplayer_peer->get_unique_id();
}

void SceneMultiplayer::set_refuse_new_connections(bool in_refuse) {
	RETURN_IF_MSG(multiplayer_peer.is_null(), "No multiplayer peer is assigned. Unable to set 'refuse_new_connections'.");
	multiplayer_peer->set_refuse_new_connections(in_refuse);
}

bool SceneMultiplayer::is_refusing_new_connections() const {
	RETURN_VALUE_IF_MSG(multiplayer_peer.is_null(), false, "No multiplayer peer is assigned. Unable to get 'refuse_new_connections'.");
	return multiplayer_peer->is_refusing_new_connections();
}

Vector<int> SceneMultiplayer::get_peer_ids() {
	RETURN_VALUE_IF_MSG(multiplayer_peer.is_null(), Vector<int>(), "No multiplayer peer is assigned. Assume no peers are connected.");

	Vector<int> ret;
	for (const int &E : connected_peers) {
		ret.push_back(E);
	}

	return ret;
}

Vector<int> SceneMultiplayer::get_authenticating_peer_ids() {
	Vector<int> out;
	out.resize(pending_peers.size());
	int idx = 0;
	for (const KeyValue<int, PendingPeer> &E : pending_peers) {
		out.write[idx++] = E.key;
	}
	return out;
}

void SceneMultiplayer::set_allow_object_decoding(bool in_enable) {
	allow_object_decoding = in_enable;
}

bool SceneMultiplayer::is_object_decoding_allowed() const {
	return allow_object_decoding;
}

String SceneMultiplayer::get_rpc_md5(const Object *in_obj) {
	return rpc->get_rpc_md5(in_obj);
}

Error SceneMultiplayer::rpcp(Object *in_obj, int in_peer_id, const StringName &in_method, const Variant **in_arg, int in_argcount) {
	return rpc->rpcp(in_obj, in_peer_id, in_method, in_arg, in_argcount);
}

Error SceneMultiplayer::object_configuration_add(Object *in_obj, Variant in_config) {
	if (in_obj == nullptr && in_config.get_type() == Variant::ENTITY_PATH) {
		set_root_path(in_config);
		return OK;
	}
	MultiplayerSpawner *spawner = Object::cast_to<MultiplayerSpawner>(in_config.get_validated_object());
	MultiplayerSynchronizer *sync = Object::cast_to<MultiplayerSynchronizer>(in_config.get_validated_object());
	if (spawner) {
		return replicator->on_spawn(in_obj, in_config);
	} else if (sync) {
		return replicator->on_replication_start(in_obj, in_config);
	}
	return ERR_INVALID_PARAMETER;
}

Error SceneMultiplayer::object_configuration_remove(Object *in_obj, Variant in_config) {
	if (in_obj == nullptr && in_config.get_type() == Variant::ENTITY_PATH) {
		RETURN_VALUE_IF(root_path != in_config.operator EntityPath(), ERR_INVALID_PARAMETER);
		set_root_path(EntityPath());
		return OK;
	}
	MultiplayerSpawner *spawner = Object::cast_to<MultiplayerSpawner>(in_config.get_validated_object());
	MultiplayerSynchronizer *sync = Object::cast_to<MultiplayerSynchronizer>(in_config.get_validated_object());
	if (spawner) {
		return replicator->on_despawn(in_obj, in_config);
	}
	if (sync) {
		return replicator->on_replication_stop(in_obj, in_config);
	}
	return ERR_INVALID_PARAMETER;
}

void SceneMultiplayer::set_server_relay_enabled(bool in_enabled) {
	server_relay = in_enabled;
}

bool SceneMultiplayer::is_server_relay_enabled() const {
	return server_relay;
}

void SceneMultiplayer::set_max_sync_packet_size(int in_size_arg) {
	replicator->set_max_sync_packet_size(in_size_arg);
}

int SceneMultiplayer::get_max_sync_packet_size() const {
	return replicator->get_max_sync_packet_size();
}

void SceneMultiplayer::set_max_delta_packet_size(int in_size_arg) {
	replicator->set_max_delta_packet_size(in_size_arg);
}

int SceneMultiplayer::get_max_delta_packet_size() const {
	return replicator->get_max_delta_packet_size();
}

void SceneMultiplayer::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_root_path", "path"), &SceneMultiplayer::set_root_path);
	ClassRegistry::bind_method(D_METHOD("get_root_path"), &SceneMultiplayer::get_root_path);
	ClassRegistry::bind_method(D_METHOD("clear"), &SceneMultiplayer::clear);

	ClassRegistry::bind_method(D_METHOD("disconnect_peer", "id"), &SceneMultiplayer::disconnect_peer);

	ClassRegistry::bind_method(D_METHOD("get_authenticating_peers"), &SceneMultiplayer::get_authenticating_peer_ids);
	ClassRegistry::bind_method(D_METHOD("send_auth", "id", "data"), &SceneMultiplayer::send_auth);
	ClassRegistry::bind_method(D_METHOD("complete_auth", "id"), &SceneMultiplayer::complete_auth);

	ClassRegistry::bind_method(D_METHOD("set_auth_callback", "callback"), &SceneMultiplayer::set_auth_callback);
	ClassRegistry::bind_method(D_METHOD("get_auth_callback"), &SceneMultiplayer::get_auth_callback);
	ClassRegistry::bind_method(D_METHOD("set_auth_timeout", "timeout"), &SceneMultiplayer::set_auth_timeout);
	ClassRegistry::bind_method(D_METHOD("get_auth_timeout"), &SceneMultiplayer::get_auth_timeout);

	ClassRegistry::bind_method(D_METHOD("set_refuse_new_connections", "refuse"), &SceneMultiplayer::set_refuse_new_connections);
	ClassRegistry::bind_method(D_METHOD("is_refusing_new_connections"), &SceneMultiplayer::is_refusing_new_connections);
	ClassRegistry::bind_method(D_METHOD("set_allow_object_decoding", "enable"), &SceneMultiplayer::set_allow_object_decoding);
	ClassRegistry::bind_method(D_METHOD("is_object_decoding_allowed"), &SceneMultiplayer::is_object_decoding_allowed);
	ClassRegistry::bind_method(D_METHOD("set_server_relay_enabled", "enabled"), &SceneMultiplayer::set_server_relay_enabled);
	ClassRegistry::bind_method(D_METHOD("is_server_relay_enabled"), &SceneMultiplayer::is_server_relay_enabled);
	ClassRegistry::bind_method(D_METHOD("send_bytes", "bytes", "id", "mode", "channel"), &SceneMultiplayer::send_bytes, DEFVAL(MultiplayerPeer::TARGET_PEER_BROADCAST), DEFVAL(MultiplayerPeer::TRANSFER_MODE_RELIABLE), DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("get_max_sync_packet_size"), &SceneMultiplayer::get_max_sync_packet_size);
	ClassRegistry::bind_method(D_METHOD("set_max_sync_packet_size", "size"), &SceneMultiplayer::set_max_sync_packet_size);
	ClassRegistry::bind_method(D_METHOD("get_max_delta_packet_size"), &SceneMultiplayer::get_max_delta_packet_size);
	ClassRegistry::bind_method(D_METHOD("set_max_delta_packet_size", "size"), &SceneMultiplayer::set_max_delta_packet_size);

	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "root_path"), "set_root_path", "get_root_path");
	ADD_PROPERTY(PropertyInfo(Variant::CALLABLE, "auth_callback"), "set_auth_callback", "get_auth_callback");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "auth_timeout", PROPERTY_HINT_RANGE, "0,30,0.1,or_greater,suffix:s"), "set_auth_timeout", "get_auth_timeout");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_object_decoding"), "set_allow_object_decoding", "is_object_decoding_allowed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "refuse_new_connections"), "set_refuse_new_connections", "is_refusing_new_connections");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "server_relay"), "set_server_relay_enabled", "is_server_relay_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_sync_packet_size"), "set_max_sync_packet_size", "get_max_sync_packet_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_delta_packet_size"), "set_max_delta_packet_size", "get_max_delta_packet_size");

	ADD_PROPERTY_DEFAULT("refuse_new_connections", false);

	ADD_SIGNAL(MethodInfo("peer_authenticating", PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("peer_authentication_failed", PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("peer_packet", PropertyInfo(Variant::INT, "id"), PropertyInfo(Variant::PACKED_BYTE_ARRAY, "packet")));
}

SceneMultiplayer::SceneMultiplayer() {
	relay_buffer.instantiate();
	cache.instantiate(this);
	replicator.instantiate(this, cache.ptr());
	rpc.instantiate(this, cache.ptr(), replicator.ptr());
	set_multiplayer_peer(Ref<OfflineMultiplayerPeer>(heap_new(OfflineMultiplayerPeer)));
}

SceneMultiplayer::~SceneMultiplayer() {
	clear();
	// Ensure unref in reverse order for safety (we shouldn't use those pointers in the deconstructors anyway).
	rpc.unref();
	replicator.unref();
	cache.unref();
}
