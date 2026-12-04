/**************************************************************************/
/*  dtls_server.h                                                         */

#pragma once

#include "core/io/packet_peer_dtls.h"

class DTLSServer : public RefCounted {
	ORBLIT_CLASS(DTLSServer, RefCounted);

protected:
	static inline DTLSServer *(*_create)(bool in_notify_postinitialize) = nullptr;
	static void register_members();

	static inline bool available = false;

public:
	static bool is_available();
	static DTLSServer *create(bool in_notify_postinitialize = true);

	virtual Error setup(Ref<TLSOptions> in_options) = 0;
	virtual void stop() = 0;
	virtual Ref<PacketPeerDTLS> take_connection(Ref<PacketPeerUDP> in_peer) = 0;
};
