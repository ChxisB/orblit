/**************************************************************************/
/*  multiplayer_api.cpp                                                   */

#include "multiplayer_api.h"

#include "core/io/marshalls.h"
#include "core/object/class_registry.h"

StringName MultiplayerAPI::default_interface;

void MultiplayerAPI::set_default_interface(const StringName &in_interface) {
	RETURN_IF_MSG(!ClassRegistry::is_parent_class(in_interface, MultiplayerAPI::get_static_class_name()), vformat("Can't make %s the default multiplayer interface since it does not extend MultiplayerAPI.", in_interface));
	default_interface = StringName(in_interface, true);
}

StringName MultiplayerAPI::get_default_interface() {
	return default_interface;
}

Ref<MultiplayerAPI> MultiplayerAPI::create_default_interface() {
	if (default_interface != StringName()) {
		return Ref<MultiplayerAPI>(Object::cast_to<MultiplayerAPI>(ClassRegistry::instantiate(default_interface)));
	}
	return Ref<MultiplayerAPI>(heap_new(MultiplayerAPIExtension));
}

// The variant is compressed and encoded; The first byte contains all the meta
// information and the format is:
// - The first LSB 6 bits are used for the variant type.
// - The next two bits are used to store the encoding mode.
// - Boolean values uses the encoding mode to store the value.
#define VARIANT_META_TYPE_MASK 0x3F
#define VARIANT_META_EMODE_MASK 0xC0
#define VARIANT_META_BOOL_MASK 0x80
#define ENCODE_8 0 << 6
#define ENCODE_16 1 << 6
#define ENCODE_32 2 << 6
#define ENCODE_64 3 << 6
Error MultiplayerAPI::encode_and_compress_variant(const Variant &in_variant, uint8_t *out_buffer_arg, int &out_len_arg, bool in_allow_object_decoding) {
	// Unreachable because `VARIANT_MAX` == 38 and `ENCODE_VARIANT_MASK` == 77
	CRASH_IF(in_variant.get_type() > VARIANT_META_TYPE_MASK);

	uint8_t *buf = out_buffer_arg;
	out_len_arg = 0;
	uint8_t encode_mode = 0;

	switch (in_variant.get_type()) {
		case Variant::BOOL: {
			if (buf) {
				// We don't use encode_mode for booleans, so we can use it to store the value.
				buf[0] = (in_variant.operator bool()) ? (1 << 7) : 0;
				buf[0] |= in_variant.get_type();
			}
			out_len_arg += 1;
		} break;
		case Variant::INT: {
			if (buf) {
				// Reserve the first byte for the meta.
				buf += 1;
			}
			out_len_arg += 1;
			int64_t val = in_variant;
			if (val <= (int64_t)INT8_MAX && val >= (int64_t)INT8_MIN) {
				// Use 8 bit
				encode_mode = ENCODE_8;
				if (buf) {
					buf[0] = val;
				}
				out_len_arg += 1;
			} else if (val <= (int64_t)INT16_MAX && val >= (int64_t)INT16_MIN) {
				// Use 16 bit
				encode_mode = ENCODE_16;
				if (buf) {
					encode_uint16(val, buf);
				}
				out_len_arg += 2;
			} else if (val <= (int64_t)INT32_MAX && val >= (int64_t)INT32_MIN) {
				// Use 32 bit
				encode_mode = ENCODE_32;
				if (buf) {
					encode_uint32(val, buf);
				}
				out_len_arg += 4;
			} else {
				// Use 64 bit
				encode_mode = ENCODE_64;
				if (buf) {
					encode_uint64(val, buf);
				}
				out_len_arg += 8;
			}
			// Store the meta
			if (buf) {
				buf -= 1;
				buf[0] = encode_mode | in_variant.get_type();
			}
		} break;
		default:
			// Any other case is not yet compressed.
			RETURN_IF_ERROR(encode_variant(in_variant, out_buffer_arg, out_len_arg, in_allow_object_decoding));
			if (out_buffer_arg) {
				// The first byte is not used by the marshaling, so store the type
				// so we know how to decompress and decode this variant.
				out_buffer_arg[0] = in_variant.get_type();
			}
	}

	return OK;
}

Error MultiplayerAPI::decode_and_decompress_variant(Variant &out_variant, const uint8_t *in_buffer_arg, int in_len_arg, int *out_len_arg, bool in_allow_object_decoding) {
	const uint8_t *buf = in_buffer_arg;
	int len = in_len_arg;

	RETURN_VALUE_IF(len < 1, ERR_INVALID_DATA);
	uint8_t type = buf[0] & VARIANT_META_TYPE_MASK;
	uint8_t encode_mode = buf[0] & VARIANT_META_EMODE_MASK;

	RETURN_VALUE_IF(type >= Variant::VARIANT_MAX, ERR_INVALID_DATA);

	switch (type) {
		case Variant::BOOL: {
			bool val = (buf[0] & VARIANT_META_BOOL_MASK) > 0;
			out_variant = val;
			if (out_len_arg) {
				*out_len_arg = 1;
			}
		} break;
		case Variant::INT: {
			buf += 1;
			len -= 1;
			if (out_len_arg) {
				*out_len_arg = 1;
			}
			if (encode_mode == ENCODE_8) {
				// 8 bits.
				RETURN_VALUE_IF(len < 1, ERR_INVALID_DATA);
				int8_t val = buf[0];
				out_variant = val;
				if (out_len_arg) {
					(*out_len_arg) += 1;
				}
			} else if (encode_mode == ENCODE_16) {
				// 16 bits.
				RETURN_VALUE_IF(len < 2, ERR_INVALID_DATA);
				int16_t val = decode_uint16(buf);
				out_variant = val;
				if (out_len_arg) {
					(*out_len_arg) += 2;
				}
			} else if (encode_mode == ENCODE_32) {
				// 32 bits.
				RETURN_VALUE_IF(len < 4, ERR_INVALID_DATA);
				int32_t val = decode_uint32(buf);
				out_variant = val;
				if (out_len_arg) {
					(*out_len_arg) += 4;
				}
			} else {
				// 64 bits.
				RETURN_VALUE_IF(len < 8, ERR_INVALID_DATA);
				int64_t val = decode_uint64(buf);
				out_variant = val;
				if (out_len_arg) {
					(*out_len_arg) += 8;
				}
			}
		} break;
		default:
			RETURN_IF_ERROR(decode_variant(out_variant, in_buffer_arg, in_len_arg, out_len_arg, in_allow_object_decoding));
	}

	return OK;
}

Error MultiplayerAPI::encode_and_compress_variants(const Variant **in_variants, int in_count, uint8_t *in_buffer_arg, int &out_len_arg, bool *out_raw, bool in_allow_object_decoding) {
	out_len_arg = 0;
	int size = 0;

	if (in_count == 0) {
		if (out_raw) {
			*out_raw = true;
		}
		return OK;
	}

	// Try raw encoding optimization.
	if (out_raw && in_count == 1) {
		*out_raw = false;
		const Variant &v = *(in_variants[0]);
		if (v.get_type() == Variant::PACKED_BYTE_ARRAY) {
			*out_raw = true;
			const PackedByteArray pba = v;
			if (in_buffer_arg) {
				memcpy(in_buffer_arg, pba.ptr(), pba.size());
			}
			out_len_arg += pba.size();
		} else {
			encode_and_compress_variant(v, in_buffer_arg, size, in_allow_object_decoding);
			out_len_arg += size;
		}
		return OK;
	}

	// Regular encoding.
	for (int i = 0; i < in_count; i++) {
		const Variant &v = *(in_variants[i]);
		encode_and_compress_variant(v, in_buffer_arg ? in_buffer_arg + out_len_arg : nullptr, size, in_allow_object_decoding);
		out_len_arg += size;
	}
	return OK;
}

Error MultiplayerAPI::decode_and_decompress_variants(Vector<Variant> &out_variants, const uint8_t *in_buffer_arg, int in_len_arg, int &out_len_arg, bool in_raw, bool in_allow_object_decoding) {
	out_len_arg = 0;
	int argc = out_variants.size();
	if (argc == 0 && in_raw) {
		return OK;
	}
	RETURN_VALUE_IF(in_raw && argc != 1, ERR_INVALID_DATA);
	if (in_raw) {
		out_len_arg = in_len_arg;
		PackedByteArray pba;
		pba.resize(in_len_arg);
		memcpy(pba.ptrw(), in_buffer_arg, in_len_arg);
		out_variants.write[0] = pba;
		return OK;
	}

	for (int i = 0; i < argc; i++) {
		RETURN_VALUE_IF_MSG(out_len_arg >= in_len_arg, ERR_INVALID_DATA, "Invalid packet received. Size too small.");

		int vlen;
		Error err = MultiplayerAPI::decode_and_decompress_variant(out_variants.write[i], &in_buffer_arg[out_len_arg], in_len_arg - out_len_arg, &vlen, in_allow_object_decoding);
		RETURN_VALUE_IF_MSG(err != OK, err, "Invalid packet received. Unable to decode state variable.");
		out_len_arg += vlen;
	}
	return OK;
}

Error MultiplayerAPI::_rpc_bind(int in_peer, Object *in_object, const StringName &in_method, Array in_args) {
	Vector<Variant> args;
	Vector<const Variant *> argsp;
	args.resize(in_args.size());
	argsp.resize(in_args.size());
	Variant *ptr = args.ptrw();
	const Variant **pptr = argsp.ptrw();
	for (int i = 0; i < in_args.size(); i++) {
		ptr[i] = in_args[i];
		pptr[i] = &ptr[i];
	}
	return rpcp(in_object, in_peer, in_method, argsp.size() ? argsp.ptrw() : nullptr, argsp.size());
}

void MultiplayerAPI::register_members() {
	ClassRegistry::bind_method(D_METHOD("has_multiplayer_peer"), &MultiplayerAPI::has_multiplayer_peer);
	ClassRegistry::bind_method(D_METHOD("get_multiplayer_peer"), &MultiplayerAPI::get_multiplayer_peer);
	ClassRegistry::bind_method(D_METHOD("set_multiplayer_peer", "peer"), &MultiplayerAPI::set_multiplayer_peer);
	ClassRegistry::bind_method(D_METHOD("get_unique_id"), &MultiplayerAPI::get_unique_id);
	ClassRegistry::bind_method(D_METHOD("is_server"), &MultiplayerAPI::is_server);
	ClassRegistry::bind_method(D_METHOD("get_remote_sender_id"), &MultiplayerAPI::get_remote_sender_id);
	ClassRegistry::bind_method(D_METHOD("poll"), &MultiplayerAPI::poll);
	ClassRegistry::bind_method(D_METHOD("rpc", "peer", "object", "method", "arguments"), &MultiplayerAPI::_rpc_bind, DEFVAL(Array()));
	ClassRegistry::bind_method(D_METHOD("object_configuration_add", "object", "configuration"), &MultiplayerAPI::object_configuration_add);
	ClassRegistry::bind_method(D_METHOD("object_configuration_remove", "object", "configuration"), &MultiplayerAPI::object_configuration_remove);

	ClassRegistry::bind_method(D_METHOD("get_peers"), &MultiplayerAPI::get_peer_ids);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "multiplayer_peer", PROPERTY_HINT_RESOURCE_TYPE, MultiplayerPeer::get_static_class_name(), PROPERTY_USAGE_NONE), "set_multiplayer_peer", "get_multiplayer_peer");

	ClassRegistry::bind_static_method("MultiplayerAPI", D_METHOD("set_default_interface", "interface_name"), &MultiplayerAPI::set_default_interface);
	ClassRegistry::bind_static_method("MultiplayerAPI", D_METHOD("get_default_interface"), &MultiplayerAPI::get_default_interface);
	ClassRegistry::bind_static_method("MultiplayerAPI", D_METHOD("create_default_interface"), &MultiplayerAPI::create_default_interface);

	ADD_SIGNAL(MethodInfo("peer_connected", PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("peer_disconnected", PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("connected_to_server"));
	ADD_SIGNAL(MethodInfo("connection_failed"));
	ADD_SIGNAL(MethodInfo("server_disconnected"));

	BIND_ENUM_VALUE(RPC_MODE_DISABLED);
	BIND_ENUM_VALUE(RPC_MODE_ANY_PEER);
	BIND_ENUM_VALUE(RPC_MODE_AUTHORITY);
}

/// MultiplayerAPIExtension

Error MultiplayerAPIExtension::poll() {
	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_poll, err);
	return err;
}

void MultiplayerAPIExtension::set_multiplayer_peer(const Ref<MultiplayerPeer> &in_peer) {
	ORBLIT_VIRTUAL_CALL(_set_multiplayer_peer, in_peer);
}

Ref<MultiplayerPeer> MultiplayerAPIExtension::get_multiplayer_peer() {
	Ref<MultiplayerPeer> peer;
	ORBLIT_VIRTUAL_CALL(_get_multiplayer_peer, peer);
	return peer;
}

int MultiplayerAPIExtension::get_unique_id() {
	int id = 1;
	ORBLIT_VIRTUAL_CALL(_get_unique_id, id);
	return id;
}

Vector<int> MultiplayerAPIExtension::get_peer_ids() {
	Vector<int> ids;
	ORBLIT_VIRTUAL_CALL(_get_peer_ids, ids);
	return ids;
}

Error MultiplayerAPIExtension::rpcp(Object *in_obj, int in_peer_id, const StringName &in_method, const Variant **in_arg, int in_argcount) {
	if (!ORBLIT_VIRTUAL_IS_OVERRIDDEN(_rpc)) {
		return ERR_UNAVAILABLE;
	}
	Array args;
	for (int i = 0; i < in_argcount; i++) {
		args.push_back(*in_arg[i]);
	}
	Error ret = FAILED;
	ORBLIT_VIRTUAL_CALL(_rpc, in_peer_id, in_obj, in_method, args, ret);
	return ret;
}

int MultiplayerAPIExtension::get_remote_sender_id() {
	int id = 0;
	ORBLIT_VIRTUAL_CALL(_get_remote_sender_id, id);
	return id;
}

Error MultiplayerAPIExtension::object_configuration_add(Object *in_object, Variant in_config) {
	Error err = ERR_UNAVAILABLE;
	ORBLIT_VIRTUAL_CALL(_object_configuration_add, in_object, in_config, err);
	return err;
}

Error MultiplayerAPIExtension::object_configuration_remove(Object *in_object, Variant in_config) {
	Error err = ERR_UNAVAILABLE;
	ORBLIT_VIRTUAL_CALL(_object_configuration_remove, in_object, in_config, err);
	return err;
}

void MultiplayerAPIExtension::register_members() {
	ORBLIT_VIRTUAL_BIND(_poll);
	ORBLIT_VIRTUAL_BIND(_set_multiplayer_peer, "multiplayer_peer");
	ORBLIT_VIRTUAL_BIND(_get_multiplayer_peer);
	ORBLIT_VIRTUAL_BIND(_get_unique_id);
	ORBLIT_VIRTUAL_BIND(_get_peer_ids);
	ORBLIT_VIRTUAL_BIND(_rpc, "peer", "object", "method", "args");
	ORBLIT_VIRTUAL_BIND(_get_remote_sender_id);
	ORBLIT_VIRTUAL_BIND(_object_configuration_add, "object", "configuration");
	ORBLIT_VIRTUAL_BIND(_object_configuration_remove, "object", "configuration");
}
