/**************************************************************************/
/*  stream_peer_tls.h                                                     */

#pragma once

#include "core/crypto/crypto.h"
#include "core/io/stream_peer.h"

class StreamPeerTLS : public StreamPeer {
	ORBLIT_CLASS(StreamPeerTLS, StreamPeer);

protected:
	static StreamPeerTLS *(*_create)(bool in_notify_postinitialize);
	static void register_members();

public:
	enum Status {
		STATUS_DISCONNECTED,
		STATUS_HANDSHAKING,
		STATUS_CONNECTED,
		STATUS_ERROR,
		STATUS_ERROR_HOSTNAME_MISMATCH
	};

	virtual void poll() = 0;
	virtual Error accept_stream(Ref<StreamPeer> in_base, Ref<TLSOptions> in_options) = 0;
	virtual Error connect_to_stream(Ref<StreamPeer> in_base, const String &in_common_name, Ref<TLSOptions> in_options) = 0;
	virtual Status get_status() const = 0;
	virtual Ref<StreamPeer> get_stream() const = 0;

	virtual void disconnect_from_stream() = 0;

	static StreamPeerTLS *create(bool in_notify_postinitialize = true);

	static bool is_available();
};

DECLARE_VARIANT_ENUM(StreamPeerTLS::Status);
