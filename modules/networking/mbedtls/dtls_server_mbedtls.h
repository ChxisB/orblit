/**************************************************************************/
/*  dtls_server_mbedtls.h                                                 */

#pragma once

#include "tls_context_mbedtls.h"

#include "core/io/dtls_server.h"

class DTLSServerMbedTLS : public DTLSServer {
private:
	static DTLSServer *_create_func(bool in_notify_postinitialize);
	Ref<TLSOptions> tls_options;
	Ref<CookieContextMbedTLS> cookies;

public:
	static void initialize();
	static void finalize();

	Error setup(Ref<TLSOptions> in_options) override;
	void stop() override;
	Ref<PacketPeerDTLS> take_connection(Ref<PacketPeerUDP> in_peer) override;

	DTLSServerMbedTLS();
	~DTLSServerMbedTLS() override;
};
