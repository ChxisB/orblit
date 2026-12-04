/**************************************************************************/
/*  scene_rpc_interface.cpp                                               */

#include "scene_rpc_interface.h"

#include "scene_multiplayer.h"

#include "core/debugger/engine_debugger.h"
#include "core/io/marshalls.h"
#include "core/object/callable_mp.h"
#include "scene/stage/entity.h"
#include "scene/stage/multiplayer_api.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

// The RPC meta is composed by a single byte that contains (starting from the least significant bit):
// - `NetworkCommands` in the first four bits.
// - `NetworkNodeIdCompression` in the next 2 bits.
// - `NetworkNameIdCompression` in the next 1 bit.
// - `byte_only_or_no_args` in the next 1 bit.
#define NODE_ID_COMPRESSION_SHIFT SceneMultiplayer::CMD_FLAG_0_SHIFT
#define NAME_ID_COMPRESSION_SHIFT SceneMultiplayer::CMD_FLAG_2_SHIFT
#define BYTE_ONLY_OR_NO_ARGS_SHIFT SceneMultiplayer::CMD_FLAG_3_SHIFT

#define NODE_ID_COMPRESSION_FLAG ((1 << NODE_ID_COMPRESSION_SHIFT) | (1 << (NODE_ID_COMPRESSION_SHIFT + 1)))
#define NAME_ID_COMPRESSION_FLAG (1 << NAME_ID_COMPRESSION_SHIFT)
#define BYTE_ONLY_OR_NO_ARGS_FLAG (1 << BYTE_ONLY_OR_NO_ARGS_SHIFT)

#ifdef DEBUG_ENABLED
_FORCE_INLINE_ void SceneRPCInterface::_profile_node_data(const String &in_what, ObjectID in_id_arg, int in_size_arg) {
	if (EngineDebugger::is_profiling("multiplayer:rpc")) {
		Array values = { in_what, in_id_arg, in_size_arg };
		EngineDebugger::profiler_add_frame_data("multiplayer:rpc", values);
	}
}
#endif

// Returns the packet size stripping the node path added when the node is not yet cached.
int get_packet_len(uint32_t in_node_target, int in_packet_len) {
	if (in_node_target & 0x80000000) {
		int ofs = in_node_target & 0x7FFFFFFF;
		return in_packet_len - (in_packet_len - ofs);
	} else {
		return in_packet_len;
	}
}

void SceneRPCInterface::_parse_rpc_config(const Variant &in_config, bool in_for_node, RPCConfigCache &out_cache) {
	if (in_config.get_type() == Variant::NIL) {
		return;
	}
	RETURN_IF(in_config.get_type() != Variant::DICTIONARY);
	const Dictionary config = in_config;
	Array names = config.keys();
	names.sort_custom(static_callable(&StringLikeVariantOrder::compare)); // Ensure ID order
	for (int i = 0; i < names.size(); i++) {
		CONTINUE_IF(!names[i].is_string());
		String name = names[i].operator String();
		CONTINUE_IF(config[name].get_type() != Variant::DICTIONARY);
		CONTINUE_IF(!config[name].operator Dictionary().has("rpc_mode"));
		Dictionary dict = config[name];
		// Default values should match `rpc_annotation()`.
		RPCConfig cfg;
		cfg.name = name;
		cfg.rpc_mode = ((MultiplayerAPI::RPCMode)dict.get("rpc_mode", MultiplayerAPI::RPC_MODE_AUTHORITY).operator int());
		cfg.transfer_mode = ((MultiplayerPeer::TransferMode)dict.get("transfer_mode", MultiplayerPeer::TRANSFER_MODE_RELIABLE).operator int());
		cfg.call_local = dict.get("call_local", false).operator bool();
		cfg.channel = dict.get("channel", 0).operator int();
		uint16_t id = ((uint16_t)i);
		if (in_for_node) {
			id |= (1 << 15);
		}
		out_cache.configs[id] = cfg;
		out_cache.ids[name] = id;
	}
}

const SceneRPCInterface::RPCConfigCache &SceneRPCInterface::_get_node_config(const Entity *in_node_arg) {
	const ObjectID oid = in_node_arg->get_instance_id();
	if (rpc_cache.has(oid)) {
		return rpc_cache[oid];
	}
	RPCConfigCache cache;
	_parse_rpc_config(in_node_arg->get_entity_rpc_config(), true, cache);
	if (in_node_arg->get_script_instance()) {
		_parse_rpc_config(in_node_arg->get_script_instance()->get_rpc_config(), false, cache);
	}
	rpc_cache[oid] = cache;
	return rpc_cache[oid];
}

String SceneRPCInterface::get_rpc_md5(const Object *in_obj) {
	const Entity *node = Object::cast_to<Entity>(in_obj);
	RETURN_VALUE_IF_NULL(node, "");
	const RPCConfigCache cache = _get_node_config(node);
	String rpc_list;
	for (const KeyValue<uint16_t, RPCConfig> &config : cache.configs) {
		rpc_list += String(config.value.name);
	}
	return rpc_list.md5_text();
}

Entity *SceneRPCInterface::_process_get_node(int in_from, const uint8_t *in_packet, uint32_t in_node_target, int in_packet_len) {
	Entity *root_node = Stage::get_singleton()->get_root()->get_entity(multiplayer->get_root_path());
	RETURN_VALUE_IF_NULL(root_node, nullptr);
	Entity *node = nullptr;

	if (in_node_target & 0x80000000) {
		// Use full path (not cached yet).
		int ofs = in_node_target & 0x7FFFFFFF;

		RETURN_VALUE_IF_MSG(ofs >= in_packet_len, nullptr, "Invalid packet received. Size smaller than declared.");

		String paths = String::utf8((const char *)&in_packet[ofs], in_packet_len - ofs);

		EntityPath np = paths;

		node = root_node->get_entity(np);

		if (!node) {
			PRINT_ERROR("Failed to get path from RPC: " + String(np) + ".");
		}
		return node;
	} else {
		// Use cached path.
		return Object::cast_to<Entity>(multiplayer_cache->get_cached_object(in_from, in_node_target));
	}
}

void SceneRPCInterface::process_rpc(int in_from, const uint8_t *in_packet, int in_packet_len) {
	// Extract packet meta
	int packet_min_size = 1;
	int name_id_offset = 1;
	RETURN_IF_MSG(in_packet_len < packet_min_size, "Invalid packet received. Size too small.");
	// Compute the meta size, which depends on the compression level.
	int node_id_compression = (in_packet[0] & NODE_ID_COMPRESSION_FLAG) >> NODE_ID_COMPRESSION_SHIFT;
	int name_id_compression = (in_packet[0] & NAME_ID_COMPRESSION_FLAG) >> NAME_ID_COMPRESSION_SHIFT;

	switch (node_id_compression) {
		case NETWORK_NODE_ID_COMPRESSION_8:
			packet_min_size += 1;
			name_id_offset += 1;
			break;
		case NETWORK_NODE_ID_COMPRESSION_16:
			packet_min_size += 2;
			name_id_offset += 2;
			break;
		case NETWORK_NODE_ID_COMPRESSION_32:
			packet_min_size += 4;
			name_id_offset += 4;
			break;
		default:
			RETURN_AFTER_ERROR_MSG("Was not possible to extract the node id compression mode.");
	}
	switch (name_id_compression) {
		case NETWORK_NAME_ID_COMPRESSION_8:
			packet_min_size += 1;
			break;
		case NETWORK_NAME_ID_COMPRESSION_16:
			packet_min_size += 2;
			break;
		default:
			RETURN_AFTER_ERROR_MSG("Was not possible to extract the name id compression mode.");
	}
	RETURN_IF_MSG(in_packet_len < packet_min_size, "Invalid packet received. Size too small.");

	uint32_t node_target = 0;
	switch (node_id_compression) {
		case NETWORK_NODE_ID_COMPRESSION_8:
			node_target = in_packet[1];
			break;
		case NETWORK_NODE_ID_COMPRESSION_16:
			node_target = decode_uint16(in_packet + 1);
			break;
		case NETWORK_NODE_ID_COMPRESSION_32:
			node_target = decode_uint32(in_packet + 1);
			break;
		default:
			// Unreachable, checked before.
			CRASH_ALWAYS();
	}

	Entity *node = _process_get_node(in_from, in_packet, node_target, in_packet_len);
	RETURN_IF_NULL_MSG(node, "Invalid packet received. Requested node was not found.");

	uint16_t name_id = 0;
	switch (name_id_compression) {
		case NETWORK_NAME_ID_COMPRESSION_8:
			name_id = in_packet[name_id_offset];
			break;
		case NETWORK_NAME_ID_COMPRESSION_16:
			name_id = decode_uint16(in_packet + name_id_offset);
			break;
		default:
			// Unreachable, checked before.
			CRASH_ALWAYS();
	}

	const int packet_len = get_packet_len(node_target, in_packet_len);
	_process_rpc(node, name_id, in_from, in_packet, packet_len, packet_min_size);
}

static String _get_rpc_mode_string(MultiplayerAPI::RPCMode in_mode) {
	switch (in_mode) {
		case MultiplayerAPI::RPC_MODE_DISABLED:
			return "disabled";
		case MultiplayerAPI::RPC_MODE_ANY_PEER:
			return "any_peer";
		case MultiplayerAPI::RPC_MODE_AUTHORITY:
			return "authority";
	}
	RETURN_VALUE_AFTER_ERROR_MSG(String(), "Invalid RPC mode.");
}

void SceneRPCInterface::_process_rpc(Entity *in_node_arg, const uint16_t in_rpc_method_id, int in_from, const uint8_t *in_packet, int in_packet_len, int in_offset_arg) {
	RETURN_IF_MSG(in_offset_arg > in_packet_len, "Invalid packet received. Size too small.");

	// Check that remote can call the RPC on this node.
	const RPCConfigCache &cache_config = _get_node_config(in_node_arg);
	RETURN_IF(!cache_config.configs.has(in_rpc_method_id));
	const RPCConfig &config = cache_config.configs[in_rpc_method_id];

	bool can_call = false;
	switch (config.rpc_mode) {
		case MultiplayerAPI::RPC_MODE_DISABLED: {
			can_call = false;
		} break;
		case MultiplayerAPI::RPC_MODE_ANY_PEER: {
			can_call = true;
		} break;
		case MultiplayerAPI::RPC_MODE_AUTHORITY: {
			can_call = in_from == in_node_arg->get_multiplayer_authority();
		} break;
	}

	RETURN_IF_MSG(!can_call, "RPC '" + String(config.name) + "' is not allowed on node " + String(in_node_arg->get_path()) + " from: " + itos(in_from) + ". Mode is \"" + _get_rpc_mode_string(config.rpc_mode) + "\", authority is " + itos(in_node_arg->get_multiplayer_authority()) + ".");

	int argc = 0;

	const bool byte_only_or_no_args = in_packet[0] & BYTE_ONLY_OR_NO_ARGS_FLAG;
	if (byte_only_or_no_args) {
		if (in_offset_arg < in_packet_len) {
			// This packet contains only bytes.
			argc = 1;
		}
	} else {
		// Normal variant, takes the argument count from the packet.
		RETURN_IF_MSG(in_offset_arg >= in_packet_len, "Invalid packet received. Size too small.");
		argc = in_packet[in_offset_arg];
		in_offset_arg += 1;
	}

	Vector<Variant> args;
	Vector<const Variant *> argp;
	args.resize(argc);
	argp.resize(argc);

#ifdef DEBUG_ENABLED
	_profile_node_data("rpc_in", in_node_arg->get_instance_id(), in_packet_len);
#endif

	int out;
	MultiplayerAPI::decode_and_decompress_variants(args, &in_packet[in_offset_arg], in_packet_len - in_offset_arg, out, byte_only_or_no_args, multiplayer->is_object_decoding_allowed());
	for (int i = 0; i < argc; i++) {
		argp.write[i] = &args[i];
	}

	Callable::CallError ce;

	in_node_arg->callp(config.name, (const Variant **)argp.ptr(), argc, ce);
	if (ce.error != Callable::CallError::CALL_OK) {
		String error = Variant::get_call_error_text(in_node_arg, config.name, (const Variant **)argp.ptr(), argc, ce);
		error = "RPC - " + error;
		PRINT_ERROR(error);
	}
}

void SceneRPCInterface::_send_rpc(Entity *in_node_arg, int in_to, uint16_t in_rpc_id, const RPCConfig &in_config, const StringName &in_name_arg, const Variant **in_arg, int in_argcount) {
	Ref<MultiplayerPeer> peer = multiplayer->get_multiplayer_peer();
	RETURN_IF_MSG(peer.is_null(), "Attempt to call RPC without active multiplayer peer.");

	RETURN_IF_MSG(peer->get_connection_status() == MultiplayerPeer::CONNECTION_CONNECTING, "Attempt to call RPC while multiplayer peer is not connected yet.");

	RETURN_IF_MSG(peer->get_connection_status() == MultiplayerPeer::CONNECTION_DISCONNECTED, "Attempt to call RPC while multiplayer peer is disconnected.");

	RETURN_IF_MSG(in_argcount > 255, "Too many arguments (>255).");

	if (in_to != 0 && !multiplayer->get_connected_peers().has(Math::abs(in_to))) {
		RETURN_IF_MSG(in_to == multiplayer->get_unique_id(), "Attempt to call RPC on yourself! Peer unique ID: " + itos(multiplayer->get_unique_id()) + ".");

		RETURN_AFTER_ERROR_MSG("Attempt to call RPC with unknown peer ID: " + itos(in_to) + ".");
	}

	// See if all peers have cached path (if so, call can be fast) while building the RPC target list.
	HashSet<int> targets;
	int psc_id = -1;
	bool has_all_peers = true;
	const ObjectID oid = in_node_arg->get_instance_id();
	if (in_to > 0) {
		RETURN_IF_MSG(!multiplayer_replicator->is_rpc_visible(oid, in_to), "Attempt to call an RPC to a peer that cannot see this node. Peer ID: " + itos(in_to));
		targets.insert(in_to);
		has_all_peers = multiplayer_cache->send_object_cache(in_node_arg, in_to, psc_id);
	} else {
		bool restricted = !multiplayer_replicator->is_rpc_visible(oid, 0);
		for (const int &P : multiplayer->get_connected_peers()) {
			if (in_to < 0 && P == -in_to) {
				continue; // Excluded peer.
			}
			if (restricted && !multiplayer_replicator->is_rpc_visible(oid, P)) {
				continue; // Not visible to this peer.
			}
			targets.insert(P);
			bool has_peer = multiplayer_cache->send_object_cache(in_node_arg, P, psc_id);
			has_all_peers = has_all_peers && has_peer;
		}
	}
	if (targets.is_empty()) {
		return; // No one in sight.
	}

	// Create base packet, lots of hardcode because it must be tight.
	int ofs = 0;

#define MAKE_ROOM(m_amount) \
	if (packet_cache.size() < m_amount) \
		packet_cache.resize(m_amount);

	// Encode meta.
	uint8_t command_type = SceneMultiplayer::NETWORK_COMMAND_REMOTE_CALL;
	uint8_t node_id_compression = UINT8_MAX;
	uint8_t name_id_compression = UINT8_MAX;
	bool byte_only_or_no_args = false;

	MAKE_ROOM(1);
	// The meta is composed along the way, so just set 0 for now.
	packet_cache.write[0] = 0;
	ofs += 1;

	// Encode Entity ID.
	if (has_all_peers) {
		// Compress the node ID only if all the target peers already know it.
		if (psc_id >= 0 && psc_id <= 255) {
			// We can encode the id in 1 byte
			node_id_compression = NETWORK_NODE_ID_COMPRESSION_8;
			MAKE_ROOM(ofs + 1);
			packet_cache.write[ofs] = static_cast<uint8_t>(psc_id);
			ofs += 1;
		} else if (psc_id >= 0 && psc_id <= 65535) {
			// We can encode the id in 2 bytes
			node_id_compression = NETWORK_NODE_ID_COMPRESSION_16;
			MAKE_ROOM(ofs + 2);
			encode_uint16(static_cast<uint16_t>(psc_id), &(packet_cache.write[ofs]));
			ofs += 2;
		} else {
			// Too big, let's use 4 bytes.
			node_id_compression = NETWORK_NODE_ID_COMPRESSION_32;
			MAKE_ROOM(ofs + 4);
			encode_uint32(psc_id, &(packet_cache.write[ofs]));
			ofs += 4;
		}
	} else {
		// The targets don't know the node yet, so we need to use 32 bits int.
		node_id_compression = NETWORK_NODE_ID_COMPRESSION_32;
		MAKE_ROOM(ofs + 4);
		encode_uint32(psc_id, &(packet_cache.write[ofs]));
		ofs += 4;
	}

	// Encode method ID
	if (in_rpc_id <= UINT8_MAX) {
		// The ID fits in 1 byte
		name_id_compression = NETWORK_NAME_ID_COMPRESSION_8;
		MAKE_ROOM(ofs + 1);
		packet_cache.write[ofs] = static_cast<uint8_t>(in_rpc_id);
		ofs += 1;
	} else {
		// The ID is larger, let's use 2 bytes
		name_id_compression = NETWORK_NAME_ID_COMPRESSION_16;
		MAKE_ROOM(ofs + 2);
		encode_uint16(in_rpc_id, &(packet_cache.write[ofs]));
		ofs += 2;
	}

	int len;
	Error err = MultiplayerAPI::encode_and_compress_variants(in_arg, in_argcount, nullptr, len, &byte_only_or_no_args, multiplayer->is_object_decoding_allowed());
	RETURN_IF_MSG(err != OK, "Unable to encode RPC arguments. THIS IS LIKELY A BUG IN THE ENGINE!");
	if (byte_only_or_no_args) {
		MAKE_ROOM(ofs + len);
	} else {
		MAKE_ROOM(ofs + 1 + len);
		packet_cache.write[ofs] = in_argcount;
		ofs += 1;
	}
	if (len) {
		MultiplayerAPI::encode_and_compress_variants(in_arg, in_argcount, &packet_cache.write[ofs], len, &byte_only_or_no_args, multiplayer->is_object_decoding_allowed());
		ofs += len;
	}

	RETURN_IF(command_type > 7);
	RETURN_IF(node_id_compression > 3);
	RETURN_IF(name_id_compression > 1);

#ifdef DEBUG_ENABLED
	_profile_node_data("rpc_out", in_node_arg->get_instance_id(), ofs);
#endif

	// We can now set the meta
	packet_cache.write[0] = command_type + (node_id_compression << NODE_ID_COMPRESSION_SHIFT) + (name_id_compression << NAME_ID_COMPRESSION_SHIFT) + (byte_only_or_no_args ? BYTE_ONLY_OR_NO_ARGS_FLAG : 0);

	// Take chance and set transfer mode, since all send methods will use it.
	peer->set_transfer_channel(in_config.channel);
	peer->set_transfer_mode(in_config.transfer_mode);

	if (has_all_peers) {
		for (const int P : targets) {
			multiplayer->send_command(P, packet_cache.ptr(), ofs);
		}
	} else {
		// Unreachable because the node ID is never compressed if the peers doesn't know it.
		CRASH_IF(node_id_compression != NETWORK_NODE_ID_COMPRESSION_32);

		// Not all verified path, so send one by one.

		// Append path at the end, since we will need it for some packets.
		CharString pname = String(multiplayer->get_root_path().rel_path_to(in_node_arg->get_path())).utf8();
		int path_len = encode_cstring(pname.get_data(), nullptr);
		MAKE_ROOM(ofs + path_len);
		encode_cstring(pname.get_data(), &(packet_cache.write[ofs]));

		// Not all verified path, so check which needs the longer packet.
		for (const int P : targets) {
			bool confirmed = multiplayer_cache->is_cache_confirmed(in_node_arg, P);
			if (confirmed) {
				// This one confirmed path, so use id.
				encode_uint32(psc_id, &(packet_cache.write[1]));
				multiplayer->send_command(P, packet_cache.ptr(), ofs);
			} else {
				// This one did not confirm path yet, so use entire path (sorry!).
				encode_uint32(0x80000000 | ofs, &(packet_cache.write[1])); // Offset to path and flag.
				multiplayer->send_command(P, packet_cache.ptr(), ofs + path_len);
			}
		}
	}
}

Error SceneRPCInterface::rpcp(Object *in_obj, int in_peer_id, const StringName &in_method, const Variant **in_arg, int in_argcount) {
	Ref<MultiplayerPeer> peer = multiplayer->get_multiplayer_peer();
	RETURN_VALUE_IF_MSG(peer.is_null(), ERR_UNCONFIGURED, "Trying to call an RPC while no multiplayer peer is active.");
	Entity *node = Object::cast_to<Entity>(in_obj);
	RETURN_VALUE_IF_MSG(!node || !node->is_inside_stage(), ERR_INVALID_PARAMETER, "The object must be a valid Entity inside the Stage");
	RETURN_VALUE_IF_MSG(peer->get_connection_status() != MultiplayerPeer::CONNECTION_CONNECTED, ERR_CONNECTION_ERROR, "Trying to call an RPC via a multiplayer peer which is not connected.");

	int caller_id = multiplayer->get_unique_id();
	bool call_local_native = false;
	bool call_local_script = false;
	const RPCConfigCache &config_cache = _get_node_config(node);
	uint16_t rpc_id = config_cache.ids.has(in_method) ? config_cache.ids[in_method] : UINT16_MAX;
	RETURN_VALUE_IF_MSG(rpc_id == UINT16_MAX, ERR_INVALID_PARAMETER,
			vformat("Unable to get the RPC configuration for the function \"%s\" at path: \"%s\". This happens when the method is missing or not marked for RPCs in the local script.", in_method, node->get_path()));
	const RPCConfig &config = config_cache.configs[rpc_id];

	RETURN_VALUE_IF_MSG(in_peer_id == caller_id && !config.call_local, ERR_INVALID_PARAMETER, "RPC '" + in_method + "' on yourself is not allowed by selected mode.");

	if (in_peer_id == 0 || in_peer_id == caller_id || (in_peer_id < 0 && in_peer_id != -caller_id)) {
		if (rpc_id & (1 << 15)) {
			call_local_native = config.call_local;
		} else {
			call_local_script = config.call_local;
		}
	}

	if (in_peer_id != caller_id) {
		_send_rpc(node, in_peer_id, rpc_id, config, in_method, in_arg, in_argcount);
	}

	if (call_local_native) {
		Callable::CallError ce;

		multiplayer->set_remote_sender_override(multiplayer->get_unique_id());
		node->callp(in_method, in_arg, in_argcount, ce);
		multiplayer->set_remote_sender_override(0);

		if (ce.error != Callable::CallError::CALL_OK) {
			String error = Variant::get_call_error_text(node, in_method, in_arg, in_argcount, ce);
			error = "rpc() aborted in local call:  - " + error + ".";
			PRINT_ERROR(error);
			return FAILED;
		}
	}

	if (call_local_script) {
		Callable::CallError ce;
		ce.error = Callable::CallError::CALL_OK;

		multiplayer->set_remote_sender_override(multiplayer->get_unique_id());
		node->get_script_instance()->callp(in_method, in_arg, in_argcount, ce);
		multiplayer->set_remote_sender_override(0);

		if (ce.error != Callable::CallError::CALL_OK) {
			String error = Variant::get_call_error_text(node, in_method, in_arg, in_argcount, ce);
			error = "rpc() aborted in script local call:  - " + error + ".";
			PRINT_ERROR(error);
			return FAILED;
		}
	}
	return OK;
}
