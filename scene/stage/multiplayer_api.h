/**************************************************************************/
/*  multiplayer_api.h                                                     */

#pragma once

#include "core/object/ref_counted.h"
#include "scene/stage/multiplayer_peer.h"

class MultiplayerAPI : public RefCounted {
	ORBLIT_CLASS(MultiplayerAPI, RefCounted);

private:
	static StringName default_interface;

protected:
	static void register_members();
	Error _rpc_bind(int in_peer, Object *in_obj, const StringName &in_method, Array args = Array());

public:
	enum RPCMode {
		RPC_MODE_DISABLED, // No rpc for this method, calls to this will be blocked (default)
		RPC_MODE_ANY_PEER, // Any peer can call this RPC
		RPC_MODE_AUTHORITY, // Only the node's multiplayer authority (server by default) can call this RPC
	};

	static Ref<MultiplayerAPI> create_default_interface();
	static void set_default_interface(const StringName &in_interface);
	static StringName get_default_interface();

	static Error encode_and_compress_variant(const Variant &in_variant, uint8_t *in_buffer_arg, int &out_len_arg, bool in_allow_object_decoding);
	static Error decode_and_decompress_variant(Variant &out_variant, const uint8_t *in_buffer_arg, int in_len_arg, int *out_len_arg, bool in_allow_object_decoding);
	static Error encode_and_compress_variants(const Variant **in_variants, int in_count, uint8_t *in_buffer_arg, int &out_len_arg, bool *out_raw = nullptr, bool in_allow_object_decoding = false);
	static Error decode_and_decompress_variants(Vector<Variant> &out_variants, const uint8_t *in_buffer_arg, int in_len_arg, int &out_len_arg, bool in_raw = false, bool in_allow_object_decoding = false);

	virtual Error poll() = 0;
	virtual void set_multiplayer_peer(const Ref<MultiplayerPeer> &in_peer) = 0;
	virtual Ref<MultiplayerPeer> get_multiplayer_peer() = 0;
	virtual int get_unique_id() = 0;
	virtual Vector<int> get_peer_ids() = 0;

	virtual Error rpcp(Object *in_obj, int in_peer_id, const StringName &in_method, const Variant **in_arg, int in_argcount) = 0;
	virtual int get_remote_sender_id() = 0;

	virtual Error object_configuration_add(Object *in_object, Variant in_config) = 0;
	virtual Error object_configuration_remove(Object *in_object, Variant in_config) = 0;

	bool has_multiplayer_peer() { return get_multiplayer_peer().is_valid(); }
	bool is_server() { return get_unique_id() == MultiplayerPeer::TARGET_PEER_SERVER; }

	virtual ~MultiplayerAPI() {}
};

DECLARE_VARIANT_ENUM(MultiplayerAPI::RPCMode);

class MultiplayerAPIExtension : public MultiplayerAPI {
	ORBLIT_CLASS(MultiplayerAPIExtension, MultiplayerAPI);

protected:
	static void register_members();

public:
	virtual Error poll() override;
	virtual void set_multiplayer_peer(const Ref<MultiplayerPeer> &in_peer) override;
	virtual Ref<MultiplayerPeer> get_multiplayer_peer() override;
	virtual int get_unique_id() override;
	virtual Vector<int> get_peer_ids() override;

	virtual Error rpcp(Object *in_obj, int in_peer_id, const StringName &in_method, const Variant **in_arg, int in_argcount) override;
	virtual int get_remote_sender_id() override;

	virtual Error object_configuration_add(Object *in_object, Variant in_config) override;
	virtual Error object_configuration_remove(Object *in_object, Variant in_config) override;

	// Extensions
	ORBLIT_VIRTUAL0R(Error, _poll);
	ORBLIT_VIRTUAL1(_set_multiplayer_peer, Ref<MultiplayerPeer>);
	ORBLIT_VIRTUAL0R(Ref<MultiplayerPeer>, _get_multiplayer_peer);
	ORBLIT_VIRTUAL0RC(int, _get_unique_id);
	ORBLIT_VIRTUAL0RC(PackedInt32Array, _get_peer_ids);
	ORBLIT_VIRTUAL4R(Error, _rpc, int, Object *, StringName, Array);
	ORBLIT_VIRTUAL0RC(int, _get_remote_sender_id);
	ORBLIT_VIRTUAL2R(Error, _object_configuration_add, Object *, Variant);
	ORBLIT_VIRTUAL2R(Error, _object_configuration_remove, Object *, Variant);
};
