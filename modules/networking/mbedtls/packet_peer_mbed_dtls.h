/**************************************************************************/
/*  packet_peer_mbed_dtls.h                                               */

#pragma once

#include "tls_context_mbedtls.h"

#include "core/io/packet_peer_dtls.h"

#include <mbedtls/timing.h>

class PacketPeerMbedDTLS : public PacketPeerDTLS {
private:
	enum {
		PACKET_BUFFER_SIZE = 65536
	};

	uint8_t packet_buffer[PACKET_BUFFER_SIZE];

	Status status = STATUS_DISCONNECTED;
	String hostname;

	Ref<PacketPeerUDP> base;

	static PacketPeerDTLS *_create_func(bool in_notify_postinitialize);

	static int bio_recv(void *ctx, unsigned char *buf, size_t len);
	static int bio_send(void *ctx, const unsigned char *buf, size_t len);
	void _cleanup();

protected:
	Ref<TLSContextMbedTLS> tls_ctx;
	mbedtls_timing_delay_context timer;

	Error _do_handshake();
	int _set_cookie();

public:
	virtual void poll();
	virtual Error accept_peer(Ref<PacketPeerUDP> in_base, Ref<TLSOptions> in_options, Ref<CookieContextMbedTLS> in_cookies = Ref<CookieContextMbedTLS>());
	virtual Error connect_to_peer(Ref<PacketPeerUDP> in_base, const String &in_hostname, Ref<TLSOptions> in_options = Ref<TLSOptions>());
	virtual Status get_status() const;

	virtual void disconnect_from_peer();

	virtual Error get_packet(const uint8_t **out_buffer_arg, int &out_buffer_size);
	virtual Error put_packet(const uint8_t *in_buffer_arg, int in_buffer_size);

	virtual int get_available_packet_count() const;
	virtual int get_max_packet_size() const;

	static void initialize_dtls();
	static void finalize_dtls();

	PacketPeerMbedDTLS();
	~PacketPeerMbedDTLS();
};
